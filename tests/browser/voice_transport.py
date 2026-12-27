"""Loopback only. Exercise real relay WebSockets, UDP and binary voice payloads."""
import asyncio
import gc
import hashlib
import io
import json
import logging
from contextlib import AsyncExitStack, redirect_stdout, suppress
from pathlib import Path
import signal
import re
import socket
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from aiohttp import ClientError, ClientSession, UnixConnector, WSMsgType, WSServerHandshakeError, web

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import game_relay as relay
import match_files
import relay_counts
import server_directory
import site_server

LOCAL = '127.0.0.1'
ORIGIN = 'http://127.0.0.1:18743'
VOICE = relay.OOB + b'v\0'


def shown(key):
    """How the game shows its key to the key server: with the hash that a server will ask about."""
    return relay.OOB + b'getKeyAuthorize 0 ' + key + b' PB ' + relay.game_messages.key_hash(key)


# Include NUL, spaces and high bytes so text processing cannot pass.
FRAME = bytes(range(62))
CLIENT = VOICE + struct.pack('<HB', 200, 10) + (bytes([len(FRAME)]) + FRAME) * 10
SERVER = VOICE + bytes([40]) + b''.join(bytes([i, len(FRAME)]) + FRAME for i in range(40))


# Where a game leaves its goodbye.
KEEPER = socket.inet_aton('192.0.2.4') + b'\0\1'


def udp_socket():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setblocking(False)
    sock.bind((LOCAL, 0))
    return sock


def free_port():
    with udp_socket() as sock:
        return sock.getsockname()[1]


def engine_heartbeats():
    """The two datagrams as the engine's own source builds them."""
    source = (Path(__file__).resolve().parents[2] / 'src/PC/server_mp')
    master = (source / 'sv_main_pc_mp.c').read_text()
    form = re.search(r'va\("(heartbeat %s)\\n", hbname\)', master)[1]
    # export-begin: codx
    own = re.search(r'va\("(heartbeat %s)\\n", name\)', (source / 'cod2x_server.c').read_text())[1]
    assert form == own
    # export-end
    alive = re.search(r'SV_MasterHeartbeat\("([^"]+)"\);', (source / 'sv_main_mp.c').read_text())[1]
    ended = re.search(r'SV_MasterHeartbeat\("([^"]+)"\);', master)[1]
    return [relay.OOB + (form % name).encode() + b'\n' for name in (alive, ended)]


class LoopbackRelay(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        # Test players that are gone need no time to answer.
        waits = patch.object(relay, 'GOODBYE', .1)
        waits.start()
        self.addCleanup(waits.stop)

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
            self.stopping = asyncio.Event()
            self.task = asyncio.create_task(relay.run(args, stop=self.stopping))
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

    async def test_proxy_stop_is_queued_until_socket_cleanup(self):
        loop = asyncio.get_running_loop()
        start = web.SockSite.start

        async def stop_after_start(site):
            await start(site)
            self.assertTrue(self.path.is_socket())
            signum, stop = register.call_args.args
            self.assertEqual(signum, signal.SIGTERM)
            loop.call_soon(stop)
            loop.call_soon(stop)

        with patch.object(loop, 'add_signal_handler') as register, \
                patch.object(loop, 'remove_signal_handler') as remove, \
                patch.object(web.SockSite, 'start', stop_after_start):
            await asyncio.wait_for(relay.run_cli(self.args), 2)
        remove.assert_called_once_with(signal.SIGTERM)
        self.assertFalse(self.path.exists())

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

    async def availability(self, address, forward, expected):
        self.args.browser_matches = address
        self.args.match_ports = [free_port()]
        self.args.forward_authorization = forward
        await self.start_proxy()
        headers = {'X-Real-IP': '192.0.2.1'}
        async with self.http.head('http://localhost/match', headers=headers) as reply:
            self.assertEqual(reply.status, expected)
            self.assertEqual(reply.headers.get('X-CoD2-Matches'), '1' if expected == 204 else None)
            self.assertEqual(await reply.read(), b'')
        if address:
            async with self.http.head('http://localhost/match',
                                      headers={**headers, 'Origin': 'https://other.invalid'}) as reply:
                self.assertEqual(reply.status, 403)

    async def test_hosting_available_without_opening_a_room(self):
        await self.availability('198.51.100.1', True, 204)

    async def test_discovery_only_is_not_advertised_as_playable(self):
        await self.availability('198.51.100.1', False, 404)

    async def test_normal_directory_does_not_offer_rooms(self):
        await self.availability(None, True, 404)

    def match_socket(self, path, *, origin=None, protocol=None, person='192.0.2.1'):
        protocol = protocol or ('cod2.host.v1' if path.startswith('match') else 'cod2.route.v1')
        return self.http.ws_connect('http://localhost/' + path, origin=origin or self.origin,
                                    protocols=[protocol], headers={'X-Real-IP': person})

    async def start_matches(self, *, ports=8, authority=True, announce=()):
        """Hosting on this machine only. The key server and the masters are sockets of this test."""
        loop = asyncio.get_running_loop()
        self.args.browser_matches = LOCAL
        self.args.match_ports = [free_port() for _ in range(ports)]
        self.args.announce = announce
        self.authority = udp_socket()
        self.addCleanup(self.authority.close)
        if authority:
            self.args.forward_authorization = True
        service = patch.object(relay, 'HOST_AUTHORITY', self.authority.getsockname())
        service.start()
        self.addCleanup(service.stop)
        await self.start_proxy()
        self.loop = loop

    async def open_match(self, stack, options='', **person):
        host = await stack.enter_async_context(self.match_socket('match' + options, **person))
        reply = await host.receive_json(timeout=2)
        self.assertEqual(set(reply), {'address', 'listed'} | ({'files'} if getattr(self.args, 'server_downloads', False) else set()))
        host.files = reply.get('files')
        ip, port = reply['address'].split(':')
        self.assertEqual(ip, LOCAL)
        self.assertIn(int(port), self.args.match_ports)
        return host, (ip, int(port))

    async def show_key(self, key, person='192.0.2.9'):
        """What the game does before it asks a server to be let in. Gives that question."""
        packet = shown(key)
        async with self.match_socket('authorize', protocol='cod2.auth.v1', person=person) as ws:
            await ws.send_bytes(packet)
            self.assertEqual((await self.receive(self.authority))[0], packet)
        return b'getchallenge 0 "' + relay.game_messages.key_hash(key) + b'"'

    async def join_match(self, stack, host, match, person='192.0.2.9'):
        """A browser player on the ordinary route, let in by the host's game."""
        guest = await stack.enter_async_context(self.connect(person))
        server = relay.BrowserMatch.header(match)
        for question, answer in ((await self.show_key(b'BROWSERTESTKEY01', person), b'challengeResponse -77'),
                                 (b'connect "\\name\\a\\challenge\\-77\\qport\\1"', b'connectResponse')):
            await guest.send_bytes(server + relay.OOB + question)
            frame = await host.receive_bytes(timeout=2)
            self.assertEqual(frame[6:], relay.OOB + question)
            await host.send_bytes(frame[:6] + relay.OOB + answer)
            self.assertEqual(await guest.receive_bytes(timeout=2), server + relay.OOB + answer)
        guest.place = await self.place(guest)
        return guest

    async def place(self, player):
        """The word that brings this player's page back after its line broke."""
        word = json.loads(await player.receive_str(timeout=2))['place']
        self.assertRegex(word, '^[0-9a-f]{32}$')
        return word

    async def receive(self, sock):
        return await asyncio.wait_for(self.loop.sock_recvfrom(sock, 65535), 2)

    async def become_player(self, host, sock, match):
        """The game's own steps: ask, get the number, repeat it."""
        await self.loop.sock_sendto(sock, relay.OOB + b'getchallenge', match)
        frame = await host.receive_bytes(timeout=2)
        self.assertEqual(frame[6:], relay.OOB + b'getchallenge')
        await host.send_bytes(frame[:6] + relay.OOB + b'challengeResponse -77')
        self.assertEqual((await self.receive(sock))[0], relay.OOB + b'challengeResponse -77')
        await self.loop.sock_sendto(sock, relay.OOB + b'connect "\\name\\a\\challenge\\-77\\qport\\1"', match)
        self.assertTrue((await host.receive_bytes(timeout=2))[6:].startswith(relay.OOB + b'connect'))
        return frame[:6]

    async def test_a_native_player_joins_by_address_and_keeps_that_address(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            with udp_socket() as player, udp_socket() as other:
                address = await self.become_player(host, player, match)
                self.assertEqual(address, relay.BrowserMatch.header(player.getsockname()))
                for payload in (b'\1\0\0\0update', CLIENT, bytes(2048)):
                    await self.loop.sock_sendto(player, payload, match)
                    self.assertEqual(await host.receive_bytes(timeout=2), address + payload)
                for payload in (b'snapshot', SERVER, bytes(2048)):
                    await host.send_bytes(address + payload)
                    data, sender = await self.receive(player)
                    self.assertEqual((data, sender), (payload, match))
                # A game packet from somebody who never joined stays outside.
                await self.loop.sock_sendto(other, b'\1\0\0\0update', match)
                await self.loop.sock_sendto(other, relay.OOB + b'getinfo x', match)
                self.assertEqual((await host.receive_bytes(timeout=2))[6:], relay.OOB + b'getinfo x')

    async def test_anybody_may_ask_and_nobody_may_administer(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            with udp_socket() as visitor, udp_socket() as player:
                address = await self.become_player(host, player, match)
                refused = [b'rcon password status', b'RCON password status', b' rcon password', b'"rcon" password',
                           b'ipAuthorize 1 accept', b'getIpResponse 192.0.2.1', b'updateResponse x', b'pb_test',
                           b'disconnect', b'heartbeat x']
                for sock in (visitor, player):
                    for command in refused:
                        await self.loop.sock_sendto(sock, relay.OOB + command, match)
                await self.loop.sock_sendto(visitor, relay.OOB + b'getstatus check', match)
                frame = await host.receive_bytes(timeout=2)
                self.assertEqual(frame[6:], relay.OOB + b'getstatus check')
                await self.loop.sock_sendto(player, relay.OOB + b'getstatus', match)
                self.assertEqual(await host.receive_bytes(timeout=2), address + relay.OOB + b'getstatus')
                roster = relay.OOB + b'statusResponse\n\\challenge\\check\n' + b'0 50 "player"\n' * 200
                self.assertGreater(len(roster), 2048)
                await host.send_bytes(frame[:6] + roster)
                self.assertEqual((await self.receive(visitor))[0], roster)

    async def test_a_host_reaches_only_who_wrote_to_its_own_match(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            other, elsewhere = await self.open_match(stack)
            self.assertNotEqual(match, elsewhere)
            with udp_socket() as player, udp_socket() as bystander:
                address = await self.become_player(host, player, match)
                await other.send_bytes(address + b'from the wrong match')
                await host.send_bytes(relay.BrowserMatch.header(bystander.getsockname()) + b'unasked')
                await host.send_bytes(b'wrong!' + b'nowhere')
                await host.send_bytes(address + b'x' * 2049)
                await host.send_bytes(address + b'live')
                self.assertEqual(await self.receive(player), (b'live', match))
                with self.assertRaises(BlockingIOError):
                    bystander.recvfrom(100)

    async def test_the_key_check_covers_every_address_on_the_port_and_no_other(self):
        await self.start_matches()
        service = relay.HOST_AUTH_ADDRESS
        request = relay.OOB + b'getIpAuthorize -123 127.0.0.1 "" 0'
        reply = relay.OOB + b'ipAuthorize -123 accept test-only'
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            with udp_socket() as player:
                await self.loop.sock_sendto(player, relay.OOB + b'getchallenge', match)
                await host.receive_bytes(timeout=2)
                await host.send_bytes(service + relay.OOB + b'getinfo test')
                await host.send_bytes(service + request.replace(b'127.0.0.1', b'127.0.0.9'))
                await host.send_bytes(service + request)
                self.assertEqual(await self.receive(self.authority), (request, match))
                await self.loop.sock_sendto(self.authority, reply.replace(b'-123', b'-124'), match)
                await self.loop.sock_sendto(self.authority, relay.OOB + b'getinfo x', match)
                # Only the key server's own address can answer.
                await self.loop.sock_sendto(player, reply, match)
                await self.loop.sock_sendto(self.authority, reply, match)
                self.assertEqual(await host.receive_bytes(timeout=2), service + reply)

    async def asked_about(self, host, match, frame, tag, key_hash, answer):
        """The host's game asks the key server about the player of this packet. What the game hears."""
        service = relay.HOST_AUTH_ADDRESS
        question = relay.OOB + b'getIpAuthorize %s %s "" 0' % (tag, socket.inet_ntoa(frame[:4]).encode())
        if key_hash:
            question += b' PB "%s"' % key_hash
        await host.send_bytes(service + question)
        self.assertEqual(await self.receive(self.authority), (question, match))
        await self.loop.sock_sendto(self.authority, relay.OOB + b'ipAuthorize %s %s' % (tag, answer), match)
        heard = await host.receive_bytes(timeout=2)
        self.assertTrue(heard.startswith(service + relay.OOB + b'ipAuthorize ' + tag + b' '))
        return heard[len(service + relay.OOB + b'ipAuthorize ' + tag + b' '):]

    async def key_server(self, address, **more):
        text = '%s:%d' % address
        async with self.http.post('http://localhost/servers?keys', data=text.encode(),
                                  headers={'Origin': self.origin, 'X-Real-IP': '192.0.2.9', **more}) as reply:
            self.assertEqual(reply.status, 200)
            return await reply.json()

    async def test_a_page_learns_that_the_key_server_keeps_players_out_of_a_match(self):
        await self.start_matches()
        question = relay.OOB + b'getIpAuthorize %d 127.0.0.1 "" 0'
        silent, answers = {'keyServer': 'silent'}, {'keyServer': 'answers'}
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            other, quiet = await self.open_match(stack, person='192.0.2.2')
            modern, extended = await self.open_match(stack, '?edition=cod2x', person='192.0.2.3')
            with udp_socket() as player, patch.object(relay, 'KEY_SERVER_PATIENCE', 0):
                for page, address in ((host, match), (modern, extended)):
                    await self.loop.sock_sendto(player, relay.OOB + b'getchallenge', address)
                    await page.receive_bytes(timeout=2)
                    for tag in range(3):
                        self.assertEqual(await self.key_server(address), answers if page is host else {})
                        await page.send_bytes(relay.HOST_AUTH_ADDRESS + question % tag)
                        await self.receive(self.authority)
                self.assertEqual(await self.key_server(match), silent)
                # Another match, whose game asked nothing. One that lets players in without the key server.
                self.assertEqual(await self.key_server(quiet), answers)
                self.assertEqual(await self.key_server(extended), {})
                # A server that is no match of this site is not asked anything, whoever wants to know.
                with udp_socket() as elsewhere:
                    self.assertEqual(await self.key_server(elsewhere.getsockname()), {})
                    with self.assertRaises(BlockingIOError):
                        elsewhere.recvfrom(100)
                async with self.http.post('http://localhost/servers?keys', data=b'127.0.0.1:1',
                                          headers={'Origin': 'https://other.invalid', 'X-Real-IP': '192.0.2.9'}) as reply:
                    self.assertEqual(reply.status, 403)
                # The answer comes after all.
                await self.loop.sock_sendto(self.authority, relay.OOB + b'ipAuthorize 2 accept KEY_IS_GOOD 7', match)
                await host.receive_bytes(timeout=2)
                self.assertEqual(await self.key_server(match), answers)

    async def test_nobody_waits_for_the_key_server_without_the_key_check(self):
        await self.start_matches(authority=False)
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            self.assertEqual(await self.key_server(match), {})

    async def test_a_ban_in_the_original_game_meets_one_browser_player_and_no_other(self):
        await self.start_matches()
        keys, yes = (b'BROWSERTESTKEY01', b'BROWSERTESTKEY02'), b'accept KEY_IS_GOOD 4711'
        hashes = [relay.game_messages.key_hash(key) for key in keys]
        self.assertEqual(hashes[0], b'7e3a57737a63f8e04d060cebec18fe1d')
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            server = relay.BrowserMatch.header(match)
            guests = [await stack.enter_async_context(self.connect(person)) for person in ('192.0.2.9', '192.0.2.10')]
            questions = [await self.show_key(key, person) for key, person in zip(keys, ('192.0.2.9', '192.0.2.10'))]
            # Both in the same moment. The key server has one number for both.
            await asyncio.gather(*(guest.send_bytes(server + relay.OOB + question)
                                   for guest, question in zip(guests, questions)))
            frames = {frame[6:]: frame for frame in [await host.receive_bytes(timeout=2) for _ in guests]}
            first, second = (frames[relay.OOB + question] for question in questions)
            self.assertEqual(first[:4], second[:4])
            numbers = [await self.asked_about(host, match, frame, tag, key_hash, yes)
                       for frame, tag, key_hash in zip((first, second), (b'-5', b'6'), hashes)]
            self.assertEqual(len(set(numbers)), 2)
            for number in numbers:
                self.assertRegex(number, br'^accept KEY_IS_GOOD [1-9][0-9]{0,9}$')
                self.assertLess(int(number.split()[-1]), 2 ** 31)
            # Its no stays as it is, and so does a yes about a hash that no player here showed.
            self.assertEqual(await self.asked_about(host, match, first, b'7', hashes[0], b'deny BANNED_CDKEY 4711'),
                             b'deny BANNED_CDKEY 4711')
            for key_hash in (b'0' * 32, None):
                self.assertEqual(await self.asked_about(host, match, first, b'8', key_hash, yes), yes)
            # The same player with a cleared site, from another address, and with a word missing in the answer.
            again = await stack.enter_async_context(self.connect('192.0.2.77'))
            await again.send_bytes(server + relay.OOB + await self.show_key(keys[0], '192.0.2.77'))
            third = await host.receive_bytes(timeout=2)
            for answer in (yes, b'accept'):
                self.assertEqual(await self.asked_about(host, match, third, b'9', hashes[0], answer), numbers[0])

    async def test_a_browser_player_cannot_ask_a_match_with_another_key_or_none(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            server = relay.BrowserMatch.header(match)
            honest = await self.show_key(b'BROWSERTESTKEY02', '192.0.2.10')
            own = await self.show_key(b'BROWSERTESTKEY01')
            guest = await stack.enter_async_context(self.connect('192.0.2.9'))
            await guest.send_bytes(server + relay.OOB + own)
            self.assertEqual((await host.receive_bytes(timeout=2))[6:], relay.OOB + own)
            with patch.object(relay, 'KEY_WAIT', 0):
                for question in (honest, b'getchallenge', b'GetChallenge', b'getchallenge\n', b'getchallenge 0 ""',
                                 b'getchallenge 0 "' + b'0' * 32 + b'"', own.upper(), own + b' 1', own[:-1]):
                    for _ in range(2):
                        await guest.send_bytes(server + relay.OOB + question)
                    self.assertEqual(await guest.receive_bytes(timeout=2), server + relay.OOB + relay.NO_KEY, question)
                    await guest.send_bytes(server + relay.OOB + b'getinfo x')
                    self.assertEqual((await host.receive_bytes(timeout=2))[6:], relay.OOB + b'getinfo x', question)

    async def test_nobody_can_join_without_the_key_check(self):
        await self.start_matches(authority=False)
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            with udp_socket() as visitor:
                for command in (b'getchallenge', b'connect test-only', b'getinfo check'):
                    await self.loop.sock_sendto(visitor, relay.OOB + command, match)
                self.assertEqual((await host.receive_bytes(timeout=2))[6:], relay.OOB + b'getinfo check')

    async def test_a_browser_player_joins_an_unlisted_match_by_its_address(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            server = relay.BrowserMatch.header(match)
            visitor = await stack.enter_async_context(self.connect('192.0.2.9'))
            await visitor.send_bytes(b'wrong!' + relay.OOB + b'getinfo no')
            await visitor.send_bytes(server + relay.OOB + b'getinfo yes')
            frame = await host.receive_bytes(timeout=2)
            self.assertEqual(frame[6:], relay.OOB + b'getinfo yes')
            await host.send_bytes(frame[:6] + relay.OOB + b'infoResponse')
            self.assertEqual(await visitor.receive_bytes(timeout=2), server + relay.OOB + b'infoResponse')
            async def ask(**query):
                async with self.http.get('http://localhost/servers', params=query,
                                         headers={'Origin': self.origin}) as reply:
                    return await reply.json()
            address = '%s:%d' % match
            self.assertEqual(await ask(check=address), {'result': 'listed'})
            # Only who has the address finds the match. The list never names it.
            self.assertNotIn(list(match), await ask())
            await host.close()
            # Still a match's own port, of this relay or of the version before. Nothing answers there.
            self.assertEqual(await ask(check=address), {'result': 'listed'})
            # Somebody who only looked keeps the connection.
            self.assertFalse(visitor.closed)

    async def test_a_page_never_times_the_public_lists(self):
        """The first question on a new connection takes as long as any other, however slow the lists are."""
        with udp_socket() as master:
            self.args.server, self.args.master = None, [master.getsockname()]
            await self.start_matches()
            asked = []

            async def lists():
                while True:
                    _, sender = await self.loop.sock_recvfrom(master, 65535)
                    asked.append(sender)
                    self.loop.call_later(.6, master.sendto, server_directory.RESPONSE + b'\n\0\\EOF\0\0\0', sender)

            answering = asyncio.create_task(lists())
            try:
                async with AsyncExitStack() as stack:
                    host, match = await self.open_match(stack)
                    # A page that leaves while it waits is no error, and holds up nobody.
                    with self.assertNoLogs(level='ERROR'):
                        _, gone = await asyncio.open_unix_connection(self.path)
                        gone.write(('GET /route HTTP/1.1\r\nHost: localhost\r\nOrigin: %s\r\nX-Real-IP: 192.0.2.8\r\n'
                                    'Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\n'
                                    'Sec-WebSocket-Key: AAAAAAAAAAAAAAAAAAAAAA==\r\n'
                                    'Sec-WebSocket-Protocol: cod2.route.v1\r\n\r\n' % self.origin).encode())
                        await gone.drain()
                        while not asked:
                            await asyncio.sleep(.01)
                        gone.close()
                        page = await stack.enter_async_context(self.connect('192.0.2.9'))
                        opened = self.loop.time()
                        await page.send_bytes(relay.BrowserMatch.header(match) + relay.OOB + b'getinfo abc')
                        frame = await host.receive_bytes(timeout=2)
                        await host.send_bytes(frame[:6] + relay.OOB + b'infoResponse')
                        await page.receive_bytes(timeout=2)
                        self.assertLess(self.loop.time() - opened, .3)
            finally:
                answering.cancel()
                await asyncio.gather(answering, return_exceptions=True)

    async def test_a_listed_match_is_in_the_sites_own_list_with_its_details(self):
        """The relay asks its own address then, which it refuses for any address that is on no list."""
        self.assertTrue(relay.own_address(LOCAL))
        for warm in (False, True):
            with self.subTest(warm=warm), udp_socket() as master, \
                    patch.object(server_directory, '_usable', lambda ip, port: str(ip) == LOCAL):
                self.args.server, self.args.master = None, [master.getsockname()]
                self.args.warm_directory = warm
                await self.start_matches()
                async with AsyncExitStack() as stack:
                    host, match = await self.open_match(stack)

                    async def lists():
                        while True:
                            _, sender = await self.loop.sock_recvfrom(master, 65535)
                            record = b'\\' + socket.inet_aton(match[0]) + struct.pack('!H', match[1])
                            await self.loop.sock_sendto(master, server_directory.RESPONSE + b'\n\0' + record + b'\\EOF\0\0\0', sender)

                    async def plays():
                        while True:
                            frame = await host.receive_bytes()
                            word = frame[6:].split()[-1]
                            if b'getinfo' in frame:
                                await host.send_bytes(frame[:6] + relay.OOB + b'infoResponse\n\\challenge\\' + word +
                                                      br'\protocol\118\hostname\Cedar\mapname\mp_toujane\gametype\dm')

                    async def rows():
                        async with self.http.get('http://localhost/servers', params={'details': '1', 'launcher': '1'},
                                                 headers={'Origin': self.origin}) as reply:
                            return await reply.json()

                    tasks = [asyncio.create_task(lists()), asyncio.create_task(plays())]
                    try:
                        async with asyncio.timeout(4):
                            while not (found := await rows()):  # The sweep starts with an empty list.
                                await asyncio.sleep(.05)
                            self.assertEqual([row[:2] for row in found], [list(match)])
                            if not warm:
                                # A player's own refresh, as the page does it.
                                page = await stack.enter_async_context(self.connect('192.0.2.9'))
                                await page.send_bytes(relay.BrowserMatch.header(match) + relay.OOB + b'getinfo abc')
                                self.assertIn(b'Cedar', await page.receive_bytes(timeout=2))
                            while len((await rows())[0]) != 4:
                                await asyncio.sleep(.05)
                        self.assertIn('Cedar', (await rows())[0][3])
                    finally:
                        for task in tasks:
                            task.cancel()
                        await asyncio.gather(*tasks, return_exceptions=True)
                await self.stop()

    async def test_the_relay_asks_the_servers_for_everybody_who_looks_at_the_list(self):
        with udp_socket() as master, udp_socket() as game, \
                patch.object(server_directory, '_usable', lambda ip, port: str(ip) == LOCAL), \
                patch.object(server_directory, 'LOOK_SECONDS', .6):
            self.args.server, self.args.master = None, [master.getsockname()]
            self.loop, asked = asyncio.get_running_loop(), []
            await self.start_proxy()

            async def lists():
                while True:
                    _, sender = await self.loop.sock_recvfrom(master, 65535)
                    record = b'\\' + socket.inet_aton(LOCAL) + struct.pack('!H', game.getsockname()[1])
                    await self.loop.sock_sendto(master, server_directory.RESPONSE + b'\n\0' + record + b'\\EOF\0\0\0', sender)

            async def plays():
                while True:
                    data, sender = await self.loop.sock_recvfrom(game, 65535)
                    asked.append(data[4:].split()[0])
                    if b'getstatus' in data:
                        await self.loop.sock_sendto(game, relay.OOB + b'statusResponse\n\\challenge\\' + data.split()[-1] +
                                                    br'\protocol\120\shortversion\1.4.6\sv_hostname\Cedar\mapname\mp_toujane'
                                                    br'\g_gametype\dm\sv_maxclients\16' + b'\n3 50 "Alder"\n9 60 "Birch"\n', sender)

            async def servers(**query):
                async with self.http.get('http://localhost/servers', params={'details': '1', **query},
                                         headers={'Origin': self.origin}) as reply:
                    return await reply.json(), reply.headers.get('X-CoD2-Directory-Left'), \
                        reply.headers.get('X-CoD2-Directory-Mark'), await reply.text()

            tasks = [asyncio.create_task(lists()), asyncio.create_task(plays())]
            try:
                # The game's own list and a page that only checks an address ask nobody.
                rows, left, mark, _ = await servers()
                self.assertEqual((len(rows), left, mark), (1, None, None))
                await asyncio.sleep(.1)
                self.assertEqual(asked, [])
                rows, left, mark, _ = await servers(launcher='1')
                self.assertEqual(([len(row) for row in rows], left, mark), ([2], '1 0', '0'))
                await asyncio.sleep(.1)
                rows, left, mark, text = await servers(launcher='1', since=mark)
                self.assertEqual((left, mark), ('0 0', '1'))
                self.assertIn('\\clients\\2', rows[0][3])
                self.assertEqual((await servers(launcher='1', since=mark))[0], [])
                again = (await servers(launcher='1'))[3]
                for name in ('Alder', 'Birch'):
                    self.assertNotIn(name, text + again)
                self.assertEqual(asked, [b'getstatus'])
                # Nobody looks any more.
                await asyncio.sleep(.9)
                with patch.object(server_directory, 'INFO_LIFETIME', 0):
                    await asyncio.sleep(.3)
                self.assertEqual(asked, [b'getstatus'])
            finally:
                for task in tasks:
                    task.cancel()
                await asyncio.gather(*tasks, return_exceptions=True)

    async def test_a_match_of_the_version_before_is_still_reached(self):
        await self.start_matches()
        # The other relay holds this port, and this one has never heard of the match.
        with udp_socket() as other:
            address = other.getsockname()
            self.args.match_ports.append(address[1])
            await self.stop()
            self.task = asyncio.create_task(relay.run(self.args))
            for _ in range(100):
                if self.path.exists():
                    break
                await asyncio.sleep(.02)
            self.assertEqual(await self.find('192.0.2.1', '%s:%d' % address), 'listed')
            self.assertNotEqual(await self.find('192.0.2.1', '%s:%d' % (LOCAL, free_port())), 'listed')
            async with self.connect('192.0.2.1') as player:
                await player.send_bytes(relay.BrowserMatch.header(address) + relay.OOB + b'getinfo a1')
                self.assertEqual((await self.receive(other))[0], relay.OOB + b'getinfo a1')

    async def test_no_code_opens_a_match(self):
        await self.start_matches()
        with self.assertRaises(WSServerHandshakeError) as refused:
            await self.match_socket('join')
        self.assertEqual(refused.exception.status, 404)

    async def test_an_unknown_edition_is_refused_whatever_the_page_asks(self):
        with udp_socket() as master:
            await self.start_matches(announce=[('cod2x', master.getsockname())])
            for options in ('?edition=other', '?edition=other&listed=1', '?edition=CoD2x', '?edition='):
                with self.assertRaises(WSServerHandshakeError) as refused:
                    await self.match_socket('match' + options)
                self.assertEqual(refused.exception.status, 400)
            async with self.http.head('http://localhost/match', headers={'X-Real-IP': '192.0.2.1'}) as reply:
                self.assertEqual(reply.status, 204)
                self.assertEqual(reply.headers['X-CoD2-Listing'], 'cod2x')
            await asyncio.sleep(.05)
            with self.assertRaises(BlockingIOError):
                master.recvfrom(100)

    async def test_a_public_match_reports_like_the_game(self):
        await self.reports('stock')

    # export-begin: codx
    async def test_a_public_cod2x_match_reports_like_the_game(self):
        await self.reports('cod2x')
    # export-end

    async def reports(self, edition):
        with udp_socket() as original, udp_socket() as own, udp_socket() as others:
            masters = [(edition, original.getsockname()), (edition, own.getsockname()),
                       ('cod2x' if edition == 'stock' else 'stock', others.getsockname())]
            heartbeat, flatline = engine_heartbeats()
            with patch.object(relay, 'HEARTBEAT_INTERVAL', .2), patch.object(relay, 'FAREWELLS', ()):
                await self.start_matches(announce=masters)
                told = [original, own]
                async with AsyncExitStack() as stack:
                    host, match = await self.open_match(stack, '?listed=1&edition=' + edition)
                    for master in told:
                        self.assertEqual(await self.receive(master), (heartbeat, match))
                        frame = await host.receive_bytes(timeout=2)
                        self.assertEqual(frame, relay.BrowserMatch.header(master.getsockname()) + relay.OOB + b'getstatus')
                        status = relay.OOB + b'statusResponse\n\\sv_hostname\\x\n'
                        await host.send_bytes(frame[:6] + status)
                        self.assertEqual(await self.receive(master), (status, match))
                    for master in told:
                        self.assertEqual(await self.receive(master), (heartbeat, match))
                    await host.close()
                    for master in told:
                        last = heartbeat
                        while last == heartbeat:
                            last, sender = await self.receive(master)
                        self.assertEqual((last, sender), (flatline, match))
                    # The other edition has lists of its own.
                    with self.assertRaises(BlockingIOError):
                        others.recvfrom(100)

    async def test_an_unlisted_match_is_never_reported(self):
        with udp_socket() as master:
            await self.start_matches(announce=[('stock', master.getsockname())])
            async with self.http.head('http://localhost/match', headers={'X-Real-IP': '192.0.2.1'}) as reply:
                self.assertEqual(reply.headers['X-CoD2-Listing'], 'stock')
            async with AsyncExitStack() as stack:
                for options, listed in (('', False), ('?listed=0', False)):
                    host = await stack.enter_async_context(self.match_socket('match' + options, person='192.0.2.%d' % (len(options) + 1)))
                    self.assertEqual((await host.receive_json(timeout=2))['listed'], listed)
                    await host.close()
                await asyncio.sleep(.1)
                with self.assertRaises(BlockingIOError):
                    master.recvfrom(100)
            for options in ('?edition=other', '?listed=yes'):
                with self.assertRaises(WSServerHandshakeError) as refused:
                    await self.match_socket('match' + options)
                self.assertEqual(refused.exception.status, 400)

    async def test_match_disabled_by_default(self):
        await self.start_proxy()
        for path in ('match', 'join'):
            with self.assertRaises(WSServerHandshakeError) as refused:
                await self.match_socket(path)
            self.assertEqual(refused.exception.status, 404)

    async def test_hosting_needs_ports(self):
        self.args.browser_matches = LOCAL
        with self.assertRaisesRegex(ValueError, 'match-ports'):
            await asyncio.wait_for(relay.run(self.args), 2)

    async def test_match_controls_and_shared_limits(self):
        await self.start_matches()
        with self.assertRaises(WSServerHandshakeError) as refused:
            await self.match_socket('match', origin='https://other.example.org')
        self.assertEqual(refused.exception.status, 403)
        async with AsyncExitStack() as stack:
            for _ in range(7):
                await stack.enter_async_context(self.connect('192.0.2.1'))
            await self.open_match(stack)
            for path in ('match', 'route'):
                with self.assertRaises(WSServerHandshakeError) as refused:
                    await self.match_socket(path)
                self.assertEqual(refused.exception.status, 429)

    async def test_one_person_cannot_take_every_port(self):
        with patch.object(relay, 'FAREWELLS', ()):
            await self.start_matches(ports=3)
            async with AsyncExitStack() as stack:
                first, used = await self.open_match(stack, person='2001:db8:0:1::1')
                await self.open_match(stack, person='2001:db8:0:1::2')
                third = await stack.enter_async_context(self.match_socket('match', person='2001:db8:0:1::3'))
                self.assertEqual((await third.receive(timeout=2)).data, 1008)
                _, last = await self.open_match(stack, person='192.0.2.8')
                late = await stack.enter_async_context(self.match_socket('match', person='192.0.2.9'))
                self.assertEqual((await late.receive(timeout=2)).data, 1013)
                await first.close()
                await asyncio.sleep(.05)
                _, again = await self.open_match(stack, person='192.0.2.9')
                self.assertEqual(again, used)
                self.assertNotEqual(again, last)

    async def test_players_learn_that_the_host_left(self):
        with patch.object(relay, 'FAREWELLS', (.05, .05)):
            await self.start_matches(ports=1)
            async with AsyncExitStack() as stack:
                host, match = await self.open_match(stack)
                with udp_socket() as player, udp_socket() as visitor:
                    await self.become_player(host, player, match)
                    await self.loop.sock_sendto(visitor, relay.OOB + b'getinfo x', match)
                    await host.receive_bytes(timeout=2)
                    host._response.connection.transport.abort()
                    for _ in range(2):
                        self.assertEqual(await self.receive(player), (relay.OOB + b'disconnect', match))
                    with self.assertRaises(BlockingIOError):
                        visitor.recvfrom(100)
                await asyncio.sleep(.05)
                # The port is free again, and nobody of the old match is known on it.
                _, again = await self.open_match(stack)
                self.assertEqual(again, match)

    async def test_browser_players_learn_why_the_match_closed(self):
        await self.why_the_match_closed()

    async def test_a_relay_that_stops_says_so_at_once(self):
        self.args.server_downloads = True
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            guest = await self.join_match(stack, host, match)
            other = await stack.enter_async_context(self.connect('192.0.2.30'))

            async def last(ws):
                while (await ws.receive()).type in (WSMsgType.BINARY, WSMsgType.TEXT):
                    pass
                return ws.close_code

            told = asyncio.gather(*map(last, (host, guest, other)))
            await asyncio.sleep(.1)
            self.stopping.set()
            self.assertEqual(await asyncio.wait_for(told, 3), [1001, 4002, 1001])
            await asyncio.wait_for(asyncio.shield(self.task), 3)
            self.assertFalse(self.path.exists())

    async def test_a_player_who_never_answers_does_not_hold_up_the_end(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            silent = await stack.enter_async_context(self.connect('192.0.2.30'))
            silent._response.connection.transport.pause_reading()
            self.stopping.set()
            await asyncio.wait_for(asyncio.shield(self.task), 8)

    async def test_browser_players_learn_it_from_a_relay_that_passes_on_maps(self):
        # Such a relay stops a request as soon as its connection is gone.
        self.args.server_downloads = True
        await self.why_the_match_closed()

    async def why_the_match_closed(self):
        await self.start_matches()
        # The page closes with 1000 for Stop Sharing and 4001 when the match ends.
        # A closed tab, a lost connection or any other code reads as a host that left.
        for sent, expected in ((1000, 4000), (4001, 4001), (3999, 4002), (None, 4002)):
            async with AsyncExitStack() as stack:
                host, match = await self.open_match(stack)
                guest = await self.join_match(stack, host, match)
                if sent is None:
                    host._response.connection.transport.abort()
                else:
                    await host.close(code=sent)
                closed = await guest.receive(timeout=2)
                self.assertEqual((closed.type, closed.data), (relay.WSMsgType.CLOSE, expected))

    async def bring(self, stack, host, archive, spoil=None):
        """The host's page: it sends the file that the relay asks for. Returns the name it was asked for."""
        order = await host.receive_json(timeout=2)
        ws = await stack.enter_async_context(self.match_socket('match/send?ticket=' + order['send'], protocol='cod2.send.v1'))
        sent = 0
        async for message in ws:
            piece = archive[sent:sent + int(message.data)]
            sent += len(piece)
            if spoil and sent > 20000:
                await spoil(ws, piece)
                break
            await ws.send_bytes(piece)
        return order['file']

    async def fetch(self, address, person=LOCAL, **headers):
        async with self.http.get('http://localhost' + relay.urlsplit(address).path,
                                 headers={'X-Real-IP': person, **headers}) as reply:
            return reply.status, reply.headers, await reply.read()

    async def test_players_get_the_maps_of_a_match_from_its_host(self):
        self.args.server_downloads = True
        await self.start_matches()
        archive = b'PK\x03\x04' + bytes(range(256)) * 700
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            self.assertRegex(host.files, '^' + re.escape(self.origin) + '/match/files/[A-Za-z0-9_-]{22}$')
            address = host.files + '/main/mp_harbor.iwd'
            with udp_socket() as player:
                # Nothing before the page has named it, and nothing for somebody who is not on this match.
                self.assertEqual((await self.fetch(address))[0], 404)
                await host.send_json({'files': {'main/mp_harbor.iwd': len(archive), 'main/page.iwd': 5000}})
                self.assertEqual(await host.receive_json(timeout=2), {'offered': ['main/mp_harbor.iwd', 'main/page.iwd']})
                self.assertEqual((await self.fetch(address))[0], 403)
                await self.become_player(host, player, match)
                got, name = await asyncio.gather(self.fetch(address), self.bring(stack, host, archive))
                status, headers, body = got
                self.assertEqual((status, name, body), (200, 'main/mp_harbor.iwd', archive))
                # A plain file, whatever is in it, for no page of any site.
                for field, value in {'Content-Type': 'application/octet-stream', 'Content-Disposition': 'attachment',
                                     'X-Content-Type-Options': 'nosniff', 'Cross-Origin-Resource-Policy': 'same-origin',
                                     'Content-Security-Policy': "default-src 'none'; sandbox",
                                     'Cache-Control': 'no-store'}.items():
                    self.assertEqual(headers[field], value)
                self.assertNotIn('Access-Control-Allow-Origin', headers)
                for sign in ({'Origin': self.origin}, {'Sec-Fetch-Mode': 'navigate'}, {'Sec-Fetch-Site': 'cross-site'}):
                    self.assertEqual((await self.fetch(address, **sign))[0], 403)
                self.assertEqual((await self.fetch(address, '192.0.2.99'))[0], 403)
                for other in ('/main/other.iwd', '/main/../main/mp_harbor.iwd/x', '/unbound_server.cfg', ''):
                    self.assertEqual((await self.fetch(host.files + other))[0], 404)
                self.assertEqual((await self.fetch(address.replace(host.files[-22:], 'a' * 22)))[0], 404)
                # A web page under the name of an archive never leaves.
                page = b'<!doctype html><script>alert(1)</script>'.ljust(5000)
                got, _ = await asyncio.gather(self.fetch(host.files + '/main/page.iwd'), self.bring(stack, host, page))
                self.assertEqual((got[0], got[2]), (502, b''))

                # A host that sends something else, or goes: the player's game never takes a part for the whole.
                async def longer(ws, piece):
                    await ws.send_bytes(piece + b'x')

                async def leaves(ws, piece):
                    await ws.close()

                for spoil in (longer, leaves):
                    with self.assertRaises((ClientError, ConnectionError)):
                        await asyncio.gather(self.fetch(address), self.bring(stack, host, archive, spoil))
                    await asyncio.sleep(.05)
                # A page that doesn't answer at all.
                with patch.object(match_files, 'OPENING', .2):
                    self.assertEqual((await self.fetch(address))[0], 502)
                order = await host.receive_json(timeout=2)
                with self.assertRaises(WSServerHandshakeError):
                    await self.match_socket('match/send?ticket=' + order['send'], protocol='cod2.send.v1')
                await host.close(code=4001)
                await asyncio.sleep(.1)
                self.assertEqual((await self.fetch(address))[0], 404)

    async def test_a_browser_player_gets_them_where_it_gets_any_servers_files(self):
        self.args.server_downloads = True
        await self.start_matches()
        archive = b'PK\x03\x04' + bytes(30000)
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            await self.join_match(stack, host, match)
            await host.send_json({'files': {'main/mp_harbor.iwd': len(archive)}})
            await host.receive_json(timeout=2)

            async def fetch(**headers):
                async with self.http.get('http://localhost/archive', params={'url': host.files + '/main/mp_harbor.iwd'},
                                         headers={'X-Real-IP': '192.0.2.9', **headers}) as reply:
                    return reply.status, reply.headers.get('Access-Control-Allow-Origin'), await reply.read()

            self.assertEqual((await fetch(Origin=self.origin))[0], 403)
            with patch.object(relay.Person, 'file_size', lambda *asked: len(archive)):
                self.assertEqual((await fetch(Origin='https://elsewhere.example'))[0], 403)
                got, _ = await asyncio.gather(fetch(Origin=self.origin), self.bring(stack, host, archive))
                self.assertEqual(got, (200, self.origin, archive))

    async def test_a_host_never_hands_on_the_games_own_archives(self):
        self.args.server_downloads = True
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, _ = await self.open_match(stack)
            good = {'main/mp_harbor.iwd': 20000000, 'proofmod/zz_x-1.iwd': 9}
            await host.send_json({'files': {
                'main/iw_03.iwd': 5000, 'main/IW_15.iwd': 5000, 'main/iw_99.iwd': 5000, 'main/localized_french_iw02.iwd': 5000,
                'mod/localized_x.iwd': 5000, 'main/map1.iwd': 166691505, 'main/map2.iwd': 706, 'main/voice.iwd': 168530302,
                'main/a.cfg': 5000, 'main/../a.iwd': 5000, 'a.iwd': 5000, '/main/a.iwd': 5000, 'main/a%2f.iwd': 5000,
                'main/a b.iwd': 5000, 'main/big.iwd': 2 ** 30, 'main/none.iwd': 0, 'main/true.iwd': True, 'main/text.iwd': '5',
                **good}})
            self.assertEqual(await host.receive_json(timeout=2), {'offered': list(good)})
            for wrong in ('{"files":[]}', '[]', 'no words', '[' * 5000):
                await host.send_str(wrong)
                self.assertEqual(await host.receive_json(timeout=2), {'offered': []})

    async def test_files_wait_for_the_match(self):
        line = match_files.Line()

        def pieces(count, took, now):
            for _ in range(count):
                line.flying += 1
                line.arrived(took, now)
                now += .1
            return now

        # Faster while the line stays empty, up to the most that one match gets.
        now = pieces(200, .05, 1)
        self.assertEqual(line.rate, match_files.MATCH_RATE)
        # One slow piece is the page's own affair. Four in a row are a full line, which the game shares.
        now = pieces(1, .5, now)
        now = pieces(5, .05, now)
        self.assertEqual(line.rate, match_files.MATCH_RATE)
        now = pieces(8, .12, now)
        self.assertAlmostEqual(line.rate, match_files.MATCH_RATE * .7 ** 2)
        now = pieces(600, .12, now)
        self.assertEqual(line.rate, match_files.LEAST_RATE)
        # And it comes back, with care near the last limit.
        pieces(3000, .05, now)
        self.assertEqual(line.rate, match_files.MATCH_RATE)
        self.assertEqual(line.flying, 0)

    async def test_a_guest_whose_line_broke_plays_on_or_learns_how_the_match_ended(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            guest = await self.join_match(stack, host, match)
            header = relay.BrowserMatch.header(match)
            await guest.send_bytes(header + b'\1\0\0\0move')
            address = (await host.receive_bytes(timeout=2))[:6]
            guest._response.connection.transport.abort()
            await asyncio.sleep(.1)
            # From another network, as a phone does.
            again = await stack.enter_async_context(self.connect('192.0.2.77'))
            await again.send_str('return ' + guest.place)
            self.assertEqual(await self.place(again), guest.place)
            await again.send_bytes(header + b'\2\0\0\0move')
            self.assertEqual(await host.receive_bytes(timeout=2), address + b'\2\0\0\0move')
            await host.send_bytes(address + b'\3\0\0\0news')
            self.assertEqual(await again.receive_bytes(timeout=2), header + b'\3\0\0\0news')
            again._response.connection.transport.abort()
            await asyncio.sleep(.1)
            await host.close(code=4001)
            await asyncio.sleep(.1)
            late = await stack.enter_async_context(self.connect('192.0.2.77'))
            await late.send_str('return ' + guest.place)
            self.assertEqual((await late.receive(timeout=2)).data, 4001)

    async def test_the_host_hears_the_goodbye_of_a_page_that_is_gone(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            guest = await self.join_match(stack, host, match)
            other = await self.join_match(stack, host, match, '192.0.2.30')
            goodbye = b'\1\0\x10\0goodbye'
            await guest.send_bytes(KEEPER + goodbye)
            await guest.send_bytes(relay.BrowserMatch.header(match) + b'\1\0\0\0move')
            address = (await host.receive_bytes(timeout=2))[:6]
            await guest.close()
            for _ in range(3):
                self.assertEqual(await host.receive_bytes(timeout=2), address + goodbye)
            # The other one plays on. When the match is over nobody says goodbye to it.
            await other.send_bytes(KEEPER + goodbye)
            await other.send_bytes(relay.BrowserMatch.header(match) + b'\1\0\0\0move')
            self.assertTrue((await host.receive_bytes(timeout=2)).endswith(b'move'))
            sent = []
            with patch.object(relay.BrowserMatch, 'datagram_received', lambda match, data, sender: sent.append(data)):
                await host.close(code=4001)
                self.assertEqual((await other.receive(timeout=2)).data, 4001)
                await asyncio.sleep(.1)
            self.assertEqual(sent, [])

    async def test_a_player_who_went_elsewhere_stays_connected(self):
        await self.start_matches()
        async with AsyncExitStack() as stack:
            first, left = await self.open_match(stack)
            second, now = await self.open_match(stack)
            guest = await self.join_match(stack, first, left)
            server = relay.BrowserMatch.header(now)
            await guest.send_bytes(server + relay.OOB + await self.show_key(b'BROWSERTESTKEY01'))
            await second.send_bytes((await second.receive_bytes(timeout=2))[:6] + relay.OOB + b'challengeResponse -5')
            await guest.receive_bytes(timeout=2)
            await guest.send_bytes(server + relay.OOB + b'connect "\\challenge\\-5"')
            frame = await second.receive_bytes(timeout=2)
            await first.close(code=4001)
            await second.send_bytes(frame[:6] + relay.OOB + b'connectResponse')
            self.assertEqual(await guest.receive_bytes(timeout=2), server + relay.OOB + b'connectResponse')
            await second.close(code=4001)
            self.assertEqual((await guest.receive(timeout=2)).data, 4001)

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
        # One home has a whole network of IPv6 addresses.
        async with AsyncExitStack() as stack:
            for n in range(8):
                await stack.enter_async_context(self.connect('2001:db8::%d' % (n + 1)))
            with self.assertRaises(WSServerHandshakeError) as refused:
                await self.connect('2001:db8::99')
            self.assertEqual(refused.exception.status, 429)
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

    async def find(self, person, address='198.51.100.7:28960'):
        async with self.http.post('http://localhost/servers', data=address.encode(),
                                  headers={'Origin': self.origin, 'X-Real-IP': person}) as reply:
            return (await reply.json())['result']

    async def test_a_full_site_says_so_and_keeps_who_is_there(self):
        self.args.connections = 2
        self.args.list_server = [('198.51.100.7', 28960)]
        await self.start_matches()
        self.assertEqual(await self.find('192.0.2.1'), 'listed')
        async with self.connect('192.0.2.1'), self.connect('192.0.2.2'):
            self.assertEqual(await self.find('192.0.2.3'), 'full')
            self.assertEqual(await self.find('192.0.2.1'), 'listed')
            with self.assertRaises(WSServerHandshakeError) as refused:
                await self.connect('192.0.2.3')
            self.assertEqual(refused.exception.status, 429)
            # The key check of a game that is running still passes, a new one does not.
            async with self.match_socket('authorize', protocol='cod2.auth.v1', person='192.0.2.1') as key:
                self.assertEqual(key.protocol, 'cod2.auth.v1')
            with self.assertRaises(WSServerHandshakeError):
                await self.match_socket('authorize', protocol='cod2.auth.v1', person='192.0.2.3')
            # A page that wants to host learns it as it learns that no port is left.
            async with self.match_socket('match', person='192.0.2.3') as host:
                self.assertEqual((await host.receive(timeout=2)).data, 1013)
        self.assertEqual(await self.find('192.0.2.3'), 'listed')

    async def test_a_busy_relay_lets_nobody_else_in(self):
        self.args.busy_at = 70
        self.args.list_server = [('198.51.100.7', 28960)]
        spent = [0]
        with patch.object(relay, 'LOAD_INTERVAL', .05), \
                patch.object(relay, 'time', SimpleNamespace(monotonic=asyncio.get_running_loop().time,
                                                            process_time=lambda: spent[0])):
            await self.start_proxy()
            async with self.connect('192.0.2.1'):
                self.assertEqual(await self.find('192.0.2.2'), 'listed')
                spent[0] += 1
                for _ in range(40):
                    if await self.find('192.0.2.2') == 'full':
                        break
                    await asyncio.sleep(.005)
                else:
                    self.fail('A relay at its limit let somebody in')
                self.assertEqual(await self.find('192.0.2.1'), 'listed')
                await asyncio.sleep(.2)
                self.assertEqual(await self.find('192.0.2.2'), 'listed')

    def test_a_busy_relay_opens_again_only_with_room(self):
        work = relay.Workload(70, relay.Counts())
        for share, busy in ((.69, False), (.7, True), (.65, True), (.59, False), (.65, False)):
            work.measured(share)
            self.assertEqual(work.busy, busy, share)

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


@unittest.skipUnless(sys.platform != 'win32' and hasattr(socket, 'AF_UNIX'), 'Unix proxy socket')
class PlayerIds(ProxyRelay):
    """A public relay lets a player into a CoD2x server only with the ID of their own CD key. The key is made up."""
    # The game's own test has the same pair (cod2x_player_identity.json).
    KEY = b'BROWSERTESTKEY01'
    ID = b'c0d2eb1a8e673add27345704a1fc6033'

    async def start(self):
        self.loop = asyncio.get_running_loop()
        self.authority, self.game = udp_socket(), udp_socket()
        self.addCleanup(self.authority.close)
        self.addCleanup(self.game.close)
        self.args.forward_authorization = True
        self.args.list_server = [self.game.getsockname()]
        self.args.server, self.args.port = self.game.getsockname()
        service = patch.object(relay, 'HOST_AUTHORITY', self.authority.getsockname())
        service.start()
        self.addCleanup(service.stop)
        await self.start_proxy()
        self.server = relay.BrowserMatch.header(self.game.getsockname())

    async def show(self, key=KEY, person='192.0.2.9', rest=None, passes=True):
        packet = shown(key) if rest is None else relay.OOB + b'getKeyAuthorize 0 ' + key + rest
        async with self.match_socket('authorize', protocol='cod2.auth.v1', person=person) as ws:
            await ws.send_bytes(packet)
            if passes:
                self.assertEqual((await self.receive(self.authority))[0], packet)
            else:
                await asyncio.sleep(.05)
                with self.assertRaises(BlockingIOError):
                    self.authority.recv(256)

    @staticmethod
    def request(*ids, version=b'\\protocol_cod2x\\6'):
        return (relay.OOB + b'connect "\\name\\a' + version + b''.join(b'\\cl_hwid2\\' + one for one in ids) +
                b'\\challenge\\-77\\qport\\1"')

    async def passes(self, ws, packet):
        """Whether this packet reaches the game server. A later question, not one that begins a join, shows that nothing else did."""
        await ws.send_bytes(self.server + packet)
        await ws.send_bytes(self.server + relay.OOB + b'getinfo later')
        first = (await self.receive(self.game))[0]
        if first != packet:
            self.assertEqual(first, relay.OOB + b'getinfo later')
            return False
        await self.receive(self.game)
        return True

    async def test_only_the_id_of_the_players_own_key_passes(self):
        await self.start()
        async with self.connect('192.0.2.9') as ws:
            self.assertFalse(await self.passes(ws, self.request(self.ID)))
            await self.show()
            self.assertTrue(await self.passes(ws, self.request(self.ID)))
            other = b'c0d2eb' + b'0' * 26
            for packet in (self.request(other), self.request(), self.request(self.ID, self.ID), self.request(self.ID, other),
                           self.request(other, self.ID), self.request(self.ID.upper()), self.request(self.ID[:-1]),
                           self.request(other, version=b''), self.request(self.ID)[:-1],
                           self.request(other, version=b'').replace(b'cl_hwid2', b'CL_HWID2'),
                           self.request(other).replace(b'connect ', b'CONNECT '),
                           self.request(self.ID).replace(b'\\name', b'\\cl_hwid2\\x\\name')):
                with self.subTest(packet=packet):
                    self.assertFalse(await self.passes(ws, packet))
            self.assertTrue(await self.passes(ws, self.request(self.ID)))

    async def test_an_original_player_is_not_checked(self):
        await self.start()
        async with self.connect('192.0.2.9') as ws:
            self.assertTrue(await self.passes(ws, self.request(version=b'')))

    async def test_the_id_belongs_to_the_person_who_showed_the_key(self):
        await self.start()
        await self.show()
        async with self.connect('192.0.2.10') as ws:
            self.assertFalse(await self.passes(ws, self.request(self.ID)))
        with patch.object(relay, 'KEY_LIFETIME', 0):
            async with self.connect('192.0.2.9') as ws:
                self.assertFalse(await self.passes(ws, self.request(self.ID)))

    async def test_a_key_has_one_id_however_it_is_written(self):
        await self.start()
        await self.show(self.KEY.lower())
        async with self.connect('192.0.2.9') as ws:
            self.assertTrue(await self.passes(ws, self.request(self.ID)))
            lower = b'c0d2eb' + hashlib.sha256(b'browser player identity 1\n' + self.KEY.lower()).hexdigest()[:26].encode()
            self.assertFalse(await self.passes(ws, self.request(lower)))

    async def test_only_a_whole_key_gives_an_id(self):
        await self.start()
        other = relay.game_messages.key_hash(b'BROWSERTESTKEY02')
        for key, rest in ((b'demo', b''), (self.KEY + b'0', b' PB '), (self.KEY, b' PB x'), (self.KEY, b''), (self.KEY, b' PB ' + other)):
            # The key server would get to know this key by somebody else's hash.
            await self.show(key, rest=rest, passes=False)
            digest = hashlib.sha256(b'browser player identity 1\n' + key.upper()).hexdigest()[:26].encode()
            async with self.connect('192.0.2.9') as ws:
                self.assertFalse(await self.passes(ws, self.request(b'c0d2eb' + digest)))

    async def test_many_keys_give_no_further_ids(self):
        await self.start()
        with patch.object(relay, 'KEYS', 2):
            for key in (b'A' * 16, b'B' * 16, b'A' * 16, b'C' * 16):
                await self.show(key)
            async with self.connect('192.0.2.9') as ws:
                for key, expected in ((b'A' * 16, True), (b'B' * 16, True), (b'C' * 16, False)):
                    digest = hashlib.sha256(b'browser player identity 1\n' + key).hexdigest()[:26].encode()
                    self.assertEqual(await self.passes(ws, self.request(b'c0d2eb' + digest)), expected)

    async def test_a_player_who_comes_back_shows_no_new_key(self):
        person = relay.Person()
        key = lambda letter: shown(letter * 16)
        request = self.request(relay.game_messages.player_id(key(b'A')))
        # Every twenty minutes for ten hours, each time after the ID ran out.
        for now in range(0, 36000, 1200):
            self.assertFalse(person.holds(request, now))
            person.shows_key(key(b'A'), now)
            self.assertTrue(person.holds(request, now))
        self.assertFalse(person.settled(36000))

    async def test_made_up_keys_give_few_ids_a_day(self):
        person, new = relay.Person(), 0
        for now in range(0, 86400, 60):
            key = shown(b'%016d' % now)
            person.shows_key(key, now)
            new += person.holds(self.request(relay.game_messages.player_id(key)), now)
        self.assertLessEqual(new, 18)

    async def test_the_player_is_told_after_a_moment_and_the_key_may_come_late(self):
        await self.start()
        with patch.object(relay, 'KEY_WAIT', .3):
            async with self.connect('192.0.2.9') as ws:
                for _ in range(2):
                    self.assertFalse(await self.passes(ws, self.request(self.ID)))
                with self.assertRaises(asyncio.TimeoutError):
                    await asyncio.wait_for(ws.receive(), .4)
            async with self.connect('192.0.2.9') as ws:
                self.assertFalse(await self.passes(ws, self.request(self.ID)))
                await asyncio.sleep(.35)
                self.assertFalse(await self.passes(ws, self.request(self.ID)))
                told = await ws.receive_bytes(timeout=2)
                self.assertTrue(told.startswith(self.server + relay.OOB + b'error\n\x15Your CD key'))
                self.assertNotIn(self.ID, told)
                await self.show()
                self.assertTrue(await self.passes(ws, self.request(self.ID)))

    async def test_a_second_attempt_has_the_whole_time_again(self):
        await self.start()
        with patch.object(relay, 'KEY_WAIT', .3):
            async with self.connect('192.0.2.9') as ws:
                self.assertFalse(await self.passes(ws, self.request(self.ID)))
                await asyncio.sleep(.35)
                # The player gives up and joins again: a question first, then the request.
                await ws.send_bytes(self.server + relay.OOB + await self.show_key(b'BROWSERTESTKEY02'))
                await self.receive(self.game)
                self.assertFalse(await self.passes(ws, self.request(self.ID)))
                with self.assertRaises(asyncio.TimeoutError):
                    await asyncio.wait_for(ws.receive(), .1)

    @staticmethod
    def question(key):
        return relay.OOB + b'getchallenge 0 "' + relay.game_messages.key_hash(key) + b'"'

    async def test_nobody_asks_a_server_as_another_player(self):
        await self.start()
        other = b'BROWSERTESTKEY02'
        await self.show(other, person='192.0.2.10')
        await self.show()
        own = self.question(self.KEY)
        async with self.connect('192.0.2.9') as ws:
            self.assertTrue(await self.passes(ws, own))
            with patch.object(relay, 'KEY_WAIT', 0):
                for question in (self.question(other), relay.OOB + b'getchallenge', relay.OOB + b'GetChallenge 0 ""', own + b' 1',
                                 self.question(b'0' * 16)):
                    with self.subTest(question=question):
                        self.assertFalse(await self.passes(ws, question))
                        self.assertFalse(await self.passes(ws, question))
                        self.assertEqual(await ws.receive_bytes(timeout=2), self.server + relay.OOB + relay.NO_KEY)
            self.assertTrue(await self.passes(ws, own))

    async def test_a_question_waits_for_its_key(self):
        """The key server knows a key only once it was shown, and the key has the longer way."""
        await self.start()
        async with self.connect('192.0.2.9') as ws:
            question = self.question(self.KEY)
            self.assertFalse(await self.passes(ws, question))
            await self.show()
            self.assertEqual((await self.receive(self.game))[0], question)
            # A later join shows the key again. The game that asks a second time has waited long enough.
            with patch.object(relay, 'KEY_FRESH', 0):
                self.assertFalse(await self.passes(ws, question))
                self.assertTrue(await self.passes(ws, question))
        # Whoever left asks nothing any more.
        with patch.object(relay, 'KEY_FRESH', 0):
            async with self.connect('192.0.2.9') as ws:
                self.assertFalse(await self.passes(ws, question))
            await asyncio.sleep(.05)
            await self.show()
            with self.assertRaises(BlockingIOError):
                self.game.recv(256)

    async def test_who_was_refused_asks_again_with_no_other_key_beside_theirs(self):
        """The key server may keep only the last key of an address, and all players of the site have one."""
        await self.start()
        question, other = self.question(self.KEY), b'BROWSERTESTKEY02'
        async with AsyncExitStack() as stack:
            ws = await stack.enter_async_context(self.connect('192.0.2.9'))
            keys = [await stack.enter_async_context(self.match_socket('authorize', protocol='cod2.auth.v1', person=person))
                    for person in ('192.0.2.9', '192.0.2.10')]

            async def refused(answer, turn=True):
                """Both show their keys at once. The first player's server says `answer`, and only then the other key goes out."""
                await keys[0].send_bytes(shown(self.KEY))
                self.assertEqual((await self.receive(self.authority))[0], shown(self.KEY))
                await ws.send_bytes(self.server + question)
                _, sender = await self.receive(self.game)
                await keys[1].send_bytes(shown(other))
                await asyncio.sleep(.05)
                if turn:
                    with self.assertRaises(BlockingIOError):
                        self.authority.recv(256)
                await self.loop.sock_sendto(self.game, relay.OOB + answer, sender)
                self.assertEqual((await ws.receive_bytes(timeout=2))[10:], answer)
                self.assertEqual((await self.receive(self.authority))[0], shown(other))
                await asyncio.sleep(1)

            await refused(b'needcdkey', turn=False)
            await refused(b'challengeResponse 5')
            await refused(b'needcdkey', turn=False)
            await refused(b'needcdkey')
            # Refused alone as well: the key is to blame, and nobody waits for it again.
            await refused(b'needcdkey', turn=False)
            await refused(b'challengeResponse 5', turn=False)
            found = json.loads(await (await self.http.get('http://localhost/counts')).text())
        self.assertEqual(found['key_turns'], {'let_in': 1, 'refused': 1, 'unanswered': 0})

    async def test_the_route_to_one_fixed_server_checks_too(self):
        await self.start()
        async with self.match_socket('game', protocol='cod2.game.v1', person='192.0.2.9') as ws:
            for expected in (False, True):
                for packet in (self.request(self.ID), self.question(self.KEY)):
                    await ws.send_bytes(packet)
                    await ws.send_bytes(relay.OOB + b'getinfo later')
                    first = (await self.receive(self.game))[0]
                    self.assertEqual(first == packet, expected)
                    if expected:
                        await self.receive(self.game)
                await self.show()

    async def test_nothing_of_the_key_is_logged(self):
        with self.assertLogs(level='DEBUG') as logs:
            await self.start()
            await self.show()
            async with self.connect('192.0.2.9') as ws:
                await self.passes(ws, self.request(self.ID))
                await self.passes(ws, self.request(b'0' * 32))
            logging.getLogger().debug('end')
        text = '\n'.join(logs.output).encode()
        self.assertNotIn(self.KEY, text)
        self.assertNotIn(self.ID, text)


for _name in dir(ProxyRelay):
    # The tests of the class above run there. This one only borrows its fixture.
    if _name.startswith('test_') and _name not in vars(PlayerIds):
        setattr(PlayerIds, _name, None)


@unittest.skipUnless(sys.platform != 'win32' and hasattr(socket, 'AF_UNIX'), 'Unix proxy socket')
class Forgetting(PlayerIds):
    """What the relay remembers of a person ends by itself, on a made-up clock and with nobody else arriving."""
    HOUR = 3600

    async def start(self):
        clock, self.later = asyncio.get_running_loop().time, 0
        kept = {}
        for name in ('People', 'BrowserMatches', 'OpenServers'):
            def keep(*args, name=name, made=getattr(relay, name)):
                kept[name] = made(*args)
                return kept[name]

            patcher = patch.object(relay, name, keep)
            patcher.start()
            self.addCleanup(patcher.stop)
        # The loop's own clock, so the relay's timers run as they would.
        asyncio.get_running_loop().time = lambda: clock() + self.later
        await super().start()
        self.people, self.matches = kept['People'], kept.get('BrowserMatches')

    async def pass_time(self, seconds):
        for _ in range(int(seconds) // relay.FORGET_INTERVAL):
            self.later += relay.FORGET_INTERVAL
            await asyncio.sleep(0)
            await asyncio.sleep(0)

    def ids(self):
        return [player for person in self.people.known.values() for player in person.keys]

    async def test_an_id_is_gone_twelve_hours_after_the_key_was_last_shown(self):
        await self.start()
        self.assertEqual(relay.KEY_MEMORY, 12 * self.HOUR)
        await self.show()
        await self.pass_time(11 * self.HOUR)
        # Whoever plays shows the key again, and the time starts again.
        await self.show()
        await self.pass_time(11 * self.HOUR + 3000)
        self.assertEqual(self.ids(), [relay.game_messages.player_id(shown(self.KEY))])
        # Ten minutes are left. No ID may be there when they are over, nor the address.
        await self.pass_time(600)
        self.assertEqual(self.ids(), [])
        self.assertEqual(self.people.known, {})

    async def test_an_id_goes_while_its_player_stays_connected(self):
        await self.start()
        await self.show()
        person = self.people['192.0.2.9']
        person.routes = 1
        await self.pass_time(12 * self.HOUR)
        self.assertEqual(self.ids(), [])
        self.assertIs(self.people['192.0.2.9'], person)

    async def test_everything_else_ends_too(self):
        await self.start()
        now = self.loop.time()
        person = self.people['192.0.2.9']
        person.asks(('play.example', 28960), now)
        person.files['http://example.org/a.iwd'] = 5, now
        person.fetched.take(5, now)
        await self.pass_time(120)
        self.assertEqual(person.asked, {})
        self.assertEqual(len(person.files), 1)
        await self.pass_time(relay.FILE_LIFETIME - 60)
        self.assertEqual(person.files, {})
        self.assertIn('192.0.2.9', map(str, self.people.known))
        await self.pass_time(70 * 60 - relay.FILE_LIFETIME - 60)
        self.assertEqual(self.people.known, {})

    async def test_the_words_for_the_owner_name_the_same_times(self):
        def longest(seconds):
            return -(-seconds // 60) + relay.FORGET_INTERVAL // 60

        text = site_server.MEMORY
        self.assertIn(f'up to {relay.KEY_MEMORY // self.HOUR} hours after they last play', text)
        self.assertIn(f'up to {longest(relay.FILE_LIFETIME)} minutes after they first asked', text)
        self.assertIn(f'up to {longest(relay.FILE_BURST / relay.FILE_RATE):.0f} minutes after the last download began', text)
        self.assertIn(f'looked up                 up to {longest(relay.NEW_SERVERS_WINDOW)} minutes', text)
        self.assertIn(f'up to {longest(relay.VISITOR_LIFETIME)} minutes after the last packet, '
                      f'players up to {longest(relay.PLAYER_LIFETIME)}', text)

    async def test_one_table_that_fails_does_not_keep_the_others(self):
        said, cleaned = [], []

        class Broken:
            def forget(self, now):
                raise ValueError('192.0.2.9')

        class Works:
            def forget(self, now):
                cleaned.append(now)

        with patch.object(relay, 'FORGET_INTERVAL', .01):
            worker = asyncio.create_task(relay.forget_regularly([Broken(), Works()], relay.Counts(said.append)))
            await asyncio.sleep(.05)
            worker.cancel()
        self.assertGreater(len(cleaned), 1)
        self.assertRegex(' '.join(said), r'^relay error: ValueError at game_relay\.py:[0-9]+ in forget_regularly$')


for _name in dir(PlayerIds):
    if _name.startswith('test_') and _name not in vars(Forgetting):
        setattr(Forgetting, _name, None)


@unittest.skipUnless(sys.platform != 'win32' and hasattr(socket, 'AF_UNIX'), 'Unix proxy socket')
class RelayCounts(PlayerIds):
    """The numbers of a site's relay and its lines about errors. Neither has anything of a person in it."""
    ADDRESS, NAME = '203.0.113.77', 'SecretName'

    async def counts(self, **headers):
        async with self.http.get('http://localhost/counts', headers=headers) as reply:
            return reply.status, await reply.text()

    async def ends(self, ws, answer):
        """One player asks to be let in, and the server says `answer`."""
        for packet in (relay.OOB + await self.show_key(self.KEY), relay.OOB + b'connect "\\name\\a\\challenge\\-77"'):
            await ws.send_bytes(self.server + packet)
            packet, sender = await self.receive(self.game)
        if answer:
            await self.loop.sock_sendto(self.game, relay.OOB + answer, sender)
            # Whoever is let in also gets the word for the place, once.
            while (await ws.receive(timeout=2)).type != WSMsgType.BINARY:
                pass

    async def test_the_web_server_cannot_pass_them_on(self):
        await self.start()
        self.assertEqual((await self.counts())[0], 200)
        for headers in ({'X-Real-IP': '192.0.2.1'}, {'Origin': self.origin}):
            self.assertEqual((await self.counts(**headers))[0], 404)

    async def test_every_join_ends_once_and_by_its_reason(self):
        await self.start()
        answers = {b'connectResponse': 'worked', b'error\nEXE_SERVERISFULL': 'server_full',
                   b'error\nGAME_INVALIDPASSWORD': 'password', b'error\nEXE_SERVER_IS_DIFFERENT_VER\x151.3': 'version',
                   b'error\nEXE_ERR_CDKEY_IN_USE': 'key', b'error\n\x15You are temporarily banned from this server': 'banned',
                   b'error\nEXE_ERR_HIGH_PING_ONLY': 'ping', b'error\nof our own': 'other', b'': 'unanswered'}
        async with self.connect('192.0.2.9') as ws:
            for answer in answers:
                await self.ends(ws, answer)
        await asyncio.sleep(.05)
        found = json.loads((await self.counts())[1])
        self.assertEqual({name: number for name, number in found['joins'].items() if number},
                         dict.fromkeys(answers.values(), 1))
        self.assertEqual(found['now']['connections'], 0)
        self.assertEqual(found['most']['connections'], 2)

    async def test_a_player_without_an_id_counts_once_and_may_still_get_in(self):
        with patch.object(relay, 'KEY_WAIT', .05):
            await self.start()
            async with self.connect('192.0.2.9') as ws:
                for _ in range(4):
                    await ws.send_bytes(self.server + self.request(self.ID))
                    await asyncio.sleep(.06)
                self.assertEqual(json.loads((await self.counts())[1])['joins']['no_key_seen'], 1)
                await self.show()
                await self.show()
                await self.show(rest=b' nothing', passes=False)
                await ws.send_bytes(self.server + self.request(self.ID))
                _, sender = await self.receive(self.game)
                await self.loop.sock_sendto(self.game, relay.OOB + b'connectResponse', sender)
                for _ in range(4):
                    if (await ws.receive_bytes(timeout=2)).endswith(b'connectResponse'):
                        break
                found = json.loads((await self.counts())[1])
        self.assertEqual((found['joins']['no_key_seen'], found['joins']['worked'], found['joins']['unanswered']), (1, 1, 0))
        self.assertEqual((found['keys']['new'], found['keys']['known'], found['keys']['unreadable']), (1, 1, 1))

    async def test_matches_and_server_checks(self):
        self.args.list_server = [('198.51.100.7', 28960)]
        await self.start_matches(ports=1)
        async with AsyncExitStack() as stack:
            host, match = await self.open_match(stack)
            other = await stack.enter_async_context(self.match_socket('match', person='192.0.2.8'))
            self.assertEqual((await other.receive(timeout=2)).data, 1013)
            self.assertEqual(await self.find('192.0.2.3'), 'listed')
            self.assertEqual(await self.find('192.0.2.3', 'no address'), 'invalid')
            found = json.loads((await self.counts())[1])
        self.assertEqual((found['now']['matches'], found['most']['matches']), (1, 1))
        self.assertEqual((found['matches']['opened'], found['matches']['no_port']), (1, 1))
        self.assertEqual((found['server_checks']['listed'], found['server_checks']['invalid']), (1, 1))

    async def test_an_error_says_where_and_nothing_else(self):
        said = io.StringIO()
        secret = ' '.join([self.ADDRESS, self.NAME, self.KEY.decode()])

        def fails(self, authorization, now):
            raise KeyError(secret, authorization)

        with self.assertLogs(level=logging.DEBUG) as logs, redirect_stdout(said), \
                patch.object(relay.Person, 'shows_key', fails):
            logging.getLogger().debug('begin')
            await self.start()
            packet = relay.OOB + b'getKeyAuthorize 0 ' + self.KEY + b' PB ' + self.NAME.encode()
            for _ in range(3):
                async with self.match_socket('authorize', protocol='cod2.auth.v1', person=self.ADDRESS) as ws:
                    await ws.send_bytes(packet)
                    await ws.receive(timeout=2)
            async with self.connect(self.ADDRESS) as ws:
                await ws.send_bytes(self.server + relay.OOB + b'connect "\\name\\' + self.NAME.encode() + b'\\challenge\\1"')
                await self.receive(self.game)

                async def background():
                    raise ValueError(secret)

                task = asyncio.create_task(background())
                await asyncio.sleep(0)
                await asyncio.sleep(0)
                del task
                gc.collect()
            status, numbers = await self.counts()
        lines = said.getvalue().splitlines()
        self.assertRegex(lines[0], r'^relay error: KeyError at game_relay\.py:[0-9]+ in show_key$')
        self.assertEqual(lines[1:], ['relay error: ValueError at elsewhere:0 in a library'])
        self.assertEqual(json.loads(numbers)['errors']['unexpected'], 4)
        for text in (self.ADDRESS, self.NAME, self.KEY.decode(), '127.0.0.1', self.ID.decode()):
            self.assertNotIn(text, said.getvalue())
            self.assertNotIn(text, numbers)
        # Nor does a library say it somewhere else.
        for text in (self.ADDRESS, self.NAME, self.KEY.decode()):
            self.assertNotIn(text, '\n'.join(logs.output))

    def test_the_numbers_have_fixed_names(self):
        counts = relay.Counts()
        with self.assertRaises(KeyError):
            counts.add('joins', self.NAME)

        def names(value):
            for name, inner in value.items():
                yield name
                if isinstance(inner, dict):
                    yield from names(inner)
                else:
                    self.assertIsInstance(inner, int)

        self.assertTrue(all(re.fullmatch('[a-z_]+', name) for name in names(counts.report(connections=1))))

    def test_one_place_speaks_once_a_minute(self):
        said, clock = [], [0]
        with patch.object(relay_counts, 'time', SimpleNamespace(monotonic=lambda: clock[0])):
            counts = relay.Counts(said.append)
            for second in (0, 1, 2, 61):
                clock[0] = second
                counts.error(ExceptionGroup('several', [ValueError(self.ADDRESS)]))
        self.assertEqual(said, ['relay error: ValueError at elsewhere:0 in a library',
                                'relay error: ValueError at elsewhere:0 in a library, 2 more before'])
        counts.loop_error(None, {'message': 'x', 'exception': ConnectionResetError()})
        self.assertEqual(len(said), 2)


for _name in dir(PlayerIds):
    if _name.startswith('test_') and _name not in vars(RelayCounts):
        setattr(RelayCounts, _name, None)


class OpenServerRelay(LoopbackRelay):
    """Servers on no list, all of them sockets of this test. Only the range check is told to accept them."""

    async def asyncSetUp(self):
        self.loop = asyncio.get_running_loop()
        for check, answer in (('public_server', lambda ip: ip == LOCAL), ('own_address', lambda ip: False)):
            service = patch.object(relay, check, answer)
            service.start()
            self.addCleanup(service.stop)

    async def start(self, *, any_server=True, **options):
        args = SimpleNamespace(bind=LOCAL, listen=0, origin=ORIGIN, server=None, port=28960, host_port=None,
                               **{'list_server': [], **options}, master=[], local_cod2x_identity=None,
                               download_base=None, forward_authorization=False, any_server=any_server)
        self.url = await self.listen(args, web.TCPSite)
        self.http = ClientSession()
        self.addAsyncCleanup(self.http.close)

    def server(self):
        sock = udp_socket()
        self.addCleanup(sock.close)
        return sock, sock.getsockname()[1]

    async def find(self, text, *, origin=ORIGIN):
        async with self.http.post(self.url + '/servers', data=text, headers={'Origin': origin}) as reply:
            self.assertEqual(reply.status, 200)
            return await reply.json()

    async def heard(self, sock, timeout=2):
        return await asyncio.wait_for(self.loop.sock_recvfrom(sock, 65535), timeout)

    async def answer(self, sock, *, word=None):
        """Answer the relay's question as a game server does."""
        data, relay_socket = await self.heard(sock)
        self.assertRegex(data, relay.OOB + rb'getinfo [0-9a-f]{16}$')
        fields = {b'challenge': word or data[12:], b'protocol': b'118', b'hostname': b'Test', b'mapname': b'mp_toujane',
                  b'gametype': b'tdm'}
        info = b''.join(b'\\' + key + b'\\' + value for key, value in fields.items())
        await self.loop.sock_sendto(sock, relay.OOB + b'infoResponse\n' + info, relay_socket)
        return relay_socket

    def route(self):
        return self.http.ws_connect(self.url + '/route', origin=ORIGIN, protocols=['cod2.route.v1'])

    async def test_a_server_on_no_list_is_reached_once_it_answered(self):
        await self.start()
        game, port = self.server()
        found, _ = await asyncio.gather(self.find('%s:%d' % (LOCAL, port)), self.answer(game))
        self.assertEqual(found, {'result': 'answered', 'address': '%s:%d' % (LOCAL, port)})
        header = socket.inet_aton(LOCAL) + struct.pack('!H', port)
        async with self.route() as player:
            await player.send_bytes(header + relay.OOB + b'getchallenge 0 "x"')
            data, sender = await self.heard(game)
            self.assertEqual(data, relay.OOB + b'getchallenge 0 "x"')
            await self.loop.sock_sendto(game, relay.OOB + b'challengeResponse 7', sender)
            self.assertEqual(await player.receive_bytes(timeout=2), header + relay.OOB + b'challengeResponse 7')

    async def join(self, stack, *games):
        """A player whom the first of these servers let in. Also the address the servers see."""
        player = await stack.enter_async_context(self.route())
        for game in games:
            header = relay.BrowserMatch.header(game.getsockname())
            await player.send_bytes(header + relay.OOB + b'connect "\\qport\\1"')
            _, sender = await self.heard(game)
        await self.loop.sock_sendto(games[0], relay.OOB + b'connectResponse', sender)
        self.assertTrue((await player.receive_bytes(timeout=2)).endswith(b'connectResponse'))
        player.place = json.loads(await player.receive_str(timeout=2))['place']
        return player, sender

    async def silent(self, *games):
        await asyncio.sleep(.1)
        for game in games:
            with self.assertRaises(BlockingIOError):
                game.recv(2048)

    async def test_the_goodbye_of_a_game_is_sent_when_its_page_is_gone(self):
        await self.says_goodbye()

    async def test_the_goodbye_is_sent_by_a_relay_that_passes_files_on(self):
        await self.says_goodbye(server_downloads=True)

    async def says_goodbye(self, **options):
        (game, port), (other, second) = self.server(), self.server()
        await self.start(list_server=[(LOCAL, port), (LOCAL, second)], **options)
        old, last = b'\1\0\x10\0' + b'old', b'\2\0\x10\0' + bytes(range(256))
        for how in ('closed', 'broken', 'stopped'):
            async with AsyncExitStack() as stack:
                player, sender = await self.join(stack, game)
                for goodbye in (old, last):
                    await player.send_bytes(KEEPER + goodbye)
                await self.silent(game)
                if how == 'closed':
                    await player.close()
                elif how == 'broken':
                    # Its page can come back for a while. Then it is gone.
                    with patch.object(relay, 'RETURN_TIME', .3):
                        player._response.connection.transport.abort()
                        await self.silent(game)
                else:
                    self.stopping.set()
                # Byte for byte, from the address the server knows, as often as the game says it.
                for _ in range(3):
                    self.assertEqual(await self.heard(game), (last, sender))
                await self.silent(game, other)

    async def test_a_page_whose_line_broke_comes_back_to_its_place(self):
        await self.comes_back()

    async def test_a_page_comes_back_to_a_relay_that_passes_files_on(self):
        # The library ends the work for a connection that is gone by itself then.
        await self.comes_back(server_downloads=True)

    async def comes_back(self, **options):
        game, port = self.server()
        await self.start(list_server=[(LOCAL, port)], **options)
        header, goodbye = relay.BrowserMatch.header(game.getsockname()), b'\1\0\x10\0goodbye'
        async with AsyncExitStack() as stack:
            player, sender = await self.join(stack, game)
            await player.send_bytes(KEEPER + goodbye)
            for how in ('broken', 'not known yet'):
                if how == 'broken':
                    player._response.connection.transport.abort()
                    await asyncio.sleep(.1)
                # What the server says meanwhile is old when the page is back.
                await self.loop.sock_sendto(game, b'\1\0\0\0old', sender)
                await asyncio.sleep(.05)
                if how != 'broken':
                    self.assertTrue((await player.receive_bytes(timeout=2)).endswith(b'old'))
                again = await stack.enter_async_context(self.route())
                await again.send_str('return ' + player.place)
                self.assertEqual(json.loads(await again.receive_str(timeout=2)), {'place': player.place})
                # The server sees the same address and has heard nothing of it. Another line is dead now.
                await again.send_bytes(header + b'\2\0\0\0move')
                self.assertEqual(await self.heard(game), (b'\2\0\0\0move', sender))
                await self.loop.sock_sendto(game, b'\3\0\0\0new', sender)
                self.assertEqual(await again.receive_bytes(timeout=2), header + b'\3\0\0\0new')
                if how != 'broken':
                    self.assertEqual((await player.receive(timeout=2)).data, relay.PLACE_LOST)
                again.place, player = player.place, again
                await self.silent(game)
            # A page asks whether anybody is there.
            await player.send_str('here')
            self.assertEqual(json.loads(await player.receive_str(timeout=2)), {'here': True})
            # The goodbye is still there for the end.
            await player.close()
            for _ in range(3):
                self.assertEqual(await self.heard(game), (goodbye, sender))
            await self.silent(game)
            # The word is worth nothing any more, and no other ever was.
            for word in (player.place, '0' * 32):
                late = await stack.enter_async_context(self.route())
                await late.send_str('return ' + word)
                self.assertEqual((await late.receive(timeout=2)).data, relay.PLACE_LOST)
            for word in ('return', 'return x', 'return ' + 'g' * 32):
                late = await stack.enter_async_context(self.route())
                await late.send_str(word)
                self.assertEqual((await late.receive(timeout=2)).type, relay.WSMsgType.CLOSE)

    async def test_a_page_that_is_left_with_its_connection_open_is_gone_at_once(self):
        game, port = self.server()
        await self.start(list_server=[(LOCAL, port)], server_downloads=True)
        goodbye = b'\1\0\x10\0goodbye'

        async def leave(text, status=204, origin=ORIGIN):
            async with self.http.post(self.url + '/route', data=text, headers={'Origin': origin}) as reply:
                self.assertEqual(reply.status, status)

        async with AsyncExitStack() as stack:
            player, sender = await self.join(stack, game)
            other, second = await self.join(stack, game)
            for page in (player, other):
                await page.send_bytes(KEEPER + goodbye)
            await asyncio.sleep(.05)
            # Only the word that the relay gave this page, and only from a page of the site.
            for text in ('leave ' + '0' * 32, player.place, 'leave', 'leave ' + player.place + 'a'):
                await leave(text)
            await leave('leave ' + player.place, 403, 'https://elsewhere.example')
            await self.silent(game)
            await leave('leave ' + player.place)
            for _ in range(3):
                self.assertEqual(await self.heard(game), (goodbye, sender))
            self.assertEqual((await player.receive(timeout=2)).data, relay.PLACE_LOST)
            await leave('leave ' + player.place)
            await other.send_bytes(relay.BrowserMatch.header(game.getsockname()) + b'\2\0\0\0move')
            self.assertEqual(await self.heard(game), (b'\2\0\0\0move', second))
            await self.silent(game)

    async def test_few_ports_wait_for_their_pages(self):
        game, port = self.server()
        await self.start(list_server=[(LOCAL, port)])
        goodbye = b'\1\0\x10\0goodbye'
        async with AsyncExitStack() as stack:
            with patch.object(relay, 'WAITING_PER_PERSON', 1):
                (first, one), (second, two) = await self.join(stack, game), await self.join(stack, game)
                for player in (first, second):
                    await player.send_bytes(KEEPER + goodbye)
                    await asyncio.sleep(.02)
                    player._response.connection.transport.abort()
                    await asyncio.sleep(.1)
                for _ in range(3):
                    self.assertEqual(await self.heard(game), (goodbye, two))
                await self.silent(game)
            # Nobody whom no server let in keeps a port.
            stranger = await stack.enter_async_context(self.route())
            await stranger.send_bytes(relay.BrowserMatch.header(game.getsockname()) + relay.OOB + b'connect "x"')
            _, sender = await self.heard(game)
            stranger._response.connection.transport.abort()
            await asyncio.sleep(.1)
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as free:
                free.bind(('0.0.0.0', sender[1]))
            # A relay that stops says goodbye for those who wait.
            self.stopping.set()
            for _ in range(3):
                self.assertEqual(await self.heard(game), (goodbye, one))

    async def test_no_goodbye_without_a_reason(self):
        (game, port), (other, second) = self.server(), self.server()
        await self.start(list_server=[(LOCAL, port), (LOCAL, second)])
        goodbye = b'\1\0\x10\0goodbye'
        header = relay.BrowserMatch.header(game.getsockname())
        elsewhere = relay.BrowserMatch.header(other.getsockname())

        async def leaves(*frames, games=(game,)):
            async with AsyncExitStack() as stack:
                player, _ = await self.join(stack, *games)
                for frame in frames:
                    await player.send_bytes(frame)
                    await asyncio.sleep(.02)
                await player.close()
                await asyncio.sleep(.1)

        # The game has said it itself, or it goes to another server.
        await leaves(KEEPER + goodbye, KEEPER + b'\0')
        await self.silent(game, other)
        await leaves(KEEPER + goodbye, elsewhere + relay.OOB + b'connect "x"', KEEPER + goodbye)
        self.assertEqual((await self.heard(other))[0], relay.OOB + b'connect "x"')
        await self.silent(game, other)
        # Only a packet of a game that is on, never a question of its own.
        await leaves(KEEPER + relay.OOB + b'getinfo x')
        await self.silent(game, other)
        # A server that didn't let the player in hears nothing.
        async with self.route() as player:
            await player.send_bytes(header + relay.OOB + b'connect "x"')
            await self.heard(game)
            await player.send_bytes(KEEPER + goodbye)
        await self.silent(game, other)
        # The request that arrives twice is no other server.
        await leaves(header + relay.OOB + b'connect "\\qport\\1"', KEEPER + goodbye)
        self.assertTrue((await self.heard(game))[0].startswith(relay.OOB + b'connect'))
        for _ in range(3):
            self.assertEqual((await self.heard(game))[0], goodbye)
        await self.silent(game, other)

    async def test_nothing_of_a_player_goes_where_nobody_answered(self):
        await self.start()
        game, port = self.server()
        header = socket.inet_aton(LOCAL) + struct.pack('!H', port)
        with patch.object(relay, 'QUESTION_TIMES', (0,)), patch.object(relay, 'QUESTION_TIMEOUT', .3):
            async with self.route() as player:
                for data in (relay.OOB + b'getchallenge', relay.OOB + b'connect "x"', b'\1\0\0\0game', CLIENT):
                    await player.send_bytes(header + data)
                # The relay's one question is all that arrives. A wrong word is no answer.
                asked = await self.answer(game, word=b'0' * 16)
                await asyncio.sleep(.4)
                with self.assertRaises(BlockingIOError):
                    game.recv(2048)
                # The game's next try is behind a new question, and passes after the answer.
                await player.send_bytes(header + relay.OOB + b'getchallenge')
                self.assertNotEqual(await self.answer(game), asked)
                await asyncio.sleep(.1)
                await player.send_bytes(header + relay.OOB + b'getchallenge')
                self.assertEqual((await self.heard(game))[0], relay.OOB + b'getchallenge')

    async def test_what_did_not_answer_reads_the_same_whether_it_is_closed_or_not_a_game(self):
        await self.start()
        other, port = self.server()
        with patch.object(relay, 'QUESTION_TIMES', (0,)), patch.object(relay, 'QUESTION_TIMEOUT', .4):
            started = self.loop.time()
            closed = await self.find('%s:%d' % (LOCAL, free_port()))
            self.assertGreater(self.loop.time() - started, .35)
            _, wrong = await asyncio.gather(self.answer(other, word=b'x'), self.find('%s:%d' % (LOCAL, port)))
        self.assertEqual((closed['result'], wrong['result']), ('silent', 'silent'))

    async def test_a_name_is_looked_up_here_and_checked_after(self):
        await self.start()
        game, port = self.server()
        asked = []

        def look_up(host, port, **kind):
            asked.append((host, port))
            ip = {'play.example.org': LOCAL, 'inside.example.org': '10.0.0.8'}.get(host)
            if ip is None:
                raise socket.gaierror(8, 'unknown')
            return [(socket.AF_INET, socket.SOCK_DGRAM, 17, '', (ip, port))]

        with patch.object(relay.socket, 'getaddrinfo', look_up):
            found, _ = await asyncio.gather(self.find('Play.Example.org:%d' % port), self.answer(game))
            self.assertEqual(found, {'result': 'answered', 'address': '%s:%d' % (LOCAL, port)})
            self.assertEqual(await self.find('inside.example.org'), {'result': 'network'})
            self.assertEqual(await self.find('gone.example.org'), {'result': 'name'})
            self.assertEqual(asked, [('play.example.org', port), ('inside.example.org', 28960),
                                     ('gone.example.org', 28960)])
            # Names that only mean something inside a network are never looked up.
            for name in ('localhost', 'nas', 'nas.local', 'router.lan:28960', 'db.internal'):
                self.assertEqual(await self.find(name), {'result': 'network'})
            self.assertEqual(len(asked), 3)

    async def test_nobody_answers_for_another_address(self):
        await self.start()
        game, port = self.server()
        other, _ = self.server()

        async def elsewhere():
            data, relay_socket = await self.heard(game)
            await self.loop.sock_sendto(other, relay.OOB + b'infoResponse\n\\challenge\\' + data[12:] +
                                        b'\\protocol\\118\\hostname\\T\\mapname\\m\\gametype\\dm', relay_socket)

        with patch.object(relay, 'QUESTION_TIMES', (0,)), patch.object(relay, 'QUESTION_TIMEOUT', .3):
            found, _ = await asyncio.gather(self.find('%s:%d' % (LOCAL, port)), elsewhere())
        self.assertEqual(found['result'], 'silent')

    async def test_several_connections_of_one_person_share_one_allowance(self):
        await self.start()
        game, port = self.server()
        header = socket.inet_aton(LOCAL) + struct.pack('!H', port)

        class Few(relay.Person):
            def __init__(self):
                super().__init__()
                self.packets = relay.Allowance(0, 3)

        with patch.object(relay, 'Person', Few):
            await asyncio.gather(self.find('%s:%d' % (LOCAL, port)), self.answer(game))
            async with self.route() as first, self.route() as second:
                for player in (first, second):
                    for _ in range(3):
                        await player.send_bytes(header + b'\1\0\0\0game')
                await asyncio.sleep(.1)
        for _ in range(3):
            game.recv(2048)
        with self.assertRaises(BlockingIOError):
            game.recv(2048)

    async def test_this_machine_is_reached_only_where_a_list_names_it(self):
        listed, port = self.server()
        other, unlisted = self.server()
        with patch.object(relay, 'own_address', lambda ip: ip == LOCAL), \
                patch.object(relay.socket, 'getaddrinfo',
                             lambda host, port, *_, **kind: [(socket.AF_INET, socket.SOCK_DGRAM, 17, '', (LOCAL, port))]):
            await self.start(list_server=[(LOCAL, port)])
            async with self.http.get(self.url + '/servers') as reply:
                self.assertEqual(await reply.json(), [[LOCAL, port]])
            for host in (LOCAL, 'play.example.org'):
                self.assertEqual(await self.find('%s:%d' % (host, port)),
                                 {'result': 'listed', 'address': '%s:%d' % (LOCAL, port)})
                self.assertEqual(await self.find('%s:%d' % (host, unlisted)), {'result': 'network'})
            async with self.route() as player:
                await player.send_bytes(socket.inet_aton(LOCAL) + struct.pack('!H', unlisted) + relay.OOB + b'getinfo x')
                await player.send_bytes(socket.inet_aton(LOCAL) + struct.pack('!H', port) + relay.OOB + b'getinfo x')
                self.assertEqual((await self.heard(listed))[0], relay.OOB + b'getinfo x')
            with self.assertRaises(BlockingIOError):
                other.recv(2048)

    async def test_a_link_to_the_relays_own_private_server_works_before_the_list_was_read(self):
        listed, port = self.server()
        _, unlisted = self.server()
        with patch.object(relay, 'own_address', lambda ip: ip == LOCAL):
            await self.start(list_server=[(LOCAL, port)])
            self.assertEqual(await self.find('%s:%d' % (LOCAL, unlisted)), {'result': 'network'})
            self.assertEqual(await self.find('%s:%d' % (LOCAL, port)),
                             {'result': 'listed', 'address': '%s:%d' % (LOCAL, port)})
            async with self.route() as player:
                await player.send_bytes(socket.inet_aton(LOCAL) + struct.pack('!H', port) + relay.OOB + b'getinfo x')
                self.assertEqual((await self.heard(listed))[0], relay.OOB + b'getinfo x')

    async def test_only_the_sites_own_pages_may_ask(self):
        await self.start()
        for origin in ({}, {'Origin': 'https://elsewhere.example'}):
            async with self.http.post(self.url + '/servers', data='192.0.2.1', headers=origin) as reply:
                self.assertEqual(reply.status, 403)
        async with self.http.post(self.url + '/servers', data='a' * 301, headers={'Origin': ORIGIN}) as reply:
            self.assertEqual(reply.status, 413)
        self.assertEqual(await self.find('+exec x;quit'), {'result': 'invalid'})

    async def test_without_the_option_only_listed_servers_are_reached(self):
        other, unlisted = self.server()
        await self.start(any_server=False)
        self.assertEqual(await self.find('%s:%d' % (LOCAL, unlisted)), {'result': 'address'})
        async with self.route() as player:
            await player.send_bytes(socket.inet_aton(LOCAL) + struct.pack('!H', unlisted) + relay.OOB + b'getinfo x')
            await asyncio.sleep(.1)
        with self.assertRaises(BlockingIOError):
            other.recv(2048)

    async def test_a_person_asks_for_a_limited_number_of_new_servers(self):
        await self.start()
        with patch.object(relay, 'NEW_SERVERS', 2), patch.object(relay, 'QUESTION_TIMES', (0,)), \
                patch.object(relay, 'QUESTION_TIMEOUT', .05):
            ports = [free_port() for _ in range(3)]
            results = [(await self.find('%s:%d' % (LOCAL, port)))['result'] for port in ports]
            self.assertEqual(results, ['silent', 'silent', 'busy'])
            # Packets on the game's route count the same way.
            last, port = self.server()
            async with self.route() as player:
                await player.send_bytes(socket.inet_aton(LOCAL) + struct.pack('!H', port) + relay.OOB + b'getinfo x')
                await asyncio.sleep(.1)
            with self.assertRaises(BlockingIOError):
                last.recv(2048)
            # Trying one of them again is no new one.
            self.assertEqual((await self.find('%s:%d' % (LOCAL, ports[0])))['result'], 'silent')

    async def test_many_players_ask_one_silent_server_once(self):
        await self.start()
        game, port = self.server()
        with patch.object(relay, 'QUESTION_TIMES', (0,)), patch.object(relay, 'QUESTION_TIMEOUT', .2):
            found = await asyncio.gather(*(self.find('%s:%d' % (LOCAL, port)) for _ in range(5)))
        self.assertEqual({reply['result'] for reply in found}, {'silent'})
        game.recv(2048)
        with self.assertRaises(BlockingIOError):
            game.recv(2048)


class OpenServerLimits(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.now = 1000
        loop = asyncio.get_running_loop()
        clock = patch.object(loop, 'time', lambda: self.now)
        clock.start()
        self.addCleanup(clock.stop)
        self.servers = relay.OpenServers()
        self.addCleanup(self.servers.close)
        self.asked = []

        async def question(address):
            self.asked.append(address)

        self.servers.question = question

    async def settle(self):
        for _ in range(3):
            await asyncio.sleep(0)

    def test_only_public_addresses_of_somebodys_computer(self):
        for ip in ('0.0.0.0', '10.1.2.3', '100.64.0.1', '127.0.0.1', '169.254.169.254', '172.16.0.1', '172.31.255.255',
                   '192.0.0.9', '192.0.2.1', '192.88.99.1', '192.168.1.1', '198.18.0.1', '198.51.100.1', '203.0.113.1',
                   '224.0.0.1', '239.255.255.250', '240.0.0.1', '255.255.255.255'):
            self.assertFalse(relay.public_server(ip), ip)
        for ip in ('1.1.1.1', '100.128.0.1', '172.32.0.1', '223.255.255.1'):
            self.assertTrue(relay.public_server(ip), ip)

    def test_addresses_and_names_have_one_reading(self):
        for text, expected in (('8.8.4.4', ('8.8.4.4', 28960)), (' Play.Example.ORG:28961\n', ('play.example.org', 28961)),
                               ('8.8.4.4:1', ('8.8.4.4', 1)), ('a-b.example', ('a-b.example', 28960))):
            self.assertEqual(relay.server_name(text), expected)
        for text in ('', ':28960', '8.8.4.4:', '8.8.4.4:0', '8.8.4.4:65536', '8.8.4.4:028960', '8.8.4', '134744072', '0x8.8.4.4',
                     '8.8.4.0x4', '08.8.4.4', '8.8.4.4.', '256.1.1.1', '[::1]:28960', '::1', 'a..b', '-a.example', 'a b.example',
                     'a.example;quit', 'a.example/x', 'user@a.example', 'a' * 64 + '.example', 'é.example'):
            self.assertIsNone(relay.server_name(text), text)

    async def test_an_answer_is_renewed_while_somebody_plays_and_then_ends(self):
        address, person = ('8.8.4.4', 28960), relay.Person()
        self.servers.answered[address] = self.now
        self.assertTrue(self.servers.permits(address, person))
        await self.settle()
        self.assertEqual(self.asked, [])
        self.now += relay.ANSWER_RENEWAL + 1
        self.assertTrue(self.servers.permits(address, person))
        await self.settle()
        self.assertEqual(self.asked, [address])
        self.now += relay.ANSWER_LIFETIME
        self.assertFalse(self.servers.permits(address, person))

    async def test_one_machine_and_everybody_together_have_a_ceiling(self):
        person = relay.Person()
        with patch.object(relay, 'NEW_SERVERS', 10**6):
            asked = sum(self.servers.ask(('8.8.4.4', port), person) is not None for port in range(2000, 2100))
            self.assertEqual(asked, 30)
            asked += sum(self.servers.ask(('8.8.%d.1' % n, 28960), person) is not None for n in range(200))
        self.assertEqual(asked, 90)

    async def test_private_ranges_are_refused_on_the_game_route_too(self):
        person = relay.Person()
        for address in (('10.0.0.1', 28960), ('127.0.0.1', 28960), ('224.0.0.1', 28960), ('8.8.4.4', 0)):
            self.assertFalse(self.servers.permits(address, person))
        # Name, time and router services are nobody's game server.
        for port in (53, 123, 161, 1023):
            self.assertFalse(self.servers.permits(('8.8.4.4', port), person))
            self.assertEqual(await self.servers.find(person, '8.8.4.4', port), ('port', None))
        self.assertTrue(relay.own_address(LOCAL))
        self.assertFalse(relay.own_address('8.8.4.4'))
        with patch.object(relay, 'own_address', lambda ip: True):
            self.assertFalse(self.servers.permits(('8.8.4.4', 28960), person))
            self.assertEqual(await self.servers.find(person, '8.8.4.4', 28960), ('network', None))
        await self.settle()
        self.assertEqual(self.asked, [])

    async def test_one_home_shares_its_limits_and_leaving_refills_nothing(self):
        people = relay.People()
        person = people['2001:db8:1:2::1']
        self.assertIs(people['2001:db8:1:2:ffff::9'], person)
        self.assertIsNot(people['2001:db8:1:3::1'], person)
        self.assertIsNot(people['192.0.2.1'], people['192.0.2.2'])
        self.assertEqual(sum(person.sends(b'x' * 100, self.now) for _ in range(1200)), 1000)
        self.assertIs(people['2001:db8:1:2::1'], person)
        self.now += 1
        self.assertEqual(sum(person.sends(b'x' * 2048, self.now) for _ in range(1000)), 128)
        # Idle ones are forgotten, but never one with a game open.
        person.routes = 1
        self.now += relay.NEW_SERVERS_WINDOW + 1
        people.forget(self.now)
        self.assertIs(people['2001:db8:1:2::1'], person)
        person.routes = 0
        people.forget(self.now)
        self.assertEqual(people.known, {})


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


class MatchLimits(unittest.IsolatedAsyncioTestCase):
    """What one address, a crowd and a dishonest host page can do to a match."""
    HOME = '198.51.100.1'
    INFO = relay.OOB + b'getinfo x'

    def setUp(self):
        self.sent = []
        self.match = relay.BrowserMatch(None, self.HOME)
        self.match.authority = ('192.0.2.200', 20700)
        self.match.transport = SimpleNamespace(sendto=lambda data, address: self.sent.append((data, address)))

    def player(self, address, now=0):
        self.assertTrue(self.match.accepts(relay.OOB + b'getchallenge', address, now))
        self.assertTrue(self.match.reply(relay.OOB + b'challengeResponse 5', address, now))
        self.assertTrue(self.match.accepts(relay.OOB + b'connect "\\challenge\\5"', address, now))
        self.assertFalse(self.match.accepts(self.answer(address), address, now))
        self.assertTrue(self.match.peers[address].player)

    def answer(self, address):
        """What the game's client says to the echo that the relay sent to this address."""
        questions = [data for data, to in self.sent if to == address and data.startswith(relay.OOB + b'echo ')]
        return relay.OOB + questions[-1][len(relay.OOB + b'echo '):]

    def test_only_public_addresses_and_this_machine_take_part(self):
        for ip in ('10.0.0.1', '192.168.1.5', '172.16.0.1', '127.0.0.1', '169.254.1.1', '100.64.0.1',
                   '224.0.0.1', '255.255.255.255', '0.0.0.0', '198.51.100.2'):
            self.assertFalse(self.match.accepts(self.INFO, (ip, 28960), 0), ip)
        self.assertFalse(self.match.accepts(self.INFO, ('8.8.8.8', 0), 0))
        for ip in ('8.8.8.8', self.HOME):
            self.assertTrue(self.match.accepts(self.INFO, (ip, 28960), 0), ip)

    def test_a_forged_question_brings_one_answer_and_no_stream(self):
        victim = '8.8.8.8', 28960
        self.assertTrue(self.match.accepts(relay.OOB + b'getstatus x', victim, 0))
        reply = relay.OOB + b'infoResponse\n' + bytes(1500)
        self.assertEqual([self.match.reply(reply, victim, 0) for _ in range(3)], [True, False, False])
        # A steady stream of forged questions stays a trickle.
        total = 0
        for tick in range(1000):
            now = tick / 100
            if self.match.accepts(self.INFO, victim, now) and self.match.reply(reply, victim, now):
                total += len(reply)
        self.assertLess(total, 10240 + 2048 * 10)
        # Game packets need somebody who joined.
        self.assertFalse(self.match.reply(b'snapshot', victim, 100))

    def test_many_forged_addresses_share_one_allowance(self):
        reply, total = relay.OOB + bytes(2000), 0
        for n in range(5000):
            address, now = ('8.8.%d.%d' % (n // 256, n % 256), 28960), n / 1000
            if self.match.accepts(self.INFO, address, now) and self.match.reply(reply, address, now):
                total += len(reply)
        self.assertLessEqual(total, 64 * 1024 * 6)
        self.assertLessEqual(len(self.match.peers), relay.MATCH_PEERS)
        self.assertLessEqual(len(self.match.visitors.known), relay.MATCH_VISITORS)

    def test_silent_addresses_are_forgotten(self):
        matches = relay.BrowserMatches(ORIGIN, self.match.ip, [28960])
        self.match.visitors = matches.visitors
        matches.open[self.match.address] = self.match
        self.assertTrue(self.match.accepts(relay.OOB + b'getstatus x', ('8.8.8.8', 28960), 0))
        matches.forget(relay.VISITOR_LIFETIME)
        self.assertEqual((len(self.match.peers), len(matches.visitors.known)), (1, 1))
        matches.forget(relay.VISITOR_LIFETIME + 1)
        self.assertEqual((self.match.peers, matches.visitors.known, self.match.pending_status), ({}, {}, {}))

    def test_only_who_receives_the_relays_own_word_becomes_a_player(self):
        address, elsewhere = ('8.8.8.8', 1000), ('8.8.8.8', 1001)
        connect = relay.OOB + b'connect "\\challenge\\%s\\name\\x"'
        self.assertTrue(self.match.accepts(connect % b'5', address, 0))
        self.match.reply(relay.OOB + b'challengeResponse 5', address, 0)
        for wrong in (b'6', b'55', b'-5', b''):
            self.match.accepts(connect % wrong, address, 1)
        self.assertFalse(self.match.accepts(b'\1\0\0\0x', address, 2))
        self.assertEqual([data for data, _ in self.sent], [relay.OOB + b'challengeResponse 5'])
        # The right number lets the join go on, and asks for the word.
        self.match.accepts(connect % b'5', elsewhere, 3)
        self.assertFalse(self.match.peers[elsewhere].joining)
        self.assertTrue(self.match.accepts(connect % b'5', address, 3))
        self.assertTrue(self.match.accepts(b'\1\0\0\0x', address, 3))
        self.assertFalse(self.match.peers[address].player)
        word = self.answer(address)
        self.assertRegex(word, br'^\xff{4}cod2-[0-9a-f]{16}$')
        for wrong in (word[:-1], word + b'0', relay.OOB, relay.OOB + b'cod2-' + b'0' * 16):
            self.match.accepts(wrong, address, 3)
        self.match.accepts(word, elsewhere, 3)
        self.assertFalse(self.match.peers[address].player or self.match.peers[elsewhere].player)
        # A lost question is asked again, but not with every packet.
        self.sent.clear()
        for tick in range(30):
            self.match.accepts(b'\1\0\0\0x', address, 4 + tick / 10)
        self.assertEqual(len(self.sent), 3)
        self.assertFalse(self.match.accepts(word, address, 7))
        self.assertTrue(self.match.peers[address].player)
        self.assertFalse(self.match.accepts(word, address, 7))

    def test_a_dishonest_host_cannot_turn_a_forged_join_into_a_flood(self):
        victim = '8.8.8.8', 28960
        self.match.accepts(relay.OOB + b'getchallenge', victim, 0)
        self.match.reply(relay.OOB + b'challengeResponse 5', victim, 0)
        # The host knows its number and can tell it to whoever forges packets.
        self.match.accepts(relay.OOB + b'connect "\\challenge\\5"', victim, 0)
        for tick in range(10000):
            now = tick / 1000
            self.match.accepts(b'\1\0\0\0forged', victim, now)
            self.match.reply(bytes(1400), victim, now)
        self.assertFalse(self.match.peers[victim].player)
        self.assertLess(sum(len(data) for data, _ in self.sent), 10240 + 2048 * 10)

    def test_many_matches_give_one_address_no_more_than_one(self):
        shared = relay.MatchVisitors(self.HOME)
        matches = [relay.BrowserMatch(None, self.HOME, shared) for _ in range(20)]
        victim, reply, total = ('8.8.8.8', 28960), relay.OOB + bytes(1500), 0
        for match in matches:
            match.authority, match.transport = self.match.authority, self.match.transport
        for tick in range(2000):
            for match in matches:
                if match.accepts(self.INFO, victim, tick / 200) and match.reply(reply, victim, tick / 200):
                    total += len(reply)
        self.assertLess(total, 10240 + 2048 * 10)

    def test_a_joined_player_asks_no_more_than_a_stranger(self):
        near, far, other = (self.HOME, 40000), ('8.8.8.8', 28960), (self.HOME, 40001)
        self.match.accepts(relay.OOB + b'getchallenge', near, 0)
        self.match.reply(relay.OOB + b'challengeResponse 5', near, 0)
        self.match.accepts(relay.OOB + b'connect "\\challenge\\5"', near, 0)
        self.assertTrue(self.match.peers[near].player)
        self.player(far)
        for player in (near, far):
            asked = sum(self.match.accepts(relay.OOB + word, player, 10 + tick / 100)
                        for tick in range(1000) for word in (b'getstatus x', b'getchallenge'))
            self.assertLessEqual(asked, 20 + 10 * 10)
            self.assertGreaterEqual(asked, 100)
            # The match itself and the voice go on beside it.
            self.assertTrue(self.match.accepts(b'\1\0\0\0x', player, 20))
        # Somebody else behind this machine's address has an allowance of their own.
        self.assertTrue(self.match.accepts(self.INFO, other, 19.99))

    def test_only_players_of_this_machine_carry_the_browser_mark(self):
        own, computer = b'c0d2eb' + b'5' * 26, b'0123456789abcdef' * 2
        for now, (address, player, passes) in enumerate((
                ((self.HOME, 40000), own, True), (('8.8.8.8', 28960), own, False),
                (('8.8.4.4', 28960), computer, True), (('9.9.9.9', 28960), own.upper(), False))):
            self.assertTrue(self.match.accepts(relay.OOB + b'getchallenge', address, now))
            self.match.reply(relay.OOB + b'challengeResponse 5', address, now)
            request = relay.OOB + b'connect "\\challenge\\5\\CL_hwid2\\%s\\name\\x"' % player
            self.assertEqual(self.match.accepts(request, address, now), passes, address)
            self.assertEqual(self.match.peers[address].joining, passes)
        # Nor may somebody who already joined come back with it. A name is only a name.
        self.player(('8.8.8.8', 28961), 4)
        for text, passes in ((b'cl_hwid2\\' + own, False), (b'name\\' + own, True)):
            request = relay.OOB + b'connect "\\challenge\\5\\%s"' % text
            self.assertEqual(self.match.accepts(request, ('8.8.8.8', 28961), 5), passes)

    def test_a_browser_player_of_this_machine_needs_no_word(self):
        address = self.HOME, 40000
        self.match.accepts(relay.OOB + b'getchallenge', address, 0)
        self.match.reply(relay.OOB + b'challengeResponse 5', address, 0)
        self.match.accepts(relay.OOB + b'connect "\\challenge\\5"', address, 0)
        self.assertTrue(self.match.peers[address].player)
        self.assertEqual(len(self.sent), 1)

    def test_key_checks_name_somebody_present_and_stay_rare(self):
        request = relay.OOB + b'getIpAuthorize %d 8.8.8.8 "mods/x" 0 PB "abc"'
        self.match.authorize(request % 1, 0)
        self.assertEqual(self.sent, [])
        self.match.accepts(relay.OOB + b'getchallenge', ('8.8.8.8', 5), 0)
        for n in range(60):
            self.match.authorize(request % n, 0)
        self.assertEqual(len(self.sent), 20)
        self.assertEqual({address for _, address in self.sent}, {self.match.authority})
        self.sent.clear()
        self.match.authorize(request % 99, relay.VISITOR_LIFETIME + 1)
        self.assertEqual(self.sent, [])

    def test_the_key_server_is_silent_only_while_a_game_goes_on_asking_in_vain(self):
        visitor = '8.8.8.8', 5
        def ask(now):
            self.match.accepts(relay.OOB + b'getchallenge', visitor, now)
            self.match.authorize(relay.OOB + b'getIpAuthorize 1 8.8.8.8 "" 0', now)
        self.match.edition = 'stock'
        self.assertEqual(self.match.key_server(0), 'answers')
        for now in (0, 3, 6):
            ask(now)
        self.assertEqual(self.match.key_server(7), 'answers')
        self.assertEqual(self.match.key_server(8), 'silent')
        # Nobody asks any more, so nobody knows. Two lost packets long after are no silence either.
        self.assertEqual(self.match.key_server(6 + relay.KEY_SERVER_MEMORY + 1), 'answers')
        for now in (100, 109):
            ask(now)
        self.assertEqual(self.match.key_server(110), 'answers')
        ask(112)
        self.assertEqual(self.match.key_server(112), 'silent')
        # An answer that is too late to let anybody in still shows that the key server is there.
        self.match.pending.clear()
        async def late():
            self.match.datagram_received(relay.OOB + b'ipAuthorize 1 accept KEY_IS_GOOD 7', self.match.authority)
        asyncio.run(late())
        self.assertTrue(self.match.incoming.empty())
        self.assertEqual(self.match.key_server(112), 'answers')
        # After twenty minutes the game lets players in without it.
        for now in (200, 203, 209):
            ask(now)
        self.assertEqual(self.match.key_server(209), 'silent')
        self.assertTrue(self.match.reply(relay.OOB + b'challengeResponse 5', visitor, 209))
        self.assertEqual(self.match.key_server(209), 'answers')
        for now in (300, 303, 309):
            ask(now)
        for edition, authority in (('cod2x', self.match.authority), ('stock', None)):
            self.match.edition, self.match.authority = edition, authority
            self.assertIsNone(self.match.key_server(309))

    def test_a_crowd_never_displaces_players(self):
        players = [('9.9.9.%d' % n, 28960) for n in range(1, 65)]
        for n, address in enumerate(players):
            self.player(address, n)
        for n in range(3000):
            self.match.accepts(self.INFO, ('8.8.%d.%d' % (n // 256, n % 256), 28960), 64 + n / 100)
        self.assertEqual(len(self.match.peers), relay.MATCH_PEERS)
        for address in players:
            self.assertTrue(self.match.accepts(b'\1\0\0\0x', address, 95))

    def test_player_traffic_has_a_ceiling_each_and_together(self):
        players = [('9.9.9.%d' % n, 28960) for n in range(1, 21)]
        for address in players:
            self.player(address)
        self.sent.clear()
        for _ in range(400):
            self.match.reply(bytes(1400), players[0], 0)
        self.assertLessEqual(sum(len(data) for data, _ in self.sent), 256 * 1024)
        for address in players:
            for _ in range(400):
                self.match.reply(bytes(1400), address, 0)
        self.assertLessEqual(sum(len(data) for data, _ in self.sent), 2 * 1024 * 1024)
        # A normal match, twenty updates a second at the game's highest rate, fits.
        self.sent.clear()
        for tick in range(1, 21):
            for address in players:
                self.assertTrue(self.match.reply(bytes(1250), address, 10 + tick / 20))

    def test_silence_ends_what_an_address_may_receive(self):
        visitor, player = ('8.8.8.8', 1), ('9.9.9.9', 1)
        self.match.accepts(self.INFO, visitor, 0)
        self.player(player)
        self.assertFalse(self.match.reply(relay.OOB + b'infoResponse', visitor, relay.VISITOR_LIFETIME + 1))
        # The game itself waits 240 seconds for a player who loads slowly.
        self.assertTrue(self.match.reply(b'snapshot', player, 240))
        self.assertFalse(self.match.reply(b'snapshot', player, relay.PLAYER_LIFETIME + 1))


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
