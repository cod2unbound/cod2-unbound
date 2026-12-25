"""Discover CoD2 IPv4 servers from operator-selected UDP masters."""
import asyncio
import ipaddress
import re
import secrets
import socket
import struct
from collections import Counter, deque
from contextlib import closing

OOB = b'\xff' * 4
RESPONSE = OOB + b'getserversResponse'
MAX_SERVERS = 20000
# Name, time and router services live below. No game server does, and a listed
# address gets a player's packets without being asked first.
LOWEST_PORT = 1024
MASTER_GRACE_SECONDS = 60
MASTER_INTERVAL = 15
MASTER_TIMEOUT = 2
MASTER_QUIET = .25  # Packets sent together can overtake each other, also the last one.


def _usable(ip, port):
    return ip.is_global and not ip.is_multicast and port >= LOWEST_PORT


def _parse_reply(packet):
    """Return the usable addresses and whether the list ends here, or None for an incomplete reply.

    The masters send a list as several packets. Every one but the last ends with
    EOT, which only ends the packet. The last one ends with EOF.
    """
    if not packet.startswith(RESPONSE):
        return None
    start = packet.find(b'\\', len(RESPONSE))
    if start < 0:
        return None
    servers = []
    pos = start
    while pos + 7 < len(packet) and packet[pos + 7] == ord('\\'):
        ip = ipaddress.IPv4Address(packet[pos + 1:pos + 5])
        port = struct.unpack_from('!H', packet, pos + 5)[0]
        if _usable(ip, port):
            servers.append((str(ip), port))
        pos += 7
    # A complete record can be filtered out. Only the end of the list
    # makes a packet with no complete records an authoritative empty list.
    tail = packet[pos:].rstrip(b'\0')
    if tail == b'\\EOF':
        return servers, True
    if tail == b'\\EOT' or tail == b'\\' and pos != start:
        return servers, False
    return None


def parse_servers(packet):
    reply = _parse_reply(packet)
    if reply is not None:
        yield from reply[0]


async def ipv4(host, port):
    addresses = await asyncio.get_running_loop().getaddrinfo(
        host, port, family=socket.AF_INET, type=socket.SOCK_DGRAM)
    return addresses[0][4]


# Share only the directory fields. Never cache a status reply, a challenge,
# client details or arbitrary server variables.
INFO_FIELDS = set(b'protocol hostname mapname clients sv_maxclients gametype pure minping maxping '
                  b'game sv_allowanonymous con_disabled pswrd ff kc hw mod voice pb'.split())
# A pass over 1000 servers takes 17 seconds, and a server whose reply was lost
# keeps its details until the pass after the next.
INFO_LIFETIME = 45
INFO_RATE = 60
INFO_WINDOW = 1.01  # Leave 10 ms for timer and delivery jitter per 60 sends.
INFO_SPACING = .1  # Between two questions to one address, which can run many servers.
# The questions for the launcher's list go out only while somebody looks at it.
LOOK_SECONDS = 60  # After the last look, so that the next person finds the answers there.
RENEW_SECONDS = 20
ANSWER_SECONDS = 1  # Then a server is asked a second time. A later answer still counts.
VALUE_LIMIT = 200


def _public_fields(raw, challenge, limit=1024):
    if not raw.startswith(b'\\') or len(raw) >= limit or any(c < 32 or c == 127 for c in raw):
        return None
    parts = raw[1:].split(b'\\')
    if len(parts) % 2:
        return None
    fields = {}
    for key, value in zip(parts[::2], parts[1::2]):
        key = key.lower()
        if not key or key in fields:
            return None
        fields[key] = value
    if fields.get(b'challenge') != challenge or fields.get(b'protocol') not in (b'118', b'120'):
        return None
    return fields


def public_info(packet, challenge):
    prefix = OOB + b'infoResponse\n'
    if not packet.startswith(prefix):
        return None
    raw = packet[len(prefix):].rstrip(b'\x00\r\n')
    fields = _public_fields(raw, challenge)
    if not fields:
        return None
    if not all(fields.get(k) for k in (b'hostname', b'mapname', b'gametype')):
        return None
    return b''.join(b'\\' + k + b'\\' + v for k, v in fields.items() if k in INFO_FIELDS).decode('latin1')


def launcher_status(packet, challenge):
    """Only complete, unreserved status replies can stand in for launcher fields."""
    if not challenge or len(packet) >= len(OOB) + 8192:
        return None
    lines = packet.rstrip(b'\0').replace(b'\r\n', b'\n').split(b'\n')
    if not 3 <= len(lines) <= 67 or lines[0] != OOB + b'statusResponse' or lines[-1]:
        return None
    fields = _public_fields(lines[1], challenge)
    if not fields or fields.get(b'sv_privateclients') != b'0':
        return None
    if not all(fields.get(k) for k in (b'sv_hostname', b'mapname', b'g_gametype', b'shortversion')):
        return None
    if any(fields.get(k) not in (b'0', b'1') for k in (b'pswrd', b'sv_punkbuster', b'mod', b'sv_pure')):
        return None
    # Count complete player lines, without retaining or returning their contents.
    count = len(lines) - 3
    players = str(count).encode()
    capacity = fields.get(b'sv_maxclients', b'')
    if (not re.fullmatch(br'[1-9][0-9]?', capacity) or count > int(capacity) or
            fields.get(b'clients', players) != players or
            any(not re.fullmatch(br'-?\d+ +-?\d+ +"[^\x00\r\n]*"', line) for line in lines[2:-1])):
        return None
    preview = {b'hostname': fields[b'sv_hostname'], b'gametype': fields[b'g_gametype'],
               b'clients': players, b'pb': fields[b'sv_punkbuster'], b'pure': fields[b'sv_pure']}
    if fields.get(b'fs_game'):
        preview[b'game'] = fields[b'fs_game']
    for key in (b'protocol', b'shortversion', b'mapname', b'sv_maxclients', b'pswrd', b'mod'):
        preview[key] = fields[key]
    return b''.join(b'\\' + k + b'\\' + v for k, v in preview.items()).decode('latin1')


def status_row(packet, challenge):
    """What the list shows of a server, from its status reply, or None.

    That reply names every player. The lines are only counted here: no name and
    no score is kept, handed on or written down.
    """
    if len(packet) >= len(OOB) + 16384:
        return None
    head, _, rest = packet.rstrip(b'\0').replace(b'\r\n', b'\n').partition(b'\n')
    raw, _, players = rest.partition(b'\n')
    if head != OOB + b'statusResponse':
        return None
    fields = _public_fields(raw, challenge, 8192)
    if not fields or not all(fields.get(k) for k in (b'sv_hostname', b'mapname', b'g_gametype')):
        return None
    row = {name: fields[key][:VALUE_LIMIT] for name, key in (
        ('protocol', b'protocol'), ('shortversion', b'shortversion'), ('hostname', b'sv_hostname'),
        ('mapname', b'mapname'), ('gametype', b'g_gametype'), ('game', b'fs_game'), ('mod', b'mod'),
        ('pswrd', b'pswrd'), ('pb', b'sv_punkbuster'), ('pure', b'sv_pure')) if fields.get(key)}
    row['clients'] = str(len(re.findall(br'^-?\d+ +-?\d+ +"', players, re.M))).encode()
    # Only the short reply says how many places the public has when some are reserved.
    if fields.get(b'sv_privateclients', b'0') == b'0':
        row['sv_maxclients'] = fields.get(b'sv_maxclients', b'')[:3]
    return {name: value.decode('latin1') for name, value in row.items() if value}


def row_text(row):
    return ''.join(f'\\{name}\\{value}' for name, value in row.items())


def text_row(text):
    parts = text[1:].split('\\')
    return dict(zip(parts[::2], parts[1::2]))


class _Pace:
    """When the next question may go out: not too many in any second, and few to one address."""

    def __init__(self):
        self.loop = asyncio.get_running_loop()
        self.sent = deque(maxlen=INFO_RATE)
        self.asked = {}
        self.next = self.loop.time()

    async def turn(self, ip):
        # Schedule against the clock so timer rounding does not accumulate
        # across hundreds of servers. Also enforce the limit over every
        # rolling second, even after stalls.
        if len(self.sent) == INFO_RATE:
            self.next = max(self.next, self.sent[0] + INFO_WINDOW)
        self.next = max(self.next, self.asked.get(ip, 0) + INFO_SPACING)
        if self.next > self.loop.time():
            await asyncio.sleep(self.next - self.loop.time())

    def took(self, ip):
        now = self.loop.time()
        self.sent.append(now)
        if len(self.asked) > 2000:
            self.asked = {ip: at for ip, at in self.asked.items() if now - at < INFO_SPACING}
        self.asked[ip] = now
        self.next = max(self.next + 1 / INFO_RATE, now + 0.9 / INFO_RATE)


class _Asked:
    """How often one server was asked since it last answered, and when."""
    __slots__ = ('tries', 'at', 'seats', 'seats_at')

    def __init__(self):
        self.tries = self.at = self.seats = self.seats_at = 0


class _LookReplies(asyncio.DatagramProtocol):
    def __init__(self, directory):
        self.directory = directory
        self.pending = {}

    def datagram_received(self, packet, peer):
        for command, reply, record in ((b'getstatus', b'statusResponse', self.directory.record_look),
                                       (b'getinfo', b'infoResponse', self.directory.record)):
            if packet.startswith(OOB + reply) and (peer, command) in self.pending:
                record(peer, packet, *self.pending[peer, command], asyncio.get_running_loop().time())


class _GameInfoReplies(asyncio.DatagramProtocol):
    def __init__(self, directory):
        self.directory = directory
        self.pending = {}

    def datagram_received(self, packet, peer):
        request = self.pending.get(peer)
        if request and len(packet) <= 2048:
            challenge, sent = request
            if self.directory.record(peer, packet, challenge, sent, asyncio.get_running_loop().time()):
                del self.pending[peer]


def spread(peers):
    """Sort servers so that those at one address are far apart, each address evenly over the whole list."""
    many = Counter(ip for ip, _ in peers)
    seen = Counter()
    placed = []
    for ip, port in sorted(peers):
        placed.append((seen[ip] / many[ip], ip, port))
        seen[ip] += 1
    return [(ip, port) for _, ip, port in sorted(placed)]


class _PartialReply(set):
    """Addresses from packets of a list whose last packet did not arrive."""


class ServerDirectory:
    def __init__(self, seeds, masters):
        self.seeds = seeds
        self.masters = masters
        self.servers = set()
        self.details = {}
        self.launcher_details = {}
        self.master_replies = {}
        self.lock = asyncio.Lock()
        self.next_refresh = 0
        self.snapshot_deadline = 0
        self.listing_task = None
        self._opening = None
        self._early = set()
        # The list for launchers. Each new row has a higher mark, so that a page can ask for what it lacks.
        self.looked = 0
        self.watch = None
        self.asked = {}
        self.seats = set()
        self.mark = 0
        self.marks = {}

    def record(self, sender, packet, challenge, start, now):
        if (sender not in self.servers and sender not in self._early) or not 0 <= now - start <= 3:
            return
        info = public_info(packet, challenge)
        if info:
            self.details[sender] = (now, max(1, round(1000 * (now - start))), info)
            self._changed(sender)
            shown = self.launcher_details.get(sender)
            if shown and now - shown[0] < INFO_LIFETIME:
                # The edition is only in the status reply, and the public places only in this one.
                self.seats.discard(sender)
                fresh = text_row(info)
                row = {**text_row(shown[2]), 'clients': fresh.get('clients', '0'), 'mapname': fresh['mapname'],
                       'gametype': fresh['gametype']}
                if 'sv_maxclients' in fresh:
                    row['sv_maxclients'] = fresh['sv_maxclients']
                self.launcher_details[sender] = (now, shown[1], row_text(row))
            return True

    def record_status(self, sender, packet, challenge, start, now):
        if sender in self.servers and 0 <= now - start <= 3:
            info = launcher_status(packet, challenge)
            if info:
                self.launcher_details[sender] = (now, max(1, round(1000 * (now - start))), info)
                self.seats.discard(sender)
                self._changed(sender)

    def record_look(self, sender, packet, challenge, start, now):
        if sender not in self.servers or not 0 <= now - start <= 3:
            return
        row = status_row(packet, challenge)
        if row is None:
            return
        if 'sv_maxclients' not in row:
            # Until the short reply is there, the places of the last one still say more than none.
            before = self.launcher_details.get(sender)
            places = before and text_row(before[2]).get('sv_maxclients')
            if places:
                row['sv_maxclients'] = places
            if sender in self.asked:
                self.asked[sender].seats = 0
            self.seats.add(sender)
        else:
            self.seats.discard(sender)
        self.launcher_details[sender] = (now, max(1, round(1000 * (now - start))), row_text(row))
        self._changed(sender)

    def _changed(self, peer):
        self.mark += 1
        self.marks[peer] = self.mark

    def _discovery_order(self):
        # The launcher checks rows in order. Interleave different master
        # and protocol listings so one address range cannot occupy every
        # early slot. Shared addresses form their own group. Only the
        # game's reply determines the edition.
        peers = spread(self.servers)
        if len(self.master_replies) < 2:
            yield from peers
            return
        groups = {}
        listings = tuple(self.master_replies.values())
        for peer in peers:
            sources = tuple(i for i, listing in enumerate(listings) if peer in listing)
            if sources not in groups:
                groups[sources] = deque()
            groups[sources].append(peer)
        pending = deque(groups.values())
        while pending:
            group = pending.popleft()
            yield group.popleft()
            if group:
                pending.append(group)

    def rows(self, now, *, launcher=False):
        for peer in self._discovery_order():
            detail = self._shown(peer, now) if launcher else self.details.get(peer)
            if detail and now - detail[0] < INFO_LIFETIME:
                yield (*peer, *detail[1:])
            else:
                yield peer

    def _shown(self, peer, now):
        """The launcher's row of one server while it is recent. Only a status reply has the edition."""
        for rows in (self.launcher_details, self.details):
            detail = rows.get(peer)
            if detail and now - detail[0] < INFO_LIFETIME:
                return detail

    # The questions for the launcher's list

    def look(self):
        """Somebody looks at the list now. Its servers are asked from here on, and until nobody has looked for a while."""
        self.looked = asyncio.get_running_loop().time()
        if self.watch is None or self.watch.done():
            self.asked = {}
            self.watch = asyncio.create_task(self._watch())
        return self.watch

    def rows_since(self, now, mark):
        """Only the rows that changed after this mark."""
        for peer in self.servers:
            if self.marks.get(peer, 0) > mark and (detail := self._shown(peer, now)):
                yield (*peer, *detail[1:])

    def outstanding(self, now):
        """How many servers can still answer their first question, and how many rows can still gain something."""
        first = later = 0
        for peer in self.servers:
            asked, shown = self.asked.get(peer), self._shown(peer, now)
            waits = asked and now - asked.at < ANSWER_SECONDS
            if shown:
                later += peer in self.seats and 'sv_maxclients' not in text_row(shown[2]) and (not asked or asked.seats < 2 or now - asked.seats_at < ANSWER_SECONDS)
            elif not asked or not asked.tries or asked.tries == 1 and waits:
                first += 1
            else:
                later += asked.tries == 1 or waits
        return first, later

    def _questions(self, now):
        """What to ask next. Servers that nobody asked yet come before every second question."""
        first, again, places, renewed = [], [], [], []
        for peer in self._discovery_order():
            asked = self.asked.setdefault(peer, _Asked())
            shown = self._shown(peer, now)
            if not asked.tries:
                if not shown or now - shown[0] >= RENEW_SECONDS:
                    first.append((peer, b'getstatus'))
            elif now - asked.at < ANSWER_SECONDS:
                continue
            elif not shown or shown[0] < asked.at:
                # One that never answers is asked no more often than a row is renewed.
                if asked.tries == 1 or now - asked.at >= RENEW_SECONDS:
                    again.append(peer)
            elif peer in self.seats and asked.seats < 2:
                if now - asked.seats_at >= ANSWER_SECONDS:
                    places.append((peer, b'getinfo'))
            elif now - shown[0] >= RENEW_SECONDS:
                renewed.append((peer, b'getstatus'))
        # Some servers answer only the short question. Two in a row to one address would hold up all others.
        return first or [(peer, b'getstatus') for peer in again] + places + [(peer, b'getinfo') for peer in again] or renewed

    async def _watch(self):
        loop = asyncio.get_running_loop()
        transport, replies = await loop.create_datagram_endpoint(
            lambda: _LookReplies(self), local_addr=('0.0.0.0', 0), family=socket.AF_INET)
        pace = _Pace()
        try:
            while loop.time() - self.looked < LOOK_SECONDS:
                replies.pending = {peer: request for peer, request in replies.pending.items()
                                   if loop.time() - request[1] <= 3}
                questions = self._questions(loop.time())
                for peer, command in questions:
                    await pace.turn(peer[0])
                    if loop.time() - self.looked >= LOOK_SECONDS:
                        break
                    if self._asks(peer, command, loop.time()):
                        challenge = secrets.token_hex(8).encode('ascii')
                        replies.pending[peer, command] = challenge, loop.time()
                        transport.sendto(OOB + command + b' ' + challenge, peer)
                        pace.took(peer[0])
                if not questions:
                    await asyncio.sleep(.25)
        finally:
            transport.close()

    def _asks(self, peer, command, now):
        """Note a question that goes out now, unless it isn't needed any more."""
        if peer not in self.servers:
            return False
        asked, shown = self.asked.setdefault(peer, _Asked()), self._shown(peer, now)
        answered = shown and shown[0] >= asked.at
        if command == b'getstatus':
            # A server that answered since starts again with one question.
            asked.tries = 1 if not asked.tries or answered else 2
            asked.at = now
        elif peer in self.seats:
            asked.seats, asked.seats_at = asked.seats + 1, now
        elif answered:
            return False
        return True

    def _offer(self, peers):
        # Only the gateway's first sweep may start on a completed source
        # while other masters are pending. It cannot publish a route.
        limit = min(MAX_SERVERS, INFO_RATE * MASTER_TIMEOUT)
        if self._opening is None or len(self._early) >= limit:
            return
        for peer in spread(peers):
            if peer not in self._early:
                self._early.add(peer)
                self._opening.put_nowait(peer)
                if len(self._early) >= limit:
                    break

    async def _listing(self, master, protocol):
        result = await self.query(master, protocol)
        if not isinstance(result, _PartialReply):
            self._offer(result)
        return result

    async def _sweep_order(self):
        sent = set()
        if self._opening is not None:
            opening = self._opening
            while self._opening is not None:
                peer = await opening.get()
                if peer is None or self._opening is None:
                    break
                sent.add(peer)
                yield peer
        for peer in self._discovery_order():
            if peer not in sent:
                yield peer

    async def _refresh_listings(self):
        loop = asyncio.get_running_loop()
        if self._opening is not None:
            try:
                await self._refresh()
            finally:
                # Switch to the merged order even if the lookup was cancelled.
                self._opening.put_nowait(None)
                self._opening = None
                for peer in self._early - self.servers:
                    self.details.pop(peer, None)
                self._early.clear()
        while True:
            await asyncio.sleep(max(0, self.next_refresh - loop.time()))
            await self._refresh()

    async def keep_fresh(self):
        """One operator sweep per gateway, independent of browser count."""
        loop = asyncio.get_running_loop()
        cold = self.masters and not self.servers
        if not cold:
            await self.refresh()
        transport, replies = await loop.create_datagram_endpoint(
            lambda: _GameInfoReplies(self), local_addr=('0.0.0.0', 0), family=socket.AF_INET)
        # A master can take longer to answer than the spare time in a
        # game info sweep. Keep querying the current list while it answers.
        if cold:
            self._opening = asyncio.Queue()
        try:
            async with asyncio.TaskGroup() as tasks:
                self.listing_task = tasks.create_task(self._refresh_listings())
                await self._sweep(transport, replies)
        finally:
            transport.close()
            self.listing_task = None
            self._opening = None
            self._early.clear()

    async def _sweep(self, transport, replies):
        loop = asyncio.get_running_loop()
        pace = _Pace()
        while True:
            started = loop.time()
            # Only skip a recent reply if it can cover the next two
            # passes, so that one lost packet empties no row.
            crowd = max(Counter(ip for ip, _ in self.servers).values(), default=0)
            lasts = max(12, len(self.servers) * INFO_WINDOW / INFO_RATE, crowd * INFO_SPACING)
            reuse = max(0, INFO_LIFETIME - 2 * lasts - 4)
            async for peer in self._sweep_order():
                # Replies to the end of the last pass still have the full three seconds.
                if (waiting := replies.pending.get(peer)) and loop.time() - waiting[1] <= 3:
                    continue
                await pace.turn(peer[0])
                if peer not in self.servers and peer not in self._early:
                    continue
                recent = self.details.get(peer)
                if recent and loop.time() - recent[0] < reuse:
                    continue
                challenge = secrets.token_hex(8).encode('ascii')
                now = loop.time()
                replies.pending[peer] = (challenge, now)
                transport.sendto(OOB + b'getinfo ' + challenge, peer)
                pace.took(peer[0])
            replies.pending = {addr: request for addr, request in replies.pending.items()
                               if loop.time() - request[1] <= 3}
            await asyncio.sleep(max(0, started + 12 - loop.time()))

    async def query(self, master, protocol):
        loop = asyncio.get_running_loop()
        found = set()
        received_reply = ended = False
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            udp.setblocking(False)
            await loop.sock_connect(udp, master)
            await loop.sock_sendall(udp, OOB + f'getservers {protocol} full empty'.encode())
            deadline = loop.time() + MASTER_TIMEOUT
            for _ in range(128):
                left = deadline - loop.time()
                try:
                    packet = await asyncio.wait_for(loop.sock_recv(udp, 65535), min(left, MASTER_QUIET) if ended else left)
                except asyncio.TimeoutError:
                    break
                reply = _parse_reply(packet)
                if reply is None:
                    continue
                servers, final = reply
                received_reply = True
                found.update(servers)
                ended = ended or final
        if ended:
            return found
        if not received_reply:
            raise TimeoutError("No master directory reply")
        # Without its end a list can lack anything, also when it is short and from a master that never marks the end.
        # Then a server that left it stays for the grace time, which harms less than losing those that are still there.
        return _PartialReply(found)

    async def names(self, address):
        """Whether the operator named this server, for as long as the list was not read. From then on it is on the list."""
        return not self.next_refresh and address in await asyncio.gather(*(ipv4(*seed) for seed in self.seeds), return_exceptions=True)

    async def refresh(self):
        # Only a running operator sweep can serve the last complete snapshot
        # during the next lookup. Cold starts and local relays wait as usual.
        if (self.listing_task and not self.listing_task.done() and self.servers and
                asyncio.get_running_loop().time() < self.snapshot_deadline):
            return
        await self._refresh()

    async def _refresh(self):
        async with self.lock:
            now = asyncio.get_running_loop().time()
            if now < self.next_refresh:
                return
            seed_results = await asyncio.gather(*(ipv4(*s) for s in self.seeds), return_exceptions=True)
            seeds = dict.fromkeys(s for s in seed_results if isinstance(s, tuple))
            current = set(list(seeds)[:MAX_SERVERS])
            self._offer(current)
            queries = [(master, protocol) for master in self.masters for protocol in (118, 120)]
            replies = await asyncio.gather(*(self._listing(*query) for query in queries),
                                           return_exceptions=True)
            # Reserve slots for configured endpoints before filling from the masters.
            discovered = set()
            for query, result in zip(queries, replies):
                # Only a final packet can withdraw omitted addresses. During
                # loss, refresh the age of each address actually received.
                if isinstance(result, BaseException):
                    result = _PartialReply()
                entries = dict.fromkeys(sorted(result)[:MAX_SERVERS], now)
                if isinstance(result, _PartialReply):
                    for peer, seen in self.master_replies.get(query, {}).items():
                        if len(entries) >= MAX_SERVERS:
                            break
                        if now - seen < MASTER_GRACE_SECONDS:
                            entries.setdefault(peer, seen)
                self.master_replies[query] = entries
                discovered.update(entries.keys() - current)
            current.update(sorted(discovered)[:MAX_SERVERS - len(current)])
            self.servers = current
            self.details = {addr: row for addr, row in self.details.items()
                            if addr in current and now - row[0] < INFO_LIFETIME}
            self.launcher_details = {addr: row for addr, row in self.launcher_details.items()
                                     if addr in current and now - row[0] < INFO_LIFETIME}
            self.asked = {peer: asked for peer, asked in self.asked.items() if peer in current}
            self.marks = {peer: mark for peer, mark in self.marks.items() if peer in current}
            self.seats &= current
            self.next_refresh = now + MASTER_INTERVAL
            # A slow query must never extend the life of an omitted address.
            deadline = self.next_refresh + MASTER_TIMEOUT
            for entries in self.master_replies.values():
                if entries:
                    deadline = min(deadline, min(entries.values()) + MASTER_GRACE_SECONDS)
            self.snapshot_deadline = deadline
