import asyncio
import random
import socket
import struct
import sys
import unittest
from unittest.mock import AsyncMock
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'web'))
import server_directory
from server_directory import RESPONSE, ServerDirectory, _parse_reply, parse_servers, spread


PACKET_RECORDS = 111
FIXTURES = Path(__file__).resolve().parents[2] / 'tests/launcher/fixtures'


def master_response(*servers, end=b'EOF'):
    """One packet as the masters send it. EOT ends a packet, and only the last one of a list ends with EOF."""
    records = (socket.inet_aton(host) + struct.pack('!H', port) for host, port in servers)
    return RESPONSE + b'\n\0' + b''.join(b'\\' + row for row in records) + b'\\' + end + bytes(3)


def master_list(servers):
    servers = list(servers)
    parts = [servers[i:i + PACKET_RECORDS] for i in range(0, len(servers), PACKET_RECORDS)] or [[]]
    return [master_response(*part, end=b'EOF' if part is parts[-1] else b'EOT') for part in parts]


class QuickLoop(asyncio.SelectorEventLoop):
    """Time passes only when everybody waits, and then at once."""

    def __init__(self):
        super().__init__()
        self.now = 0
        select = self._selector.select

        def skip(timeout):
            events = select(0)
            if not events and timeout:
                self.now += timeout
            return events

        self._selector.select = skip

    def time(self):
        return self.now


def many_servers(count):
    """As the real lists are: a third alone at its address, the others on hosts that run up to 60."""
    servers, host = [], 0
    sizes = [60, 45, 40, 33, 30, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 2]
    while len(servers) < count:
        size = min(sizes[host % 17] if host % 50 < 17 else 1, count - len(servers))
        servers += [(f'192.0.{host >> 8}.{host & 255}', 28960 + i) for i in range(size)]
        host += 1
    return servers


class SweepTests(unittest.TestCase):
    def sweep(self, servers, seconds, lost=0):
        """Run the relay's own questions for a while. Gives when each was asked, and how many rows were empty each second."""
        asked, empty = [], []
        directory = ServerDirectory([], [('127.0.0.1', 27950)])
        directory.query = AsyncMock(side_effect=lambda master, protocol: set(servers) if protocol == 118 else set())
        chance, missing = random.Random(4), set()

        async def play():
            loop = asyncio.get_running_loop()

            async def endpoint(make, **_):
                replies = make()

                def sendto(data, peer):
                    asked.append((loop.time(), peer))
                    # Never two of one server in a row.
                    if peer in missing or chance.random() >= lost:
                        missing.discard(peer)
                        info = (server_directory.OOB + b'infoResponse\n\\challenge\\' + data.split()[1] +
                                br'\protocol\118\hostname\Cedar\mapname\mp_toujane\gametype\dm')
                        loop.call_later(.08, replies.datagram_received, info, peer)
                    else:
                        missing.add(peer)

                return unittest.mock.Mock(sendto=sendto), replies

            with unittest.mock.patch.object(loop, 'create_datagram_endpoint', endpoint):
                worker = asyncio.create_task(directory.keep_fresh())
                for _ in range(seconds):
                    await asyncio.sleep(1)
                    empty.append(sum(len(row) == 2 for row in directory.rows(loop.time())))
                worker.cancel()
                await asyncio.gather(worker, return_exceptions=True)

        with asyncio.Runner(loop_factory=QuickLoop) as runner:
            runner.run(play())
        return asked, empty

    def test_every_row_keeps_its_details(self):
        for count, full in ((560, 11), (1000, 19)):
            for lost in (0, .05):
                with self.subTest(count=count, lost=lost):
                    servers = many_servers(count)
                    self.assertEqual(len(set(servers)), count)
                    asked, empty = self.sweep(servers, 200, lost)
                    if not lost:
                        self.assertEqual(set(empty[full:]), {0})
                    # Some of the replies that never came belong to the first pass.
                    self.assertEqual(set(empty[3 * full:]), {0})
                    self.assertGreater(empty[0], 0)
                    times = [at for at, _ in asked]
                    self.assertGreater(min(b - a for a, b in zip(times, times[60:])), 1)
                    last = {}
                    for at, (ip, _) in asked:
                        self.assertGreater(at - last.get(ip, -1), .0999, ip)
                        last[ip] = at

    def looks(self, servers, looks, seconds, *, silent=0, reserved=0, lost=()):
        """Somebody looks at these times, until the list has all it can get. Gives the questions and what each one saw."""
        asked, saw = [], []
        directory = ServerDirectory([], [('127.0.0.1', 27950)])
        directory.query = AsyncMock(side_effect=lambda master, protocol: set(servers) if protocol == 118 else set())
        dead = set(servers[::silent]) if silent else set()
        private = set(servers[1::reserved]) if reserved else set()
        lost = list(lost)

        async def play():
            loop = asyncio.get_running_loop()

            async def endpoint(make, **_):
                replies = make()

                def sendto(data, peer):
                    command, word = data[4:].split()
                    asked.append((loop.time(), peer, command))
                    if peer in dead:
                        return
                    if peer in lost:
                        lost.remove(peer)
                        return
                    if command == b'getinfo':
                        reply = (b'infoResponse\n\\challenge\\' + word + br'\protocol\118\hostname\Cedar\mapname\mp_toujane'
                                 br'\gametype\dm\clients\2\sv_maxclients\14')
                    else:
                        reply = (b'statusResponse\n\\challenge\\' + word + br'\protocol\118\shortversion\1.3\sv_hostname\Cedar'
                                 br'\mapname\mp_toujane\g_gametype\dm\sv_maxclients\16\sv_privateClients' + b'\\' +
                                 (b'4' if peer in private else b'0') + b'\\motd\\Juniper\n7 40 "Alder"\n-1 60 "^1Birch \\x"\n')
                    loop.call_later(.08, replies.datagram_received, server_directory.OOB + reply, peer)

                return unittest.mock.Mock(sendto=sendto), replies

            async def person():
                start, mark, rows = loop.time(), None, {}
                full = ends = None
                while True:
                    await directory.refresh()
                    directory.look()
                    found = directory.rows(loop.time(), launcher=True) if mark is None else directory.rows_since(loop.time(), mark)
                    rows.update({row[:2]: row for row in found if len(row) == 4})
                    mark, (first, later) = directory.mark, directory.outstanding(loop.time())
                    if full is None and len(rows) == len(servers) - len(dead):
                        full = loop.time() - start
                    if ends is None and not first:
                        ends = loop.time() - start
                    if not first and not later:
                        saw.append((full, ends, loop.time() - start, rows))
                        return
                    await asyncio.sleep(.75)

            with unittest.mock.patch.object(loop, 'create_datagram_endpoint', endpoint):
                people = [loop.call_later(at, lambda: tasks.append(asyncio.create_task(person()))) for at in looks]
                await asyncio.sleep(seconds)
                self.assertEqual((len(people), all(task.done() for task in tasks)), (len(tasks), True))
                for task in tasks:
                    task.result()
                over = directory.watch.done()
                directory.watch.cancel()
                await asyncio.gather(directory.watch, return_exceptions=True)
                return directory, over

        tasks = []
        with asyncio.Runner(loop_factory=QuickLoop) as runner:
            directory, over = runner.run(play())
        return asked, saw, directory, over

    def test_a_list_is_asked_for_while_somebody_looks_and_shared(self):
        servers = many_servers(560)
        asked, saw, directory, over = self.looks(servers, (0, 4, 50), 130, silent=10, reserved=3)
        first, during, next_one = saw
        self.assertLess(first[0], 12, 'every server that answers')
        self.assertLess(first[1], 12, 'the end of the refresh')
        self.assertLess(first[2], 18, 'the public places of all')
        self.assertLess(during[1], 12)
        self.assertLess(next_one[1], .1, 'somebody else looked in the last minute')
        self.assertEqual(len(next_one[3]), 504)
        for number, server in enumerate(servers):
            if number % 10:
                places = server_directory.text_row(first[3][server][3])['sv_maxclients']
                self.assertEqual(places, '14' if number % 3 == 1 else '16', 'the public places, also with reserved ones')
        for row in first[3].values():
            fields = server_directory.text_row(row[3])
            self.assertEqual((fields['shortversion'], fields['clients']), ('1.3', '2'))
        # Nobody is asked before the first look, nor a minute after the last.
        self.assertTrue(over)
        times = [at for at, _, _ in asked]
        self.assertLess(times[-1], 50 + first[2] + 61)
        self.assertGreater(min(b - a for a, b in zip(times, times[60:])), 1)
        last, count = {}, Counter(peer for _, peer, _ in asked)
        for at, (ip, _), _ in asked:
            self.assertGreater(at - last.get(ip, -1), .0999, ip)
            last[ip] = at
        self.assertGreaterEqual(min(count.values()), 4, 'the rows are renewed')
        self.assertLessEqual(max(count.values()), 2 * 130 / server_directory.RENEW_SECONDS)
        # The players' names came with every one of these replies.
        kept = repr([directory.launcher_details, directory.details, saw])
        for name in ('Alder', 'Birch', 'Juniper'):
            self.assertNotIn(name, kept)
        self.assertIn('Cedar', kept)

    def test_one_look_ends_a_minute_later(self):
        asked, saw, _, over = self.looks(many_servers(40), (3,), 90)
        self.assertTrue(over)
        self.assertGreaterEqual(asked[0][0], 3)
        self.assertLess(asked[-1][0], 3 + saw[0][2] + 60)
        self.assertGreater(asked[-1][0], 3 + 40)

    def test_a_lost_reply_is_asked_for_again(self):
        servers = many_servers(40)
        _, saw, _, _ = self.looks(servers, (0,), 30, lost=servers[5:9])
        full, ends, last, rows = saw[0]
        self.assertEqual(len(rows), 40)
        self.assertLess(last, 7)  # All at one address, so 4 s for the first question alone.

    def test_a_status_reply_leaves_its_players_behind(self):
        fields = (br'\challenge\xyz\protocol\120\sv_hostname\Cedar\mapname\mp_toujane\g_gametype\sd\shortversion\1.4.6'
                  br'\sv_maxclients\20\sv_privateClients\2\pswrd\0\fs_game\main')
        packet = server_directory.OOB + b'statusResponse\n' + fields + b'\n12 40 "Alder"\n-3 999 "Bi\xffrch"\n0 1 "7 7 \\x"\n'
        row = server_directory.status_row(packet, b'xyz')
        self.assertEqual(row, {'protocol': '120', 'hostname': 'Cedar', 'mapname': 'mp_toujane', 'gametype': 'sd', 'shortversion': '1.4.6',
                               'pswrd': '0', 'game': 'main', 'clients': '3'})
        self.assertEqual(server_directory.text_row(server_directory.row_text(row)), row)
        self.assertEqual(server_directory.status_row(packet.replace(b'Clients\\2', b'Clients\\0'), b'xyz')['sv_maxclients'], '20')
        self.assertIsNone(server_directory.status_row(packet, b'abc'))
        self.assertIsNone(server_directory.status_row(packet.replace(b'statusResponse', b'infoResponse'), b'xyz'))
        long = packet.replace(b'Cedar', b'C' * 900).replace(b'\\pswrd', b'\\x\\' + b'y' * 3000 + b'\\pswrd')
        self.assertLess(len(server_directory.row_text(server_directory.status_row(long, b'xyz'))), 1024)

    def test_servers_of_one_address_are_far_apart(self):
        servers = many_servers(560)
        order = spread(servers)
        self.assertEqual(order, spread(set(servers)))
        self.assertCountEqual(order, servers)
        # Whoever asks from the top, at any pace, asks no address in a row.
        for start in range(0, 560, 60):
            self.assertLessEqual(max(Counter(ip for ip, _ in order[start:start + 60]).values()), 9)
        self.assertGreater(max(Counter(ip for ip, _ in sorted(servers)[:60]).values()), 50)


class DirectoryTests(unittest.IsolatedAsyncioTestCase):
    def test_only_complete_public_ipv4_addresses_are_admitted(self):
        packet = master_response(('127.0.0.1', 123), ('8.8.8.8', 28960),
                                 ('224.0.0.1', 28960), ('1.1.1.1', 0), ('1.1.1.1', 53),
                                 ('1.1.1.1', 1023), ('1.1.1.1', 1024))
        self.assertEqual(list(parse_servers(packet)), [('8.8.8.8', 28960), ('1.1.1.1', 1024)])
        self.assertEqual(list(parse_servers(RESPONSE + b'\\abc')), [])
        self.assertEqual(list(parse_servers(b'invalid' + packet)), [])

    def test_continuation_packet_must_end_at_a_record_boundary(self):
        first = ('8.8.8.8', 28960)
        continuation = master_response(first)[:-6]
        self.assertEqual(list(parse_servers(continuation)), [first])
        self.assertEqual(list(parse_servers(continuation + b'abc')), [])
        self.assertEqual(list(parse_servers(master_response(first, end=b'EOT'))), [first])

    @unittest.skipUnless(FIXTURES.is_dir(), 'the recorded replies are not in this copy of the source')
    def test_recorded_replies_are_read_whole(self):
        found = {path.name: _parse_reply(path.read_bytes()) for path in sorted(FIXTURES.glob('*-1*.bin'))}
        self.assertEqual({name: (len(servers), ends) for name, (servers, ends) in found.items()}, {
            'cod2master.activision.com-118.bin': (111, False), 'cod2master.activision.com-120.bin': (91, True),
            'master.cod2x.me-118.bin': (111, False), 'master.cod2x.me-120.bin': (111, False)})

    async def test_a_list_of_several_packets_arrives_whole(self):
        listed = [('8.8.8.8', 20000 + i) for i in range(400)]
        packets = master_list(listed)
        self.assertEqual([len(packet) for packet in packets[:3]], [808] * 3)
        replies = {118: packets, 120: master_list([])}
        master, _ = await self.start_master(replies)
        directory = ServerDirectory([], [master])
        # In order, with the last packet first, and with it in the middle.
        for order in (packets, packets[::-1], [packets[0], packets[3], packets[1], packets[2]]):
            replies[118] = order
            result = await directory.query(master, 118)
            self.assertEqual((result, type(result)), (set(listed), set))
        started = asyncio.get_running_loop().time()
        await directory.refresh()
        self.assertEqual(directory.servers, set(listed))
        self.assertLess(asyncio.get_running_loop().time() - started, 1, 'the end is known, so nobody waits for the timeout')

        # Without its end a list is no reason to drop anybody, however short or empty it is.
        for lost in (packets[:3], [master_response(listed[0], end=b'EOT')], [master_response(end=b'EOT')]):
            replies[118] = lost
            directory.next_refresh = 0
            with unittest.mock.patch('server_directory.MASTER_TIMEOUT', .3):
                await directory.refresh()
            self.assertEqual(directory.servers, set(listed))
        replies[118] = packets[3:]
        directory.next_refresh = 0
        await directory.refresh()
        self.assertEqual(directory.servers, set(listed[333:]))

    async def test_packets_after_the_end_cannot_hold_the_list_open(self):
        class Endless(asyncio.DatagramProtocol):
            def connection_made(self, transport):
                self.transport = transport

            def datagram_received(self, data, peer):
                async def send():
                    while True:
                        self.transport.sendto(master_response(('8.8.8.8', 28960)), peer)
                        await asyncio.sleep(.05)
                tasks.append(asyncio.create_task(send()))

        tasks, loop = [], asyncio.get_running_loop()
        transport, _ = await loop.create_datagram_endpoint(Endless, local_addr=('127.0.0.1', 0))
        self.addCleanup(transport.close)
        started = loop.time()
        with unittest.mock.patch('server_directory.MASTER_TIMEOUT', .6):
            await ServerDirectory([], []).query(transport.get_extra_info('sockname'), 118)
        self.assertLess(loop.time() - started, .8)
        tasks[0].cancel()

    async def start_master(self, replies):
        queries = []

        class Master(asyncio.DatagramProtocol):
            def connection_made(self, transport):
                self.transport = transport

            def datagram_received(self, data, peer):
                protocol = int(data.split()[1])
                queries.append(protocol)
                for packet in replies[protocol]:
                    self.transport.sendto(packet, peer)

        loop = asyncio.get_running_loop()
        transport, _ = await loop.create_datagram_endpoint(Master, local_addr=('127.0.0.1', 0))
        self.addCleanup(transport.close)
        return transport.get_extra_info('sockname'), queries

    async def test_master_protocols_and_seed_ports_survive_cached_refresh(self):
        replies = {p: [master_response(('8.8.8.8', 28000 + p))] for p in (118, 120)}
        master, queries = await self.start_master(replies)
        directory = ServerDirectory([('127.0.0.1', 28960), ('127.0.0.1', 28961)], [master])
        await asyncio.gather(directory.refresh(), directory.refresh())
        self.assertCountEqual(queries, [118, 120])
        self.assertEqual(directory.servers, {('127.0.0.1', 28960), ('127.0.0.1', 28961),
                                             ('8.8.8.8', 28118), ('8.8.8.8', 28120)})

    async def test_truncated_reply_preserves_recent_listing_but_empty_reply_withdraws_it(self):
        first = ('8.8.8.8', 28960)
        second = ('1.1.1.1', 28961)
        replies = {118: [master_response(first)], 120: [master_response(second)]}
        master, _ = await self.start_master(replies)
        directory = ServerDirectory([], [master])
        await directory.refresh()
        self.assertEqual(directory.servers, {first, second})
        cached = directory.master_replies[master, 118]

        # An address with no port must not clear the list or extend its lifetime.
        replies[118] = [RESPONSE + b'\\' + socket.inet_aton(first[0])]
        directory.next_refresh = 0
        await directory.refresh()
        self.assertEqual(directory.servers, {first, second})
        self.assertEqual(directory.master_replies[master, 118], cached)

        replies[118] = [master_response() + b'\0']  # Empty, and at its end.
        directory.next_refresh = 0
        await directory.refresh()
        self.assertEqual(directory.servers, {second})

        # A later reply may span multiple datagrams. Ignore private records.
        third = ('8.8.8.8', 28962)
        replies[118] = [master_response(first, end=b'EOT'), master_response(third)]
        replies[120] = [master_response(('127.0.0.1', 28960))]
        directory.next_refresh = 0
        await directory.refresh()
        self.assertEqual(directory.servers, {first, third})

    async def test_missing_final_packet_keeps_recent_servers_without_extending_their_lifetime(self):
        old, new, other = [('8.8.8.8', port) for port in (28960, 28961, 28962)]
        replies = {118: [master_response(old)], 120: [master_response(other)]}
        master, _ = await self.start_master(replies)
        directory = ServerDirectory([], [master])
        await directory.refresh()

        # The next list starts with a new address, but the final packet never arrives.
        replies[118] = [master_response(new, end=b'EOT')]
        replies[120] = [master_response()]
        directory.next_refresh = 0
        await directory.refresh()
        self.assertEqual(directory.servers, {old, new})

        # Only the address actually seen in the partial reply is still fresh.
        replies[118] = [master_response(new, end=b'EOT')]
        directory.next_refresh = 0
        with unittest.mock.patch('server_directory.MASTER_GRACE_SECONDS', 1):
            await directory.refresh()
        self.assertEqual(directory.servers, {new})

        replies[118] = [master_response()]
        directory.next_refresh = 0
        await directory.refresh()
        self.assertEqual(directory.servers, set())

    async def test_full_directory_keeps_configured_server_reachable(self):
        seed = ('127.0.0.1', 28960)
        discovered = {('1.1.1.1', port) for port in range(1, 20001)}
        directory = ServerDirectory([seed], [('127.0.0.1', 27950)])
        directory.query = AsyncMock(return_value=discovered | {seed})

        await directory.refresh()

        self.assertTrue(seed in directory.servers, "Configured server missing from full directory")
        self.assertEqual(len(directory.servers), 20000)
        self.assertEqual(directory.servers - {seed}, discovered - {('1.1.1.1', 20000)})

    async def test_unavailable_master_keeps_recent_servers_until_recovery_or_expiry(self):
        master = ('127.0.0.1', 27950)
        first = ('8.8.8.8', 28960)
        second = ('1.1.1.1', 28961)
        directory = ServerDirectory([], [master])
        directory.query = AsyncMock(side_effect=[
            {first}, {second}, TimeoutError(), set(), TimeoutError(), OSError(),
        ])
        await directory.refresh()
        self.assertEqual(directory.servers, {first, second})
        directory.next_refresh = 0
        await directory.refresh()
        self.assertEqual(directory.servers, {first})
        directory.next_refresh = 0
        with unittest.mock.patch('server_directory.MASTER_GRACE_SECONDS', 0):
            await directory.refresh()
        self.assertEqual(directory.servers, set())

    async def test_cold_rows_mix_listing_sources_and_preserve_details(self):
        # The second master overlaps the first. Its own addresses would
        # otherwise wait for every lower address to answer first.
        a, b = ('127.0.0.1', 1), ('127.0.0.1', 2)
        directory = ServerDirectory([], [a, b])
        peers = [('192.0.2.1', 28000 + i) for i in range(24)]
        replies = {(a, 118): set(peers[:20]), (b, 118): set(peers[16:22]),
                   (b, 120): set(peers[22:])}
        directory.query = AsyncMock(side_effect=lambda m, p: replies.get((m, p), set()))
        await directory.refresh()
        directory.details[peers[20]] = (1, 23, 'current')
        rows = list(directory.rows(2))
        order = [row[:2] for row in rows]
        self.assertCountEqual(order, peers)
        self.assertEqual(order[:8], [peers[i] for i in (0, 16, 20, 22, 1, 17, 21, 23)])
        self.assertEqual(rows[2], (*peers[20], 23, 'current'))
        self.assertEqual(list(directory.rows(46)), order)
        directory.next_refresh = 0
        replies.clear()
        replies[a, 118] = set(peers[1:9])
        await directory.refresh()
        self.assertEqual(list(directory.rows(47)), peers[1:9])

    async def test_complete_status_only_supplies_a_temporary_launcher_preview(self):
        directory = ServerDirectory([], [])
        peer = ('192.0.2.1', 28960)
        directory.servers = {peer}
        packet = (b'\xff\xff\xff\xffstatusResponse\n' +
                  br'\challenge\xyz\protocol\118\sv_hostname\Juniper\mapname\mp_toujane\g_gametype\sd'
                  br'\sv_maxclients\16\sv_privateClients\0\sv_punkbuster\0\pswrd\1\mod\1'
                  br'\sv_pure\1\shortversion\1.4.6\fs_game\testmod\extra\omit'
                  b'\n1 22 "Alpha"\n-1 35 "Beta"\n')
        for bad in (packet[:-1], packet.replace(b'xyz', b'wrong'), packet.replace(b'Beta"', b'Beta'),
                    packet.replace(br'Clients\0', br'Clients\1'), packet.replace(br'\16', br'\1'),
                    packet.replace(br'\extra\omit', br'\clients\3'),
                    packet.replace(br'\extra\omit', br'\protocol\120')):
            directory.record_status(peer, bad, b'xyz', 1, 1.1)
        directory.record_status(peer, packet, b'xyz', 1, 5)
        directory.record_status(peer, packet.replace(b'xyz', b''), b'', 1, 1.1)
        self.assertEqual(list(directory.rows(5, launcher=True)), [peer])
        directory.record_status(peer, packet, b'xyz', 5, 5.031)
        self.assertEqual(list(directory.rows(6)), [peer])
        row, = directory.rows(6, launcher=True)
        self.assertEqual(row[:3], (*peer, 31))
        parts = row[3][1:].split('\\')
        self.assertEqual(dict(zip(parts[::2], parts[1::2])), {
            'protocol': '118', 'hostname': 'Juniper', 'mapname': 'mp_toujane',
            'gametype': 'sd', 'sv_maxclients': '16', 'pb': '0', 'pswrd': '1',
            'mod': '1', 'pure': '1', 'shortversion': '1.4.6', 'game': 'testmod', 'clients': '2'})
        self.assertEqual(list(directory.rows(50.031, launcher=True)), [peer])
        info = (b'\xff\xff\xff\xffinfoResponse\n' +
                br'\challenge\xyz\protocol\118\hostname\Cedar\mapname\mp_toujane\gametype\dm')
        directory.record(peer, info, b'xyz', 6, 6.01)
        # The short reply has the newer map and players, but not the edition.
        row, = directory.rows(7, launcher=True)
        self.assertEqual({key: server_directory.text_row(row[3])[key] for key in ('gametype', 'clients', 'shortversion', 'sv_maxclients')},
                         {'gametype': 'dm', 'clients': '0', 'shortversion': '1.4.6', 'sv_maxclients': '16'})
        await directory.refresh()
        self.assertFalse(directory.launcher_details)

    def test_only_recent_matching_public_info_is_shared(self):
        directory = ServerDirectory([], [])
        peer, other = ('192.0.2.1', 28960), ('192.0.2.2', 28960)
        directory.servers = {peer, other}
        packet = (b'\xff\xff\xff\xffinfoResponse\n' +
                  br'\challenge\xyz\protocol\118\hostname\Juniper\mapname\mp_toujane\gametype\sd'
                  br'\clients\3\sv_maxclients\12\extra\private')
        for bad in (packet.replace(b'xyz', b'abc'), packet+b'\\hostname\\duplicate',
                    packet.replace(b'118', b'999'), packet.replace(b'infoResponse', b'statusResponse')):
            directory.record(peer, bad, b'xyz', 1, 1.025)
        self.assertCountEqual(directory.rows(2), [peer, other])
        directory.record(peer, packet, b'xyz', 1, 1.025)
        second, first = sorted(directory.rows(2), key=len)
        self.assertEqual(first[:3], (*peer, 25))
        self.assertEqual(first[3], r'\protocol\118\hostname\Juniper\mapname\mp_toujane\gametype\sd'
                                   r'\clients\3\sv_maxclients\12')
        self.assertEqual(second, other)
        self.assertEqual(sorted(directory.rows(46.025)), [peer, other])

    async def test_cold_gateway_prepares_early_replies_without_publishing_a_partial_directory(self):
        loop = asyncio.get_running_loop()
        received, finish = asyncio.Event(), asyncio.Event()
        requests = []

        class Game(asyncio.DatagramProtocol):
            def connection_made(self, transport):
                self.socket = transport

            def datagram_received(self, data, sender):
                requests.append(data)
                challenge = data.removeprefix(b'\xff\xff\xff\xffgetinfo ')
                self.socket.sendto(b'\xff\xff\xff\xffinfoResponse\n\\challenge\\' + challenge +
                                   br'\protocol\118\hostname\Cedar\mapname\mp_brecourt\gametype\dm',
                                   sender)
                received.set()

        transport, _ = await loop.create_datagram_endpoint(Game, local_addr=('127.0.0.1', 0))
        self.addCleanup(transport.close)
        peer = transport.get_extra_info('sockname')
        directory = ServerDirectory([], [('127.0.0.1', 27950)])

        async def query(master, protocol):
            if protocol == 120:
                await finish.wait()
            return {peer}

        directory.query = query
        worker = asyncio.create_task(directory.keep_fresh())
        try:
            await asyncio.wait_for(received.wait(), 1)
            async with asyncio.timeout(1):
                while peer not in directory.details:
                    await asyncio.sleep(.01)
            self.assertEqual(list(directory.rows(loop.time())), [])
            self.assertNotIn(peer, directory.servers)
            finish.set()
            await asyncio.wait_for(directory.refresh(), 1)
            row, = directory.rows(loop.time())
            self.assertEqual(row[:2], peer)
            self.assertIn('Cedar', row[3])
            await asyncio.sleep(.1)
            self.assertEqual(len(requests), 1)
        finally:
            worker.cancel()
            await asyncio.gather(worker, return_exceptions=True)
        self.assertTrue(worker.cancelled())

    async def test_cancel_during_first_lookup_discards_unpublished_details(self):
        peer = ('127.0.0.1', 28960)
        directory = ServerDirectory([], [('127.0.0.1', 27950)])
        sent = asyncio.Event()

        async def query(master, protocol):
            if protocol == 120:
                await asyncio.Future()
            return {peer}

        directory.query = query
        endpoint = unittest.mock.Mock(), unittest.mock.Mock(pending={})
        endpoint[0].sendto.side_effect = lambda *_: sent.set()
        with unittest.mock.patch.object(asyncio.get_running_loop(), 'create_datagram_endpoint',
                                        return_value=endpoint):
            worker = asyncio.create_task(directory.keep_fresh())
            try:
                await asyncio.wait_for(sent.wait(), 1)
                directory.details[peer] = (1, 1, 'preview')
            finally:
                worker.cancel()
                await asyncio.gather(worker, return_exceptions=True)
        self.assertTrue(worker.cancelled())
        self.assertFalse(directory.details)
        self.assertFalse(directory.servers)
        self.assertFalse(directory.lock.locked())
        self.assertIsNone(directory.listing_task)
        endpoint[0].close.assert_called_once()

    async def test_warm_directory_serves_current_list_while_master_is_waiting(self):
        peer = ('127.0.0.1', 28960)
        directory = ServerDirectory([], [('127.0.0.1', 27950)])
        started, finish = asyncio.Event(), asyncio.Event()

        async def query(master, protocol):
            if protocol == 120:
                return set()
            if not directory.servers:
                return {peer}
            started.set()
            await finish.wait()
            return set()

        directory.query = query
        endpoint = unittest.mock.Mock(), unittest.mock.Mock(pending={})
        with (unittest.mock.patch('server_directory.MASTER_INTERVAL', .05),
              unittest.mock.patch.object(asyncio.get_running_loop(), 'create_datagram_endpoint',
                                         return_value=endpoint)):
            worker = asyncio.create_task(directory.keep_fresh())
            try:
                await asyncio.wait_for(started.wait(), 1)
                await asyncio.wait_for(directory.refresh(), .5)
                self.assertEqual(directory.servers, {peer})
                # Once the snapshot expires, callers wait for a fresh listing.
                directory.snapshot_deadline = 0
                waiting = asyncio.create_task(directory.refresh())
                await asyncio.sleep(0)
                self.assertFalse(waiting.done())
                finish.set()
                await asyncio.wait_for(waiting, 1)
                self.assertFalse(directory.servers)
            finally:
                worker.cancel()
                await asyncio.gather(worker, return_exceptions=True)
            self.assertTrue(worker.cancelled())
            self.assertIsNone(directory.listing_task)
            endpoint[0].close.assert_called_once()

    async def test_warm_directory_shares_only_live_game_info_and_stops_with_relay(self):
        class Game(asyncio.DatagramProtocol):
            def connection_made(self, transport):
                self.socket = transport

            def datagram_received(self, data, sender):
                requests.append(data)
                prefix = b'\xff\xff\xff\xffgetinfo '
                if not data.startswith(prefix):
                    return
                reply = (b'\xff\xff\xff\xffinfoResponse\n\\challenge\\' + data[len(prefix):] +
                         br'\protocol\118\hostname\Juniper\mapname\mp_brecourt\gametype\dm'
                         br'\clients\3\sv_maxclients\16\kc\1\hw\2\extra\omit')
                self.socket.sendto(reply, sender)

        requests = []
        loop = asyncio.get_running_loop()
        transport, _ = await loop.create_datagram_endpoint(Game, local_addr=('127.0.0.1', 0))
        self.addCleanup(transport.close)
        peer = transport.get_extra_info('sockname')
        directory = ServerDirectory([peer], [])
        worker = asyncio.create_task(directory.keep_fresh())
        try:
            async with asyncio.timeout(3):
                while peer not in directory.details:
                    await asyncio.sleep(.01)
            row, = directory.rows(loop.time())
            self.assertEqual(row[:2], peer)
            self.assertGreaterEqual(row[2], 1)
            self.assertEqual(row[3], r'\protocol\118\hostname\Juniper\mapname\mp_brecourt'
                                     r'\gametype\dm\clients\3\sv_maxclients\16\kc\1\hw\2')
            await directory.refresh()
            await asyncio.sleep(.1)
            self.assertEqual(len(requests), 1)
        finally:
            worker.cancel()
            await asyncio.gather(worker, return_exceptions=True)
        self.assertTrue(worker.cancelled())
