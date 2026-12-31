"""Carry a player's own Call of Duty 2 from Steam to the site's page, without being able to read the sign-in.

Steam lets no page of another site talk to it. The page asks this relay instead,
in two ways. For the sign-in it gets a plain pipe to one of Steam's connection
servers. The page seals everything itself with a key only it and Steam have, and
this relay ends a connection that isn't sealed. For the files the page names a
part of the game and a piece, never an address. The pieces stay encrypted: only
Steam gives the page the key, and only for an account that owns the game.

Nothing is stored, and nothing about a player is counted or said.
"""
import asyncio
import json
import re
import socket
import struct
import time
from collections import Counter
from contextlib import suppress
from dataclasses import dataclass, field

from aiohttp import ClientError, ClientSession, ClientTimeout, DummyCookieJar, TCPConnector, WSMsgType, web
from yarl import URL

from relay_counts import BROKEN_OFF

DIRECTORY = 'https://api.steampowered.com'
CONNECTION_SERVERS = '/ISteamDirectory/GetCMList/v1/?cellid=0&format=json'
FILE_SERVERS = '/IContentServerDirectoryService/GetServersForSteamPipe/v1/?cell_id=0&max_servers=20'
DIRECTORY_LIMIT = 1024 * 1024
DIRECTORY_LIFETIME = 3600
DIRECTORY_RETRY = 60

# Call of Duty 2 for Windows: what every copy shares, then one part for each language. SteamGame in
# launcher/SteamDownload.swift names the same ones.
DEPOTS = frozenset((2631, 2632, 2633, 2634, 2636, 2637, 2638, 2639))
PIECE_LIMIT = 2 * 1024 * 1024
LIST_LIMIT = 8 * 1024 * 1024

# One person's place. It ends some time after the last piece, so a page that was closed doesn't hold it for long.
PLACE_LINGER = 120
PIECES_PER_PERSON = 8
# A whole copy and most of a second one, then a whole one again each day.
PERSON_BURST = 6 * 1024 ** 3
PERSON_RATE = 4 * 1024 ** 3 / 86400
SESSION_LIFETIME = 900
SESSION_UP = 256 * 1024
SESSION_DOWN = 16 * 1024 * 1024
SERVERS_TO_TRY = 8
GREETING_TIME = 5
PIECE_TIME = 60
PASSED = 65536

# Ends of a session, as the page reads them.
FULL, ONE_EACH, NO_SERVER, NOT_SEALED, TOO_LONG, ENDED = 4001, 4002, 4003, 4004, 4005, 4000

MAGIC = b'VT01'
ENCRYPT_REQUEST, ENCRYPT_RESPONSE, ENCRYPT_RESULT = 1303, 1304, 1305


class NotSealed(ValueError):
    pass


class SealedOnly:
    """One direction of a connection. Lets the start of Steam's encryption pass, and after it only sealed messages.

    A page with a fault, or one somebody else made, could otherwise send a sign-in in clear through here.
    """

    def __init__(self, handshake, longest):
        self.handshake = list(handshake)
        self.longest = longest
        self.held = b''
        self.left = 0

    def feed(self, data):
        """The bytes that may pass on now."""
        passed = []
        while data:
            if self.left:
                part, data = data[:self.left], data[self.left:]
                self.left -= len(part)
                passed.append(part)
                continue
            # The head of a message, and the whole of one that belongs to the start, waits until it is complete.
            self.held, data = self.held + data, b''
            if len(self.held) < 8:
                break
            length, magic = struct.unpack_from('<I4s', self.held)
            if magic != MAGIC or length > self.longest:
                raise NotSealed
            if self.handshake:
                if length > 1024:
                    raise NotSealed
                if len(self.held) < 8 + length:
                    break
                if not self.handshake.pop(0)(self.held[8:8 + length]):
                    raise NotSealed
                passed.append(self.held[:8 + length])
                data = self.held[8 + length:]
            else:
                if length < 32 or length % 16:
                    raise NotSealed
                passed.append(self.held[:8])
                self.left, data = length, self.held[8:]
            self.held = b''
        return b''.join(passed)


def encrypt_request(message):
    return len(message) >= 44 and struct.unpack_from('<I16xII', message) == (ENCRYPT_REQUEST, 1, 1)


def encrypt_response(message):
    # The wrapped key, its checksum and an empty number. There is no room for anything else.
    return len(message) == 164 and struct.unpack_from('<I16xII', message) == (ENCRYPT_RESPONSE, 1, 128) and message[-4:] == bytes(4)


def encrypt_result(message):
    return len(message) >= 24 and struct.unpack_from('<I16xI', message) == (ENCRYPT_RESULT, 1)


def connection_servers(answer, public):
    """The addresses in Steam's list that are what they should be: public ones, at Steam's ports."""
    found = []
    for entry in answer['response']['serverlist'][:100]:
        match = re.fullmatch(r'([0-9.]{7,15}):(270[0-9]{2})', entry) if isinstance(entry, str) else None
        with suppress(ValueError):
            if match and public(match[1]):
                found.append((match[1], int(match[2])))
    return list(dict.fromkeys(found))


def file_servers(answer):
    found = []
    for entry in answer['response']['servers'][:100]:
        host = entry.get('host') if isinstance(entry, dict) else None
        # Steam's own. Those of its partners have other rules, and some only serve one network.
        if (isinstance(host, str) and re.fullmatch(r'[a-z0-9-]{1,63}\.steamcontent\.com', host) and
                entry.get('type') in ('SteamCache', 'CDN') and entry.get('https_support') in ('mandatory', 'optional')):
            found.append(URL.build(scheme='https', host=host))
    return list(dict.fromkeys(found))


class Listing:
    """One of Steam's public lists, asked for once an hour for everybody. The last good one stays."""

    def __init__(self, get, address, read):
        self.get, self.address, self.read = get, address, read
        self.found = []
        self.asking = None
        self.next_question = None

    async def __call__(self):
        now = time.monotonic()
        if self.asking is None and (self.next_question is None or now >= self.next_question):
            self.asking = asyncio.create_task(self.ask())
            self.asking.add_done_callback(self.answered)
        if self.asking:
            # Somebody who leaves must not end the question of the others.
            await asyncio.shield(asyncio.wait([self.asking]))
        return list(self.found)

    async def ask(self):
        async with asyncio.timeout(20):
            async with await self.get(self.address) as reply:
                if reply.status != 200:
                    raise ValueError('Expected a list')
                text = b''
                async for part in reply.content.iter_chunked(PASSED):
                    text += part
                    if len(text) > DIRECTORY_LIMIT:
                        raise ValueError('The list is too long')
        found = self.read(json.loads(text))
        if not found:
            raise ValueError('The list is empty')
        return found

    def answered(self, task):
        self.asking = None
        good = not task.cancelled() and not task.exception()
        if good:
            self.found = task.result()
        self.next_question = time.monotonic() + (DIRECTORY_LIFETIME if good else DIRECTORY_RETRY)


@dataclass
class Place:
    session: bool = False
    pieces: int = 0
    used: float = field(default_factory=time.monotonic)

    def over(self, now):
        return not self.session and not self.pieces and now - self.used > PLACE_LINGER


class Pace:
    """Files take turns below a fixed rate, so that games beside them keep the line and the processor."""

    def __init__(self, rate):
        self.rate = rate
        self.free_at = 0

    async def take(self, amount):
        now = time.monotonic()
        self.free_at = max(self.free_at, now) + amount / self.rate
        if self.free_at - now > 0.05:
            await asyncio.sleep(self.free_at - now)


class SteamRelay:
    def __init__(self, origin, person, places, *, rate, busy, counts, public, allowance, socket_factory=None, stand_in=None):
        self.origin, self.person, self.busy, self.counts = origin, person, busy, counts
        self.most = places
        self.allowance = allowance
        self.pace = Pace(rate)
        self.socket_factory = socket_factory
        # A stand-in for Steam on this machine, for tests: the address of its lists, which then name loopback only.
        self.stand_in = URL(stand_in) if stand_in else None
        self.http = None
        self.places = {}
        self.allowances = {}
        self.refused = {}
        self.troubled = Counter()
        base = str(self.stand_in).rstrip('/') if self.stand_in else DIRECTORY
        self.connections = Listing(self.get, URL(base + CONNECTION_SERVERS), self.local_connections if stand_in else lambda answer: connection_servers(answer, public))
        self.files = Listing(self.get, URL(base + FILE_SERVERS), self.local_files if stand_in else file_servers)
        self.routes = [web.get('/steam/ready', self.ready, allow_head=False),
                       web.get('/steam/session', self.session, allow_head=False),
                       web.get(r'/steam/list/{depot:[0-9]{4}}/{list:[0-9]{1,20}}/{code:[0-9]{1,20}}', self.list, allow_head=False),
                       web.get(r'/steam/piece/{depot:[0-9]{4}}/{piece:[0-9a-f]{40}}', self.piece, allow_head=False)]

    @staticmethod
    def local_connections(answer):
        return [('127.0.0.1', int(entry.removeprefix('127.0.0.1:'))) for entry in answer['response']['serverlist']]

    @staticmethod
    def local_files(answer):
        return [URL.build(scheme='http', host='127.0.0.1', port=int(entry['host'].removeprefix('127.0.0.1:')))
                for entry in answer['response']['servers']]

    async def client(self, app):
        connector = TCPConnector(limit=64, family=socket.AF_INET, socket_factory=None if self.stand_in else self.socket_factory)
        self.http = ClientSession(connector=connector, cookie_jar=DummyCookieJar(), auto_decompress=False,
                                  timeout=ClientTimeout(total=None, sock_connect=10, sock_read=30),
                                  headers={'Accept-Encoding': 'identity', 'User-Agent': 'CoD2 Unbound'})
        try:
            yield
        finally:
            tasks = [listing.asking for listing in (self.connections, self.files) if listing.asking]
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks, return_exceptions=True)
            await self.http.close()

    async def get(self, url):
        return await self.http.get(url, allow_redirects=False)

    def check(self, request):
        """Only the site's own pages. A request to the page's own address carries no Origin."""
        origins = request.headers.getall('Origin', [])
        own = request.headers.getall('Sec-Fetch-Site', []) == ['same-origin']
        if origins != [self.origin] and (origins or not own):
            raise web.HTTPForbidden()
        return {'Access-Control-Allow-Origin': self.origin, 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff'}

    def forget(self, now):
        """Called every minute. Nothing of a person stays longer than its use."""
        for person in [person for person, place in self.places.items() if place.over(now)]:
            del self.places[person]
        for person, allowance in list(self.allowances.items()):
            allowance.take(0, now)
            if allowance.left >= allowance.burst:
                del self.allowances[person]
        self.refused = {server: until for server, until in self.refused.items() if until > now}

    def full(self, person):
        now = time.monotonic()
        for other in [other for other, place in self.places.items() if place.over(now)]:
            del self.places[other]
        return person not in self.places and (len(self.places) >= self.most or self.busy())

    async def ready(self, request):
        """Whether a download could start now. The page asks before it shows a code to scan."""
        headers = self.check(request)
        return web.json_response({'free': not self.full(self.person(request))}, headers=headers)

    async def connect(self):
        """The first server of Steam's list that greets. Some take a connection and end it without a word."""
        now = time.monotonic()
        servers = await self.connections()
        servers.sort(key=lambda server: self.refused.get(server, 0) > now)
        for server in servers[:SERVERS_TO_TRY]:
            writer = None
            try:
                async with asyncio.timeout(GREETING_TIME):
                    reader, writer = await asyncio.open_connection(*server)
                    greeting = await reader.readexactly(8)
                    length, magic = struct.unpack('<I4s', greeting)
                    if magic == MAGIC and 44 <= length <= 1024:
                        self.refused.pop(server, None)
                        return reader, writer, greeting
            except (OSError, TimeoutError, asyncio.IncompleteReadError):
                pass
            except BaseException:
                if writer:
                    writer.transport.abort()
                raise
            if writer:
                writer.transport.abort()
            self.refused[server] = now + 600
        return None

    async def session(self, request):
        """A pipe between the page and one of Steam's connection servers. Both ends seal what goes through it."""
        self.check(request)
        if request.headers.getall('Origin', []) != [self.origin]:
            raise web.HTTPForbidden()
        person = self.person(request)
        ws = web.WebSocketResponse(max_msg_size=SESSION_UP, compress=False, heartbeat=30)
        await ws.prepare(request)
        place = self.places.get(person)
        if place and place.session:
            return await self.end(ws, ONE_EACH, 'one_each')
        if self.full(person):
            return await self.end(ws, FULL, 'full')
        place = self.places.setdefault(person, Place())
        place.session = True
        writer = None
        try:
            found = await self.connect()
            if not found:
                return await self.end(ws, NO_SERVER, 'no_server')
            reader, writer, greeting = found
            async with asyncio.timeout(SESSION_LIFETIME):
                code, name = await self.carry(ws, reader, writer, greeting)
            return await self.end(ws, code, name)
        except TimeoutError:
            return await self.end(ws, TOO_LONG, 'too_long')
        finally:
            place.session = False
            place.used = time.monotonic()
            if writer:
                writer.transport.abort()

    async def end(self, ws, code, name):
        self.counts.add('steam_sessions', name)
        await ws.close(code=code)
        return ws

    async def carry(self, ws, reader, writer, greeting):
        async def down():
            check, total, data = SealedOnly((encrypt_request, encrypt_result), SESSION_DOWN), 0, greeting
            while data:
                total += len(data)
                if total > SESSION_DOWN:
                    return TOO_LONG, 'too_long'
                passed = check.feed(data)
                if passed:
                    async with asyncio.timeout(PIECE_TIME):
                        await ws.send_bytes(passed)
                data = await reader.read(PASSED)
            return ENDED, 'ended'

        async def up():
            check, total = SealedOnly((encrypt_response,), SESSION_UP), 0
            async for message in ws:
                if message.type != WSMsgType.BINARY:
                    return NOT_SEALED, 'not_sealed'
                total += len(message.data)
                if total > SESSION_UP:
                    return TOO_LONG, 'too_long'
                writer.write(check.feed(message.data))
                await writer.drain()
            return ENDED, 'ended'

        ways = [asyncio.create_task(down()), asyncio.create_task(up())]
        try:
            done, _ = await asyncio.wait(ways, return_when=asyncio.FIRST_COMPLETED)
            return done.pop().result()
        except NotSealed:
            return NOT_SEALED, 'not_sealed'
        except (OSError, ConnectionError):
            return ENDED, 'ended'
        finally:
            for way in ways:
                way.cancel()
            await asyncio.gather(*ways, return_exceptions=True)

    async def list(self, request):
        depot, name, code = (request.match_info[key] for key in ('depot', 'list', 'code'))
        return await self.pass_on(request, depot, f'manifest/{name}/5/{code}', LIST_LIMIT)

    async def piece(self, request):
        return await self.pass_on(request, request.match_info['depot'], 'chunk/' + request.match_info['piece'], PIECE_LIMIT)

    async def pass_on(self, request, depot, what, most):
        headers = self.check(request)
        if int(depot) not in DEPOTS:
            raise web.HTTPNotFound(headers=headers)
        person = self.person(request)
        place = self.places.get(person)
        # Without a session of the last minutes there is no download that this could belong to.
        if place is None or place.over(time.monotonic()):
            raise web.HTTPForbidden(headers=headers)
        if place.pieces >= PIECES_PER_PERSON:
            raise web.HTTPTooManyRequests(headers=headers)
        place.pieces += 1
        try:
            return await self.fetch(request, person, f'/depot/{depot}/{what}', most, headers)
        finally:
            place.pieces -= 1
            place.used = time.monotonic()

    async def fetch(self, request, person, target, most, headers):
        servers = await self.files()
        # Steam lists the nearest first. One that failed lately goes behind the others.
        servers.sort(key=lambda server: self.troubled[server])
        response = None
        for server in servers[:3]:
            try:
                async with await self.get(server.join(URL(target))) as upstream:
                    length = upstream.content_length
                    # Steam's answer to a wrong name or a stale code is the same at every server.
                    if upstream.status in (401, 403, 404):
                        return web.Response(status=404, headers=headers)
                    if (upstream.status != 200 or length is None or
                            upstream.headers.get('Content-Encoding', 'identity').lower() != 'identity'):
                        self.trouble(server)
                        continue
                    if not 0 < length <= most:
                        return web.Response(status=502, headers=headers)
                    allowance = self.allowances.setdefault(person, self.allowance(PERSON_RATE, PERSON_BURST))
                    if not allowance.take(length, time.monotonic()):
                        return web.Response(status=429, headers=headers)
                    response = web.StreamResponse(headers={**headers, 'Content-Type': 'application/octet-stream',
                                                           'Content-Length': str(length)})
                    await self.pace.take(length)
                    await response.prepare(request)
                    async for part in upstream.content.iter_chunked(PASSED):
                        async with asyncio.timeout(PIECE_TIME):
                            await response.write(part)
                    await response.write_eof()
                    return response
            except (ClientError, OSError, TimeoutError):
                self.trouble(server)
                if response is not None:
                    # Never finish a cut piece as a good one. The page asks again.
                    request[BROKEN_OFF] = True
                    if request.transport is not None:
                        request.transport.abort()
                    return response
        return web.Response(status=502, headers=headers)

    def trouble(self, server):
        self.troubled[server] += 1
        if self.troubled[server] > 20:
            self.troubled.clear()
