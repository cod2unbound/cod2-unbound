"""Discover CoD2 IPv4 servers from operator-selected UDP masters."""
import asyncio
import ipaddress
import secrets
import socket
import struct
from contextlib import closing

OOB = b'\xff' * 4
RESPONSE = OOB + b'getserversResponse'
MAX_SERVERS = 20000
MASTER_GRACE_SECONDS = 60


def _parse_reply(packet):
    """Return the usable addresses and end marker, or None for an incomplete reply."""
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
        if ip.is_global and not ip.is_multicast and port:
            servers.append((str(ip), port))
        pos += 7
    # A complete record can be filtered out. Only an explicit end marker
    # makes a packet with no complete records an authoritative empty list.
    tail = packet[pos:].rstrip(b'\0')
    if tail == b'\\EOT':
        return servers, True
    if tail == b'\\' and pos != start:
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
INFO_LIFETIME = 15


def public_info(packet, challenge):
    prefix = OOB + b'infoResponse\n'
    if not packet.startswith(prefix):
        return None
    raw = packet[len(prefix):].rstrip(b'\x00\r\n')
    if not raw.startswith(b'\\') or len(raw) >= 1024 or any(c < 32 or c == 127 for c in raw):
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
    if not all(fields.get(k) for k in (b'hostname', b'mapname', b'gametype')):
        return None
    return b''.join(b'\\' + k + b'\\' + v for k, v in fields.items() if k in INFO_FIELDS).decode('latin1')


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


class _PartialReply(set):
    """Addresses from continuation packets received without the end marker."""


class ServerDirectory:
    def __init__(self, seeds, masters):
        self.seeds = seeds
        self.masters = masters
        self.servers = set()
        self.details = {}
        self.master_replies = {}
        self.lock = asyncio.Lock()
        self.next_refresh = 0

    def record(self, sender, packet, challenge, start, now):
        if sender not in self.servers or not 0 <= now - start <= 3:
            return
        info = public_info(packet, challenge)
        if info:
            self.details[sender] = (now, max(1, round(1000 * (now - start))), info)
            return True

    def rows(self, now):
        for peer in sorted(self.servers):
            detail = self.details.get(peer)
            if detail and now - detail[0] < INFO_LIFETIME:
                yield (*peer, *detail[1:])
            else:
                yield peer

    async def keep_fresh(self):
        """One optional operator task per gateway, independent of browser count."""
        loop = asyncio.get_running_loop()
        transport, replies = await loop.create_datagram_endpoint(
            lambda: _GameInfoReplies(self), local_addr=('0.0.0.0', 0), family=socket.AF_INET)
        try:
            while True:
                started = loop.time()
                await self.refresh()
                # A long directory can take more than one refresh interval.
                # Replies from its tail still have the full three seconds.
                replies.pending = {addr: request for addr, request in replies.pending.items()
                                   if started - request[1] <= 3}
                for peer in sorted(self.servers):
                    if peer not in self.servers or peer in replies.pending:
                        continue
                    # Reuse a recent player reply if it will cover the next cycle.
                    recent = self.details.get(peer)
                    if recent and loop.time() - recent[0] < 2:
                        continue
                    challenge = secrets.token_hex(8).encode('ascii')
                    replies.pending[peer] = (challenge, loop.time())
                    transport.sendto(OOB + b'getinfo ' + challenge, peer)
                    await asyncio.sleep(1 / 30)
                await asyncio.sleep(max(0, started + 12 - loop.time()))
        finally:
            transport.close()

    async def query(self, master, protocol):
        loop = asyncio.get_running_loop()
        found = set()
        received_reply = False
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            udp.setblocking(False)
            await loop.sock_connect(udp, master)
            await loop.sock_sendall(udp, OOB + f'getservers {protocol} full empty'.encode())
            deadline = loop.time() + 2
            for _ in range(128):
                try:
                    packet = await asyncio.wait_for(loop.sock_recv(udp, 65535), deadline - loop.time())
                except asyncio.TimeoutError:
                    break
                reply = _parse_reply(packet)
                if reply is None:
                    continue
                servers, final = reply
                received_reply = True
                found.update(servers)
                if final:
                    return found
        if not received_reply:
            raise TimeoutError("No master directory reply")
        return _PartialReply(found)

    async def refresh(self):
        async with self.lock:
            now = asyncio.get_running_loop().time()
            if now < self.next_refresh:
                return
            seed_results = await asyncio.gather(*(ipv4(*s) for s in self.seeds), return_exceptions=True)
            queries = [(master, protocol) for master in self.masters for protocol in (118, 120)]
            replies = await asyncio.gather(*(self.query(*query) for query in queries),
                                           return_exceptions=True)
            # Reserve slots for configured endpoints before filling from the masters.
            seeds = dict.fromkeys(s for s in seed_results if isinstance(s, tuple))
            current = set(list(seeds)[:MAX_SERVERS])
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
            self.next_refresh = now + 15
