"""Loopback only. Exercise real relay WebSockets, UDP and binary voice payloads."""
import asyncio
from contextlib import AsyncExitStack, suppress
from pathlib import Path
import socket
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from aiohttp import ClientSession, UnixConnector, WSServerHandshakeError, web

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import game_relay as relay

LOCAL = '127.0.0.1'
ORIGIN = 'http://127.0.0.1:18743'
VOICE = relay.OOB + b'v\0'
# Include NUL, spaces and high bytes so text processing cannot pass.
FRAME = bytes(range(62))
CLIENT = VOICE + struct.pack('<HB', 200, 10) + (bytes([len(FRAME)]) + FRAME) * 10
SERVER = VOICE + bytes([40]) + b''.join(bytes([i, len(FRAME)]) + FRAME for i in range(40))


class LoopbackRelay(unittest.IsolatedAsyncioTestCase):
    async def start_relay(self, helper=None):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind((LOCAL, 0))
            port = sock.getsockname()[1]
        self.address = socket.inet_aton(LOCAL) + struct.pack('!H', port)
        args = SimpleNamespace(bind=LOCAL, listen=0, origin=ORIGIN, server=LOCAL,
                               host_bind=LOCAL, host_port=port, port=port,
                               list_server=[], master=[], local_cod2x_identity=helper,
                               download_base=None, forward_authorization=False)
        self.url = await self.listen(args, web.TCPSite)
        self.http = ClientSession()
        self.addAsyncCleanup(self.http.close)

    async def listen(self, args, site_type):
        ready = asyncio.get_running_loop().create_future()
        start = site_type.start

        async def report(site):
            await start(site)
            ready.set_result(site.name)

        with patch.object(site_type, 'start', report):
            self.task = asyncio.create_task(relay.run(args))
            self.addAsyncCleanup(self.stop)
            done, _ = await asyncio.wait([ready, self.task], timeout=3,
                                         return_when=asyncio.FIRST_COMPLETED)
            if self.task in done:
                await self.task
            self.assertIn(ready, done)
            return ready.result()

    async def stop(self):
        self.task.cancel()
        with suppress(asyncio.CancelledError):
            await self.task


class LocalIdentity(LoopbackRelay):
    async def test_only_the_local_cod2x_route_receives_the_identity(self):
        value = 'a' * 32

        async def communicate():
            return value.encode(), None

        provider = SimpleNamespace(communicate=communicate, returncode=0)
        with patch.object(asyncio, 'create_subprocess_exec', return_value=provider):
            await self.start_relay('test-helper')
            for protocol in ('cod2.route.v1', 'cod2x.local.route.v1'):
                async with self.http.ws_connect(self.url+'/route', origin=ORIGIN, protocols=[protocol]) as ws:
                    self.assertEqual(ws.protocol, protocol)
                    if protocol == 'cod2x.local.route.v1':
                        self.assertEqual(await asyncio.wait_for(ws.receive_str(), 2), value)
                    else:
                        with self.assertRaises(asyncio.TimeoutError):
                            await asyncio.wait_for(ws.receive(), .2)


@unittest.skipUnless(sys.platform != 'win32' and hasattr(socket, 'AF_UNIX'), 'Unix proxy socket')
class ProxyRelay(LoopbackRelay):
    async def asyncSetUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / 'relay.sock'
        self.origin = 'https://play.example.org'
        self.args = SimpleNamespace(proxy_socket=str(self.path), origin=self.origin,
                                    bind=LOCAL, listen=0, server=LOCAL, port=28960,
                                    host_port=None, list_server=[], master=[], local_cod2x_identity=None,
                                    download_base=None, forward_authorization=False)

    async def start_proxy(self):
        await self.listen(self.args, web.SockSite)
        self.assertTrue(self.path.is_socket())
        self.assertEqual(self.path.stat().st_mode & 0o777, 0o660)
        self.http = ClientSession(connector=UnixConnector(path=str(self.path), limit=130))
        self.addAsyncCleanup(self.http.close)

    def connect(self, *addresses):
        return self.http.ws_connect('http://localhost/route', origin=self.origin,
                                    protocols=['cod2.route.v1'],
                                    headers=[('X-Real-IP', address) for address in addresses])

    async def test_proxy_counts_each_address_and_releases_slots(self):
        await self.start_proxy()
        async with AsyncExitStack() as stack:
            for _ in range(8):
                await stack.enter_async_context(self.connect('192.0.2.1'))
            for address in ('192.0.2.2', '2001:db8::1'):
                other = await stack.enter_async_context(self.connect(address))
                self.assertEqual(other.protocol, 'cod2.route.v1')
            for address in ('192.0.2.1', '::ffff:192.0.2.1'):
                with self.assertRaises(WSServerHandshakeError) as refused:
                    await self.connect(address)
                self.assertEqual(refused.exception.status, 429)
        async with self.connect('192.0.2.1') as again:
            self.assertEqual(again.protocol, 'cod2.route.v1')
        await self.stop()
        self.assertFalse(self.path.exists())

    async def test_proxy_keeps_the_shared_limit(self):
        await self.start_proxy()
        async with AsyncExitStack() as stack:
            for index in range(128):
                await stack.enter_async_context(self.connect(f'192.0.2.{1 + index // 8}'))
            with self.assertRaises(WSServerHandshakeError) as refused:
                await self.connect('192.0.2.17')
            self.assertEqual(refused.exception.status, 429)

    async def test_proxy_requires_one_address(self):
        await self.start_proxy()
        for headers in [(), ('unknown',), ('192.0.2.1', '192.0.2.2'), ('192.0.2.1, 192.0.2.2',)]:
            with self.assertRaises(WSServerHandshakeError) as refused:
                await self.connect(*headers)
            self.assertEqual(refused.exception.status, 400)

    async def test_private_socket_never_replaces_existing_file(self):
        self.path.write_text('occupied')
        with self.assertRaises((OSError, ValueError)):
            await asyncio.wait_for(relay.run(self.args), 2)
        self.assertEqual(self.path.read_text(), 'occupied')

    async def test_private_socket_requires_restricted_directory(self):
        self.path.parent.chmod(0o755)
        with self.assertRaises(ValueError):
            await asyncio.wait_for(relay.run(self.args), 2)
        self.assertFalse(self.path.exists())

    async def test_proxy_cannot_enable_local_modes(self):
        for name, value in [('host_port', 28960), ('public_downloads', True),
                            ('local_cod2x_identity', 'unused'), ('origin', ORIGIN)]:
            args = SimpleNamespace(**vars(self.args))
            setattr(args, name, value)
            with self.subTest(name=name), self.assertRaises(ValueError):
                await asyncio.wait_for(relay.run(args), 2)
            self.assertFalse(self.path.exists())


class VoiceRelay(LoopbackRelay):
    async def asyncSetUp(self):
        await self.start_relay()

    async def test_relay_delay_does_not_query_the_directory(self):
        with patch.object(relay.ServerDirectory, 'refresh') as refresh:
            async with self.http.get(self.url+'/ping', headers={'Origin': ORIGIN}) as response:
                self.assertEqual(response.status, 204)
                self.assertEqual(response.headers['Access-Control-Allow-Origin'], ORIGIN)
                self.assertEqual(response.headers['Cache-Control'], 'no-store')
                self.assertEqual(await response.read(), b'')
            async with self.http.get(self.url+'/ping', headers={'Origin': 'https://other.invalid'}) as response:
                self.assertEqual(response.status, 403)
            refresh.assert_not_called()

    async def test_cached_host_page_releases_only_its_match(self):
        first = self.url + '/host?match=65e63482-b60b-4444-a6c8-884bbb68eb41'
        second = self.url + '/host?match=d771be82-f599-451c-8a69-fff753772e15'
        headers = {'Origin': ORIGIN}
        async with self.http.ws_connect(first, origin=ORIGIN, protocols=['cod2.host.v1']) as host:
            async with self.http.post(first, headers=headers) as response:
                self.assertEqual(response.status, 204)
                self.assertEqual(response.headers['Access-Control-Allow-Origin'], ORIGIN)
            # The worker may still finish its final frame during the grace period.
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
                peer.setblocking(False)
                peer.sendto(b'last', (LOCAL, struct.unpack('!H', self.address[4:])[0]))
                frame = await asyncio.wait_for(host.receive_bytes(), 2)
                self.assertEqual(frame[6:], b'last')
                await host.send_bytes(frame[:6] + b'done')
                self.assertEqual(await asyncio.wait_for(
                    asyncio.get_running_loop().sock_recv(peer, 32), 2), b'done')
            await asyncio.wait_for(host.receive(), 3)
            self.assertTrue(host.closed)
        async with self.http.ws_connect(second, origin=ORIGIN, protocols=['cod2.host.v1']) as host:
            async with self.http.post(first, headers=headers) as response:
                self.assertEqual(response.status, 204)
            async with self.http.post(second, headers={'Origin': 'https://other.invalid'}) as response:
                self.assertEqual(response.status, 403)
            with self.assertRaises(asyncio.TimeoutError):
                await asyncio.wait_for(host.receive(), 1.25)

    async def test_full_size_game_datagram_keeps_socket_open(self):
        async with self.http.ws_connect(self.url+'/host', origin=ORIGIN, protocols=['cod2.host.v1']) as host:
            for path, protocol, header in [('/route', 'cod2.route.v1', self.address),
                                           ('/game', 'cod2.game.v1', b'')]:
                with self.subTest(path=path):
                    async with self.http.ws_connect(self.url+path, origin=ORIGIN, protocols=[protocol]) as client:
                        for data in (bytes(range(256)) * 8, b'next packet'):
                            await client.send_bytes(header + data)
                            frame = await host.receive_bytes(timeout=2)
                            self.assertEqual(frame[6:], data)
                            await host.send_bytes(frame)
                            self.assertEqual(await client.receive_bytes(timeout=2), header + data)

    async def exchange(self, path, protocol, header):
        async with self.http.ws_connect(self.url+'/host', origin=ORIGIN, protocols=['cod2.host.v1']) as host, \
                self.http.ws_connect(self.url+path, origin=ORIGIN, protocols=[protocol]) as client:
            # A normal game datagram follows each burst to expose silent drops
            # without relying on the absence of a reply during a fixed wait.
            marker = b'\x11\x00\x00\x00test'
            for data in [VOICE, CLIENT[:-1], CLIENT + b'x', CLIENT, marker]:
                await client.send_bytes(header + data)
            arrival = await host.receive_bytes(timeout=2)
            peer = arrival[:6]
            self.assertEqual(arrival[6:], CLIENT)
            self.assertEqual(await host.receive_bytes(timeout=2), peer + marker)
            self.assertGreater(len(SERVER), 2048)
            if header:
                for invalid in [SERVER[:-1], SERVER+b'x', b'z'*len(SERVER)]:
                    await host.send_bytes(peer + invalid)
            for data in [SERVER, marker]:
                await host.send_bytes(peer + data)
            self.assertEqual(await client.receive_bytes(timeout=2), header + SERVER)
            self.assertEqual(await client.receive_bytes(timeout=2), header + marker)

    async def test_full_server_roster_on_directory_route(self):
        # Both editions can advertise protocol 118. The launcher needs the
        # version from status even when a long player list follows it.
        roster = b''.join(b'105 124 "PlayerNumber%02dABCD"\n' % i for i in range(63))
        fields = br'\protocol\118\shortversion\1.4.6.8\sv_hostname\Maple\sv_maxclients\64'
        fields += br'\mapname\mp_brecourt\g_gametype\tdm\sv_privateclients\0\sv_pure\1'
        fields += br'\sv_allowDownload\1\sv_voice\1\sv_maxRate\25000\scr_friendlyfire\0'
        fields += br'\scr_tdm_timelimit\30\scr_tdm_scorelimit\300\gamename\Call of Duty 2'
        async with self.http.ws_connect(self.url+'/host', origin=ORIGIN, protocols=['cod2.host.v1']) as host, \
                self.http.ws_connect(self.url+'/route', origin=ORIGIN, protocols=['cod2.route.v1']) as client:
            for suffix, echo in [(b' 1234abcd', br'\challenge\1234abcd'), (b'', b'')]:
                request = relay.OOB + b'getstatus' + suffix
                response = relay.OOB + b'statusResponse\n' + fields + echo + b'\n' + roster
                self.assertGreater(len(response), 2048)
                await client.send_bytes(self.address + request)
                frame = await host.receive_bytes(timeout=2)
                self.assertEqual(frame[6:], request)
                peer = frame[:6]
                if echo:
                    await host.send_bytes(peer + response.replace(echo, br'\challenge\late'))
                await host.send_bytes(peer + response)
                await host.send_bytes(peer + response)
                await host.send_bytes(peer + b'end')
                self.assertEqual(await client.receive_bytes(timeout=2), self.address + response)
                self.assertEqual(await client.receive_bytes(timeout=2), self.address + b'end')

    async def test_directory_routes_only_to_the_listed_port(self):
        async with self.http.ws_connect(self.url+'/host', origin=ORIGIN, protocols=['cod2.host.v1']) as host, \
                self.http.ws_connect(self.url+'/route', origin=ORIGIN, protocols=['cod2.route.v1']) as client:
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as unlisted:
                unlisted.bind((LOCAL, 0))
                unlisted.setblocking(False)
                other = self.address[:4] + struct.pack('!H', unlisted.getsockname()[1])
                await client.send_bytes(other + relay.OOB + b'getinfo test')
                await client.send_bytes(self.address + relay.OOB + b'unknown')
                # A valid request and reply finish the round trip before we check
                # the other socket. No timed wait for a missing datagram.
                request = relay.OOB + b'getchallenge'
                await client.send_bytes(self.address + request)
                frame = await host.receive_bytes(timeout=2)
                self.assertEqual(frame[6:], request)
                reply = relay.OOB + b'challengeResponse 42'
                await host.send_bytes(frame[:6] + reply)
                self.assertEqual(await client.receive_bytes(timeout=2), self.address + reply)
                with self.assertRaises(BlockingIOError):
                    unlisted.recv(2048)

    async def test_game_socket_limit_per_peer(self):
        async with AsyncExitStack() as stack:
            for _ in range(8):
                await stack.enter_async_context(self.http.ws_connect(
                    self.url+'/route', origin=ORIGIN, protocols=['cod2.route.v1']))
            with self.assertRaises(WSServerHandshakeError) as refused:
                await stack.enter_async_context(self.http.ws_connect(
                    self.url+'/game', origin=ORIGIN, protocols=['cod2.game.v1'],
                    headers={'X-Real-IP': '192.0.2.2'}))
            self.assertEqual(refused.exception.status, 429)
        async with self.http.ws_connect(self.url+'/game', origin=ORIGIN, protocols=['cod2.game.v1']) as game:
            self.assertEqual(game.protocol, 'cod2.game.v1')

    async def test_directory_route(self):
        await self.exchange('/route', 'cod2.route.v1', self.address)

    async def test_fixed_game(self):
        await self.exchange('/game', 'cod2.game.v1', b'')


class GameBudget(unittest.TestCase):
    def test_game_packet_and_byte_limits_reset_independently_per_connection(self):
        for size, limit in [(64, 400), (2048, 128)]:
            with self.subTest(size=size):
                budget = relay.GamePacketBudget()
                for _ in range(limit):
                    self.assertTrue(budget.accepts(bytes(size), 10))
                self.assertFalse(budget.accepts(b'x', 10.999))
                self.assertTrue(relay.GamePacketBudget().accepts(bytes(size), 10.999))
                self.assertTrue(budget.accepts(bytes(size), 11))

    def test_queries_share_a_limit_but_do_not_crowd_out_game_updates(self):
        budget = relay.GamePacketBudget()
        for packet in [b'', bytes(2049)]:
            self.assertFalse(budget.accepts(packet, 10))
        for command in [b'getinfo test', b'getstatus', b'getchallenge', b'connect'] * 8:
            self.assertTrue(budget.accepts(relay.OOB + command, 10))
        self.assertFalse(budget.accepts(relay.OOB + b'getinfo test', 10.999))
        self.assertTrue(budget.accepts(bytes(1200), 10.999))
        self.assertTrue(budget.accepts(relay.OOB + b'getchallenge', 11))


class VoiceBudget(unittest.TestCase):
    def test_frame_boundaries(self):
        for packet, from_server in [(CLIENT, False), (SERVER, True)]:
            self.assertTrue(relay.voice_packet(packet, from_server=from_server))
            for end in range(len(packet)):
                self.assertFalse(relay.voice_packet(packet[:end], from_server=from_server), end)
            self.assertFalse(relay.voice_packet(packet+b'x', from_server=from_server))
        sample = bytes([63, 255]) + bytes(range(255))
        self.assertTrue(relay.voice_packet(VOICE + bytes([1]) + sample, from_server=True))
        for bad in [bytes([1, 64]) + sample[1:], bytes([41]) + sample*41, bytes([1, 0, 0])]:
            self.assertFalse(relay.voice_packet(VOICE + bad, from_server=True))

    def test_allowed_frames_and_existing_limits(self):
        budget = relay.GamePacketBudget()
        for i in range(32):
            self.assertTrue(budget.accepts(CLIENT, 10))
        self.assertFalse(budget.accepts(CLIENT, 10))
        self.assertTrue(budget.accepts(CLIENT, 11))
        self.assertTrue(budget.accepts(VOICE+b'\x00\x00\x01\x01\x00', 11))
        for bad in [VOICE, CLIENT[:-1], CLIENT+b'x', CLIENT.replace(b'v\0', b'V\0', 1),
                    VOICE+b'\x00\x00\x00', VOICE+b'\x00\x00\x01\x00',
                    VOICE+b'\x00\x00\x0b'+b'\x01x'*11, SERVER, relay.OOB+b'unknown']:
            self.assertFalse(budget.accepts(bad, 11))
        self.assertFalse(budget.accepts(b'x'*2049, 11))
        self.assertTrue(budget.accepts(relay.OOB+b'getinfo test', 11))


if __name__ == '__main__':
    unittest.main()
