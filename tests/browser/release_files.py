"""Check the site's own way to zPAM's and CoD2x's releases against a stand-in for GitHub on loopback."""
import asyncio
import base64
import hashlib
import json
import os
import re
import socket
import sys
import unittest
from contextlib import suppress
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from aiohttp import ClientError, ClientSession, web
from aiohttp.test_utils import TestServer
from yarl import URL

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/web'))
import game_relay as relay
import release_files

ORIGIN = 'https://play.example'
PAGE = {'Origin': ORIGIN}
STORE = 'https://release-assets.githubusercontent.com/file?sig=a%2Fb'


class Rules(unittest.TestCase):
    def offered(self, line, listing):
        release = release_files.newest_zpam(line, listing)
        return release and {'version': release.version, 'asset': release.name, 'url': release.url,
                            'bytes': release.size, 'sha256': release.sha256}

    def test_the_shared_cases(self):
        rows = json.loads((ROOT / 'tests/browser/release_listings.json').read_text('utf-8'))
        for row in rows:
            for line, name in ((3, 'three'), (4, 'four')):
                with self.subTest(row['name'], line=line):
                    self.assertEqual(self.offered(line, row['listing'].encode()), row[name])

    @unittest.skipUnless((ROOT / 'tests/launcher/fixtures/core-parity/hosting.json').is_file(), 'Requires the launchers')
    def test_the_launchers_cases(self):
        hosting = json.loads((ROOT / 'tests/launcher/fixtures/core-parity/hosting.json').read_text('utf-8'))
        for row in hosting['releases']:
            line = {'three': 3, 'four': 4}[row.pop('line')]
            self.assertEqual(self.offered(line, base64.b64decode(hosting['listing'])), row)

    @unittest.skipUnless((ROOT / 'launcher/Core.swift').is_file(), 'Requires the Mac launcher')
    def test_the_pinned_release_is_the_desktops(self):
        source = (ROOT / 'launcher/Core.swift').read_text('utf-8')

        if os.environ.get('COD2_CODX_147') != '1':
            source = re.sub(r'#if COD2_CODX_147\n[^#]*?#else\n', '', source)

        def pinned(name):
            if name == 'releaseURL' and os.environ.get('COD2_CODX_147') == '1':
                literal = re.search(r'static let releaseURL = URL\(string: "([^"]+)"', source)[1]
                return literal.replace(r'\(version)', pinned('version'))
            return re.search(rf'static let {name} = (?:URL\(string: )?"?([^"\s)]+)', source)[1]

        self.assertEqual(release_files.COD2X, release_files.Release(
            pinned('releaseURL').rsplit('/', 1)[1], pinned('version'), pinned('releaseURL'),
            int(pinned('releaseSize').replace('_', '')), pinned('releaseSHA256')))

    def test_only_githubs_file_hosts(self):
        start = URL(release_files.COD2X.url)
        self.assertEqual(str(release_files.file_host(STORE, start)), STORE)
        for address in (None, '', '/other', 'https://github.com/other', 'https://files.example/a', STORE.replace('https', 'http'),
                        STORE.replace('.com/', '.com:8443/'), STORE.replace('//', '//a:b@'), STORE.replace('.com/', '.com.files.example/'),
                        '//127.0.0.1/a', 'https://release-assets.githubusercontent.com.:443/a', STORE + '#x', STORE + 'x' * 4096):
            with self.subTest(address), self.assertRaises(ValueError):
                release_files.file_host(address, start)


class Files(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.body = bytes(range(256)) * 1024
        self.asked = []
        self.listing = self.releases()
        self.serve = self.whole
        self.places = {'/eyza-cod2/': STORE, '/callofduty2x/': STORE}
        self.gone = asyncio.Event()
        github = web.Application()
        github.router.add_get('/{path:.*}', self.github)
        self.github_server = TestServer(github)
        await self.github_server.start_server()
        self.addAsyncCleanup(self.github_server.close)

        async def get(files, url):
            # The one place that contacts anything, sent to the stand-in instead.
            self.asked.append(str(url))
            there = self.github_server.make_url('/').with_path('/' + url.host + url.raw_path)
            return await files.http.get(there, allow_redirects=False)

        self.addCleanup(patch.stopall)
        patch.object(release_files.ReleaseFiles, 'get', get).start()
        patch.object(relay, 'server_file_socket', lambda address: socket.socket(*address[:3])).start()
        patch.object(release_files, 'COD2X', release_files.Release(
            'files.zip', '1', release_files.COD2X.url, len(self.body), hashlib.sha256(self.body).hexdigest())).start()

    def releases(self, version='336', **asset):
        name = f'zpam{version}.zip'
        return json.dumps([{'assets': [{
            'name': name, 'browser_download_url': release_files.ZPAM_DOWNLOADS + 'v/' + name, 'size': len(self.body),
            'digest': 'sha256:' + hashlib.sha256(self.body).hexdigest(), **asset}]}]).encode()

    async def github(self, request):
        host, _, path = request.path[1:].partition('/')
        if host == 'api.github.com':
            if isinstance(self.listing, int):
                return web.Response(status=self.listing)
            return web.Response(body=self.listing)
        for start, target in self.places.items():
            if host == 'github.com' and ('/' + path).startswith(start):
                # HTTPFound would write a signed address another way.
                return web.Response(status=302, headers={'Location': target})
        return await self.serve(request)

    async def whole(self, request):
        return web.Response(body=self.body)

    async def start(self, **options):
        args = SimpleNamespace(bind='127.0.0.1', listen=0, origin=ORIGIN, server=None, host_port=None, list_server=[],
                               master=[('master.test', 20710)], local_cod2x_identity=None, download_base=None,
                               forward_authorization=False, **{'release_files': True, **options})
        ready = asyncio.get_running_loop().create_future()
        original = web.TCPSite.start

        async def started(site):
            await original(site)
            ready.set_result(site.name)

        with patch.object(web.TCPSite, 'start', started):
            task = asyncio.create_task(relay.run(args))
            self.addAsyncCleanup(self.stop, task)
            await asyncio.wait([ready, task], timeout=3, return_when=asyncio.FIRST_COMPLETED)
            if task.done():
                await task
        self.client = ClientSession(headers=PAGE)
        self.addAsyncCleanup(self.client.close)
        self.url = ready.result() + '/release/'

    async def stop(self, task):
        task.cancel()
        with suppress(asyncio.CancelledError):
            await task

    async def fetch(self, name):
        async with self.client.get(self.url + name) as reply:
            return reply.status, await reply.read()

    async def broken(self, name):
        """The answer breaks off, and what came of it is not the whole file."""
        got = b''
        with self.assertRaises(ClientError):
            async with self.client.get(self.url + name) as reply:
                self.assertEqual(reply.status, 200)
                async for piece in reply.content.iter_any():
                    got += piece
        self.assertLess(len(got), len(self.body))

    async def test_what_is_offered_and_the_file(self):
        await self.start()
        async with self.client.get(self.url + 'zpam3') as reply:
            self.assertEqual(await reply.json(), {
                'name': 'zpam336.zip', 'version': '3.36', 'url': release_files.ZPAM_DOWNLOADS + 'v/zpam336.zip',
                'size': len(self.body), 'sha256': hashlib.sha256(self.body).hexdigest()})
            self.assertEqual(reply.headers['Cache-Control'], 'no-store')
        self.assertEqual(await self.fetch('zpam3/3.36'), (200, self.body))
        self.assertEqual(await self.fetch('cod2x-files'), (200, self.body))
        self.assertEqual((await self.fetch('zpam4'))[0], 502)
        self.assertEqual((await self.fetch('zpam3/3.35'))[0], 410)
        for name in ('zpam5', 'zpam3/3.365', 'zpam3/../cod2x', 'zpam3/3.36/x', 'other', 'cod2x-files/x', ''):
            self.assertEqual((await self.fetch(name))[0], 404, name)
        self.assertEqual(self.asked, [release_files.ZPAM_LISTING, release_files.ZPAM_DOWNLOADS + 'v/zpam336.zip', STORE,
                                      release_files.COD2X.url, STORE])

    async def test_only_the_sites_own_pages(self):
        await self.start()
        async with ClientSession() as other:
            for headers, status in (({}, 403), ({'Origin': 'https://other.example'}, 403), ({'Sec-Fetch-Site': 'cross-site'}, 403),
                                    ({'Sec-Fetch-Site': 'none'}, 403), ({'Sec-Fetch-Site': 'same-site'}, 403),
                                    ({'Origin': 'null', 'Sec-Fetch-Site': 'same-origin'}, 403),
                                    ({'Sec-Fetch-Site': 'same-origin'}, 200), (PAGE, 200)):
                for name in ('zpam3', 'zpam3/3.36', 'cod2x-files'):
                    async with other.get(self.url + name, headers=headers) as reply:
                        self.assertEqual(reply.status, status, headers)
            async with other.head(self.url + 'cod2x-files', headers=PAGE) as reply:
                self.assertEqual(reply.status, 405)

    async def test_the_list_is_asked_once_an_hour_for_everybody(self):
        await self.start()
        replies = await asyncio.gather(*(self.fetch('zpam3') for _ in range(8)))
        self.assertEqual({status for status, _ in replies}, {200})
        self.assertEqual(self.asked.count(release_files.ZPAM_LISTING), 1)
        later = asyncio.get_running_loop().time()
        with patch.object(release_files.ReleaseFiles, 'now', lambda files: later):
            # A later answer is no good: what was offered stays.
            for bad in (500, b'<!doctype html>', b'[]', self.releases('338') + b' ' * release_files.LISTING_LIMIT):
                self.listing = bad
                later += 3600
                self.assertEqual(json.loads((await self.fetch('zpam3'))[1])['version'], '3.36')
            self.listing = self.releases('337')
            later += 3600
            self.assertEqual(json.loads((await self.fetch('zpam3'))[1])['version'], '3.37')
        self.assertEqual((await self.fetch('zpam3/3.36'))[0], 410)
        self.assertEqual(self.asked.count(release_files.ZPAM_LISTING), 6)

    async def test_a_good_list_holds_an_hour_and_a_failure_five_minutes(self):
        clock = [1000.0]
        with patch.object(release_files.ReleaseFiles, 'now', lambda files: clock[0]):
            await self.start()

            async def after(seconds, status, questions, version=None):
                clock[0] += seconds
                got, body = await self.fetch('zpam3')
                self.assertEqual((got, len(self.asked)), (status, questions), seconds)
                if version:
                    self.assertEqual(json.loads(body)['version'], version)

            good, self.listing = self.listing, 403
            await after(0, 502, 1)
            self.assertEqual((await self.fetch('zpam3/3.36'))[0], 502)
            await after(299, 502, 1)
            await after(1, 502, 2)
            self.listing = good
            await after(299, 502, 2)
            await after(1, 200, 3, '3.36')
            self.listing = self.releases('337')
            await after(3599, 200, 3, '3.36')
            self.listing = 500
            await after(1, 200, 4, '3.36')
            self.listing = self.releases('337')
            await after(299, 200, 4, '3.36')
            await after(1, 200, 5, '3.37')
            await after(3599, 200, 5, '3.37')

    async def test_wrong_files_never_arrive_whole(self):
        good = self.body
        await self.start()

        async def streamed(request, body):
            reply = web.StreamResponse()
            await reply.prepare(request)
            await reply.write(body)
            return reply

        for body in (good[:-1] + b'x', good[:-1]):
            with self.subTest(len(body)):
                self.serve = lambda request, body=body: streamed(request, body)
                await self.broken('cod2x-files')
        # Said before a byte is passed on.
        for body in (good + b'x', good[:-1], b''):
            async def exact(request, body=body):
                return web.Response(body=body)
            self.serve = exact
            self.assertEqual((await self.fetch('cod2x-files'))[0], 502)
        for status in (404, 206, 500):
            async def other(request, status=status):
                return web.Response(status=status, body=good)
            self.serve = other
            self.assertEqual((await self.fetch('cod2x-files'))[0], 502)

        async def packed(request):
            return web.Response(body=good, headers={'Content-Encoding': 'gzip'})
        self.serve = packed
        self.assertEqual((await self.fetch('cod2x-files'))[0], 502)
        # Nobody is left counted.
        self.serve = self.whole
        self.assertEqual(await self.fetch('cod2x-files'), (200, good))

    async def test_an_endless_answer_is_cut(self):
        await self.start()

        async def endless(request):
            reply = web.StreamResponse()
            await reply.prepare(request)
            try:
                while True:
                    await reply.write(self.body)
            finally:
                self.gone.set()
        self.serve = endless
        await self.broken('cod2x-files')
        await asyncio.wait_for(self.gone.wait(), 3)

    async def test_a_foreign_redirect_is_not_followed(self):
        await self.start()
        for target in ('https://files.example/a', 'http://release-assets.githubusercontent.com/a', 'https://127.0.0.1/a', '/callofduty2x/again'):
            self.places['/callofduty2x/'] = target
            self.asked.clear()
            self.assertEqual((await self.fetch('cod2x-files'))[0], 502)
            self.assertEqual(self.asked, [release_files.COD2X.url])

        async def around(request):
            return web.Response(status=302, headers={'Location': STORE})
        self.places['/callofduty2x/'], self.serve = STORE, around
        self.asked.clear()
        self.assertEqual((await self.fetch('cod2x-files'))[0], 502)
        self.assertEqual(len(self.asked), 5)

    async def test_a_cancelled_download_ends_the_upstream_one(self):
        started = asyncio.Event()

        async def slow(request):
            reply = web.StreamResponse()
            await reply.prepare(request)
            await reply.write(self.body[:200000])
            started.set()
            try:
                while True:
                    await asyncio.sleep(0.01)
                    if request.transport is None or request.transport.is_closing():
                        self.gone.set()
                        return reply
            finally:
                self.gone.set()
        self.serve = slow
        await self.start()
        reply = await self.client.get(self.url + 'cod2x-files')
        await asyncio.wait_for(started.wait(), 3)
        reply.close()
        await asyncio.wait_for(self.gone.wait(), 3)
        self.serve = self.whole
        for _ in range(50):
            status, body = await self.fetch('cod2x-files')
            if status == 200:
                break
            await asyncio.sleep(0.02)
        self.assertEqual((status, body), (200, self.body))

    async def test_one_each_and_four_for_everybody(self):
        release = asyncio.Event()

        async def waiting(request):
            await release.wait()
            return web.Response(body=self.body)
        self.serve = waiting
        with patch.object(relay, 'person_at', lambda address: self.who):
            await self.start()
            running = []
            for self.who in range(4):
                self.asked.clear()
                running.append(asyncio.create_task(self.fetch('cod2x-files')))
                while STORE not in self.asked:
                    await asyncio.sleep(0.01)
            self.assertEqual(await self.fetch('zpam3/3.36'), (429, release_files.ONE_EACH.encode()))
            self.who = 9
            self.assertEqual(await self.fetch('cod2x-files'), (503, release_files.BUSY.encode()))
            self.assertEqual((await self.fetch('zpam3'))[0], 200)
            release.set()
            self.assertEqual({status for status, _ in await asyncio.gather(*running)}, {200})
            self.assertEqual((await self.fetch('cod2x-files'))[0], 200)

    async def test_somebody_who_stops_reading_frees_the_place(self):
        self.body = b'x' * 40_000_000
        with patch.object(release_files, 'PIECE_TIME', 0.3), patch.object(release_files, 'COD2X', release_files.Release(
                'files.zip', '1', release_files.COD2X.url, len(self.body), hashlib.sha256(self.body).hexdigest())):
            await self.start()
            async with self.client.get(self.url + 'cod2x-files') as reply:
                await asyncio.sleep(1)
                with self.assertRaises(ClientError):
                    await reply.read()
            self.assertEqual((await self.fetch('cod2x-files'))[0], 200)

    async def test_off_unless_it_is_asked_for(self):
        await self.start(release_files=False)
        self.assertEqual((await self.fetch('cod2x-files'))[0], 404)
        self.assertEqual(self.asked, [])


if __name__ == '__main__':
    unittest.main()
