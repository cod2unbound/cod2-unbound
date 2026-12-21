"""Check the local player's Internet download option with loopback fixtures only."""
import asyncio
import gzip
from contextlib import suppress
from pathlib import Path
import socket
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from aiohttp import ClientSession, web
from aiohttp.test_utils import TestServer

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import game_relay as relay

LOCAL = '127.0.0.1'
ORIGIN = 'http://127.0.0.1:18743'


class ServerDownloads(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.args = SimpleNamespace(bind=LOCAL, listen=0, origin=ORIGIN, server=None,
                                    host_port=None, list_server=[], master=[('master.test', 20710)],
                                    local_cod2x_identity=None, download_base=None,
                                    public_downloads=True, forward_authorization=False)
        self.client = ClientSession(headers={'Origin': ORIGIN})
        self.addAsyncCleanup(self.client.close)

    async def start(self):
        if getattr(self.args, 'archive_socket', None):
            await self.start_site(web.UnixSite, relay.archive_worker(self.args.archive_socket))
        self.url = await self.start_site(web.TCPSite, relay.run(self.args))

    async def start_site(self, site_type, server):
        ready = asyncio.get_running_loop().create_future()
        original = site_type.start

        async def started(site):
            await original(site)
            ready.set_result(site.name)

        with patch.object(site_type, 'start', started):
            task = asyncio.create_task(server)
            self.addAsyncCleanup(self.stop, task)
            await asyncio.wait([ready, task], timeout=3, return_when=asyncio.FIRST_COMPLETED)
            if task.done():
                await task
            return ready.result()

    async def stop(self, task):
        task.cancel()
        with suppress(asyncio.CancelledError):
            await task

    async def test_directory_join_and_resume(self):
        await self.join_and_resume()

    @unittest.skipUnless(hasattr(socket, 'AF_UNIX'), 'Requires Unix domain sockets')
    async def test_separate_downloader(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.args.archive_socket = str(Path(tmp.name) / 'files')
        await self.join_and_resume('/files//mods/')

    async def test_trailing_slash_in_server_base(self):
        # SV_WWWRedirectClient adds '/' even when sv_wwwBaseURL ends with it.
        await self.join_and_resume('/files//mods/')

    async def join_and_resume(self, directory='/mods/'):
        requests = []
        agents = []

        async def origin(request):
            agents.append(request.headers.get('User-Agent'))
            requests.append((request.path, request.headers.get('Range'), request.headers.get('If-Range')))
            if request.path.startswith(directory):
                raise web.HTTPFound('/cdn/~[league]!.iwd')
            return web.Response(status=206, body=b'tail', headers={'ETag': '"one"', 'Content-Range': 'bytes 4-7/8'})

        app = web.Application()
        app.router.add_get(directory + '{name}', origin)
        app.router.add_get('/cdn/{name}', origin)
        files = TestServer(app)
        await files.start_server()
        self.addAsyncCleanup(files.close)
        params = {'url': str(files.make_url(directory + '~[league]!.iwd'))}
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as game:
            game.bind((LOCAL, 0))
            game.setblocking(False)
            addr = socket.inet_aton(LOCAL) + struct.pack('!H', game.getsockname()[1])

            def loopback(address):
                self.assertEqual(address[-1], (LOCAL, files.port))
                return socket.socket(*address[:3])

            with patch.object(relay.ServerDirectory, 'query', return_value={game.getsockname()}), \
                    patch.object(relay, 'public_file_socket', loopback):
                await self.start()
                url = self.url + '/archive'
                async with self.client.ws_connect(self.url + '/route', protocols=['cod2.route.files.v1']) as ws:
                    self.assertEqual(ws.protocol, 'cod2.route.files.v1')
                    async with self.client.get(url, params=params) as before:
                        self.assertEqual(before.status, 403)
                    await ws.send_bytes(addr + relay.OOB + b'connect test')
                    loop = asyncio.get_running_loop()
                    _, caller = await asyncio.wait_for(loop.sock_recvfrom(game, 256), 2)
                    game.sendto(relay.OOB + b'connectResponse', caller)
                    await ws.receive_bytes(timeout=2)
                    headers = {'If-Range': '"one"', 'Range': 'bytes=4-'}
                    async with self.client.get(url, params=params, headers=headers) as reply:
                        self.assertEqual(reply.status, 206)
                        self.assertEqual(await reply.read(), b'tail')
                        self.assertEqual(reply.headers['Content-Range'], 'bytes 4-7/8')
                    self.assertEqual(requests, [(directory + '~[league]!.iwd', 'bytes=4-', '"one"'),
                                                ('/cdn/~[league]!.iwd', 'bytes=4-', '"one"')])

                    self.assertEqual(agents, ['CoD2 wwwdl'] * 2)

                    # Exercise the HTTPS edition choice without leaving loopback.
                    # Only the test origin uses cleartext, after header selection.
                    agents.clear()
                    original = relay.open_public_file

                    async def local_https(http, target, headers):
                        self.assertEqual(target.scheme, 'https')
                        return await original(http, target.with_scheme('http'), headers)

                    params['url'] = params['url'].replace('http:', 'https:')
                    with patch.object(relay, 'open_public_file', local_https):
                        for edition in ('cod2x', 'stock', 'unknown'):
                            params['edition'] = edition
                            async with self.client.get(url, params=params, headers=headers) as reply:
                                self.assertEqual(reply.status, 206)
                                self.assertEqual(await reply.read(), b'tail')
                    self.assertEqual(agents, ['CoD2x'] * 2 + ['CoD2 wwwdl'] * 4)

    async def test_archive_errors_without_host_page(self):
        async def error(request):
            return web.Response(status=int(request.match_info['status']), text='file host error')

        app = web.Application()
        app.router.add_get('/main/{status}.iwd', error)
        files = TestServer(app)
        await files.start_server()
        self.addAsyncCleanup(files.close)
        self.args.public_downloads = False
        self.args.download_base = str(files.make_url('/main/'))
        await self.start()
        for status in (403, 404, 408, 413, 416, 429, 500, 502, 503, 504):
            with self.subTest(status=status):
                params = {'url': self.args.download_base + str(status) + '.iwd'}
                async with self.client.get(self.url + '/archive', params=params) as reply:
                    self.assertEqual(reply.status, 504 if status == 408 else status)
                    self.assertEqual(await reply.read(), b'')

    async def test_compressed_mirror(self):
        # A mirror may compress an IWD even after a request for identity.
        data = b'PK' + b'map' * 1024

        async def archive(request):
            return web.Response(body=gzip.compress(data), headers={'Content-Encoding': 'gzip'})

        app = web.Application()
        app.router.add_get('/main/test.iwd', archive)
        files = TestServer(app)
        await files.start_server()
        self.addAsyncCleanup(files.close)
        self.args.public_downloads = False
        self.args.download_base = str(files.make_url('/main/'))
        await self.start()
        params = {'url': self.args.download_base + 'test.iwd'}
        async with self.client.get(self.url + '/archive', params=params) as reply:
            self.assertEqual(await reply.read(), data)
            self.assertIn('Content-Encoding', reply.headers['Access-Control-Expose-Headers'])

    async def test_cancel_stalled_download(self):
        # Leaving the match must release the file host even if it never
        # sends another chunk for the relay to write to the browser.
        stopped = asyncio.Event()
        release = asyncio.Event()

        async def stalled(request):
            reply = web.StreamResponse()
            await reply.prepare(request)
            await reply.write(b'PK')
            try:
                await release.wait()
            finally:
                stopped.set()
            return reply

        app = web.Application()
        app.router.add_get('/main/slow.iwd', stalled)
        files = TestServer(app)
        await files.start_server()
        self.addAsyncCleanup(files.close)
        self.args.public_downloads = False
        self.args.download_base = str(files.make_url('/main/'))
        await self.start()
        try:
            params = {'url': self.args.download_base + 'slow.iwd'}
            async with self.client.get(self.url + '/archive', params=params) as reply:
                self.assertEqual(await reply.content.readexactly(2), b'PK')
                reply.close()
            await asyncio.wait_for(stopped.wait(), 2)
        finally:
            release.set()

    async def test_fixed_directory(self):
        async def archive(request):
            return web.Response(body=b'contents')

        app = web.Application()
        app.router.add_get('/main/~[league]!.iwd', archive)
        files = TestServer(app)
        await files.start_server()
        self.addAsyncCleanup(files.close)
        self.args.public_downloads = False
        self.args.download_base = str(files.make_url('/main/'))
        await self.start()
        params = {'url': self.args.download_base + '~%5Bleague%5D!.iwd'}
        async with self.client.get(self.url + '/archive', params=params) as reply:
            self.assertEqual(await reply.read(), b'contents')

    def test_file_hosts(self):
        for name in ('main/zpam345.iwd', 'main/zpam_maps_v17.iwd', 'mod/Custom Map.IWD'):
            self.assertEqual(relay.file_url('https://files.test/' + name).path, '/' + name)
        target = relay.file_url('http://files.test:28080/~mod/%5Bteam%5D!.iwd')
        self.assertEqual((target.path, target.port), ('/~mod/[team]!.iwd', 28080))
        for name in ('index.html', 'mod/bad%00name.iwd', 'mod/.iwd', 'mod/.../map.iwd'):
            with self.assertRaises(ValueError):
                relay.file_url('https://files.test/' + name)
        with self.assertRaises(OSError):
            relay.public_file_socket((socket.AF_INET, socket.SOCK_STREAM, 0, '', (LOCAL, 80)))

    async def test_local_only(self):
        self.args.bind = '0.0.0.0'
        with self.assertRaises(ValueError):
            await relay.run(self.args)


if __name__ == '__main__':
    unittest.main()
