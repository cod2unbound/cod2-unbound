"""Maps and mods of a match that a browser hosts, passed from the host's page to a player who joins it.

The match gets an address of its own on this site, which only its players
learn. When one of them asks for a file, the relay asks the host's page for it,
piece by piece, and hands every piece on. Nothing is written or kept.

The host's line at home carries the match too. A piece that takes longer than
on an empty line had to queue there, and so did the game's own packets. Then
the relay asks more slowly.
"""
import asyncio
import re
import secrets
from collections import Counter, deque

from aiohttp import WSMsgType, web

from relay_counts import BROKEN_OFF

FOLDER = '/match/files/'
PROTOCOL = 'cod2.send.v1'
# A name that is the same in an address, in a game's request and on the host's list.
NAME = re.compile(r'[A-Za-z0-9_-]{1,32}/(?!\.)[A-Za-z0-9_.!()+,=@~-]{1,59}\.iwd', re.I)
NAMES = 64
FILE_LIMIT = 512 * 1024 ** 2
# The game's own archives. Every player has them, and they are not anybody's to hand on.
GAME_ARCHIVE = re.compile(r'(iw_[0-9]+|localized_.*)\.iwd', re.I)
GAME_SIZES = frozenset((
    162248089, 145087064, 164849656, 166691505, 167614395, 167121878, 49366825, 2438462, 167893004, 168002498,
    167770114, 167727066, 167659421, 170373438, 95725502, 26569995,
    168398774, 168530302, 168661767, 168644916, 168613245, 168478961, 168106160, 139489678, 153153908, 124935,
    55786984, 706))
AT_ONCE = 16
PER_MATCH = 8
PER_PERSON = 2
# Bytes a second: together, for one match, and what one download begins with and never goes below.
ALL_RATE = 6 * 1024 ** 2
MATCH_RATE = 1024 ** 2
FIRST_RATE = 32 * 1024
LEAST_RATE = 16 * 1024
# While the relay has this much to do, in percent of its processor, files get a quarter of that.
BUSY = 50
PIECE = 8192
# Pieces asked for and not here yet, in seconds of the present rate.
AHEAD = .25
# How much longer than on an empty line a piece may take, and how often that line is looked at afresh.
QUEUE = .02
AFRESH = 20
OPENING = 8
PIECE_TIME = 30
HEADERS = {
    'Content-Type': 'application/octet-stream', 'Content-Disposition': 'attachment', 'X-Content-Type-Options': 'nosniff',
    'Content-Security-Policy': "default-src 'none'; sandbox", 'Cross-Origin-Resource-Policy': 'same-origin',
    'Referrer-Policy': 'no-referrer', 'Cache-Control': 'no-store'}


class HostFailed(Exception):
    """The host's page is gone, or it sent something else than it was asked for."""


class Pace:
    """Takes turns so that together they stay below a rate."""

    def __init__(self, rate):
        self.rate = rate
        self.next = 0

    async def take(self, size, rate=None):
        now = asyncio.get_running_loop().time()
        start = max(now, self.next)
        self.next = start + size / (rate or self.rate)
        if start > now:
            await asyncio.sleep(start - now)


class Line:
    """The line of one host, and how fast it can send files without holding up its own match."""

    def __init__(self):
        self.rate = FIRST_RATE
        self.pace = Pace(FIRST_RATE)
        # Pieces that were asked for and are not here yet, and whose turn it is to ask.
        self.flying = 0
        self.turn = asyncio.Lock()
        self.landed = asyncio.Event()
        self.changed = 0
        # Where the line was full the last time. Near that it goes on carefully.
        self.full = MATCH_RATE
        self.afresh(0)

    def afresh(self, now):
        self.looked = now
        self.empty = None
        self.late = deque(maxlen=4)

    async def fewer_than(self, most):
        while self.flying >= most:
            self.landed.clear()
            await self.landed.wait()

    async def ready(self, size):
        """Wait until the host can be asked for one more piece."""
        loop = asyncio.get_running_loop()
        async with self.turn:
            if loop.time() - self.looked >= AFRESH:
                # What the files themselves keep waiting there would pass for the ordinary delay in time.
                await self.fewer_than(1)
                await asyncio.sleep(.1)
                self.afresh(loop.time())
            await self.fewer_than(max(2, self.rate * AHEAD / PIECE))
            await self.pace.take(size, self.rate)
            self.flying += 1

    def arrived(self, took, now):
        """A piece is here, so many seconds after it was asked for."""
        self.gone(1)
        self.empty = took if self.empty is None else min(self.empty, took)
        self.late.append(took - self.empty)
        # A page can be slow for a moment for reasons of its own. A line that is full delays every piece.
        if len(self.late) == self.late.maxlen and min(self.late) > QUEUE:
            self.full = self.rate
            self.rate = max(LEAST_RATE, self.rate * (.7 if min(self.late) < 5 * QUEUE else .4))
            self.late.clear()
            self.changed = now
            # What is on the way already belongs to the rate before.
            self.pace.next = max(self.pace.next, now + min(took, 1))
        elif now - self.changed >= .05 and self.late[-1] <= QUEUE:
            self.rate = min(MATCH_RATE, self.rate * (1.05 if self.rate < .8 * self.full else 1.003))
            self.changed = now

    def gone(self, pieces):
        self.flying -= pieces
        self.landed.set()


class Upload:
    """One file on its way from the page of a host."""

    def __init__(self, match, size):
        self.match = match
        self.size = size
        self.claimed = False
        self.over = asyncio.Event()
        # What was asked for and when, and what is here. None stands for an end before the end of the file.
        self.asked = deque()
        self.here = asyncio.Queue()
        self.room = asyncio.Event()

    async def ask(self, ws, everybody):
        """Ask for the whole file, no faster than the host's line, the match, the relay and the player can take it."""
        line, left, loop = self.match.line, self.size, asyncio.get_running_loop()
        while left:
            size = min(PIECE, left)
            while len(self.asked) + self.here.qsize() >= max(2, line.rate * AHEAD / PIECE):
                self.room.clear()
                await self.room.wait()
            await line.ready(size)
            self.asked.append((None, size))
            await everybody(size)
            self.asked[-1] = loop.time(), size
            left -= size
            await ws.send_str(str(size))

    async def read(self, ws, everybody):
        """Serve the connection of the host's page."""
        loop, left = asyncio.get_running_loop(), self.size
        asking = asyncio.create_task(self.ask(ws, everybody))
        try:
            while left:
                message = await ws.receive()
                if (message.type != WSMsgType.BINARY or not self.asked or self.asked[0][0] is None or
                        len(message.data) != self.asked[0][1]):
                    break
                self.match.line.arrived(loop.time() - self.asked.popleft()[0], loop.time())
                self.here.put_nowait(message.data)
                left -= len(message.data)
        finally:
            asking.cancel()
            self.match.line.gone(len(self.asked))
            self.here.put_nowait(None)
            await asyncio.gather(asking, return_exceptions=True)

    async def pieces(self):
        left, patience = self.size, OPENING
        while left:
            async with asyncio.timeout(patience):
                piece = await self.here.get()
            if piece is None:
                raise HostFailed
            self.room.set()
            left, patience = left - len(piece), PIECE_TIME
            yield piece


class MatchFiles:
    def __init__(self, origin, person, percent, may_fetch):
        self.origin = origin
        self.person = person
        # How much the relay has to do, and whether somebody's allowance for files holds so much more.
        self.percent = percent
        self.may_fetch = may_fetch
        self.matches = {}
        self.uploads = {}
        self.running = Counter()
        self.pace = Pace(ALL_RATE)
        self.routes = [web.get(FOLDER + '{word}/{name:.+}', self.download, allow_head=False),
                       web.get('/match/send', self.receive, allow_head=False)]

    def open(self, match):
        """Returns the address of a match that begins. It is worth nothing before its page has named files."""
        match.word = secrets.token_urlsafe(16)
        match.files = {}
        match.line = Line()
        self.matches[match.word] = match
        return self.origin + FOLDER + match.word

    def close(self, match):
        self.matches.pop(match.word, None)
        match.files = {}
        for upload in self.uploads.values():
            if upload.match is match:
                upload.here.put_nowait(None)

    def offered(self, match, named):
        """The host's page names its files. Returns the names that players get from here."""
        files = {}
        for name, size in list(named.items())[:NAMES] if isinstance(named, dict) else ():
            if (NAME.fullmatch(name) and type(size) is int and 4 < size <= FILE_LIMIT and size not in GAME_SIZES and
                    not GAME_ARCHIVE.fullmatch(name.split('/')[1])):
                files[name] = size
        match.files = files
        return list(files)

    def find(self, path):
        """The match and the file's name behind an address of this site, or None."""
        word, _, name = path.removeprefix(FOLDER).partition('/')
        match = self.matches.get(word) if path.startswith(FOLDER) else None
        return (match, name) if match and name in match.files else None

    async def download(self, request):
        """For a game outside a browser. It has to be playing on this match, or on its way there."""
        # A browser says what it is. Nobody can open such an address in one, and no page can read it.
        if 'Origin' in request.headers or any(name.startswith('Sec-Fetch-') for name in request.headers):
            raise web.HTTPForbidden(headers=HEADERS)
        found = self.find(request.path)
        if found is None:
            raise web.HTTPNotFound(headers=HEADERS)
        if not found[0].has_player(str(self.person(request)), asyncio.get_running_loop().time()):
            raise web.HTTPForbidden(headers=HEADERS)
        match, name = found
        if not self.may_fetch(request, match.files[name]):
            raise web.HTTPTooManyRequests(headers=HEADERS)
        return await self.pass_on(request, match, name)

    async def pass_on(self, request, match, name, headers=None):
        """Any failure before the first byte lets the game take the file from the match itself."""
        headers = {**(headers or {}), **HEADERS}
        person = self.person(request)
        if (len(self.uploads) >= AT_ONCE or self.running[match] >= PER_MATCH or self.running[person] >= PER_PERSON):
            raise web.HTTPTooManyRequests(headers=headers)
        ticket, upload = secrets.token_urlsafe(16), Upload(match, match.files[name])
        self.uploads[ticket] = upload
        self.running.update((match, person))
        response = None
        try:
            await match.host.send_json({'send': ticket, 'file': name})
            async for piece in upload.pieces():
                if response is None:
                    if piece[:4] != b'PK\x03\x04':
                        raise HostFailed
                    response = web.StreamResponse(headers={**headers, 'Content-Length': str(upload.size)})
                    await response.prepare(request)
                async with asyncio.timeout(PIECE_TIME):
                    await response.write(piece)
            await response.write_eof()
            return response
        except (HostFailed, TimeoutError, ConnectionError):
            if response is None:
                return web.Response(status=502, headers=headers)
            # Never finish a part as a whole file.
            request[BROKEN_OFF] = True
            if request.transport is not None:
                request.transport.abort()
            return response
        finally:
            upload.over.set()
            del self.uploads[ticket]
            self.running -= Counter((match, person))

    async def everybody(self, size):
        """All files of all matches together leave the relay time for the game's packets."""
        await self.pace.take(size, ALL_RATE / 4 if self.percent() >= BUSY else ALL_RATE)

    async def receive(self, request):
        """The host's page brings the file it was asked for."""
        if request.headers.getall('Origin', []) != [self.origin]:
            raise web.HTTPForbidden()
        upload = self.uploads.get(request.query.get('ticket'))
        ws = web.WebSocketResponse(protocols=[PROTOCOL], compress=False, heartbeat=20, max_msg_size=PIECE + 1)
        if upload is None or upload.claimed or not ws.can_prepare(request).protocol:
            raise web.HTTPNotFound()
        upload.claimed = True
        await ws.prepare(request)
        reading = asyncio.create_task(upload.read(ws, self.everybody))
        over = asyncio.create_task(upload.over.wait())
        try:
            await asyncio.wait((reading, over), return_when=asyncio.FIRST_COMPLETED)
        finally:
            reading.cancel()
            over.cancel()
            await asyncio.gather(reading, over, return_exceptions=True)
        await ws.close()
        return ws
