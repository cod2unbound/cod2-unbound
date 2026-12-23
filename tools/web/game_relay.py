"""Relay browser game packets to operator-approved multiplayer servers."""
import argparse
import asyncio
import errno
import ipaddress
import os
import re
import signal
import socket
import struct
import uuid
from contextlib import closing, contextmanager, nullcontext, suppress
from pathlib import Path
from urllib.parse import quote, unquote, urlsplit

from aiohttp import ClientError, ClientSession, ClientTimeout, DummyCookieJar, TCPConnector, WSMsgType, web
from yarl import URL

from server_directory import OOB, ServerDirectory


def endpoint(value):
    host, sep, port = value.rpartition(':')
    if not sep or not host or not port.isdecimal() or not 1 <= int(port) <= 65535:
        raise argparse.ArgumentTypeError('Expected an IPv4 hostname or address followed by :port')
    return host, int(port)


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


async def open_public_file(http, target, headers):
    for _ in range(6):
        result = await http.get(target, headers=headers, allow_redirects=False)
        if result.status not in (301, 302, 303, 307, 308):
            return result
        result.close()
        target = file_url(result.headers.get('Location'), target)
    raise ValueError


def archive_session(public_files, archive_socket=None):
    if archive_socket:
        from aiohttp import UnixConnector
        connector = UnixConnector(path=archive_socket, limit=2)
    elif public_files:
        connector = TCPConnector(socket_factory=public_file_socket, limit=2)
    else:
        connector = None
    return ClientSession(connector=connector, cookie_jar=DummyCookieJar() if public_files else None,
                         timeout=ClientTimeout(total=None, sock_connect=10, sock_read=30),
                         auto_decompress=False, headers={'Accept-Encoding': 'identity'})


async def stream_archive(request, http, target, headers, public_files, archive_socket=None):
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
            upstream = await open_public_file(http, target, {**resume, 'User-Agent': agent})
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
        if public_files and (upstream.content_length or 0) > 2147483647:
            return web.Response(status=413, headers=headers)
        # The relay streams the wire bytes unchanged. Keep their coding so
        # Fetch can decode mirrors that compress despite requesting identity.
        for field in ('Content-Length', 'Content-Encoding', 'Content-Range', 'ETag'):
            if field in upstream.headers:
                headers[field] = upstream.headers[field]
        response = web.StreamResponse(status=upstream.status, headers=headers)
        await response.prepare(request)
        sent = 0
        try:
            async for chunk in upstream.content.iter_chunked(65536):
                sent += len(chunk)
                if public_files and sent > 2147483647:
                    raise ConnectionError
                await response.write(chunk)
        except (ClientError, OSError):
            # Never finish a truncated response as a successful download.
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


def remember_status(data, pending, address, now):
    query = data[len(OOB):].rstrip(b'\x00\r\n')
    if re.fullmatch(br'getstatus(?: [A-Za-z0-9_-]{1,32})?', query):
        pending[address] = (query.partition(b' ')[2], now)


HOST_AUTHORITY = ('cod2master.activision.com', 20700)
# Close codes a guest can tell apart. The host's page closes with 1000 when it
# stops sharing and 4001 when its match ends. Anything else means it went away.
MATCH_ENDINGS = (1000, 4001)
MATCH_GUESTS = 64
HOST_AUTH_ADDRESS = socket.inet_aton('192.0.2.2') + struct.pack('!H', 20700)


class HostAuthority(asyncio.DatagramProtocol):
    def __init__(self, queue):
        self.queue = queue

    def datagram_received(self, data, peer):
        if 0 < len(data) <= 2048:
            with suppress(asyncio.QueueFull):
                self.queue.put_nowait(data)


class BrowserMatch:
    """One host, with private addressed frames that never enter the UDP directory."""

    def __init__(self, host, relay_ip):
        self.host = host
        self.ip = relay_ip
        self.server = relay_ip + struct.pack('!H', 28960)
        self.port = 28961
        self.guests = {}
        self.pending_status = {}
        self.authority = None
        self.pending = {}
        self.next_request = 0
        self.service_queue = asyncio.Queue(maxsize=32)

    def authorize(self, data):
        if not self.authority or not self.guests or len(data) > 256:
            return
        request = re.fullmatch(OOB + br'getIpAuthorize (-?[0-9]{1,10}) ([0-9.]+) "[^"\x00-\x1f]*" [01](?: PB "[A-Za-z0-9]*")?[\r\n]*', data)
        if not request or request[2] != socket.inet_ntoa(self.ip).encode('ascii'):
            return
        now = asyncio.get_running_loop().time()
        self.pending = {tag: expiration for tag, expiration in self.pending.items() if expiration > now}
        if len(self.pending) >= 64 or now < self.next_request:
            return
        self.next_request = now + 1 / (2 * len(self.guests))
        self.pending[request[1]] = now + 10
        self.authority.sendto(data)

    async def replies(self):
        while True:
            data = await self.service_queue.get()
            message = re.match(OOB + br'ipAuthorize (-?[0-9]{1,10}) ', data)
            if message and self.pending.pop(message[1], 0) > asyncio.get_running_loop().time():
                await self.host.send_bytes(HOST_AUTH_ADDRESS + data)

    async def serve(self):
        async for message in self.host:
            if message.type != WSMsgType.BINARY or len(message.data) < 7:
                await self.host.close(code=1003)
                break
            address, data = message.data[:6], message.data[6:]
            if address == HOST_AUTH_ADDRESS:
                self.authorize(data)
                continue
            peer = self.guests.get(address)
            if peer is None:
                continue
            status = (data.startswith(OOB + b'statusResponse') and requested_status(
                data, self.pending_status, address, asyncio.get_running_loop().time()))
            if len(data) > 2048 and not status and not voice_packet(data, from_server=True):
                continue
            # A stalled guest must not hold up the rest of the match.
            with suppress(asyncio.QueueFull):
                peer[1].put_nowait(self.server + data)

    async def join(self, guest):
        if self.host.closed or self.port > 65535:
            await guest.close(code=1008)
            return
        if len(self.guests) >= MATCH_GUESTS:
            # The invitation still works once someone leaves.
            await guest.close(code=1013)
            return
        # Ports identify connections within this room. Never recycle a departed
        # player's address, even if a late reply is still queued in the game.
        await guest.send_str(f'{socket.inet_ntoa(self.ip)}:28960')
        address = self.ip + struct.pack('!H', self.port)
        self.port += 1
        replies = asyncio.Queue(maxsize=32)
        self.guests[address] = guest, replies

        async def send():
            while True:
                await guest.send_bytes(await replies.get())

        async def receive():
            budget = GamePacketBudget()
            loop = asyncio.get_running_loop()
            async for message in guest:
                if message.type != WSMsgType.BINARY or len(message.data) < 7:
                    await guest.close(code=1003)
                    break
                data = message.data[6:]
                now = loop.time()
                if message.data[:6] != self.server or not budget.accepts(data, now):
                    continue
                if not self.authority and data.startswith(OOB) and not data.startswith(
                        (OOB + b'getinfo', OOB + b'getstatus', VOICE)):
                    continue
                if data.startswith(OOB + b'getstatus'):
                    remember_status(data, self.pending_status, address, now)
                await self.host.send_bytes(address + data)

        tasks = [asyncio.create_task(send()), asyncio.create_task(receive())]
        try:
            done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
            for task in done:
                with suppress(ConnectionError):
                    task.result()
        finally:
            del self.guests[address]
            self.pending_status.pop(address, None)
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)


def browser_match_routes(origin, address, forward_authorization=False):
    relay_ip = ipaddress.IPv4Address(address).packed
    rooms = {}

    async def availability(request):
        # A same-origin HEAD may omit Origin. This never opens a room or UDP socket.
        if request.headers.getall('Origin', []) not in ([], [origin]):
            raise web.HTTPForbidden()
        if not forward_authorization:
            raise web.HTTPNotFound()
        return web.Response(status=204, headers={'X-CoD2-Matches': '1', 'Cache-Control': 'no-store'})

    async def match(request):
        if request.headers.getall('Origin', []) != [origin]:
            raise web.HTTPForbidden()
        hosting = request.path == '/match'
        protocol = 'cod2.host.v1' if hosting else 'cod2.route.v1'
        ws = web.WebSocketResponse(protocols=[protocol], compress=False, heartbeat=20,
                                   max_msg_size=65513 if hosting else ADDRESSED_FRAME_LIMIT)
        if not ws.can_prepare(request).protocol:
            raise web.HTTPBadRequest(text='Addressed game transport required')
        await ws.prepare(request)
        # Keep invitations out of URLs, directory responses and access logs.
        if hosting:
            invitation = uuid.uuid4().hex
            room = BrowserMatch(ws, relay_ip)
            responses = None
            try:
                if forward_authorization:
                    loop = asyncio.get_running_loop()
                    room.authority, _ = await loop.create_datagram_endpoint(
                        lambda: HostAuthority(room.service_queue), remote_addr=HOST_AUTHORITY,
                        family=socket.AF_INET)
                    responses = asyncio.create_task(room.replies())
                rooms[invitation] = room
                await ws.send_str(invitation)
                await room.serve()
            finally:
                rooms.pop(invitation, None)
                if room.authority:
                    room.authority.close()
                if responses:
                    responses.cancel()
                    await asyncio.gather(responses, return_exceptions=True)
                ending = ws.close_code if ws.close_code in MATCH_ENDINGS else 1001
                await asyncio.gather(*(guest.close(code=ending) for guest, _ in room.guests.values()),
                                     return_exceptions=True)
        else:
            try:
                message = await ws.receive(timeout=5)
            except TimeoutError:
                await ws.close(code=1008)
                return ws
            room = rooms.get(message.data) if message.type == WSMsgType.TEXT else None
            if room is None:
                await ws.close(code=1008)
            else:
                await room.join(ws)
        return ws

    return [web.head('/match', availability), web.get('/match', match, allow_head=False),
            web.get('/join', match)]


async def run(args, *, stop=None):
    proxy = getattr(args, 'proxy_socket', None)
    if proxy is not None:
        if (not args.origin or urlsplit(args.origin).scheme != 'https' or
                not urlsplit(args.origin).hostname or getattr(args, 'join_site', None) or
                getattr(args, 'host_site', None) or args.host_port is not None):
            raise ValueError('A proxy socket requires an HTTPS origin and a shared game relay')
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
    joined = set()
    seeds = list(args.list_server)
    if args.server:
        seeds.append((args.server, args.port))
    directory = ServerDirectory(seeds, args.master)
    if args.forward_authorization and not local and urlsplit(args.origin).scheme != 'https':
        raise ValueError('Shared authorization forwarding requires an HTTPS client origin')
    connections = {}

    @web.middleware
    async def limit_sockets(request, handler):
        if request.path not in ('/route', '/game', '/authorize', '/host', '/match', '/join'):
            return await handler(request)
        peer = proxy_peer(request) if proxy is not None else request.remote
        if sum(connections.values()) >= 128 or connections.get(peer, 0) >= 8:
            raise web.HTTPTooManyRequests()
        connections[peer] = connections.get(peer, 0) + 1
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
            if (host, port) in directory.servers:
                reason = 'listed'
            elif any(ip == host for ip, _ in directory.servers):
                reason = 'port'
            else:
                reason = 'address'
            return web.json_response({'result': reason}, headers=headers)
        if request.query.get('details') == '1':
            rows = directory.rows(loop.time(), launcher=request.query.get('launcher') == '1')
            response = web.json_response(list(rows), headers=headers)
            # A slow directory refresh is shared by all rows, but adds no
            # latency to a game packet. Let the client subtract this wait.
            response.headers['X-CoD2-Directory-Ms'] = str(round(1000 * (loop.time() - started)))
            response.headers['Access-Control-Expose-Headers'] = 'X-CoD2-Directory-Ms'
            return response
        return web.json_response(sorted(directory.servers), headers=headers)

    async def route(request):
        if request.headers.get('Origin') != args.origin:
            raise web.HTTPForbidden()
        protocols = ['cod2.route.files.v1'] if base or public_files else []
        protocols.append('cod2.route.v1')
        if identity:
            protocols.insert(0, 'cod2x.local.route.files.v1' if base or public_files else 'cod2x.local.route.v1')
        ws = web.WebSocketResponse(protocols=protocols, compress=False, max_msg_size=ADDRESSED_FRAME_LIMIT,
                                   heartbeat=20)
        if not ws.can_prepare(request).protocol:
            raise web.HTTPBadRequest(text='Addressed game transport required')
        loop = asyncio.get_running_loop()
        await ws.prepare(request)
        # A launcher or Original client can share this relay without requesting identity.
        if identity and ws.ws_protocol.startswith('cod2x.local.'):
            await ws.send_str(identity.decode('ascii'))
        await directory.refresh()
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            udp.bind(('0.0.0.0', 0))
            udp.setblocking(False)
            contacted = set()
            joining = None
            # Reuse replies from ordinary player refreshes on this route.
            pending_info = {}
            pending_status = {}

            async def receive():
                while True:
                    data, sender = await loop.sock_recvfrom(udp, 65535)
                    # A full scoreboard and up to 40 voice frames can each
                    # exceed the ordinary datagram size. Consume a matching
                    # request even if this particular roster is small.
                    status = (data.startswith(OOB + b'statusResponse') and
                              requested_status(data, pending_status, sender, loop.time()))
                    if sender in contacted and (0 < len(data) <= 2048 or status or voice_packet(data, from_server=True)):
                        if public_files and sender == joining and data.startswith(OOB + b'connectResponse'):
                            joined.add(ws)
                        if status:
                            challenge, start = status
                            directory.record_status(sender, data, challenge, start, loop.time())
                        if sender in pending_info and data.startswith(OOB + b'infoResponse'):
                            challenge, start = pending_info.pop(sender)
                            directory.record(sender, data, challenge, start, loop.time())
                        await ws.send_bytes(socket.inet_aton(sender[0]) + struct.pack('!H', sender[1]) + data)

            async def transmit():
                nonlocal joining
                budget = GamePacketBudget()
                async for msg in ws:
                    if msg.type != WSMsgType.BINARY or not 6 < len(msg.data) <= 6 + GAME_PAYLOAD:
                        return
                    addr = socket.inet_ntoa(msg.data[:4]), struct.unpack_from('!H', msg.data, 4)[0]
                    data = msg.data[6:]
                    if addr not in directory.servers or not budget.accepts(data, loop.time()):
                        continue
                    if data.startswith(OOB + b'getinfo '):
                        challenge = data[12:].rstrip(b'\x00\r\n')
                        if re.fullmatch(br'[A-Za-z0-9_-]{1,32}', challenge):
                            pending_info[addr] = (challenge, loop.time())
                    elif data.startswith(OOB + b'getstatus'):
                        remember_status(data, pending_status, addr, loop.time())
                    if public_files and data.startswith(OOB + b'connect '):
                        joined.discard(ws)
                        joining = addr
                    contacted.add(addr)
                    await loop.sock_sendto(udp, data, addr)

            tasks = [asyncio.create_task(receive()), asyncio.create_task(transmit())]
            try:
                done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
                for task in done:
                    task.result()
            finally:
                joined.discard(ws)
                for task in tasks:
                    task.cancel()
                await asyncio.gather(*tasks, return_exceptions=True)
        return ws

    async def archive(request):
        if request.headers.get('Origin') not in (args.origin, None):
            raise web.HTTPForbidden()
        raw = request.query.get('url', '')
        if public_files:
            if request.headers.get('Origin') != args.origin or not joined or request.method == 'HEAD':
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
        destination = ('cod2master.activision.com', 20700) if authorize else (args.server, args.port)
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
                    elif not budget.accepts(msg.data, loop.time()):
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

    app = web.Application(middlewares=[limit_sockets])
    if getattr(args, 'browser_matches', None):
        if proxy is None:
            raise ValueError('Browser matches require an HTTPS proxy socket')
        app.add_routes(browser_match_routes(args.origin, args.browser_matches, args.forward_authorization))
    if lan:
        app.add_routes(lan.routes)
    if getattr(args, 'warm_directory', False):
        async def warm_directory(app):
            worker = asyncio.create_task(directory.keep_fresh())
            try:
                yield
            finally:
                worker.cancel()
                with suppress(asyncio.CancelledError):
                    await worker

        app.cleanup_ctx.append(warm_directory)
    app.router.add_get('/ping', ping)
    app.router.add_get('/servers', servers)
    app.router.add_get('/route', route)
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
    runner = web.AppRunner(app, access_log=None, handler_cancellation=bool(base or public_files))
    listener_context = proxy_listener(proxy) if proxy is not None else nullcontext()
    with listener_context as listener:
        async with archive_session(public_files, archive_socket) as http:
            await runner.setup()
            try:
                if listener is not None:
                    await web.SockSite(runner, listener).start()
                else:
                    await web.TCPSite(runner, args.bind, args.listen).start()
                if lan:
                    print(lan.links, flush=True)
                if stop is None:
                    await asyncio.Future()
                else:
                    await stop.wait()
            finally:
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
    parser.add_argument("--warm-directory", action="store_true",
                        help="Keep public game info ready for listed servers while this gateway runs")
    parser.add_argument("--browser-matches", metavar="RELAY_IPV4", type=ipaddress.IPv4Address,
                        help="Enable invitation-only browser matches on the HTTPS proxy using its IPv4 address")
    parser.add_argument("--host-port", type=int, help="UDP port for native peers joining the browser host")
    parser.add_argument("--host-bind", default="127.0.0.1", help="Game UDP listen address")
    parser.add_argument("--port", type=int, default=28960)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--listen", type=int, default=28961)
    parser.add_argument("--proxy-socket", metavar="PATH",
                        help="Listen only on a private Unix socket for an HTTPS proxy supplying X-Real-IP")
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
    parser.add_argument("--public-downloads", action="store_true",
                        help="Allow server IWD redirects for a local player joining master-listed servers")
    parser.add_argument("--local-cod2x-identity", metavar="HELPER",
                        help="Use the local player's native identity for the configured CoD2x server")
    args = parser.parse_args()
    if args.invite and not args.host_site:
        parser.error("--invite requires --host-site")
    if not (args.server or args.list_server or args.master or args.browser_matches) and args.host_port is None:
        parser.error("select --server, --list-server, --master, --browser-matches or --host-port")
    try:
        asyncio.run(run_cli(args))
    except (ValueError, OSError) as error:
        parser.error(str(error))
    except KeyboardInterrupt:
        pass
