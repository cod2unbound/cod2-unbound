"""Relay browser game packets to operator-approved multiplayer servers."""
import argparse
import asyncio
import errno
import functools
import ipaddress
import json
import logging
import os
import re
import secrets
import signal
import socket
import struct
import time
import weakref
import zlib
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing, contextmanager, nullcontext, suppress
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit

from aiohttp import ClientError, ClientSession, ClientTimeout, DummyCookieJar, TCPConnector, WSCloseCode, WSMsgType, web
from yarl import URL

import game_messages
from match_files import MatchFiles
from relay_counts import BROKEN_OFF, Counts, journal, refusal
from release_files import ReleaseFiles
from steam_relay import SteamRelay
from server_directory import LOWEST_PORT, OOB, ServerDirectory, ipv4, public_info


def endpoint(value):
    host, sep, port = value.rpartition(':')
    if not sep or not host or not port.isdecimal() or not 1 <= int(port) <= 65535:
        raise argparse.ArgumentTypeError('Expected an IPv4 hostname or address followed by :port')
    return host, int(port)


def port_range(value):
    first, sep, last = value.partition('-')
    if not first.isdecimal() or not last.isdecimal() or not 1024 <= int(first) <= int(last) <= 65535:
        raise argparse.ArgumentTypeError('Expected FIRST-LAST with ports from 1024 to 65535')
    return range(int(first), int(last) + 1)


def announcement(value):
    edition, sep, master = value.partition('=')
    if edition not in ('stock', 'cod2x'):
        raise argparse.ArgumentTypeError('Expected stock=HOST:PORT or cod2x=HOST:PORT')
    return edition, endpoint(master)


VOICE = OOB + b'v\0'


def voice_packet(data, *, from_server):
    """Check the complete binary frame list emitted by the game."""
    if not data.startswith(VOICE):
        return False
    # The client prefixes its count with a little-endian qport. Only
    # server packets identify the talker before each length-prefixed frame.
    pos = len(VOICE) if from_server else len(VOICE) + 2
    if pos >= len(data) or not 1 <= data[pos] <= (40 if from_server else 10):
        return False
    count = data[pos]
    pos += 1
    for _ in range(count):
        if from_server:
            if pos >= len(data) or data[pos] >= 64:
                return False
            pos += 1
        if pos >= len(data) or not data[pos]:
            return False
        pos += 1 + data[pos]
    return pos == len(data)


def requested_status(data, pending, sender, now):
    """Return the matching request and send time for one SVC_Status reply."""
    # The server builds an 8192-byte C string, then prepends the OOB marker.
    if sender not in pending or len(data) >= len(OOB) + 8192:
        return None
    challenge, sent = pending[sender]
    if now - sent > 3:
        del pending[sender]
        return None
    header = data.split(b'\n', 2)
    if len(header) != 3 or header[0].rstrip(b'\r') != OOB + b'statusResponse':
        return None
    if not header[1].startswith(b'\\'):
        return None
    parts = header[1][1:].rstrip(b'\r').split(b'\\')
    if len(parts) % 2:
        return None
    echoes = [v for k, v in zip(parts[::2], parts[1::2]) if k.lower() == b'challenge']
    # The in-game Server Info command sends getstatus without an argument.
    if len(echoes) > 1 or (echoes[0] if echoes else b'') != challenge:
        return None
    return pending.pop(sender)


# aiohttp treats max_msg_size as an exclusive bound on incoming frames.
# GamePacketBudget checks the inclusive UDP payload limit after framing.
GAME_PAYLOAD = 2048
GAME_FRAME_LIMIT = GAME_PAYLOAD + 1
ADDRESSED_FRAME_LIMIT = 6 + GAME_FRAME_LIMIT


class GamePacketBudget:
    def __init__(self):
        self.start = self.packets = self.size = self.queries = 0

    def accepts(self, data, now):
        if not 0 < len(data) <= GAME_PAYLOAD:
            return False
        if now - self.start >= 1:
            self.start = now
            self.packets = self.size = self.queries = 0
        self.packets += 1
        self.size += len(data)
        if self.packets > 400 or self.size > 256 * 1024:
            return False
        if not data.startswith(OOB):
            return True
        self.queries += 1
        if self.queries > 32:
            return False
        if data.startswith(VOICE):
            return voice_packet(data, from_server=False)
        command = re.split(br'[\x00-\x20]', data[4:32], 1)[0].lower()
        return command in (b'getinfo', b'getstatus', b'getchallenge', b'connect')


def public_file_socket(address):
    # Check the numeric destination used for this very connection, including
    # literal hosts, every DNS result and any later CDN redirect.
    family, kind, proto, _, peer = address
    ip = ipaddress.ip_address(peer[0])
    if not ip.is_global or ip.is_multicast or ip.is_reserved or getattr(ip, "is_site_local", False):
        raise OSError('Expected a public file host')
    return socket.socket(family, kind, proto)


def iwd_name(name):
    # Mod authors use punctuation for sort order and clan tags. Check the
    # decoded components and extension, independent of how a URL escaped them.
    # SV_WWWRedirectClient appends a slash even to a base ending in '/'.
    # Check nonempty components without rewriting the path sent to the host.
    parts = name.split('/')
    return (len(parts[-1]) > 4 and parts[-1].lower().endswith('.iwd') and
            all(part.strip('.') and part.isprintable() for part in parts if part) and
            not any(c in name for c in ':\\'))


def file_url(value, previous=None):
    if not value or len(value) > 4096 or any(ord(c) < 32 for c in value):
        raise ValueError
    url = URL(value)
    if previous is not None:
        url = previous.join(url)
    if (url.scheme not in ('http', 'https') or not url.host or url.user is not None or
            url.password is not None or url.fragment or not url.port or
            not iwd_name(url.path.lstrip('/'))):
        raise ValueError
    return url


def server_file_url(value, previous=None):
    """A file address as a game server may name it, and what it may redirect to."""
    url = file_url(value, previous)
    # The rest below are services that a request could disturb.
    if url.port not in (80, 443) and url.port < LOWEST_PORT:
        raise ValueError
    return url


def server_file_socket(address):
    # One family, so no address of the other can stand for one of this network.
    family, kind, proto, _, peer = address
    if family != socket.AF_INET or not public_server(peer[0]) or own_address(peer[0]):
        raise OSError('Expected a public file host')
    return socket.socket(family, kind, proto)


async def open_public_file(http, target, headers, check=file_url):
    for _ in range(6):
        result = await http.get(target, headers=headers, allow_redirects=False)
        if result.status not in (301, 302, 303, 307, 308):
            return result
        result.close()
        target = check(result.headers.get('Location'), target)
    raise ValueError


def archive_session(public_files, archive_socket=None, server_files=False):
    if archive_socket:
        from aiohttp import UnixConnector
        connector = UnixConnector(path=archive_socket, limit=2)
    elif server_files:
        connector = TCPConnector(socket_factory=server_file_socket, family=socket.AF_INET, limit=FILES_AT_ONCE)
    elif public_files:
        connector = TCPConnector(socket_factory=public_file_socket, limit=2)
    else:
        connector = None
    return ClientSession(connector=connector, cookie_jar=DummyCookieJar() if public_files or server_files else None,
                         timeout=ClientTimeout(total=None, sock_connect=10, sock_read=30),
                         auto_decompress=False, headers={'Accept-Encoding': 'identity'})


async def archive_start(upstream):
    """The first bytes of a file when they are those of an IWD, a ZIP archive. None for a web page or anything else."""
    start = b''
    while len(start) < 64 and not upstream.content.at_eof():
        start += await upstream.content.readany()
    coding = upstream.headers.get('Content-Encoding', 'identity').lower()
    try:
        first = (start if coding == 'identity' else
                 zlib.decompressobj(47).decompress(start, 4) if coding in ('gzip', 'deflate') else b'')
    except zlib.error:
        return None
    return start if first[:4] == b'PK\x03\x04' else None


async def stream_archive(request, http, target, headers, public_files, archive_socket=None, size=None):
    """Pass one file through. With `size`, a game server named the file and that many bytes are the most it gets."""
    resume = {}
    if 'Range' in request.headers or 'If-Range' in request.headers:
        offset = request.headers.get('Range', '')
        validator = request.headers.get('If-Range', '')
        if not re.fullmatch(r'bytes=[0-9]{1,15}-', offset) or not re.fullmatch(r'"[!#-~]{1,256}"', validator):
            raise web.HTTPBadRequest(headers=headers)
        resume = {'Range': offset, 'If-Range': validator}
    try:
        if archive_socket:
            params = {'url': str(target)}
            if request.query.get('edition') == 'cod2x':
                params['edition'] = 'cod2x'
            upstream = await http.get('http://localhost/archive', params=params,
                                      allow_redirects=False, headers=resume)
        elif public_files:
            # Match DL_BeginDownload for the original URL across redirects.
            # Only the game edition selects the fixed product name.
            cod2x = target.scheme == 'https' and request.query.get('edition') == 'cod2x'
            agent = 'CoD2x' if cod2x else 'CoD2 wwwdl'
            check = {} if size is None else {'check': server_file_url}
            upstream = await open_public_file(http, target, {**resume, 'User-Agent': agent}, **check)
        else:
            upstream = await http.get(target, allow_redirects=False, headers=resume)
    except (ClientError, OSError, ValueError):
        return web.Response(status=502, headers=headers)
    async with upstream:
        # Chrome can repeat a 408 before fetch sees it. Report an upstream
        # timeout as 504 so the game alone controls its single retry.
        if upstream.status == 408:
            return web.Response(status=504, headers=headers)
        # Preserve other host errors without forwarding error pages.
        if 400 <= upstream.status < 600:
            return web.Response(status=upstream.status, headers=headers)
        if upstream.status != 200 and not (resume and upstream.status == 206):
            return web.Response(status=404, headers=headers)
        # A mirror that compresses again adds a little to an archive.
        most = 2147483647 if size is None else min(size + size // 1000 + 1024, 2147483647)
        if public_files and (upstream.content_length or 0) > most:
            return web.Response(status=413 if size is None else 404, headers=headers)
        start = b''
        if size is not None and upstream.status == 200:
            try:
                start = await archive_start(upstream)
            except (ClientError, OSError):
                return web.Response(status=502, headers=headers)
            if start is None or len(start) > most:
                return web.Response(status=404, headers=headers)
        # The relay streams the wire bytes unchanged. Keep their coding so
        # Fetch can decode mirrors that compress despite requesting identity.
        for field in ('Content-Length', 'Content-Encoding', 'Content-Range', 'ETag'):
            if field in upstream.headers:
                headers[field] = upstream.headers[field]
        response = web.StreamResponse(status=upstream.status, headers=headers)
        await response.prepare(request)
        sent = len(start)
        try:
            if start:
                await response.write(start)
            async for chunk in upstream.content.iter_chunked(65536):
                sent += len(chunk)
                if public_files and sent > most:
                    raise ConnectionError
                await response.write(chunk)
        except (ClientError, OSError):
            # Never finish a truncated response as a successful download.
            request[BROKEN_OFF] = True
            if request.transport is not None:
                request.transport.close()
        return response


async def archive_worker(path):
    """Serve the Internet relay over a private Unix socket in a separate process."""
    async def download(request):
        try:
            target = file_url(request.query.get('url'))
        except ValueError:
            raise web.HTTPNotFound()
        return await stream_archive(request, http, target, {}, True)

    app = web.Application()
    app.router.add_get('/archive', download, allow_head=False)
    runner = web.AppRunner(app, access_log=None, handler_cancellation=True)
    async with archive_session(True) as http:
        await runner.setup()
        try:
            await web.UnixSite(runner, path).start()
            await asyncio.Future()
        finally:
            await runner.cleanup()


@contextmanager
def proxy_listener(path):
    """Only the reverse proxy and relay should have access to this socket."""
    path = Path(path)
    if os.name != 'posix' or not path.is_absolute():
        raise ValueError('The proxy requires an absolute Unix socket path')
    directory = path.parent.stat()
    if directory.st_uid != os.geteuid() or directory.st_mode & 0o027:
        raise ValueError('Use a relay-owned socket directory with mode 0700 or 0750')
    with closing(socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)) as sock:
        # Bind exclusively. Never unlink an existing listener to start a new one.
        sock.bind(str(path))
        created = path.lstat()
        try:
            path.chmod(0o660)
            yield sock
        finally:
            with suppress(FileNotFoundError):
                if os.path.samestat(created, path.lstat()):
                    path.unlink()


def proxy_peer(request):
    """The proxy replaces X-Real-IP with the single address of its client."""
    values = request.headers.getall('X-Real-IP', [])
    if len(values) != 1 or '%' in values[0]:
        raise web.HTTPBadRequest(text='Expected one client IP address')
    try:
        address = ipaddress.ip_address(values[0])
    except ValueError:
        raise web.HTTPBadRequest(text='Expected one client IP address') from None
    if isinstance(address, ipaddress.IPv6Address) and address.ipv4_mapped:
        return address.ipv4_mapped
    return address


def own_page(request, origin):
    """Whether the site's own page asks. A browser names no origin when a page reads from its own address."""
    return request.headers.getall('Origin', []) == [origin] or (
        'Origin' not in request.headers and request.headers.getall('Sec-Fetch-Site', []) == ['same-origin'])


def person_at(address):
    """One home has a whole network of IPv6 addresses. Count it as one person."""
    ip = ipaddress.ip_address(address)
    return ipaddress.ip_network((ip, 64), strict=False) if ip.version == 6 else ip


def remember_status(data, pending, address, now):
    query = data[len(OOB):].rstrip(b'\x00\r\n')
    if re.fullmatch(br'getstatus(?: [A-Za-z0-9_-]{1,32})?', query):
        pending[address] = (query.partition(b' ')[2], now)


# What a server says once it has the key server's word.
KEY_REFUSED = OOB + b'needcdkey'
KEY_ANSWERS = KEY_REFUSED, OOB + b'challengeResponse', OOB + b'error'
HOST_AUTHORITY = ('cod2master.activision.com', 20700)
# A match's game asks again every two or three seconds. The key server counts as silent
# when so many questions in a row got no answer for so long, and nobody knows any more
# once the game has stopped asking.
KEY_SERVER_QUESTIONS = 3
KEY_SERVER_PATIENCE = 8
KEY_SERVER_MEMORY = 30
HOST_AUTH_ADDRESS = socket.inet_aton('192.0.2.2') + struct.pack('!H', 20700)
# The game leaves its own goodbye here, for when its page can't send it any more. Nobody has this address.
GOODBYE_KEEPER = '192.0.2.4', 1
# A browser player learns from the close code of its route why a match ended.
# The host's page closes with 1000 when it stops sharing and 4001 when its
# match ends. Anything else means that it went away.
MATCH_ENDINGS = {1000: 4000, 4001: 4001}
HOST_GONE = 4002
# Seconds that players have to answer when the relay stops.
GOODBYE = 2
# The editions whose server side is complete in a browser. No match of another
# one opens, whatever a page asks for.
# A line that broke for a moment. A player whom a server let in keeps the way there, with its UDP port, for this many
# seconds, so the server sees only a gap. The page asks LISTENING when it hears nothing, and shows the word it was
# given to come back. A page that comes too late reads PLACE_LOST as a lost connection.
RETURN_TIME = 30
WAITING_PLACES = 64
WAITING_PER_PERSON = 2
LISTENING = 'here'
PLACE_LOST = 4003
MATCH_EDITIONS = ('stock', 'cod2x')
BROWSER_ID = b'\\cl_hwid2\\' + game_messages.MARK
# Two matches cover one that is ending while the next opens, or two tabs.
MATCHES_PER_HOST = 2
MATCH_PEERS = 256
MATCH_VISITORS = 4096
# A visitor who only asked something is forgotten after a minute. A player is
# kept for longer than the game's own timeout, which is 240 seconds.
VISITOR_LIFETIME = 60
PLAYER_LIFETIME = 300
HEARTBEAT_INTERVAL = 180
STATUS_INTERVAL = 600
# The game leaves on a disconnect notice only after three seconds of silence.
FAREWELLS = (3.2, 1, 1)


# Game, key check and hosting sockets together. A site sets its own number, from
# what its machine carried in tests/browser/relay_load.py.
CONNECTIONS = 128
CONNECTIONS_PER_PERSON = 8
# After a restart everybody comes back at once.
WAITING_CONNECTIONS = 1024
LOAD_INTERVAL = 5
SITE_FULL = web.RequestKey('site_full', bool)


class Workload:
    """How much of its one processor this relay uses, so that it turns people away before it slows everybody down.

    Guests of a hosted match may play without a browser. They hold no socket
    here, so counting sockets alone does not show what the relay carries.
    """

    def __init__(self, most, counts):
        self.most = most
        self.counts = counts
        self.busy = False
        self.percent = 0

    def measured(self, share):
        self.percent = round(100 * share)
        self.counts.reached('busy_percent', self.percent)
        if self.most is None:
            return
        # Open again only with some room, or the answer would change back and forth.
        self.busy = share >= (self.most - 10 if self.busy else self.most) / 100

    async def watch(self):
        clock, used = time.monotonic(), time.process_time()
        while True:
            await asyncio.sleep(LOAD_INTERVAL)
            now, spent = time.monotonic(), time.process_time()
            self.measured((spent - used) / (now - clock))
            clock, used = now, spent


class Allowance:
    """A steady rate with a burst. Nothing accumulates beyond the burst."""

    def __init__(self, rate, burst):
        self.rate = rate
        self.burst = self.left = burst
        self.updated = None

    def take(self, amount, now):
        if self.updated is not None:
            self.left = min(self.burst, self.left + (now - self.updated) * self.rate)
        self.updated = now
        if amount > self.left:
            return False
        self.left -= amount
        return True


# Maps and mods that game servers name. A person's allowance holds several
# large mods and then refills at one megabyte a second.
FILES_AT_ONCE = 16
FILES_PER_PERSON = 2
FILE_LIFETIME = 1800
FILE_RATE = 1024 * 1024
FILE_BURST = 4 * 1024 ** 3
DEFAULT_PORT = 28960
# The game shows its key when it connects and every five minutes in a match.
# A household has a few keys. The relay cannot see whether a key is genuine, so
# somebody who types made-up ones gets few new IDs a day. A key shown before is
# no new one, however often its player comes back.
KEY_LIFETIME = 900
KEYS = 6
KEY_RENEWAL = 7200
KEY_MEMORY = KEYS * KEY_RENEWAL
# The privacy page promises that an ID is gone after KEY_MEMORY. So whatever
# has run out is thrown away this often, whether or not anybody else comes, and
# an ID that would run out before the next time goes too.
FORGET_INTERVAL = 60
# The key travels on its own connection. The game repeats its request every
# two or three seconds, so an early one is only left out.
KEY_WAIT = 2.5
# The key server knows every player of this site by one address. How many keys one
# person's game can have shown, how long a key counts as just shown, and how long
# the others' keys wait for somebody the key server refused at first.
KEYS_SHOWN = 64
KEY_FRESH = 5
KEY_TURN = 1
NO_KEY = (b'error\n\x15Your CD key could not be matched to this connection. '
          b'Check it in Settings, then reload the page and join again.')
# Thirty recent servers and a few typed addresses fit into a minute. Trying
# every address of even a small network this way takes hours.
NEW_SERVERS = 40
NEW_SERVERS_WINDOW = 60
# A server is asked again while somebody plays there. One that has gone
# silent, or whose address now belongs to somebody else, gets no more packets.
ANSWER_LIFETIME = 120
ANSWER_RENEWAL = 30
QUESTION_TIMES = (0, 1)
QUESTION_TIMEOUT = 2.5
LOCAL_NAMES = ('localhost', 'local', 'lan', 'home', 'internal', 'intranet', 'private', 'corp', 'home.arpa')


def server_name(text):
    """Split an address or a host name with an optional port, or return None."""
    host, sep, port = text.strip().lower().partition(':')
    if not sep:
        port = str(DEFAULT_PORT)
    if not re.fullmatch(r'[1-9][0-9]{0,4}', port) or int(port) > 65535 or len(host) > 253:
        return None
    labels = host.split('.')
    if not all(re.fullmatch(r'[a-z0-9](?:[a-z0-9_-]{0,61}[a-z0-9])?', label) for label in labels):
        return None
    if labels[-1].isdecimal() or labels[-1].startswith('0x'):
        # The system would read 127.1 or 0x7f000001 as an address too.
        try:
            host = str(ipaddress.IPv4Address(host))
        except ValueError:
            return None
    return host, int(port)


def public_server(ip):
    """Whether game packets may go to this address at all."""
    ip = ipaddress.IPv4Address(ip)
    return (ip.is_global and not ip.is_multicast and not ip.is_reserved and
            # Assigned to protocols, not to anybody's computer.
            ip not in ipaddress.ip_network('192.0.0.0/24') and ip not in ipaddress.ip_network('192.88.99.0/24'))


def own_address(ip):
    """Whether this machine holds the address itself. Its firewall does not see such packets."""
    with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as probe:
        try:
            probe.bind((ip, 0))
            return True
        except OSError:
            return False


class Joining:
    """The server a player connects to, and what it last said to that player."""

    def __init__(self, server, challenge):
        self.server = server
        self.challenge = challenge
        self.packets = deque(maxlen=32)

    def names(self, address, target):
        """The size when this server told this player to fetch `target`, or None."""
        files = set()
        for path in (address, unquote(address)):
            parts = path.split('/')
            files.update('/'.join(parts[-n:]) for n in (1, 2, 3))
        for packet in reversed(self.packets):
            for file in files:
                offer = game_messages.web_download(packet, self.challenge, file.encode('latin-1', 'replace'))
                if not offer:
                    continue
                with suppress(ValueError):
                    if server_file_url(offer[0]) == target:
                        return offer[1]
        return None


class Person:
    """What everything that comes from one home may send and ask together."""

    def __init__(self):
        self.seen = 0
        self.routes = 0
        # Places on servers that wait for a page to come back.
        self.waits = 0
        self.asked = {}
        # Eight players behind one address at the game's highest packet rate.
        self.packets = Allowance(1000, 1000)
        self.size = Allowance(256 * 1024, 256 * 1024)
        self.joining = set()
        self.files = {}
        self.fetching = 0
        self.lookups = Allowance(1, 10)
        self.fetched = Allowance(FILE_RATE, FILE_BURST)
        self.keys = {}
        self.hashes = {}
        self.new_keys = Allowance(1 / KEY_RENEWAL, KEYS)
        # By the hash of a key: when it was last shown, the question to a server that waits for it, and what became of
        # a key that the key server refused.
        self.shown = {}
        self.waiting = {}
        self.refused = {}
        self.turns = Allowance(1 / 60, 3)
        self.turn = None

    def shows_key(self, authorization, now):
        """Remember the ID of the key in this packet, and say what became of it. The key itself is not kept."""
        self.seen = now
        self.forget(now)
        player = game_messages.player_id(authorization)
        if not player:
            return 'unreadable'
        known = player in self.keys
        if not known and not self.new_keys.take(1, now):
            return 'too_many'
        self.keys[player] = now
        self.hashes[game_messages.key_hash(game_messages.shown_key(authorization))] = player
        return 'known' if known else 'new'

    def number(self, key_hash, now):
        """The number that belongs to a key this person showed, by the key's hash, or None. The relay worked the hash
        out itself, so nobody can show a key and call it by somebody else's."""
        player = self.hashes.get(key_hash)
        if player not in self.keys or now - self.keys[player] >= KEY_LIFETIME:
            return None
        return game_messages.ban_number(player)

    def key_went(self, authorization, now):
        """The key in this packet is on its way to the key server. Returns its hash, or None."""
        key = game_messages.shown_key(authorization)
        if not key:
            return None
        key_hash = game_messages.key_hash(key)
        self.shown.pop(key_hash, None)
        if len(self.shown) >= KEYS_SHOWN:
            del self.shown[next(iter(self.shown))]
        self.shown[key_hash] = now
        return key_hash

    def may_ask(self, key_hash, now, again):
        """Whether a question with this hash may go to a server now. It follows the key, which travels on its own.

        Every try shows the key once more, so one shown long ago is waited for. A game that asks `again` had no luck
        with that, and the key server may still know the key."""
        shown = self.shown.get(key_hash)
        return (shown is not None and now - shown < (KEY_LIFETIME if again else KEY_FRESH) and
                self.refused.get(key_hash) != 'waits')

    def answered(self, key_hash, refused, now):
        """What the server said to a question. The first no gets a turn of its own, one in that turn is the key's fault."""
        if self.turn and self.turn[0] == key_hash:
            if not self.turn[1].done():
                self.turn[1].set_result(not refused)
        elif not refused:
            self.refused.pop(key_hash, None)
        elif key_hash not in self.refused and self.turns.take(1, now):
            self.refused[key_hash] = 'waits'

    async def ask_alone(self, key_hash):
        """Nobody else's key goes to the key server until this player's server has its answer. Returns how it ended."""
        # The key and the question leave the game together, on two connections.
        for _ in range(10):
            if key_hash in self.waiting:
                break
            await asyncio.sleep(.03)
        else:
            return None
        answer = asyncio.get_running_loop().create_future()
        self.turn = key_hash, answer
        self.refused.pop(key_hash)
        try:
            async with asyncio.timeout(KEY_TURN):
                await self.waiting.pop(key_hash)()
                if await answer:
                    return 'let_in'
            self.refused[key_hash] = 'known'
            return 'refused'
        except TimeoutError:
            return 'unanswered'
        finally:
            self.turn = None

    def holds(self, request, now):
        """Whether a connection request carries the ID of a key this person showed, once."""
        player = game_messages.one_value(game_messages.connect_info(request), b'cl_hwid2')
        return player in self.keys and now - self.keys[player] < KEY_LIFETIME

    def file_size(self, address, target, now):
        """The size of a file that the server this person joins named, or None.

        A server can disconnect the player for the download, so what it named
        stays valid for a while. Nothing else in the request is believed.
        """
        self.seen = now
        self.forget(now)
        if target not in self.files:
            if not self.joining or not self.lookups.take(1, now):
                return None
            size = next(filter(None, (server.names(address, target) for server in self.joining)), None)
            if size is None:
                return None
            self.files[target] = size, now
        return self.files[target][0]

    def forget(self, now):
        self.keys = {player: shown for player, shown in self.keys.items() if now - shown < KEY_MEMORY - FORGET_INTERVAL}
        self.hashes = {name: player for name, player in self.hashes.items() if player in self.keys}
        self.shown = {name: shown for name, shown in self.shown.items() if now - shown < KEY_LIFETIME}
        self.refused = {name: state for name, state in self.refused.items() if name in self.shown}
        self.files = {url: named for url, named in self.files.items() if now - named[1] < FILE_LIFETIME}
        self.asked = {server: sent for server, sent in self.asked.items() if now - sent < NEW_SERVERS_WINDOW}

    def settled(self, now):
        """Whether forgetting this person gives them nothing back. A key they could show as a new one is still known."""
        fetched = self.fetched.updated
        return not (self.routes or self.waits or self.fetching or self.keys or self.files or now - self.seen < NEW_SERVERS_WINDOW or
                    fetched is not None and now - fetched < FILE_BURST / FILE_RATE)

    def sends(self, data, now):
        self.seen = now
        return self.packets.take(1, now) and self.size.take(len(data), now)

    def asks(self, server, now):
        """Asking the same server again is no new one. Its own limit covers that."""
        self.seen = now
        self.forget(now)
        if server not in self.asked and len(self.asked) >= NEW_SERVERS:
            return False
        self.asked[server] = now
        return True


class People:
    def __init__(self):
        self.known = {}

    def __getitem__(self, address):
        now = asyncio.get_running_loop().time()
        key = person_at(address)
        if key not in self.known:
            self.known[key] = Person()
            self.known[key].seen = now
        return self.known[key]

    def forget(self, now):
        for person in self.known.values():
            person.forget(now)
        # Leaving and coming back must not refill anything.
        self.known = {key: person for key, person in self.known.items() if not person.settled(now)}


async def forget_regularly(tables, counts):
    while True:
        await asyncio.sleep(FORGET_INTERVAL)
        for table in tables:
            try:
                table.forget(asyncio.get_running_loop().time())
            except Exception as error:
                # The others still have to be cleaned, and this one again in a minute.
                counts.error(error)


class OpenServers:
    """Public servers on no list. Each one must answer the relay before a player's packet goes there.

    The relay asks for the server's public information with a random word that
    travels only to that address, so nobody can answer for somebody else. A
    refusal, a closed port and silence look alike to the player, so this finds
    game servers and nothing else.
    """

    def __init__(self, listed=lambda address: False, own=None):
        self.listed = listed
        self.own = own  # Whether the operator named this server, also before the list was first read.
        self.answered = {}
        self.questions = {}
        self.targets = {}
        # Together, players cannot make the relay a nuisance to anybody.
        self.asking = Allowance(30, 90)
        # A name server that never answers holds up other names only.
        self.names = ThreadPoolExecutor(4, thread_name_prefix='server-name')
        self.resolving = 0

    def close(self):
        for question in self.questions.values():
            question.cancel()
        self.names.shutdown(wait=False, cancel_futures=True)

    def forget(self, now):
        self.answered = {known: heard for known, heard in self.answered.items() if now - heard <= ANSWER_LIFETIME}
        self.targets = {known: limit for known, limit in self.targets.items() if now - limit.updated < NEW_SERVERS_WINDOW}

    async def find(self, person, host, port):
        """Resolve and ask one server for a player. Returns the result and its address."""
        now = asyncio.get_running_loop().time()
        if host in LOCAL_NAMES or '.' not in host or host.endswith(tuple('.' + name for name in LOCAL_NAMES)):
            return 'network', None
        try:
            ip = str(ipaddress.IPv4Address(host))
        except ValueError:
            if not person.asks((host, port), now) or self.resolving >= 16:
                return 'busy', None
            ip = await self.resolve(host, port)
            if ip is None:
                return 'name', None
        # Checked after resolving, and the player gets the number, so the name
        # cannot lead anywhere else later.
        address = ip, port
        if self.listed(address):
            return 'listed', address
        if not public_server(ip) or own_address(ip):
            return ('listed', address) if self.own and await self.own(address) else ('network', None)
        if port < LOWEST_PORT:
            return 'port', None
        if not self.current(address):
            # A name was counted before it was looked up.
            question = self.ask(address, person if ip == host else None)
            if question is None:
                return 'busy', address
            await asyncio.shield(question)
        return 'answered' if self.current(address) else 'silent', address

    async def resolve(self, host, port):
        def look_up():
            try:
                return socket.getaddrinfo(host, port, family=socket.AF_INET, type=socket.SOCK_DGRAM)[0][4][0]
            except (OSError, UnicodeError):
                return None

        self.resolving += 1
        lookup = asyncio.get_running_loop().run_in_executor(self.names, look_up)
        lookup.add_done_callback(self.resolved)
        try:
            return await asyncio.wait_for(asyncio.shield(lookup), 5)
        except TimeoutError:
            return None

    def resolved(self, lookup):
        self.resolving -= 1

    def current(self, address):
        answered = self.answered.get(address)
        return answered is not None and asyncio.get_running_loop().time() - answered <= ANSWER_LIFETIME

    def permits(self, address, person):
        """Whether a player's packet may go to this address now. Ask first if it may not."""
        now = asyncio.get_running_loop().time()
        current = self.current(address)
        if not current or now - self.answered[address] > ANSWER_RENEWAL:
            self.ask(address, None if current else person)
        return current

    def ask(self, address, person):
        """Return the question on its way to this address, or None if no more may be asked now."""
        if address in self.questions:
            return self.questions[address]
        now = asyncio.get_running_loop().time()
        ip = address[0]
        if (address[1] < LOWEST_PORT or not public_server(ip) or own_address(ip) or
                (person and not person.asks(address, now))):
            return None
        if ip not in self.targets:
            # One machine can run many servers, but nobody hears more than this.
            self.targets[ip] = Allowance(1, 30)
        if not self.targets[ip].take(1, now) or not self.asking.take(1, now):
            return None
        question = self.questions[address] = asyncio.create_task(self.question(address))
        question.add_done_callback(lambda _: self.questions.pop(address, None))
        return question

    async def question(self, address):
        loop = asyncio.get_running_loop()
        word = secrets.token_hex(8).encode('ascii')
        started = loop.time()
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            udp.setblocking(False)
            udp.bind(('0.0.0.0', 0))

            async def send():
                for wait in QUESTION_TIMES:
                    await asyncio.sleep(started + wait - loop.time())
                    # A network that refuses is as silent as one that does not.
                    with suppress(OSError):
                        await loop.sock_sendto(udp, OOB + b'getinfo ' + word, address)

            async def listen():
                while True:
                    try:
                        data, sender = await loop.sock_recvfrom(udp, 2048)
                    except OSError:
                        await asyncio.sleep(.1)
                        continue
                    if sender == address and public_info(data, word):
                        return

            sending = asyncio.create_task(send())
            try:
                await asyncio.wait_for(listen(), QUESTION_TIMEOUT)
            except TimeoutError:
                return
            finally:
                sending.cancel()
        self.answered[address] = loop.time()


class Route:
    """One player's way to the servers: the UDP port they see, and what the relay knows of the join.

    It goes with the page's connection. If that breaks without a farewell while
    the player is on a server, it waits for the page to come back.
    """

    def __init__(self, person):
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            self.udp.bind(('0.0.0.0', 0))
            self.udp.setblocking(False)
        except OSError:
            self.udp.close()
            raise
        self.person = person
        self.ws = None
        self.tasks = []
        self.contacted = set()
        self.joining = self.match = self.download = self.nameless = None
        # The last question to be let in: where it went, and with which key's hash. And one that waits for its key.
        self.asked = self.held = None
        # The server this player was let in by, and the game's own goodbye to it.
        self.server = self.goodbye = None
        # The server this player asks to be let in by, until it is known how that ended.
        self.trying = None
        # Replies from ordinary player refreshes on this route.
        self.pending_info = {}
        self.pending_status = {}
        # What only this player's page knows, once a server let the player in.
        self.word = None
        self.timer = None
        # Why it is over, for a page that comes back to it.
        self.code = PLACE_LOST

    async def close(self, code):
        """The match is over. A page whose line is broken just now hears it when it is back."""
        self.code = code
        if self.ws is not None:
            await self.ws.close(code=code)

    def end(self):
        """The player is gone. The game itself sends its goodbye three times too."""
        # The port of a match that is over can already be another's.
        if self.goodbye and not (self.match and self.match.address == self.server and self.match.ended):
            for _ in range(3):
                with suppress(OSError):
                    self.udp.sendto(self.goodbye, self.server)
        self.goodbye = None
        self.person.joining.discard(self.download)
        if self.match:
            self.match.guests.discard(self)
        self.udp.close()


class Places:
    """The routes of players who are on a server, by the word that brings a page back to its own."""

    def __init__(self, counts):
        self.counts = counts
        self.known = {}
        self.stopping = False

    def give(self, route):
        """Returns the word for a player who was let in."""
        if route.word is None:
            route.word = secrets.token_hex(16)
            self.known[route.word] = route
        return route.word

    def waiting(self):
        return [route for route in self.known.values() if route.timer]

    def keep(self, route):
        """Whether a route whose line broke waits for its page."""
        waiting = self.waiting()
        if (self.stopping or not route.server or route.word is None or len(waiting) >= WAITING_PLACES or
                sum(other.person is route.person for other in waiting) >= WAITING_PER_PERSON or
                (route.match and route.match.ended)):
            return False
        route.ws = None
        route.timer = asyncio.get_running_loop().call_later(RETURN_TIME, self.expire, route)
        route.person.waits += 1
        self.counts.add('places', 'kept')
        return True

    def leave(self, route):
        if route.timer:
            route.timer.cancel()
            route.timer = None
            route.person.waits -= 1

    def expire(self, route):
        self.leave(route)
        self.counts.add('places', 'gone')
        self.end(route)

    def end(self, route):
        self.leave(route)
        self.known.pop(route.word, None)
        route.end()

    def find(self, word, person):
        """The route that a page comes back to, with the connection it had there if that one still looks open."""
        route = self.known.get(word)
        if route is None or (route.match and route.match.ended):
            return None, PLACE_LOST if route is None else route.code
        self.leave(route)
        # Another network can mean another address.
        route.person.joining.discard(route.download)
        route.person = person
        if route.download:
            person.joining.add(route.download)
        # What the server sent meanwhile is old, and it repeats what matters.
        with suppress(OSError):
            while True:
                route.udp.recv(65535)
        self.counts.add('places', 'back')
        return route, None

    def leave_now(self, word):
        """The page is left. Returns the connection that a stopped page can still hold, or None."""
        route = self.known.get(word)
        if route is None:
            return None
        for task in route.tasks:
            task.cancel()
        ws, route.ws = route.ws, None
        self.end(route)
        return ws

    def stop(self):
        self.stopping = True
        for route in self.waiting():
            self.end(route)


class MatchPeer:
    """One address that wrote to the match. A player is one that proved it receives there."""

    def __init__(self):
        self.seen = 0
        self.joining = False
        self.player = False
        self.challenge = None
        self.owed = 0
        # The host page knows the game's challenge number, so repeating that
        # proves nothing about a third address. The game's client repeats an
        # echo to whoever asks, and only the relay knows this word.
        self.word = b'cod2-' + secrets.token_hex(8).encode('ascii')
        self.next_word = 0
        self.budget = GamePacketBudget()
        self.sending = Allowance(256 * 1024, 256 * 1024)
        self.next_authorization = 0


class MatchVisitor:
    """What may come from and go to one IP address before it proved anything."""

    def __init__(self):
        self.asking = Allowance(10, 20)
        self.replying = Allowance(2048, 10240)
        self.seen = 0


class MatchVisitors:
    """One allowance for each IP address, whichever of the matches it writes to."""

    def __init__(self, ip):
        self.ip = ip
        self.known = {}

    def get(self, address, now):
        # Players of the site's own server list all arrive from this machine.
        # Each has a socket with limits of its own, so tell them apart by port.
        key = address if address[0] == self.ip else address[0]
        visitor = self.known.pop(key, None) or MatchVisitor()
        if len(self.known) >= MATCH_VISITORS:
            del self.known[next(iter(self.known))]
        # The longest silent one is first, and the first to be forgotten.
        self.known[key] = visitor
        visitor.seen = now
        return visitor

    def forget(self, now):
        # Both allowances are full again long before.
        self.known = {key: visitor for key, visitor in self.known.items() if now - visitor.seen <= VISITOR_LIFETIME}


class BrowserMatch(asyncio.DatagramProtocol):
    """One browser host behind its own public UDP port.

    Players keep their real addresses towards the game. The host page is not
    trusted either. It can only answer addresses that wrote to this port.
    """

    def __init__(self, host, ip, visitors=None, counts=None):
        self.host = host
        self.counts = counts or Counts()
        self.ip = ip
        self.visitors = visitors or MatchVisitors(ip)
        self.address = None
        self.transport = None
        self.authority = None
        self.guests = set()
        self.peers = {}
        self.pending_status = {}
        self.pending = {}
        self.numbers = {}
        self.edition = None
        # Questions the key server left unanswered: how many, the first and the last.
        self.unanswered = 0, 0, 0
        self.incoming = asyncio.Queue(maxsize=512)
        # Together, strangers cannot use up the host's connection or make
        # this port worth abusing. Players are counted separately.
        self.asking = Allowance(100, 100)
        self.replying = Allowance(64 * 1024, 64 * 1024)
        self.sending = Allowance(2 * 1024 * 1024, 2 * 1024 * 1024)
        self.authorizing = Allowance(10, 20)
        self.ended = False
        # Passes the match's own maps and mods to its players (match_files.py), or None.
        self.files_of = None

    def connection_made(self, transport):
        self.transport = transport
        self.address = self.ip, transport.get_extra_info('sockname')[1]

    @staticmethod
    def header(address):
        return socket.inet_aton(address[0]) + struct.pack('!H', address[1])

    def peer(self, address, now):
        peer = self.peers.get(address)
        if peer and now - peer.seen <= (PLAYER_LIFETIME if peer.player else VISITOR_LIFETIME):
            return peer
        self.forget(address)
        return None

    def has_player(self, ip, now):
        return any(known[0] == ip and peer.player and self.peer(known, now) for known, peer in list(self.peers.items()))

    def forget(self, address):
        self.peers.pop(address, None)
        self.pending_status.pop(self.header(address), None)

    def remember(self, address, now):
        peer = self.peer(address, now)
        if peer is None:
            if len(self.peers) >= MATCH_PEERS:
                # A crowd of strangers never displaces somebody who is playing.
                strangers = [known for known, other in self.peers.items() if not other.player]
                if not strangers:
                    return None
                # Somebody halfway in goes last.
                self.forget(min(strangers, key=lambda known: (self.peers[known].joining, self.peers[known].seen)))
            peer = self.peers[address] = MatchPeer()
        peer.seen = now
        return peer

    def accepts(self, data, address, now):
        """Decide whether the host's game sees one datagram."""
        if self.ended or not 1 <= address[1] <= 65535:
            return False
        ip = ipaddress.IPv4Address(address[0])
        if address[0] != self.ip and (not ip.is_global or ip.is_multicast):
            return False
        # The mark belongs to browser players, who come from this machine. The
        # relay checked theirs. From anywhere else it is a copy, and a ban for
        # what its owner does would hit the player it was copied from.
        if address[0] != self.ip and data.startswith(OOB) and BROWSER_ID in data.lower():
            return False
        peer = self.peer(address, now)
        if peer and peer.player:
            if not peer.budget.accepts(data, now):
                return False
            # A joined player asks no more than a stranger. The game can't
            # hold them to that: players of the site's own list all reach it
            # from this machine's address.
            if data.startswith(OOB) and not data.startswith(VOICE) and \
                    not self.visitors.get(address, now).asking.take(1, now):
                return False
            peer.seen = now
        else:
            visitor = self.visitors.get(address, now)
            if peer and peer.joining and data.rstrip(b'\0\r\n') == OOB + peer.word:
                peer.player = True
                peer.seen = now
                return False
            # Only the questions a server answers for anybody. This list has
            # no remote administration, for strangers and players alike.
            game = not data.startswith(OOB)
            if (game and not (peer and peer.joining)) or data.startswith(VOICE) or \
                    not (peer.budget if peer else GamePacketBudget()).accepts(data, now):
                return False
            # Without the key check nobody can be let in.
            if not self.authority and not data.startswith((OOB + b'getinfo', OOB + b'getstatus')):
                return False
            if not game and (not visitor.asking.take(1, now) or not self.asking.take(1, now)):
                return False
            peer = self.remember(address, now)
            if peer is None:
                return False
            peer.owed = min(peer.owed + 1, 20)
            challenge = re.match(OOB + br'connect .*?\\challenge\\(-?[0-9]{1,10})(?=[\\"])', data, re.S | re.I)
            if challenge and peer.challenge is not None and challenge[1] == peer.challenge:
                peer.joining = True
                # The kernel accepts this machine's own address only from this
                # machine, where the site's own players have their sockets.
                peer.player = address[0] == self.ip
            if peer.joining and not peer.player and now >= peer.next_word:
                question = OOB + b'echo ' + peer.word
                if visitor.replying.take(len(question), now):
                    peer.next_word = now + 1
                    self.transport.sendto(question, address)
        if data.startswith(OOB + b'getstatus'):
            remember_status(data, self.pending_status, self.header(address), now)
        return True

    def datagram_received(self, data, address):
        now = asyncio.get_running_loop().time()
        if address == self.authority:
            message = re.match(OOB + br'ipAuthorize (-?[0-9]{1,10}) ', data)
            if message:
                self.unanswered = 0, 0, 0
            expiration, number = self.pending.pop(message[1], (0, None)) if message else (0, None)
            if len(data) > 2048 or expiration <= now:
                return
            answer = data[message.end():].split(None, 1)[:1]
            self.counts.add('match_keys', {b'accept': 'accepted', b'deny': 'denied'}.get(b''.join(answer).lower(), 'other'))
            frame = HOST_AUTH_ADDRESS + (game_messages.answer_with(data, number) if number else data)
        elif self.accepts(data, address, now):
            frame = self.header(address) + data
        else:
            return
        # A stalled host loses packets, as a slow server would.
        with suppress(asyncio.QueueFull):
            self.incoming.put_nowait(frame)

    def error_received(self, error):
        """A departed player's machine may refuse packets. The game times them out."""

    def learn(self, key_hash, number):
        """A player of this site is about to ask to be let in, with a key that the relay saw."""
        self.numbers.pop(key_hash, None)
        if len(self.numbers) >= MATCH_PEERS:
            del self.numbers[next(iter(self.numbers))]
        self.numbers[key_hash] = number

    def authorize(self, data, now):
        if not self.authority or len(data) > 256:
            return
        request = re.fullmatch(OOB + br'getIpAuthorize (-?[0-9]{1,10}) ([0-9.]{7,15}) "[^"\x00-\x1f]*" [01](?: PB "([A-Za-z0-9]*)")?[\r\n]*', data)
        if not request:
            return
        ip = request[2].decode('ascii')
        self.pending = {tag: waiting for tag, waiting in self.pending.items() if waiting[0] > now}
        if len(self.pending) >= 64 or not any(
                known[0] == ip and self.peer(known, now) for known in list(self.peers)) or \
                not self.authorizing.take(1, now):
            return
        # The players of the site all have this machine's address. Each gets the
        # number of the key they showed here, so a ban meets one of them alone,
        # however the key server tells them apart.
        self.pending[request[1]] = now + 10, self.numbers.get(request[3]) if ip == self.ip else None
        self.transport.sendto(data, self.authority)
        count, first, last = self.unanswered
        self.unanswered = (count + 1, first, now) if count and now - last <= KEY_SERVER_MEMORY else (1, now, now)

    def key_server(self, now):
        """Whether the key server answers this match, or None where nobody waits for it.

        Only the original game keeps players out while it is silent.
        """
        if self.edition != 'stock' or not self.authority or self.ended:
            return None
        count, first, last = self.unanswered
        silent = count >= KEY_SERVER_QUESTIONS and now - first >= KEY_SERVER_PATIENCE and now - last <= KEY_SERVER_MEMORY
        return 'silent' if silent else 'answers'

    def reply(self, data, address, now):
        """Send one of the host's datagrams if this address may have it."""
        peer = self.peer(address, now)
        if peer is None or self.ended:
            return False
        status = (data.startswith(OOB + b'statusResponse') and
                  requested_status(data, self.pending_status, self.header(address), now))
        if len(data) > 2048 and not status and not voice_packet(data, from_server=True):
            return False
        if peer.player:
            if not peer.sending.take(len(data), now):
                return False
        else:
            # One packet for each that came, and no more than a slow trickle
            # of bytes, also while somebody is joining. A forged sender
            # address gains nothing worth forging.
            if not peer.owed or not (peer.joining or data.startswith(OOB)) or \
                    not self.visitors.get(address, now).replying.take(len(data), now) or \
                    not self.replying.take(len(data), now):
                return False
            peer.owed -= 1
            challenge = re.fullmatch(OOB + br'challengeResponse (-?[0-9]{1,10})[\x00\r\n]*', data)
            if challenge:
                peer.challenge = challenge[1]
                # The game lets somebody in, with the key server's word or without it.
                self.unanswered = 0, 0, 0
        if not self.sending.take(len(data), now):
            return False
        self.transport.sendto(data, address)
        return True

    async def deliver(self):
        while True:
            await self.host.send_bytes(await self.incoming.get())

    async def serve(self):
        async for message in self.host:
            if message.type == WSMsgType.TEXT and self.files_of:
                await self.offer(message.data)
                continue
            if message.type != WSMsgType.BINARY or len(message.data) < 7:
                await self.host.close(code=1003)
                break
            data, now = message.data[6:], asyncio.get_running_loop().time()
            if message.data[:6] == HOST_AUTH_ADDRESS:
                self.authorize(data, now)
            else:
                port, = struct.unpack_from('!H', message.data, 4)
                self.reply(data, (socket.inet_ntoa(message.data[:4]), port), now)

    async def offer(self, text):
        """The page names the maps and mods that its players may need."""
        try:
            words = json.loads(text)
        except (ValueError, RecursionError):
            words = None
        named = words.get('files') if isinstance(words, dict) else None
        await self.host.send_json({'offered': self.files_of.offered(self, named)})

    async def announce(self, masters):
        """Report a public match as the game's own dedicated server does."""
        loop = asyncio.get_running_loop()
        next_status = 0
        while True:
            now = loop.time()
            for master in masters:
                self.transport.sendto(OOB + b'heartbeat COD-2\n', master)
                # The server also sends its status without being asked. Only
                # the host's game knows it, so ask in the master's name.
                if now >= next_status:
                    peer = self.remember(master, now)
                    if peer:
                        peer.owed += 1
                        query = OOB + b'getstatus'
                        remember_status(query, self.pending_status, self.header(master), now)
                        with suppress(asyncio.QueueFull):
                            self.incoming.put_nowait(self.header(master) + query)
            if now >= next_status:
                next_status = now + STATUS_INTERVAL
            await asyncio.sleep(HEARTBEAT_INTERVAL)

    async def farewell(self):
        """Tell the players that nobody will answer, or they would wait minutes for a timeout."""
        now = asyncio.get_running_loop().time()
        players = [address for address, peer in self.peers.items() if peer.player and self.peer(address, now)]
        for pause in FAREWELLS if players else ():
            await asyncio.sleep(pause)
            for address in players:
                self.transport.sendto(OOB + b'disconnect', address)


class BrowserMatches:
    """The matches that browsers host on this machine's public ports."""

    def __init__(self, origin, ip, ports, masters=(), forward_authorization=False, counts=None):
        self.origin = origin
        self.counts = counts or Counts()
        self.ip = str(ip)
        self.ports = deque(ports)
        self.places = frozenset(ports)
        self.masters = {edition: [master for name, master in masters if name == edition]
                        for edition in MATCH_EDITIONS}
        self.forward_authorization = forward_authorization
        self.visitors = MatchVisitors(self.ip)
        self.open = {}
        self.hosts = {}
        self.closing = set()
        # Passes on what the matches need, or None.
        self.files = None
        # The relay stops: whatever a host's page answers, its match did not end by its own wish.
        self.stopping = False

    def owns(self, address):
        return address in self.open

    def forget(self, now):
        self.visitors.forget(now)
        for match in self.open.values():
            for address in list(match.peers):
                match.peer(address, now)

    def reserves(self, address):
        """Whether this address is only ever a match of this site.

        While a new version of the relay takes over, matches of the one before
        go on. Players who arrive now must still reach them. An ended match
        is one that does not answer, and no address in somebody's own network.
        """
        return address[0] == self.ip and address[1] in self.places

    @property
    def routes(self):
        return [web.head('/match', self.availability), web.get('/match', self.host, allow_head=False)]

    async def availability(self, request):
        # A same-origin HEAD may omit Origin. This never opens a room or UDP socket.
        if request.headers.getall('Origin', []) not in ([], [self.origin]):
            raise web.HTTPForbidden()
        if not self.forward_authorization:
            raise web.HTTPNotFound()
        listed = ','.join(edition for edition, masters in self.masters.items() if masters)
        return web.Response(status=204, headers={
            'X-CoD2-Matches': '1', 'X-CoD2-Listing': listed, 'Cache-Control': 'no-store'})

    async def bind(self, match):
        """Take the port that has been free the longest, so old players miss the next match."""
        loop = asyncio.get_running_loop()
        for _ in range(len(self.ports)):
            port = self.ports.popleft()
            try:
                await loop.create_datagram_endpoint(lambda: match, local_addr=(self.ip, port), family=socket.AF_INET)
                return port
            except OSError:
                self.ports.append(port)
        return None

    async def host(self, request):
        if request.headers.getall('Origin', []) != [self.origin]:
            raise web.HTTPForbidden()
        edition = request.query.get('edition', 'stock')
        if edition not in MATCH_EDITIONS or request.query.get('listed', '0') not in ('0', '1'):
            raise web.HTTPBadRequest(text='Unknown match options')
        ws = web.WebSocketResponse(protocols=['cod2.host.v1'], compress=False, heartbeat=20, max_msg_size=65513)
        if not ws.can_prepare(request).protocol:
            raise web.HTTPBadRequest(text='Addressed game transport required')
        await ws.prepare(request)
        if request.get(SITE_FULL):
            # The same answer as with no port left, so the page can say why.
            self.counts.add('matches', 'site_full')
            await ws.close(code=1013)
            return ws
        person = proxy_peer(request)
        if person.version == 6:
            # One home has a whole network of these.
            person = ipaddress.ip_network((person, 64), strict=False)
        if self.hosts.get(person, 0) >= MATCHES_PER_HOST:
            self.counts.add('matches', 'too_many_from_one_address')
            await ws.close(code=1008)
            return ws
        self.hosts[person] = self.hosts.get(person, 0) + 1
        try:
            await self.play(ws, edition, request.query.get('listed') == '1')
        finally:
            self.hosts[person] -= 1
            if not self.hosts[person]:
                del self.hosts[person]
        return ws

    async def play(self, ws, edition, listed):
        match = BrowserMatch(ws, self.ip, self.visitors, self.counts)
        match.edition = edition
        masters = []
        try:
            if self.forward_authorization:
                match.authority = await ipv4(*HOST_AUTHORITY)
            if listed:
                masters = [await ipv4(*master) for master in self.masters[edition]]
        except OSError:
            self.counts.add('matches', 'failed')
            await ws.close(code=1011)
            return
        port = await self.bind(match)
        if port is None:
            self.counts.add('matches', 'no_port')
            await ws.close(code=1013)
            return
        tasks = [asyncio.create_task(match.deliver())]
        opened = {'address': '%s:%d' % match.address, 'listed': bool(masters)}
        if self.files:
            match.files_of = self.files
            opened['files'] = self.files.open(match)
        try:
            await ws.send_json(opened)
            self.open[match.address] = match
            self.counts.add('matches', 'opened')
            self.counts.reached('matches', len(self.open))
            if masters:
                tasks.append(asyncio.create_task(match.announce(masters)))
            for task in tasks:
                task.add_done_callback(self.counts.task_ended)
            await match.serve()
        except ConnectionError:
            pass
        finally:
            self.open.pop(match.address, None)
            if self.files:
                self.files.close(match)
            for task in tasks:
                task.cancel()
            match.ended = True
            for master in masters:
                match.transport.sendto(OOB + b'heartbeat flatline\n', master)
            # A task of its own. This request can be cut off as soon as the host's connection is gone.
            code = HOST_GONE if self.stopping else MATCH_ENDINGS.get(ws.close_code, HOST_GONE)
            ending = asyncio.create_task(self.finish(match, port, code))
            self.closing.add(ending)
            ending.add_done_callback(self.closing.discard)
            await asyncio.gather(*tasks, return_exceptions=True)

    async def finish(self, match, port, code):
        try:
            await asyncio.gather(match.farewell(), *(guest.close(code) for guest in list(match.guests)),
                                 return_exceptions=True)
        finally:
            match.transport.close()
            self.ports.append(port)

    async def stop(self, app):
        for ending in list(self.closing):
            ending.cancel()
        await asyncio.gather(*self.closing, return_exceptions=True)


async def run(args, *, stop=None):
    proxy = getattr(args, 'proxy_socket', None)
    if proxy is not None:
        if (not args.origin or urlsplit(args.origin).scheme != 'https' or
                not urlsplit(args.origin).hostname or getattr(args, 'join_site', None) or
                getattr(args, 'host_site', None) or args.host_port is not None):
            raise ValueError('A proxy socket requires an HTTPS origin and a shared game relay')
    # On somebody's own computer an error may say everything. On a site it says where it was, and no more.
    counts = Counts(None if proxy is None else journal)
    if proxy is not None:
        asyncio.get_running_loop().set_exception_handler(counts.loop_error)
    lan = None
    if getattr(args, 'join_site', None) or getattr(args, 'host_site', None):
        from lan_site import prepare
        lan = prepare(args)
    local = proxy is None and args.bind == '127.0.0.1' and urlsplit(args.origin).hostname == '127.0.0.1'
    identity = None
    if args.local_cod2x_identity:
        if not local or urlsplit(args.origin).scheme not in ('http', 'https'):
            raise ValueError('Local CoD2x identity requires a loopback browser origin and relay')
        helper = await asyncio.create_subprocess_exec(args.local_cod2x_identity, stdout=asyncio.subprocess.PIPE)
        output, _ = await helper.communicate()
        identity = output.strip()
        if helper.returncode or not re.fullmatch(b'[0-9a-fA-F]{32}', identity):
            raise ValueError('The native client identity provider failed')

    base = urlsplit(args.download_base) if args.download_base else None
    if base and (base.scheme not in ('http', 'https') or not base.hostname or base.username or
                 base.password or base.query or base.fragment or not base.path.endswith('/')):
        raise ValueError('The download base must be an HTTP(S) directory URL ending in /')

    public_files = getattr(args, 'public_downloads', False)
    if public_files and (not local or base or not args.master or args.server or args.list_server or
                         args.host_port is not None or urlsplit(args.origin).scheme not in ('http', 'https')):
        raise ValueError('Public downloads require a local directory-only game relay')
    archive_socket = getattr(args, 'archive_socket', None)
    if archive_socket and not public_files:
        raise ValueError('An archive worker requires the local Internet file route')
    server_files = getattr(args, 'server_downloads', False)
    if server_files and (base or public_files):
        raise ValueError('Use one of --server-downloads, --public-downloads and --download-base')
    fetching = 0
    joined = set()
    places = Places(counts)
    retired = set()
    seeds = list(args.list_server)
    if args.server:
        seeds.append((args.server, args.port))
    directory = ServerDirectory(seeds, args.master)
    # A relay for one's own network or with a sweep of its own leaves the questions to each page.
    shares_answers = bool(args.master) and not getattr(args, 'warm_directory', False)
    if args.forward_authorization and not local and urlsplit(args.origin).scheme != 'https':
        raise ValueError('Shared authorization forwarding requires an HTTPS client origin')
    matches = None
    if getattr(args, 'browser_matches', None):
        if proxy is None:
            raise ValueError('Browser matches require an HTTPS proxy socket')
        if not getattr(args, 'match_ports', None):
            raise ValueError('Browser matches require --match-ports')
        matches = BrowserMatches(args.origin, args.browser_matches, args.match_ports,
                                 getattr(args, 'announce', ()), args.forward_authorization, counts)
    files = None
    connections = {}
    most = getattr(args, 'connections', None) or CONNECTIONS
    workload = Workload(getattr(args, 'busy_at', None), counts)

    def full():
        return sum(connections.values()) >= most or workload.busy

    people = People()
    # Keys go to the key server one after the other. Nobody waits unless that server refused somebody.
    showing = asyncio.Lock()

    async def show_key(person, data, send):
        """Pass a player's key on, and then the question that waited for it."""
        shown = person.shows_key(data, asyncio.get_running_loop().time())
        counts.add('keys', shown)
        if shown == 'unreadable' and not local:
            return
        async with showing:
            await send(data)
            key_hash = person.key_went(data, asyncio.get_running_loop().time())
            if person.refused.get(key_hash) == 'waits':
                ended = await person.ask_alone(key_hash)
                if ended:
                    counts.add('key_turns', ended)
            elif key_hash in person.waiting:
                await person.waiting.pop(key_hash)()

    def listed(address):
        return address in directory.servers or bool(matches and matches.reserves(address))

    open_servers = OpenServers(listed, directory.names) if getattr(args, 'any_server', False) else None

    def peer_address(request):
        return proxy_peer(request) if proxy is not None else request.remote

    @web.middleware
    async def limit_sockets(request, handler):
        if request.path not in ('/route', '/game', '/authorize', '/host', '/match'):
            return await handler(request)
        peer = person_at(peer_address(request))
        closed = full()
        if closed and request.path == '/match' and request.method == 'GET':
            request[SITE_FULL] = True
            return await handler(request)
        # Somebody whose game is connected keeps the key check it needs every few minutes.
        # So does the page that comes back after its line broke.
        known = closed and people[peer_address(request)]
        if closed and (request.path == '/authorize' and known.routes or
                       request.path == '/route' and (known.routes or known.waits)):
            closed = False
        if closed or connections.get(peer, 0) >= CONNECTIONS_PER_PERSON:
            counts.add('matches' if request.path == '/match' else 'joins',
                       'site_full' if closed else 'too_many_from_one_address')
            raise web.HTTPTooManyRequests()
        connections[peer] = connections.get(peer, 0) + 1
        counts.reached('connections', sum(connections.values()))
        try:
            return await handler(request)
        finally:
            connections[peer] -= 1
            if connections[peer] == 0:
                del connections[peer]

    async def ping(request):
        # Reflect only the browser-to-relay leg. Do not refresh the server
        # directory, allocate a game socket or send any UDP traffic here.
        if request.headers.get('Origin') not in (None, args.origin):
            raise web.HTTPForbidden()
        return web.Response(status=204, headers={
            'Access-Control-Allow-Origin': args.origin, 'Cache-Control': 'no-store'})

    async def servers(request):
        if request.headers.get('Origin') not in (None, args.origin):
            raise web.HTTPForbidden()
        loop = asyncio.get_running_loop()
        started = loop.time()
        since = request.query.get('since', '')
        since = int(since) if shares_answers and re.fullmatch('[0-9]{1,15}', since) else None
        if since is None:
            await directory.refresh()
        headers = {'Access-Control-Allow-Origin': args.origin, 'Cache-Control': 'no-store'}
        if 'check' in request.query:
            # Consult exactly the same directory as the datagram route. A
            # browser-supplied address is never resolved or contacted here.
            address = request.query['check']
            if len(address) > 21:
                raise web.HTTPBadRequest(headers=headers)
            try:
                host, port = endpoint(address)
            except argparse.ArgumentTypeError:
                raise web.HTTPBadRequest(headers=headers)
            if listed((host, port)):
                reason = 'listed'
            elif any(ip == host for ip, _ in directory.servers):
                reason = 'port'
            else:
                reason = 'address'
            return web.json_response({'result': reason}, headers=headers)
        if request.query.get('details') == '1':
            launcher = request.query.get('launcher') == '1'
            if launcher and shares_answers:
                # Only the launcher's open list asks for this. Its servers are asked for everybody who looks.
                if directory.watch is None or directory.watch.done():
                    directory.look().add_done_callback(counts.task_ended)
                else:
                    directory.look()
                headers['X-CoD2-Directory-Mark'] = str(directory.mark)
                headers['X-CoD2-Directory-Left'] = '%d %d' % directory.outstanding(loop.time())
            if launcher and since is not None:
                rows = directory.rows_since(loop.time(), since)
            else:
                rows = directory.rows(loop.time(), launcher=launcher)
            response = web.json_response(list(rows), headers=headers)
            # A slow directory refresh is shared by all rows, but adds no
            # latency to a game packet. Let the client subtract this wait.
            response.headers['X-CoD2-Directory-Ms'] = str(round(1000 * (loop.time() - started)))
            response.headers['Access-Control-Expose-Headers'] = \
                'X-CoD2-Directory-Ms, X-CoD2-Directory-Mark, X-CoD2-Directory-Left'
            return response
        return web.json_response(sorted(directory.servers), headers=headers)

    async def find_server(request):
        """Whether a player can reach one server. Its address travels in the body, so no log keeps it."""
        if request.headers.getall('Origin', []) != [args.origin]:
            raise web.HTTPForbidden()
        headers = {'Access-Control-Allow-Origin': args.origin, 'Cache-Control': 'no-store'}
        if request.content_length is None or request.content_length > 300:
            raise web.HTTPRequestEntityTooLarge(300, request.content_length or 0, headers=headers)
        try:
            server = server_name((await request.read()).decode('ascii'))
        except UnicodeDecodeError:
            server = None
        if server is None:
            counts.add('server_checks', 'invalid')
            return web.json_response({'result': 'invalid'}, headers=headers)
        if 'keys' in request.query:
            # Somebody waits to be let into a match of this site, or hosts it. Nobody is contacted for this.
            match = matches and matches.open.get(server)
            answer = match and match.key_server(asyncio.get_running_loop().time())
            return web.json_response({'keyServer': answer} if answer else {}, headers=headers)
        # Say so before the game starts and loads for a minute. Somebody whose
        # game is connected already has a place.
        person = people[peer_address(request)]
        if full() and not person.routes:
            counts.add('server_checks', 'full')
            return web.json_response({'result': 'full'}, headers=headers)
        result, address = 'listed', server
        if not listed(server):
            if open_servers:
                result, address = await open_servers.find(person, *server)
            else:
                await directory.refresh()
                if not listed(server):
                    same = any(ip == server[0] for ip, _ in directory.servers)
                    result, address = 'port' if same else 'address', None
        counts.add('server_checks', result)
        reply = {'result': result}
        if address:
            reply['address'] = '%s:%d' % address
        return web.json_response(reply, headers=headers)

    async def route(request):
        if request.headers.get('Origin') != args.origin:
            raise web.HTTPForbidden()
        files = base or public_files or server_files
        protocols = ['cod2.route.files.v1'] if files else []
        protocols.append('cod2.route.v1')
        if identity:
            protocols.insert(0, 'cod2x.local.route.files.v1' if files else 'cod2x.local.route.v1')
        ws = web.WebSocketResponse(protocols=protocols, compress=False, max_msg_size=ADDRESSED_FRAME_LIMIT,
                                   heartbeat=20)
        if not ws.can_prepare(request).protocol:
            raise web.HTTPBadRequest(text='Addressed game transport required')
        # The page times its first question from the moment the connection is open, so the public
        # lists are read before that. Otherwise their answer counts as the server's.
        await directory.refresh()
        if request.transport is None:  # The page left while it waited.
            return ws
        await ws.prepare(request)
        # A launcher or Original client can share this relay without requesting identity.
        if identity and ws.ws_protocol.startswith('cod2x.local.'):
            await ws.send_str(identity.decode('ascii'))
        person = people[peer_address(request)]
        person.routes += 1
        try:
            await exchange(ws, person,
                           lambda addr: listed(addr) or (open_servers and open_servers.permits(addr, person)))
        finally:
            person.routes -= 1
        return ws

    async def leave(request):
        """A page that is left says so here. Its game may be stopped already, and its connection still open."""
        if request.headers.get('Origin') != args.origin:
            raise web.HTTPForbidden()
        word = re.fullmatch(b'leave ([0-9a-f]{32})', await request.content.read(64))
        if word:
            retire(places.leave_now(word[1].decode()))
        return web.Response(status=204, headers={'Cache-Control': 'no-store'})

    def retire(ws):
        """End a connection that may not know yet that it is dead. Nobody waits for that."""
        if ws is None:
            return
        joined.discard(ws)
        ending = asyncio.create_task(ws.close(code=PLACE_LOST))
        retired.add(ending)
        ending.add_done_callback(retired.discard)

    def named_player(data):
        """Whether a public relay has to check the player's ID in this packet."""
        return (not local and re.match(OOB + br'connect[\x00-\x20]', data, re.I) and
                game_messages.names_player(data))

    async def exchange(ws, person, allowed):
        """Carry one player's packets to and from the servers they may reach."""
        loop = asyncio.get_running_loop()
        first = await ws.receive()
        back = first.type == WSMsgType.TEXT and re.fullmatch('return ([0-9a-f]{32})', first.data)
        if back:
            r, code = places.find(back[1], person)
            if r is None:
                await ws.close(code=code)
                return
            before, r.ws, first = r.ws, ws, None
            if before is not None:
                # Nobody but this connection reads the port from here on.
                for task in r.tasks:
                    task.cancel()
                retire(before)
            if public_files:
                joined.add(ws)
            await ws.send_json({'place': r.word})
        else:
            r = Route(person)
            r.ws = ws
        def ended(outcome):
            if r.trying:
                counts.add('joins', outcome)
            r.trying = None

        def tries(addr):
            if r.trying != addr:
                ended('unanswered')
                r.trying = addr

        async def receive():
            while True:
                data, sender = await loop.sock_recvfrom(r.udp, 65535)
                # A full scoreboard and up to 40 voice frames can each
                # exceed the ordinary datagram size. Consume a matching
                # request even if this particular roster is small.
                status = (data.startswith(OOB + b'statusResponse') and
                          requested_status(data, r.pending_status, sender, loop.time()))
                if r.download and sender == r.download.server and len(data) <= 1400:
                    r.download.packets.append(data)
                if sender in r.contacted and (0 < len(data) <= 2048 or status or voice_packet(data, from_server=True)):
                    if r.asked and sender == r.asked[0] and data.startswith(KEY_ANSWERS):
                        person.answered(r.asked[1], data.startswith(KEY_REFUSED), loop.time())
                    if sender == r.trying and data.startswith(OOB + b'connectResponse'):
                        ended('worked')
                    elif sender == r.trying and data.startswith(OOB + b'error'):
                        ended(refusal(data))
                    if sender == r.joining and data.startswith(OOB + b'connectResponse'):
                        r.server = sender
                        if public_files:
                            joined.add(ws)
                        if matches and matches.owns(sender):
                            r.match = matches.open[sender]
                            r.match.guests.add(r)
                    if status:
                        challenge, start = status
                        directory.record_status(sender, data, challenge, start, loop.time())
                    if sender in r.pending_info and data.startswith(OOB + b'infoResponse'):
                        challenge, start = r.pending_info.pop(sender)
                        directory.record(sender, data, challenge, start, loop.time())
                    await ws.send_bytes(socket.inet_aton(sender[0]) + struct.pack('!H', sender[1]) + data)
                    if sender == r.server and r.word is None:
                        await ws.send_json({'place': places.give(r)})

        async def ask(addr, data, key_hash):
            """Send a question to be let in. A match hosted here bans by the key's number, which the relay gives."""
            r.held = None
            if matches and matches.owns(addr):
                number = person.number(key_hash, loop.time())
                if number is None:
                    return
                matches.open[addr].learn(key_hash, number)
            # A new attempt, so the key has its time again.
            r.nameless = None
            r.asked = addr, key_hash
            tries(addr)
            r.contacted.add(addr)
            with suppress(OSError):  # The game asks again.
                await loop.sock_sendto(r.udp, data, addr)

        async def transmit():
            """Returns whether the line broke. A page that goes says so."""
            nonlocal first
            budget = GamePacketBudget()
            while True:
                msg, first = first or await ws.receive(), None
                if msg.type in (WSMsgType.CLOSED, WSMsgType.CLOSING, WSMsgType.ERROR):
                    return True
                if msg.type == WSMsgType.TEXT and msg.data == LISTENING:
                    if budget.accepts(b'\0', loop.time()):
                        await ws.send_json({'here': True})
                    continue
                if msg.type != WSMsgType.BINARY or not 6 < len(msg.data) <= 6 + GAME_PAYLOAD:
                    return False
                addr = socket.inet_ntoa(msg.data[:4]), struct.unpack_from('!H', msg.data, 4)[0]
                data = msg.data[6:]
                leaves_goodbye = addr == GOODBYE_KEEPER
                if leaves_goodbye:
                    addr = r.server
                if (not addr or not budget.accepts(data, loop.time()) or not person.sends(data, loop.time()) or
                        not allowed(addr)):
                    continue
                if leaves_goodbye:
                    # A single byte takes it back: the game has said goodbye itself.
                    r.goodbye = data if len(data) > 1 and not data.startswith(OOB) else None
                    continue
                if data.startswith(OOB + b'getinfo '):
                    challenge = data[12:].rstrip(b'\x00\r\n')
                    if re.fullmatch(br'[A-Za-z0-9_-]{1,32}', challenge):
                        r.pending_info[addr] = (challenge, loop.time())
                elif data.startswith(OOB + b'getstatus'):
                    remember_status(data, r.pending_status, addr, loop.time())
                # A server of the original game bans by the number that the key server has for the hash in this
                # question. All players here have one address there, so a page could ask with the hash of another
                # one, or without any, and be let in and banned as that player. It has to be a key they showed.
                key_hash = None if local else game_messages.asks_to_join(data)
                keyless = key_hash is not None and (
                    not person.may_ask(key_hash, loop.time(), r.held is not None and r.held[:2] == (addr, key_hash)) or
                    bool(matches and matches.owns(addr)) and person.number(key_hash, loop.time()) is None)
                if keyless:
                    # The game repeats this until it hears something, and only the last one counts.
                    r.held = addr, key_hash, functools.partial(ask, addr, data, key_hash)
                    person.waiting[key_hash] = r.held[2]
                if keyless or named_player(data) and not person.holds(data, loop.time()):
                    if not r.nameless or r.nameless[0] != addr:
                        r.nameless = addr, loop.time()
                        tries(addr)
                    elif loop.time() - r.nameless[1] >= KEY_WAIT:
                        ended('no_key_seen')
                        await ws.send_bytes(msg.data[:6] + OOB + NO_KEY)
                    continue
                if key_hash is not None:
                    await ask(addr, data, key_hash)
                    continue
                if data.startswith(OOB + b'getchallenge'):
                    r.nameless = None
                    tries(addr)
                if data.startswith(OOB + b'connect '):
                    r.nameless = r.goodbye = None
                    if addr != r.server:
                        r.server = None
                    if addr != r.joining:
                        tries(addr)
                    joined.discard(ws)
                    if r.match and r.match.address != addr:
                        r.match.guests.discard(r)
                    r.joining = addr
                    if server_files:
                        challenge = game_messages.one_value(game_messages.connect_info(data), b'challenge') or b''
                        number = int(challenge) if re.fullmatch(br'-?[0-9]{1,11}', challenge) else None
                        # The player repeats the request until the server answers.
                        if number is not None and (not r.download or
                                                   (r.download.server, r.download.challenge) != (addr, number)):
                            person.joining.discard(r.download)
                            r.download = Joining(addr, number)
                            person.joining.add(r.download)
                r.contacted.add(addr)
                await loop.sock_sendto(r.udp, data, addr)

        r.tasks = tasks = [asyncio.create_task(receive()), asyncio.create_task(transmit())]
        broken, cut = False, None
        try:
            try:
                await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
            except asyncio.CancelledError as error:
                # With downloads on, the library ends this as soon as the connection is gone.
                cut = error
            if not tasks[1].done():
                # Nothing can be sent any more. What the page said last can still be waiting to be read.
                await asyncio.wait(tasks[1:], timeout=1)
            for task in tasks:
                if task.done() and not task.cancelled() and not isinstance(task.exception(), ConnectionError):
                    task.result()
            broken = not tasks[1].done() or tasks[1].cancelled() or bool(tasks[1].exception()) or tasks[1].result()
        finally:
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            # The page came back on another connection, and everything is there now.
            if r.ws is ws:
                ended('unanswered')
                if r.held and person.waiting.get(r.held[1]) is r.held[2]:
                    del person.waiting[r.held[1]]
                joined.discard(ws)
                if not (broken and places.keep(r)):
                    places.end(r)
        if cut:
            raise cut

    async def server_file(request, headers):
        """Pass on a map or mod that the server a player joins named, and nothing else."""
        nonlocal fetching
        person = people[peer_address(request)]
        raw = request.query.get('url', '')
        try:
            target = server_file_url(raw)
        except ValueError:
            raise web.HTTPNotFound(headers=headers)
        now = asyncio.get_running_loop().time()
        size = person.file_size(raw.partition('://')[2], target, now)
        if size is None:
            raise web.HTTPForbidden(headers=headers)
        have = re.match(r'bytes=([0-9]{1,15})-', request.headers.get('Range', ''))
        rest = max(0, size - int(have[1])) if have else size
        if fetching >= FILES_AT_ONCE or person.fetching >= FILES_PER_PERSON or not person.fetched.take(rest, now):
            raise web.HTTPTooManyRequests(headers=headers)
        fetching += 1
        person.fetching += 1
        try:
            # A match hosted here names this site, and its host's page has the file.
            hosted = files and target.origin() == URL(args.origin).origin() and files.find(target.path)
            if hosted:
                return await files.pass_on(request, *hosted, headers)
            return await stream_archive(request, http, target, headers, True, size=size)
        finally:
            fetching -= 1
            person.fetching -= 1

    async def archive(request):
        if request.headers.get('Origin') not in (args.origin, None):
            raise web.HTTPForbidden()
        raw = request.query.get('url', '')
        if server_files:
            if not own_page(request, args.origin) or request.method == 'HEAD':
                raise web.HTTPForbidden()
        elif public_files:
            if not own_page(request, args.origin) or not joined or request.method == 'HEAD':
                raise web.HTTPForbidden()
            try:
                target = file_url(raw)
            except ValueError:
                raise web.HTTPNotFound()
        else:
            url = urlsplit(raw)
            if not base or (url.scheme, url.netloc) != (base.scheme, base.netloc) or url.query or url.fragment:
                raise web.HTTPNotFound()
            if not url.path.startswith(base.path):
                raise web.HTTPNotFound()
            name = unquote(url.path[len(base.path):]).lstrip('/')
            if not iwd_name(name):
                raise web.HTTPNotFound()
            # Construct the URL from the operator's directory. Redirects require
            # their own configured base and may never change the upstream host.
            target = base.geturl() + quote(name)
        headers = {'Access-Control-Allow-Origin': args.origin, 'Content-Type': 'application/octet-stream',
                   'Access-Control-Expose-Headers': 'Content-Encoding, Content-Range, ETag', 'Cache-Control': 'no-store'}
        if request.method == 'OPTIONS':
            return web.Response(status=204, headers={**headers, 'Access-Control-Allow-Methods': 'GET',
                                                      'Access-Control-Allow-Headers': 'Range, If-Range'})
        if server_files:
            return await server_file(request, headers)
        return await stream_archive(request, http, target, headers, public_files, archive_socket)

    # A cached page can freeze its worker before the socket closes. Only
    # that page's match may retire the binding, even across a rapid restart.
    host_exits = {}

    async def leave_host(request):
        if not local or request.headers.get('Origin') != args.origin:
            raise web.HTTPForbidden()
        leaving = host_exits.get(request.query.get('match'))
        if leaving is not None:
            leaving.set()
        return web.Response(status=204, headers={'Access-Control-Allow-Origin': args.origin})

    async def host(request):
        if not local or request.headers.get('Origin') != args.origin:
            raise web.HTTPForbidden()
        client = web.WebSocketResponse(protocols=['cod2.host.v1'], compress=False, max_msg_size=65513)
        if not client.can_prepare(request).protocol:
            raise web.HTTPBadRequest(text='Hosting subprotocol required')
        loop = asyncio.get_running_loop()
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            try:
                udp.bind((args.host_bind, args.host_port))
            except OSError as error:
                raise web.HTTPConflict(text='Game UDP port unavailable') from error
            udp.setblocking(False)
            await client.prepare(request)
            peers = {}

            async def receive_peers():
                while True:
                    data, addr = await loop.sock_recvfrom(udp, 65535)
                    if not data or (lan and addr[0] not in lan.invited):
                        continue
                    header = socket.inet_aton(addr[0]) + struct.pack('!H', addr[1])
                    if header not in peers and len(peers) >= 256:
                        oldest = min(peers, key=peers.get)
                        if loop.time() - peers[oldest] < 60:
                            continue
                        del peers[oldest]
                    peers[header] = loop.time()
                    await client.send_bytes(header + data)

            async def send_replies():
                async for msg in client:
                    if msg.type != WSMsgType.BINARY or len(msg.data) < 7:
                        await client.close(code=1003, message=b'Expected an addressed datagram')
                        return
                    header = msg.data[:6]
                    if header in peers and loop.time() - peers[header] < 60:
                        addr = socket.inet_ntoa(header[:4]), struct.unpack('!H', header[4:])[0]
                        try:
                            await loop.sock_sendto(udp, msg.data[6:], addr)
                        except OSError as error:
                            if error.errno not in (errno.EHOSTUNREACH, errno.ENETUNREACH, errno.ECONNREFUSED):
                                raise
                            peers.pop(header, None)

            tasks = [asyncio.create_task(receive_peers()), asyncio.create_task(send_replies())]
            match = request.query.get('match')
            if match:
                leaving = host_exits[match] = asyncio.Event()

                async def finish_frame():
                    await leaving.wait()
                    # Keep both directions live for the final disconnect packets.
                    await asyncio.sleep(1)

                tasks.append(asyncio.create_task(finish_frame()))
            try:
                done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
                for task in done:
                    task.result()
            finally:
                if match:
                    del host_exits[match]
                for task in tasks:
                    task.cancel()
                await asyncio.gather(*tasks, return_exceptions=True)
        return client

    async def session(request):
        if request.headers.get('Origin') != args.origin:
            raise web.HTTPForbidden()
        authorize = request.path == '/authorize'
        if authorize:
            if not (local or args.forward_authorization):
                raise web.HTTPForbidden()
            protocols = ['cod2.auth.v1']
        elif identity:
            protocols = (['cod2x.local.files.v1'] if base else []) + ['cod2x.local.v1']
        else:
            protocols = (['cod2.files.v1'] if base else []) + ['cod2.game.v1']
        client = web.WebSocketResponse(protocols=protocols, compress=False,
                                       max_msg_size=256 if authorize else GAME_FRAME_LIMIT)
        if (authorize or identity) and not client.can_prepare(request).protocol:
            raise web.HTTPBadRequest(text='Client subprotocol required')
        await client.prepare(request)
        if identity and not authorize:
            await client.send_str(identity.decode('ascii'))
        destination = HOST_AUTHORITY if authorize else (args.server, args.port)
        person = people[peer_address(request)]
        loop = asyncio.get_running_loop()
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            udp.setblocking(False)
            await loop.sock_connect(udp, destination)

            async def to_server():
                next_authorization = 0
                budget = GamePacketBudget()
                async for msg in client:
                    if msg.type != WSMsgType.BINARY:
                        await client.close(code=1003, message=b'Expected a binary game packet')
                        return
                    if authorize and not msg.data.startswith(b'\xff\xff\xff\xffgetKeyAuthorize '):
                        await client.close(code=1008, message=b'Unexpected authorization request')
                        return
                    if authorize:
                        if loop.time() < next_authorization:
                            continue
                        next_authorization = loop.time() + 1
                        await show_key(person, msg.data, functools.partial(loop.sock_sendall, udp))
                        continue
                    key_hash = None if local else game_messages.asks_to_join(msg.data)
                    if (not budget.accepts(msg.data, loop.time()) or
                            key_hash is not None and not person.may_ask(key_hash, loop.time(), True) or
                            named_player(msg.data) and not person.holds(msg.data, loop.time())):
                        continue
                    await loop.sock_sendall(udp, msg.data)

            async def to_browser():
                while True:
                    await client.send_bytes(await loop.sock_recv(udp, 65535))

            tasks = [asyncio.create_task(to_server()), asyncio.create_task(to_browser())]
            try:
                done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
                for task in done:
                    task.result()
            except (ConnectionError, OSError):
                pass
            finally:
                for task in tasks:
                    task.cancel()
                await asyncio.gather(*tasks, return_exceptions=True)
        return client

    async def count(request):
        """Only for a program on this machine that has the relay's own socket. The web server names a player to every request."""
        if proxy is None or 'X-Real-IP' in request.headers or 'Origin' in request.headers:
            raise web.HTTPNotFound()
        return web.json_response(counts.report(connections=sum(connections.values()),
                                               matches=len(matches.open) if matches else 0,
                                               busy_percent=workload.percent), headers={'Cache-Control': 'no-store'})

    app = web.Application(middlewares=[counts.requests, limit_sockets])

    async def watch_workload(app):
        worker = asyncio.create_task(workload.watch())
        worker.add_done_callback(counts.task_ended)
        yield
        worker.cancel()

    app.cleanup_ctx.append(watch_workload)

    # Without a word from here, the players' connections stay until the service is ended by force.
    open_sockets = weakref.WeakKeyDictionary()

    async def opened(request, response):
        if isinstance(response, web.WebSocketResponse):
            open_sockets[response] = request

    async def say_goodbye(app):
        # The hosts first: their guests learn from the ending of the match that the host is gone.
        hosts = set()
        places.stop()
        if matches:
            matches.stopping = True
            hosts = {match.host for match in matches.open.values()}
        for some in (hosts, set(open_sockets) - hosts):
            if some:
                await asyncio.wait([asyncio.create_task(ws.close(code=WSCloseCode.GOING_AWAY)) for ws in some],
                                   timeout=GOODBYE)
            if matches and matches.closing:
                await asyncio.wait(list(matches.closing), timeout=GOODBYE)
        for request in list(open_sockets.values()):
            if request.transport:
                request.transport.abort()  # No answer: this one is gone or asleep.

    app.on_response_prepare.append(opened)
    app.on_shutdown.append(say_goodbye)

    async def forget_people(app):
        worker = asyncio.create_task(forget_regularly([table for table in (people, open_servers, matches, steam) if table is not None], counts))
        yield
        worker.cancel()

    app.cleanup_ctx.append(forget_people)
    if matches:
        if server_files:
            # Whoever plays in a browser gets them the same way as any other server's.
            files = matches.files = MatchFiles(
                args.origin, lambda request: person_at(peer_address(request)), lambda: workload.percent,
                lambda request, size: people[peer_address(request)].fetched.take(size, asyncio.get_running_loop().time()))
            app.add_routes(files.routes)
        app.add_routes(matches.routes)
        app.on_cleanup.append(matches.stop)
    if lan:
        app.add_routes(lan.routes)
    releases = None
    if getattr(args, 'release_files', False):
        releases = ReleaseFiles(args.origin, lambda request: person_at(
            proxy_peer(request) if proxy is not None else request.remote), server_file_socket)
        app.add_routes(releases.routes)
        app.cleanup_ctx.append(releases.session)
    steam = None
    if getattr(args, 'steam_downloads', 0):
        stand_in = getattr(args, 'steam_stand_in', None)
        if stand_in and not local:
            raise ValueError('A stand-in for Steam requires a loopback browser origin and relay')
        steam = SteamRelay(args.origin, lambda request: person_at(peer_address(request)), args.steam_downloads,
                           rate=args.steam_rate * 1024 * 1024, busy=lambda: workload.busy, counts=counts,
                           public=public_server, allowance=Allowance, socket_factory=server_file_socket, stand_in=stand_in)
        app.add_routes(steam.routes)
        app.cleanup_ctx.append(steam.client)
    if shares_answers:
        async def end_questions(app):
            yield
            if directory.watch:
                directory.watch.cancel()
                await asyncio.gather(directory.watch, return_exceptions=True)

        app.cleanup_ctx.append(end_questions)
    if getattr(args, 'warm_directory', False):
        async def warm_directory(app):
            worker = asyncio.create_task(directory.keep_fresh())
            worker.add_done_callback(counts.task_ended)
            try:
                yield
            finally:
                worker.cancel()
                with suppress(asyncio.CancelledError):
                    await worker

        app.cleanup_ctx.append(warm_directory)
    app.router.add_get('/counts', count)
    app.router.add_get('/ping', ping)
    app.router.add_get('/servers', servers)
    app.router.add_post('/servers', find_server)
    app.router.add_get('/route', route)
    app.router.add_post('/route', leave)
    if args.host_port is not None:
        if not local:
            raise ValueError('Hosting requires a loopback browser origin and control relay')
        app.router.add_get('/host', host)
        app.router.add_post('/host', leave_host)
    if args.server:
        app.router.add_get('/game', session)
    app.router.add_get('/authorize', session)
    app.router.add_get('/archive', archive)
    app.router.add_options('/archive', archive)
    # A player can cancel while the mirror is silent. Stop the upstream
    # read on disconnect so a stale request cannot hold a download slot.
    quiet = {}
    if proxy is not None:
        # The library would write an error with its message, which can hold a player's key.
        quiet['logger'] = logging.getLogger('site-relay')
        quiet['logger'].disabled = True
    runner = web.AppRunner(app, access_log=None, handler_cancellation=bool(base or public_files or server_files or releases or steam), **quiet)
    listener_context = proxy_listener(proxy) if proxy is not None else nullcontext()
    with listener_context as listener:
        async with archive_session(public_files, archive_socket, server_files) as http:
            await runner.setup()
            try:
                if listener is not None:
                    await web.SockSite(runner, listener, backlog=WAITING_CONNECTIONS).start()
                else:
                    await web.TCPSite(runner, args.bind, args.listen).start()
                if lan:
                    print(lan.links, flush=True)
                if stop is None:
                    await asyncio.Future()
                else:
                    await stop.wait()
            finally:
                if open_servers:
                    open_servers.close()
                await runner.cleanup()


async def run_cli(args):
    if args.proxy_socket is None or os.name != 'posix':
        return await run(args)
    # Raising KeyboardInterrupt in an arbitrary callback can lose the stop
    # request. Let the server coroutine close the runner and unlink its socket.
    loop = asyncio.get_running_loop()
    stop = asyncio.Event()
    loop.add_signal_handler(signal.SIGTERM, stop.set)
    try:
        await run(args, stop=stop)
    finally:
        loop.remove_signal_handler(signal.SIGTERM)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server")
    parser.add_argument("--list-server", type=endpoint, action="append", default=[], metavar="HOST:PORT",
                        help="Include an operator-approved game server (repeatable)")
    parser.add_argument("--master", type=endpoint, action="append", default=[], metavar="HOST:PORT",
                        help="Discover public servers from a trusted UDP game master (repeatable)")
    parser.add_argument("--any-server", action="store_true",
                        help="Let players join public servers on no list, once the server answered this relay")
    parser.add_argument("--warm-directory", action="store_true",
                        help="Keep public game info ready for listed servers while this gateway runs")
    parser.add_argument("--browser-matches", metavar="RELAY_IPV4", type=ipaddress.IPv4Address,
                        help="Let browsers host matches on this machine's public IPv4 address")
    parser.add_argument("--match-ports", metavar="FIRST-LAST", type=port_range,
                        help="Public UDP ports for --browser-matches, one for each match")
    parser.add_argument("--announce", metavar="EDITION=HOST:PORT", type=announcement, action="append", default=[],
                        help="Report listed browser matches of the stock or cod2x edition to this game master (repeatable)")
    parser.add_argument("--host-port", type=int, help="UDP port for native peers joining the browser host")
    parser.add_argument("--host-bind", default="127.0.0.1", help="Game UDP listen address")
    parser.add_argument("--port", type=int, default=28960)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--listen", type=int, default=28961)
    parser.add_argument("--proxy-socket", metavar="PATH",
                        help="Listen only on a private Unix socket for an HTTPS proxy supplying X-Real-IP")
    parser.add_argument("--connections", metavar="NUMBER", type=int, default=CONNECTIONS,
                        help="Sockets of all players together (default: %(default)s). Beyond it the page says that the site is full")
    parser.add_argument("--busy-at", metavar="PERCENT", type=int, choices=range(20, 101),
                        help="Let nobody else in while this relay uses this much of one processor")
    parser.add_argument("--forward-authorization", action="store_true",
                        help="Forward the retail key exchange for the approved HTTPS client origin")
    client = parser.add_mutually_exclusive_group(required=True)
    client.add_argument("--origin", help="Exact origin of the browser client")
    client.add_argument("--join-site", metavar="SITE", help="Serve a paired site locally for one LAN guest")
    client.add_argument("--host-site", metavar="SITE", help="Serve a paired site locally to host a LAN match")
    parser.add_argument("--invite", action="append", default=[], metavar="IP",
                        help="Allow this player address to join --host-site (repeatable)")
    parser.add_argument("--download-base",
                        help="Server's HTTP(S) IWD directory (trailing slash optional for LAN sites). "
                             "With --host-site, print the game settings and guest option for an existing file server.")
    parser.add_argument("--server-downloads", action="store_true",
                        help="Pass on the maps and mods that the server a player joins names, and nothing else")
    parser.add_argument("--release-files", action="store_true",
                        help="Pass on zPAM's newest release and CoD2x's client release from GitHub for this site's pages")
    parser.add_argument("--steam-downloads", metavar="NUMBER", type=int, default=0,
                        help="Carry this many downloads of the game from Steam at once, each for an account that owns it (default: off)")
    parser.add_argument("--steam-rate", metavar="MB", type=int, default=20,
                        help="Megabytes a second for all --steam-downloads together (default: %(default)s)")
    parser.add_argument("--steam-stand-in", metavar="URL", help="Ask this program on loopback instead of Steam, for tests")
    parser.add_argument("--public-downloads", action="store_true",
                        help="Allow server IWD redirects for a local player joining master-listed servers")
    parser.add_argument("--local-cod2x-identity", metavar="HELPER",
                        help="Use the local player's native identity for the configured CoD2x server")
    args = parser.parse_args()
    if args.connections < 1:
        parser.error("--connections must be at least 1")
    if args.steam_downloads < 0 or args.steam_rate < 1:
        parser.error("--steam-downloads must not be negative and --steam-rate must be at least 1")
    if args.invite and not args.host_site:
        parser.error("--invite requires --host-site")
    if not (args.server or args.list_server or args.master or args.browser_matches or args.any_server) and \
            args.host_port is None:
        parser.error("select --server, --list-server, --master, --any-server, --browser-matches or --host-port")
    try:
        asyncio.run(run_cli(args))
    except Exception as error:
        if args.proxy_socket:
            Counts(journal).error(error)
        if isinstance(error, (ValueError, OSError)):
            parser.error(str(error))
        raise
    except KeyboardInterrupt:
        pass
