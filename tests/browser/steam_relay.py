"""Try to misuse the relay's way to Steam, against a stand-in on loopback. Needs aiohttp, like the relay."""
import asyncio
import io
import re
import struct
import sys
import time
import unittest
from contextlib import redirect_stderr, redirect_stdout, suppress
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from aiohttp import ClientError, ClientSession, WSMsgType, web
from aiohttp.test_utils import TestServer

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/web'))
import game_relay as relay
import steam_relay

ORIGIN = 'http://127.0.0.1:18743'
PAGE = {'Origin': ORIGIN}
PIECE = '0123456789abcdef' * 2 + '01234567'
SECRET = b'made-up-token-that-must-not-be-seen'


def frame(payload):
    return struct.pack('<I4s', len(payload), b'VT01') + payload


def old(kind, *numbers, rest=b''):
    return struct.pack('<I16s', kind, b'\xff' * 16) + struct.pack(f'<{len(numbers)}I', *numbers) + rest


REQUEST = frame(old(1303, 1, 1, rest=b'c' * 16))
RESPONSE = frame(old(1304, 1, 128, rest=b'k' * 128 + struct.pack('<II', 5, 0)))
RESULT = frame(old(1305, 1))
SEALED = frame(b's' * 48)


class Rules(unittest.TestCase):
    def test_only_public_connection_servers_at_steams_ports(self):
        entries = ['162.254.196.67:27017', '162.254.196.67:27017', '127.0.0.1:27017', '10.0.0.1:27017', '192.168.1.1:27017',
                   '162.254.196.67:22', '162.254.196.67:80', '162.254.196.67:27100', 'cm.example:27017', '162.254.196.67', '999.1.1.1:27017',
                   '169.254.169.254:27017', 5, None, {'a': 1}, '162.254.196.67:27018 ']
        found = steam_relay.connection_servers({'response': {'serverlist': entries}}, relay.public_server)
        self.assertEqual(found, [('162.254.196.67', 27017)])

    def test_only_steams_own_file_servers_and_only_sealed(self):
        good = {'type': 'SteamCache', 'host': 'cache1-abc1.steamcontent.com', 'https_support': 'mandatory'}
        bad = [{**good, 'host': host} for host in ('steamcontent.com', 'a.steamcontent.com.example', 'a.b.steamcontent.com', '127.0.0.1',
                                                   'evil.example', 'x@a.steamcontent.com', 'a.steamcontent.com:80', 'a.steamcontent.com/x', None)]
        found = steam_relay.file_servers({'response': {'servers': [
            *bad, {**good, 'https_support': 'none'}, {**good, 'type': 'OpenCache'}, 'x', good, good]}})
        self.assertEqual([str(url) for url in found], ['https://cache1-abc1.steamcontent.com'])

    @unittest.skipUnless((ROOT / 'launcher/SteamDownload.swift').is_file(), 'Requires the Mac launcher')
    def test_the_parts_are_the_mac_launchers(self):
        source = (ROOT / 'launcher/SteamDownload.swift').read_text('utf-8')
        named = re.findall(r'case \.\w+: (26\d\d)', source) + re.findall(r'Depot\(id: (26\d\d)', source)
        self.assertEqual({int(depot) for depot in named}, steam_relay.DEPOTS)

    def test_what_is_not_sealed_never_passes(self):
        def page():
            return steam_relay.SealedOnly((steam_relay.encrypt_response,), 4096)
        # Whole, byte by byte, and all at once.
        for size in (1, 7, 100, 10 ** 6):
            check, stream = page(), RESPONSE + SEALED * 3
            passed = b''.join(check.feed(stream[at:at + size]) for at in range(0, len(stream), size))
            self.assertEqual(passed, stream)
        for wrong in (b'GET / HTTP/1.1\r\n\r\n', SEALED, RESULT, REQUEST, frame(SECRET), frame(old(1304, 1, 128, rest=b'k' * 128 + SECRET)),
                      frame(old(1304, 1, 64, rest=b'k' * 64)), frame(old(1304, 1, 128, rest=b'k' * 128 + struct.pack('<II', 5, 7)))):
            with self.assertRaises(steam_relay.NotSealed, msg=wrong):
                page().feed(wrong)
        for wrong in (frame(SECRET), frame(b'x' * 16), frame(b''), frame(b'x' * 8192), RESPONSE, b'NOT A MESSAGE...'):
            check = page()
            check.feed(RESPONSE)
            with self.assertRaises(steam_relay.NotSealed, msg=wrong):
                check.feed(wrong)

    def test_off_unless_asked_for(self):
        source = (ROOT / 'tools/web/game_relay.py').read_text('utf-8')
        self.assertIn('"--steam-downloads", metavar="NUMBER", type=int, default=0', source)


class Relay(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.asked = []
        self.greeting = REQUEST
        self.received = b''
        self.body = bytes(range(256)) * 64
        self.serve = self.whole
        self.open = set()
        self.connection = await asyncio.start_server(self.steam, '127.0.0.1', 0)
        self.addAsyncCleanup(self.end_steam)
        self.port = self.connection.sockets[0].getsockname()[1]
        self.names = [f'127.0.0.1:{self.port}']
        app = web.Application()
        app.router.add_get('/{path:.*}', self.answer)
        self.site = TestServer(app)
        await self.site.start_server()
        self.addAsyncCleanup(self.site.close)
        self.said = io.StringIO()

    async def end_steam(self):
        self.connection.close()
        for writer in self.open:
            writer.transport.abort()

    async def steam(self, reader, writer):
        self.open.add(writer)
        writer.write(self.greeting)
        with suppress(OSError):
            while data := await reader.read(65536):
                self.received += data
                if self.received == RESPONSE:
                    writer.write(RESULT)
        writer.close()

    async def answer(self, request):
        self.asked.append(request.path_qs)
        if request.path.startswith('/ISteamDirectory/'):
            return web.json_response({'response': {'serverlist': self.names}})
        if request.path.startswith('/IContentServerDirectoryService/'):
            return web.json_response({'response': {'servers': [{'host': f'127.0.0.1:{self.site.port}'}]}})
        return await self.serve(request)

    async def whole(self, request):
        return web.Response(body=self.body)

    async def start(self, **options):
        args = SimpleNamespace(bind='127.0.0.1', listen=0, origin=ORIGIN, server=None, host_port=None, list_server=[('127.0.0.1', 9)],
                               master=[], local_cod2x_identity=None, download_base=None, forward_authorization=False,
                               **{'steam_downloads': 2, 'steam_rate': 1000, 'steam_stand_in': str(self.site.make_url('/')), **options})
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
        self.url = ready.result() + '/steam/'

    async def stop(self, task):
        task.cancel()
        with suppress(asyncio.CancelledError):
            await task

    def connect(self, **options):
        return self.client.ws_connect(self.url + 'session', **options)

    async def status(self, name, **options):
        async with self.client.get(self.url + name, **options) as reply:
            await reply.read()
            return reply.status

    async def closed(self, ws):
        async with asyncio.timeout(5):
            while (message := await ws.receive()).type == WSMsgType.BINARY:
                pass
        self.assertIn(message.type, (WSMsgType.CLOSE, WSMsgType.CLOSED, WSMsgType.CLOSING))
        return ws.close_code

    async def test_a_session_and_its_pieces(self):
        await self.start()
        self.assertEqual(await self.status(f'piece/2632/{PIECE}'), 403)
        async with self.connect() as ws:
            self.assertEqual((await ws.receive()).data, REQUEST)
            await ws.send_bytes(RESPONSE)
            self.assertEqual((await ws.receive()).data, RESULT)
            await ws.send_bytes(SEALED)
            async with self.client.get(self.url + f'piece/2632/{PIECE}') as reply:
                self.assertEqual((reply.status, await reply.read()), (200, self.body))
                self.assertEqual(reply.headers['Cache-Control'], 'no-store')
        self.assertEqual(self.received, RESPONSE + SEALED)
        # The files come after the sign-out, so the place stays for a while.
        self.assertEqual(await self.status('list/2634/123456/789'), 200)
        self.assertEqual(self.asked[-1], '/depot/2634/manifest/123456/5/789')

    async def test_no_other_part_no_other_address(self):
        await self.start()
        async with self.connect() as ws:
            await ws.receive()
            before = len(self.asked)
            for name in (f'piece/2635/{PIECE}', f'piece/0730/{PIECE}', f'piece/730/{PIECE}', f'piece/2632/{PIECE.upper()}', f'piece/2632/{PIECE}0',
                         f'piece/2632/{PIECE[:-1]}', f'piece/2632/..%2F..%2Fx', f'piece/2632/{PIECE}/x', 'piece/2632/', 'list/2632/1', 'list/2632/1/x',
                         'list/2635/1/1', 'list/2632/' + '1' * 21 + '/1', f'piece/2632/{PIECE}%3Fx', 'piece/http:%2F%2F127.0.0.1%2F', ''):
                self.assertEqual(await self.status(name), 404, name)
            self.assertEqual(len(self.asked), before)

    async def test_only_the_sites_own_page(self):
        await self.start()
        async with self.connect() as ws, ClientSession() as other:
            await ws.receive()
            for headers in ({}, {'Origin': 'https://other.example'}, {'Origin': 'null'}, {'Sec-Fetch-Site': 'cross-site'}):
                for name in ('ready', f'piece/2632/{PIECE}', 'list/2632/1/1'):
                    async with other.get(self.url + name, headers=headers) as reply:
                        self.assertEqual(reply.status, 403, headers)
                with self.assertRaises(ClientError):
                    await other.ws_connect(self.url + 'session', headers=headers)

    async def test_a_page_that_does_not_seal_is_cut_off(self):
        await self.start()
        async with self.connect() as ws:
            await ws.receive()
            await ws.send_bytes(frame(SECRET))
            self.assertEqual(await self.closed(ws), steam_relay.NOT_SEALED)
        async with self.connect() as ws:
            await ws.receive()
            await ws.send_str(SECRET.decode())
            self.assertEqual(await self.closed(ws), steam_relay.NOT_SEALED)
        self.assertNotIn(SECRET, self.received)

    async def test_a_server_that_does_not_seal_is_not_passed_on(self):
        self.greeting = frame(old(1303, 1, 1, rest=b'c' * 16 + b'x' * 2000))
        await self.start()
        async with self.connect() as ws:
            self.assertEqual(await self.closed(ws), steam_relay.NO_SERVER)

    async def test_a_server_that_starts_another_way_is_cut_off(self):
        self.greeting = frame(old(1306, 1, 1, rest=b'c' * 16))
        await self.start()
        async with self.connect() as ws:
            self.assertEqual(await self.closed(ws), steam_relay.NOT_SEALED)

    async def test_too_much_and_too_long(self):
        await self.start()
        with patch.object(steam_relay, 'SESSION_UP', 1000):
            async with self.connect() as ws:
                await ws.receive()
                await ws.send_bytes(RESPONSE)
                for _ in range(30):
                    await ws.send_bytes(SEALED)
                self.assertEqual(await self.closed(ws), steam_relay.TOO_LONG)
        with patch.object(steam_relay, 'SESSION_LIFETIME', 0.2):
            async with self.connect() as ws:
                self.assertEqual(await self.closed(ws), steam_relay.TOO_LONG)

    async def test_the_places(self):
        await self.start(steam_downloads=1)
        with patch.object(steam_relay.SteamRelay, 'check', lambda self, request: setattr(
                self, 'person', lambda request: request.headers['Person']) or {}):
            def someone(name):
                return {'headers': {**PAGE, 'Person': name}}

            async def free(name):
                async with self.client.get(self.url + 'ready', **someone(name)) as reply:
                    return (await reply.json())['free']
            self.assertEqual((await free('a'), await free('b')), (True, True))
            async with self.connect(**someone('a')) as ws:
                await ws.receive()
                self.assertEqual((await free('a'), await free('b')), (True, False))
                async with self.connect(**someone('a')) as again:
                    self.assertEqual(await self.closed(again), steam_relay.ONE_EACH)
                async with self.connect(**someone('b')) as other:
                    self.assertEqual(await self.closed(other), steam_relay.FULL)
                self.assertEqual(await self.status(f'piece/2632/{PIECE}', **someone('b')), 403)
            self.assertFalse(await free('b'))
            with patch.object(steam_relay, 'PLACE_LINGER', -1):
                self.assertTrue(await free('b'))
                self.assertEqual(await self.status(f'piece/2632/{PIECE}', **someone('a')), 403)

    async def test_how_many_pieces_one_person_gets_at_once(self):
        gate = asyncio.Event()

        async def slow(request):
            await gate.wait()
            return await self.whole(request)
        await self.start()
        async with self.connect() as ws:
            await ws.receive()
            self.serve = slow
            waiting = [asyncio.create_task(self.status(f'piece/2632/{PIECE}')) for _ in range(steam_relay.PIECES_PER_PERSON)]
            await asyncio.sleep(0.3)
            self.assertEqual(await self.status(f'piece/2632/{PIECE}'), 429)
            gate.set()
            self.assertEqual(set(await asyncio.gather(*waiting)), {200})

    async def test_an_allowance_ends(self):
        with patch.object(steam_relay, 'PERSON_BURST', 40000), patch.object(steam_relay, 'PERSON_RATE', 0):
            await self.start()
            async with self.connect() as ws:
                await ws.receive()
                self.assertEqual([await self.status(f'piece/2632/{PIECE}') for _ in range(4)], [200, 200, 429, 429])

    async def test_bad_answers_of_a_file_server(self):
        await self.start()
        async with self.connect() as ws:
            await ws.receive()
            for body, status, headers, expected in ((b'x', 500, {}, 502), (b'x', 404, {}, 404), (b'x', 403, {}, 404), (b'', 200, {}, 502),
                                                    (b'x', 302, {'Location': 'http://127.0.0.1:9/'}, 502), (b'x', 200, {'Content-Encoding': 'gzip'}, 502),
                                                    (bytes(steam_relay.PIECE_LIMIT + 1), 200, {}, 502)):
                async def answer(request):
                    return web.Response(body=body, status=status, headers=headers)
                self.serve = answer
                self.assertEqual(await self.status(f'piece/2632/{PIECE}'), expected, (status, headers))

            async def cut(request):
                response = web.StreamResponse(headers={'Content-Length': '100000'})
                await response.prepare(request)
                await response.write(b'x' * 50000)
                request.transport.abort()
                return response
            self.serve = cut
            with self.assertRaises(ClientError):
                await self.status(f'piece/2632/{PIECE}')

    async def test_a_silent_server_is_left_for_the_next(self):
        silent = await asyncio.start_server(lambda reader, writer: writer.close(), '127.0.0.1', 0)
        self.addCleanup(silent.close)
        self.names.insert(0, f'127.0.0.1:{silent.sockets[0].getsockname()[1]}')
        await self.start()
        async with self.connect() as ws:
            self.assertEqual((await ws.receive()).data, REQUEST)

    async def test_nothing_is_said_about_a_player(self):
        with redirect_stdout(self.said), redirect_stderr(self.said):
            await self.start()
            async with self.connect() as ws:
                await ws.receive()
                await ws.send_bytes(frame(SECRET))
                await self.closed(ws)
            await self.status(f'piece/2632/{PIECE}')
        self.assertEqual(self.said.getvalue(), '')

    async def test_off_and_the_stand_in_only_at_home(self):
        await self.start(steam_downloads=0)
        for name in ('ready', f'piece/2632/{PIECE}', 'session'):
            self.assertEqual(await self.status(name), 404, name)
        with self.assertRaisesRegex(ValueError, 'loopback'):
            await relay.run(SimpleNamespace(
                bind='127.0.0.1', listen=0, origin='https://play.example', server=None, host_port=None, list_server=[], master=[('master.test', 20710)],
                local_cod2x_identity=None, download_base=None, forward_authorization=False, steam_downloads=1, steam_rate=1,
                steam_stand_in='http://127.0.0.1:9'))


if __name__ == '__main__':
    unittest.main()
