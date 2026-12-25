"""Check the local player's Internet download option with loopback fixtures only."""
import asyncio
import gzip
from contextlib import suppress
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from aiohttp import ClientSession, web
from aiohttp.test_utils import TestServer

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import game_messages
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


class GameServer(asyncio.DatagramProtocol):
    """Accepts a player and answers each connection with a message that names a web address."""

    def __init__(self):
        self.said = []
        self.packets = []
        self.sequence = 5

    def connection_made(self, transport):
        self.transport = transport
        self.address = transport.get_extra_info('sockname')

    def datagram_received(self, data, sender):
        if data.startswith(relay.OOB + b'connect '):
            challenge = int(game_messages.one_value(game_messages.connect_info(data), b'challenge'))
            self.transport.sendto(relay.OOB + b'connectResponse', sender)
            for file, url, size in self.said:
                self.transport.sendto(self.message(challenge, file, url, size), sender)
                # The game keeps talking while the player's request is on its way.
                self.transport.sendto(self.message(challenge, file, None, 0), sender)
            for packet in self.packets:
                self.transport.sendto(packet, sender)

    def message(self, challenge, file, url, size):
        self.sequence += 1
        text = b'\x07' if url is None else b'\x05\xff\xff' + url.encode() + b'\0' + struct.pack('<iI', size, 1) + b'\x07'
        return (struct.pack('<II', self.sequence, 3) +
                game_messages.disguise(game_messages.pack(text), challenge, self.sequence, b'download ' + file.encode()))


class NamedByServer(ServerDownloads):
    """--server-downloads: a shared relay passes on what the joined server names, and nothing else."""

    async def asyncSetUp(self):
        await super().asyncSetUp()
        self.args.public_downloads = False
        self.args.server_downloads = True
        self.contents = b'PK\x03\x04' + b'map' * 5000
        self.requests = []

        async def file(request):
            self.requests.append(request)
            reply = self.reply(request)
            return await reply if asyncio.iscoroutine(reply) else reply

        self.reply = lambda request: web.Response(body=self.contents, headers={'ETag': '"one"'})
        app = web.Application()
        app.router.add_get('/{name:.*}', file)
        self.files = TestServer(app)
        await self.files.start_server()
        self.addAsyncCleanup(self.files.close)
        loop = asyncio.get_running_loop()
        transport, self.game = await loop.create_datagram_endpoint(GameServer, (LOCAL, 0))
        self.addCleanup(transport.close)
        self.opened = []

        def loopback(address):
            self.opened.append(address[-1])
            self.assertEqual(address[-1], (LOCAL, self.files.port))
            return socket.socket(*address[:3])

        for patcher in (patch.object(relay.ServerDirectory, 'query', return_value={self.game.address}),
                        patch.object(relay, 'server_file_socket', loopback)):
            patcher.start()
            self.addCleanup(patcher.stop)

    def named(self, file='mymod/~[league]! map.iwd', base='/files/', size=None):
        url = str(self.files.make_url(base)) + file.replace(' ', '%20')
        self.game.said.append((file.replace(' ', '%20'), url, size or len(self.contents)))
        return url

    async def join(self, challenge='-81234567'):
        ws = await self.client.ws_connect(self.url + '/route', protocols=['cod2.route.files.v1'])
        self.addAsyncCleanup(ws.close)
        self.assertEqual(ws.protocol, 'cod2.route.files.v1')
        head = socket.inet_aton(LOCAL) + struct.pack('!H', self.game.address[1])
        await ws.send_bytes(head + relay.OOB + ('connect "\\protocol\\118\\challenge\\%s\\qport\\7"' % challenge).encode())
        # With the server's first packet the page learns the word for its place there.
        await ws.receive_bytes(timeout=2)
        self.assertRegex(await ws.receive_str(timeout=2), r'^\{"place": "[0-9a-f]{32}"\}$')
        for _ in range(2 * len(self.game.said) + len(self.game.packets)):
            await ws.receive_bytes(timeout=2)
        return ws

    async def fetch(self, url, **headers):
        async with self.client.get(self.url + '/archive', params={'url': url}, headers=headers) as reply:
            return reply.status, await reply.read()

    async def test_only_the_named_file_of_the_joined_server(self):
        url = self.named()
        await self.start()
        self.assertEqual((await self.fetch(url))[0], 403)
        ws = await self.join()
        for other in (url.replace('league', 'other'), url.replace('/files/', '/else/'), url.replace('http:', 'https:'),
                      url + '?x=1', url.replace('mymod/', 'mymod2/')):
            self.assertIn((await self.fetch(other))[0], (403, 404), other)
        self.assertEqual(self.requests, [])
        self.assertEqual(await self.fetch(url), (200, self.contents))
        # What was named once stays valid when the server drops the player for the download.
        await ws.close()
        self.assertEqual(await self.fetch(url), (200, self.contents))
        request = self.requests[0]
        self.assertEqual(request.headers['User-Agent'], 'CoD2 wwwdl')
        for private in ('Cookie', 'Origin', 'Referer', 'X-Forwarded-For'):
            self.assertNotIn(private, request.headers)

    @unittest.skipUnless(shutil.which('cc'), 'Requires a C compiler')
    async def test_the_game_says_nothing_else_before_the_answer(self):
        """The server disguises its answer with the last command it has, which is not the request when
        the player's settings change while joining. The game's own code writes both sides here."""
        root = Path(__file__).resolve().parents[2]
        main = (root / 'src/PC/client_mp/cl_main_mp.c').read_text()

        def part(first, end):
            start = main.index(first)
            return main[start:main.index(end, start) + len(end)] + '\n'

        await self.start()
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, 'file_request_source.h').write_text(
                part('static inline __attribute__((always_inline)) void CL_AddReliableCommand_core(', '\n}\n') +
                part('void CL_AddReliableCommand(const char *cmd)\n{', '\n}\n') +
                part('int CL_ClearStaticDownload(void)\n{', '\n}\n') +
                part('void CL_BeginDownload(const char *localName, const char *remoteName)\n{', '\n}\n') +
                'static void sendSettings(void)\n{\nclientConnection_t *clc_p = clc;\nconst char *info;\n' +
                part('L137:\n', '\nLmain0:').removesuffix('Lmain0:\n') +
                part('Luserinfo:\n', '\nLtail:').removesuffix('Ltail:\n') + 'Lc6:\nreturn;\n}\n')
            for name, edition in (('first', []), ('cod2x', ['-DCOD2_CODX=1'])):
                file = f'mymod/{name} map.iwd'
                url = str(self.files.make_url('/files/')) + f'mymod/{name}%20map.iwd'
                program = str(Path(tmp, 'file_request'))
                subprocess.run(['cc', '-std=gnu11', '-w', '-O1', '-DCOD2_X64=1', '-DWEB_BUILD=1', '-D__EMSCRIPTEN__=1',
                                '-DCOD2_FEATURE_NET_HARDENING=1', '-DCOD2_FEATURE_WWW_DOWNLOAD=1', *edition,
                                '-fno-strict-aliasing', '-fwrapv', '-ffunction-sections', '-fdata-sections',
                                '-Isrc', '-Isrc/headers', '-Isrc/web/seams', '-I' + tmp,
                                'tests/browser/file_request.c', 'src/web/goodbye.c', 'src/PC/client_mp/cl_input.c',
                                'src/PC/client_mp/cl_net_chan_mp.c', 'src/PC/server_mp/sv_net_chan_mp.c',
                                'src/PC/qcommon/net_chan_mp.c', 'src/PC/qcommon/msg_mp.c', 'src/PC/qcommon/huffman.c',
                                '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections',
                                '-o', program], cwd=root, check=True)
                asked = subprocess.run([program, '-81234567', file, url, str(len(self.contents))],
                                       capture_output=True, text=True)
                self.assertEqual(asked.returncode, 0, asked.stdout[-400:])
                answers = [bytes.fromhex(line) for line in asked.stdout.split()]
                self.assertEqual(len(answers), 3)
                for answer in answers:
                    joining = relay.Joining(self.game.address, -81234567)
                    joining.packets.append(answer)
                    self.assertEqual(joining.names(url, relay.server_file_url(url)), len(self.contents))
                self.game.packets = answers[:1]
                await self.join()
                self.assertEqual(await self.fetch(url), (200, self.contents))

    async def test_a_page_cannot_name_the_file_itself(self):
        # Neither with another challenge than the server's, nor for a server it does not join.
        url = self.named()
        await self.start()
        with patch.object(self.game, 'message', lambda challenge, *rest: GameServer.message(self.game, challenge + 1, *rest)):
            await self.join()
        self.assertEqual((await self.fetch(url))[0], 403)
        self.assertEqual(self.requests, [])

    async def test_origin_and_method(self):
        url = self.named()
        await self.start()
        await self.join()
        for headers in ({'Origin': 'https://other.test'},):
            self.assertEqual((await self.fetch(url, **headers))[0], 403)
        async with self.client.head(self.url + '/archive', params={'url': url}) as reply:
            self.assertEqual(reply.status, 403)
        async with ClientSession() as plain:
            for headers in ({}, {'Sec-Fetch-Site': 'cross-site'}, {'Sec-Fetch-Site': 'same-site'}, {'Sec-Fetch-Site': 'none'},
                            {'Sec-Fetch-Site': 'same-origin', 'Origin': 'https://other.test'}):
                async with plain.get(self.url + '/archive', params={'url': url}, headers=headers) as reply:
                    self.assertEqual(reply.status, 403)
        async with self.client.options(self.url + '/archive', params={'url': url}) as reply:
            self.assertEqual(reply.status, 204)
        self.assertEqual(self.requests, [])

    async def test_a_page_on_the_relays_own_address_names_no_origin(self):
        url = self.named()
        await self.start()
        await self.join()
        async with ClientSession() as plain:
            async with plain.get(self.url + '/archive', params={'url': url},
                                 headers={'Sec-Fetch-Site': 'same-origin'}) as reply:
                self.assertEqual(reply.status, 200)

    async def test_only_archives_pass(self):
        url = self.named()
        await self.start()
        await self.join()
        self.contents = b'<!doctype html>' + b' ' * 100
        self.assertEqual(await self.fetch(url), (404, b''))
        self.reply = lambda request: web.Response(body=gzip.compress(b'<html>'), headers={'Content-Encoding': 'gzip'})
        self.assertEqual(await self.fetch(url), (404, b''))
        data = b'PK\x03\x04' + b'a' * 90
        self.reply = lambda request: web.Response(body=gzip.compress(data), headers={'Content-Encoding': 'gzip'})
        self.assertEqual(await self.fetch(url), (200, data))

    async def test_named_size_is_the_limit(self):
        url = self.named(size=9000)
        large = self.named('mymod/large.iwd', size=1000000)
        await self.start()
        await self.join()
        self.assertEqual(await self.fetch(url), (404, b''))
        self.contents *= 300
        self.assertEqual(await self.fetch(large), (404, b''))

        async def endless(request):
            reply = web.StreamResponse()
            await reply.prepare(request)
            with suppress(ConnectionError):
                await reply.write(b'PK\x03\x04' + b'x' * 100)
                await asyncio.sleep(.1)
                for _ in range(4000):
                    await reply.write(b'x' * 1000)
            return reply

        self.reply = endless
        received = 0
        with self.assertRaises(relay.ClientError):
            async with self.client.get(self.url + '/archive', params={'url': url}) as reply:
                async for chunk in reply.content.iter_any():
                    received += len(chunk)
        self.assertLessEqual(received, 9000 + 9 + 1024)

    async def test_resume(self):
        url = self.named()
        await self.start()
        await self.join()
        self.reply = lambda request: web.Response(status=206, body=b'tail', headers={
            'ETag': '"one"', 'Content-Range': 'bytes 4-7/8', 'X-Seen': request.headers['Range']})
        self.assertEqual(await self.fetch(url, **{'Range': 'bytes=4-', 'If-Range': '"one"'}), (206, b'tail'))
        self.assertEqual(self.requests[0].headers['Range'], 'bytes=4-')
        self.assertEqual((await self.fetch(url, Range='bytes=0-1,5-9'))[0], 400)

    async def test_redirects_are_checked_again(self):
        url = self.named()
        await self.start()
        await self.join()
        for place in ('http://127.0.0.1:22/a.iwd', 'http://files.test/index.html', 'file:///etc/a.iwd', 'http://user@files.test/a.iwd'):
            self.reply = lambda request, place=place: web.Response(status=302, headers={'Location': place})
            self.assertEqual(await self.fetch(url), (502, b''), place)
        self.assertEqual(set(self.opened), {(LOCAL, self.files.port)})
        moved = str(self.files.make_url('/cdn/a.iwd?signed=1'))
        self.reply = lambda request: (web.Response(body=self.contents) if request.path == '/cdn/a.iwd' else
                                      web.Response(status=302, headers={'Location': moved}))
        self.assertEqual(await self.fetch(url), (200, self.contents))

    async def test_limits_of_one_person(self):
        url = self.named()
        with patch.object(relay, 'FILE_BURST', 2 * len(self.contents)), patch.object(relay, 'FILE_RATE', 1):
            await self.start()
            await self.join()
            self.assertEqual([(await self.fetch(url))[0] for _ in range(3)], [200, 200, 429])

    async def test_two_files_at_once(self):
        url = self.named()
        await self.start()
        await self.join()
        release = asyncio.Event()

        async def slow(request):
            await release.wait()
            return web.Response(body=self.contents)

        self.reply = slow
        running = [asyncio.create_task(self.fetch(url)) for _ in range(2)]
        await asyncio.sleep(.2)
        self.assertEqual((await self.fetch(url))[0], 429)
        release.set()
        self.assertEqual([status for status, _ in await asyncio.gather(*running)], [200, 200])

    async def test_guessing_addresses_is_slow(self):
        self.named()
        await self.start()
        await self.join()
        looked = []
        with patch.object(relay.Joining, 'names', lambda *args: looked.append(args)):
            for n in range(30):
                self.assertEqual((await self.fetch(str(self.files.make_url('/%d/a.iwd' % n))))[0], 403)
        self.assertLessEqual(len(looked), 12)

    async def test_how_each_download_ended(self):
        counts = relay.Counts()
        with patch.object(relay, 'Counts', return_value=counts):
            await self.start()
        url = self.named()
        await self.join()
        self.assertEqual((await self.fetch(url))[0], 200)
        self.assertEqual((await self.fetch(url + 'x.iwd'))[0], 403)
        self.assertEqual((await self.fetch('ftp://x'))[0], 404)
        found = counts.report()['downloads']
        self.assertEqual({name: number for name, number in found.items() if number},
                         {'whole': 1, 'refused': 1, 'not_found': 1})

    async def test_a_file_that_breaks_off_is_no_whole_one(self):
        counts = relay.Counts()

        async def handler(request):
            request[relay.BROKEN_OFF] = True
            return web.Response()

        async def left(request):
            raise asyncio.CancelledError

        app = web.Application(middlewares=[counts.requests])
        app.router.add_get('/archive', handler)
        app.router.add_get('/release/cod2x-files', left)
        async with TestServer(app) as server:
            await self.client.get(server.make_url('/archive'))
            with suppress(Exception):
                await self.client.get(server.make_url('/release/cod2x-files'))
        self.assertEqual(counts.report()['downloads']['broken_off'], 1)
        # The client asks again after a lost connection.
        self.assertGreaterEqual(counts.report()['releases']['left'], 1)

    async def test_other_download_options_are_refused(self):
        self.args.public_downloads = True
        with self.assertRaisesRegex(ValueError, 'Use one of'):
            await relay.run(self.args)

    def test_file_sockets_stay_on_the_internet(self):
        def ask(host, family=socket.AF_INET):
            return self.socket_check((family, socket.SOCK_STREAM, 0, '', (host, 80)))

        for host in ('127.0.0.1', '10.0.0.1', '192.168.1.1', '169.254.169.254', '100.64.0.1', '172.16.0.1', '224.0.0.1', '0.0.0.0'):
            with self.assertRaises(OSError):
                ask(host)
        with self.assertRaises(OSError):
            ask('2606:4700::1111', socket.AF_INET6)
        with patch.object(relay, 'own_address', return_value=True), self.assertRaises(OSError):
            ask('8.8.8.8')
        with patch.object(relay, 'own_address', return_value=False):
            ask('8.8.8.8').close()

    socket_check = staticmethod(relay.server_file_socket)

    def test_service_ports_are_refused(self):
        for port, allowed in ((22, False), (25, False), (1023, False), (80, True), (443, True), (1024, True), (28080, True)):
            url = 'http://files.test:%d/main/a.iwd' % port
            if allowed:
                relay.server_file_url(url)
            else:
                with self.assertRaises(ValueError):
                    relay.server_file_url(url)


# These run once, with the options they were written for.
for name in [name for name in vars(ServerDownloads) if name.startswith('test_')]:
    if name not in vars(NamedByServer):
        setattr(NamedByServer, name, None)


class Messages(unittest.TestCase):
    def test_connection_requests(self):
        info = game_messages.connect_info(relay.OOB + b'connect "\\Name\\Pat\\challenge\\-5\\empty\\"')
        self.assertEqual(info, [(b'name', b'Pat'), (b'challenge', b'-5'), (b'empty', b'')])
        self.assertEqual(game_messages.one_value(info, b'challenge'), b'-5')
        for packet in (b'connect "\\a\\b"', relay.OOB + b'connect "a"', relay.OOB + b'connect "\\a\\b" "c"',
                       relay.OOB + b'connect "\\a\\b\n\\c\\d"', relay.OOB + b'connect "\\a"'):
            self.assertIsNone(game_messages.connect_info(packet))
        twice = game_messages.connect_info(relay.OOB + b'connect "\\a\\1\\A\\2"')
        self.assertIsNone(game_messages.one_value(twice, b'a'))
        self.assertIsNone(game_messages.one_value(None, b'a'))

    def test_damaged_messages(self):
        good = GameServer().message(9, 'main/a.iwd', 'http://files.test/main/a.iwd', 100)
        self.assertEqual(game_messages.web_download(good, 9, b'main/a.iwd'), ('http://files.test/main/a.iwd', 100))
        fragment = good[:3] + bytes([good[3] | 0x80]) + good[4:]
        for packet in (b'', good[:8], good[:-12], fragment, relay.OOB + good):
            self.assertIsNone(game_messages.web_download(packet, 9, b'main/a.iwd'))
        negative = GameServer().message(9, 'main/a.iwd', 'http://files.test/main/a.iwd', -1)
        self.assertIsNone(game_messages.web_download(negative, 9, b'main/a.iwd'))

    @unittest.skipUnless(shutil.which('cc'), 'Requires a C compiler')
    def test_the_engine_agrees(self):
        root = Path(__file__).resolve().parents[2]
        weights = re.search(r'int msg_hData\[256\] = \{([^}]*)\}', (root / 'src/PC/qcommon/msg_mp.c').read_text())[1]
        source = (root / 'src/PC/client_mp/cl_net_chan_mp.c').read_text()
        start = source.index('void CL_Netchan_Decode(byte *data, int size)\n{')
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, 'weights.inc').write_text(weights)
            Path(tmp, 'decode.inc').write_text(source[start:source.index('\n}\n', start) + 3])
            program = str(Path(tmp, 'codes'))
            subprocess.run(['cc', '-std=gnu11', '-w', '-DCOD2_X64=1', '-Isrc', '-Isrc/headers', '-I' + tmp,
                            'tests/browser/message_codes.c', '-o', program], cwd=root, check=True)
            printed = subprocess.run([program], capture_output=True, text=True, check=True).stdout.split('\n')
            codes = [int(length) << 12 | int(bits) for length, bits in map(str.split, filter(None, printed))]
            self.assertEqual(codes, game_messages.CODES)
            text = bytes(range(256))
            for challenge, sequence in ((-81234567, 6), (2147483647, 70000), (0, 1)):
                sent = game_messages.disguise(text, challenge, sequence, b'download main/a.iwd')
                read = subprocess.run([program, str(challenge), str(sequence), 'download main/a.iwd', sent.hex()],
                                      capture_output=True, text=True, check=True).stdout
                self.assertEqual(bytes.fromhex(read), text)


if __name__ == '__main__':
    unittest.main()
