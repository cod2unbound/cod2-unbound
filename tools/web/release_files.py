"""Pass on zPAM's server release and CoD2x's client release to the site's own pages.

GitHub doesn't let a page of another site read its downloads. The page asks its
own site instead, with a fixed name and never with an address. Nothing is
stored. The page checks the size and the SHA-256 again before it keeps a file.
"""
import asyncio
import hashlib
import json
import os
import re
import socket
from contextlib import asynccontextmanager
from dataclasses import dataclass

from aiohttp import ClientError, ClientSession, ClientTimeout, DummyCookieJar, TCPConnector, web
from yarl import URL

from relay_counts import BROKEN_OFF

ZPAM_LISTING = 'https://api.github.com/repos/eyza-cod2/zpam3/releases?per_page=30'
ZPAM_DOWNLOADS = 'https://github.com/eyza-cod2/zpam3/releases/download/'
# Where GitHub keeps the files of a release.
FILE_HOSTS = ('objects.githubusercontent.com', 'release-assets.githubusercontent.com')
LISTING_LIMIT = 4 * 1024 * 1024
LISTING_LIFETIME = 3600
LISTING_RETRY = 300
FILE_LIMIT = 1024 ** 3
AT_ONCE = 4
# The slowest whole download, and the longest a player may leave one piece unread.
DOWNLOAD_TIME = 3600
PIECE_TIME = 60
PIECE = 65536
BUSY = 'Four downloads are running on this site already. Try again in a few minutes.'
ONE_EACH = 'You are already downloading a file from this site. Wait until it is finished, then try again.'


@dataclass(frozen=True)
class Release:
    name: str
    version: str
    url: str
    size: int
    sha256: str


# The release whose menus and icons the launchers use, as pinned in CoD2xFiles of launcher/Core.swift.
COD2X = Release('CoD2x_1.4.6.8_windows.zip', '1.4.6.8',
                'https://github.com/callofduty2x/CoD2x/releases/download/v1.4.6.8/CoD2x_1.4.6.8_windows.zip',
                2577745, 'c33f52037e67eaa948746a93967d27d8c70ab58623abab48d07803600a6a8555')

if os.environ.get('COD2_CODX_147') == '1':
    COD2X = Release('CoD2x_1.4.7.1-test.3_windows.zip', '1.4.7.1-test.3',
                    'https://github.com/callofduty2x/CoD2x/releases/download/v1.4.7.1-test.3/CoD2x_1.4.7.1-test.3_windows.zip',
                    6732605, '25669c06b3eba20a8abdff6aa0967fc3aafdd656d0b730e2460b3baad1e600a6')


def no_constant(name):
    raise ValueError(f'{name} is no JSON')


def newest_zpam(line, listing):
    """The newest finished release of zPAM 3 or 4, by the rule of newestZpam in core/zpam-release.ts."""
    try:
        releases = json.loads(listing.decode('utf-8', 'replace'), parse_constant=no_constant)
    except (ValueError, RecursionError):
        return None
    for release in releases if isinstance(releases, list) else ():
        if not isinstance(release, dict) or release.get('draft') is True or release.get('prerelease') is True:
            continue
        assets = release.get('assets')
        for asset in assets if isinstance(assets, list) else ():
            if not isinstance(asset, dict):
                continue
            name, url, digest, size = (asset.get(key) for key in ('name', 'browser_download_url', 'digest', 'size'))
            if not all(isinstance(value, str) for value in (name, url, digest)):
                continue
            title = re.fullmatch('zpam([34])([0-9][0-9])[.]zip', name)
            if (not title or title[1] != str(line) or type(size) not in (int, float) or size != size // 1 or
                    not 1 <= size <= FILE_LIMIT or not re.fullmatch('sha256:[0-9a-f]{64}', digest, re.I | re.A) or
                    not plain_download(url)):
                continue
            return Release(name, f'{title[1]}.{title[2]}', url, int(size), digest[7:].lower())
    return None


def plain_download(url):
    rest = url.removeprefix(ZPAM_DOWNLOADS)
    return (rest != url and re.fullmatch(r'[!-~]+', rest) is not None and not re.search(r'[\\?#]|%2e|%2f|%5c|%25', rest, re.I) and
            not any(part in ('.', '..') for part in rest.split('/')))


def file_host(location, previous):
    """The next address of a download. GitHub sends to its own file hosts and nowhere else."""
    if not location or len(location) > 4096:
        raise ValueError('Expected a redirect')
    # A signed address must not be written another way.
    url = previous.join(URL(location, encoded=True))
    if (url.scheme != 'https' or url.port != 443 or url.user is not None or url.password is not None or
            url.fragment or url.host not in FILE_HOSTS):
        raise ValueError('Expected a file host of GitHub')
    return url


class ReleaseFiles:
    def __init__(self, origin, person, socket_factory=None):
        self.origin = origin
        self.person = person
        self.socket_factory = socket_factory
        self.http = None
        self.offered = {}
        self.next_question = None
        self.asking = None
        self.people = set()
        self.routes = [web.get('/release/zpam{line:[34]}', self.offer, allow_head=False),
                       web.get('/release/zpam{line:[34]}/{version:[0-9][.][0-9]{2}}', self.zpam, allow_head=False),
                       web.get('/release/cod2x-files', self.cod2x, allow_head=False)]

    async def session(self, app):
        connector = TCPConnector(limit=AT_ONCE + 1, family=socket.AF_INET, socket_factory=self.socket_factory)
        self.http = ClientSession(connector=connector, cookie_jar=DummyCookieJar(), auto_decompress=False,
                                  timeout=ClientTimeout(total=None, sock_connect=10, sock_read=30),
                                  headers={'Accept-Encoding': 'identity', 'User-Agent': 'CoD2 Unbound'})
        try:
            yield
        finally:
            if self.asking:
                self.asking.cancel()
                await asyncio.gather(self.asking, return_exceptions=True)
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

    async def look_up(self):
        """Ask for the list once an hour for everybody, or five minutes after a failure. The last good answer stays."""
        if self.asking is None and (self.next_question is None or self.now() >= self.next_question):
            self.asking = asyncio.create_task(self.read_listing())
            self.asking.add_done_callback(self.answered)
        if self.asking:
            # Somebody who leaves must not end the question of the others.
            await asyncio.shield(asyncio.wait([self.asking]))

    def answered(self, task):
        self.asking = None
        good = not task.cancelled() and not task.exception()
        if good:
            self.offered = task.result()
        self.next_question = self.now() + (LISTING_LIFETIME if good else LISTING_RETRY)

    @staticmethod
    def now():
        return asyncio.get_running_loop().time()

    async def read_listing(self):
        async with asyncio.timeout(20):
            async with await self.get(URL(ZPAM_LISTING)) as reply:
                if reply.status != 200 or reply.headers.get('Content-Encoding', 'identity').lower() != 'identity':
                    raise ValueError('Expected the list of releases')
                listing = b''
                async for piece in reply.content.iter_chunked(PIECE):
                    listing += piece
                    if len(listing) > LISTING_LIMIT:
                        raise ValueError('The list of releases is too long')
        found = {line: newest_zpam(line, listing) for line in ('3', '4')}
        if not any(found.values()):
            raise ValueError('The list names no release')
        return found

    async def offer(self, request):
        headers = self.check(request)
        await self.look_up()
        release = self.offered.get(request.match_info['line'])
        if release is None:
            return web.Response(status=502, headers=headers)
        return web.json_response({'name': release.name, 'version': release.version, 'url': release.url,
                                  'size': release.size, 'sha256': release.sha256}, headers=headers)

    async def zpam(self, request):
        headers = self.check(request)
        await self.look_up()
        release = self.offered.get(request.match_info['line'])
        if release is None:
            return web.Response(status=502, headers=headers)
        if release.version != request.match_info['version']:
            return web.Response(status=410, headers=headers)
        return await self.pass_on(request, release, headers)

    async def cod2x(self, request):
        return await self.pass_on(request, COD2X, self.check(request))

    @asynccontextmanager
    async def place(self, request, headers):
        person = self.person(request)
        if person in self.people:
            raise web.HTTPTooManyRequests(text=ONE_EACH, headers=headers)
        if len(self.people) >= AT_ONCE:
            raise web.HTTPServiceUnavailable(text=BUSY, headers=headers)
        self.people.add(person)
        try:
            yield
        finally:
            self.people.discard(person)

    async def open(self, release):
        url = URL(release.url)
        for _ in range(5):
            reply = await self.get(url)
            if reply.status not in (301, 302, 303, 307, 308):
                return reply
            reply.close()
            url = file_host(reply.headers.get('Location'), url)
        raise ValueError('Too many redirects')

    async def pass_on(self, request, release, headers):
        async with self.place(request, headers):
            response = None
            try:
                async with asyncio.timeout(DOWNLOAD_TIME):
                    async with await self.open(release) as upstream:
                        if (upstream.status != 200 or upstream.content_length not in (None, release.size) or
                                upstream.headers.get('Content-Encoding', 'identity').lower() != 'identity'):
                            return web.Response(status=502, headers=headers)
                        response = web.StreamResponse(headers={**headers, 'Content-Type': 'application/octet-stream',
                                                               'Content-Length': str(release.size)})
                        await response.prepare(request)
                        return await self.stream(upstream, response, release)
            except (ClientError, OSError, ValueError):
                if response is None:
                    return web.Response(status=502, headers=headers)
                # Never finish a damaged file as a good one.
                request[BROKEN_OFF] = True
                if request.transport is not None:
                    request.transport.abort()
                return response

    async def stream(self, upstream, response, release):
        checksum, received, held = hashlib.sha256(), 0, b''
        async for piece in upstream.content.iter_chunked(PIECE):
            received += len(piece)
            if received > release.size:
                raise ValueError('The file is longer than its release says')
            checksum.update(piece)
            if held:
                async with asyncio.timeout(PIECE_TIME):
                    await response.write(held)
            held = piece
        # The last piece waits for the checksum, so a wrong file never arrives whole.
        if received != release.size or checksum.hexdigest() != release.sha256:
            raise ValueError('The file is not the one its release names')
        async with asyncio.timeout(PIECE_TIME):
            await response.write(held)
        await response.write_eof()
        return response
