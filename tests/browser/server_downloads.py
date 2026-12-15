"""Check the local player's Internet download option with loopback fixtures only."""
import asyncio
from contextlib import suppress
from pathlib import Path
import socket
import struct
import sys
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
        ready = asyncio.get_running_loop().create_future()
        original = web.TCPSite.start

        async def started(site):
            await original(site)
            ready.set_result(site.name)

        with patch.object(web.TCPSite, 'start', started):
            task = asyncio.create_task(relay.run(self.args))
            self.addAsyncCleanup(self.stop, task)
            await asyncio.wait([ready, task], timeout=3, return_when=asyncio.FIRST_COMPLETED)
            if task.done():
                await task
            self.url = ready.result()

    async def stop(self, task):
        task.cancel()
        with suppress(asyncio.CancelledError):
            await task

    async def test_directory_join_and_resume(self):
        requests = []

        async def origin(request):
            requests.append((request.path, request.headers.get('Range'), request.headers.get('If-Range')))
            if request.path.startswith('/mods/'):
                raise web.HTTPFound('/cdn/map.iwd')
            return web.Response(status=206, body=b'tail', headers={'ETag': '"one"', 'Content-Range': 'bytes 4-7/8'})

        app = web.Application()
        app.router.add_get('/{dir}/map.iwd', origin)
        files = TestServer(app)
        await files.start_server()
        self.addAsyncCleanup(files.close)
        params = {'url': str(files.make_url('/mods/map.iwd'))}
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
                    self.assertEqual(requests, [('/mods/map.iwd', 'bytes=4-', '"one"'),
                                                ('/cdn/map.iwd', 'bytes=4-', '"one"')])

    async def test_fixed_directory(self):
        async def archive(request):
            return web.Response(body=b'contents')

        app = web.Application()
        app.router.add_get('/main/custom.iwd', archive)
        files = TestServer(app)
        await files.start_server()
        self.addAsyncCleanup(files.close)
        self.args.public_downloads = False
        self.args.download_base = str(files.make_url('/main/'))
        await self.start()
        params = {'url': self.args.download_base + 'custom.iwd'}
        async with self.client.get(self.url + '/archive', params=params) as reply:
            self.assertEqual(await reply.read(), b'contents')

    def test_file_hosts(self):
        for name in ('main/zpam345.iwd', 'main/zpam_maps_v17.iwd', 'mod/Custom Map.IWD'):
            self.assertEqual(relay.file_url('https://files.test/' + name).path, '/' + name)
        with self.assertRaises(ValueError):
            relay.file_url('https://files.test/index.html')
        with self.assertRaises(OSError):
            relay.public_file_socket((socket.AF_INET, socket.SOCK_STREAM, 0, '', (LOCAL, 80)))

    async def test_local_only(self):
        self.args.bind = '0.0.0.0'
        with self.assertRaises(ValueError):
            await relay.run(self.args)


if __name__ == '__main__':
    unittest.main()
