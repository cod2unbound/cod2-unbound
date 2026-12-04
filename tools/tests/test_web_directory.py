import asyncio
import socket
import struct
import sys
import unittest
from unittest.mock import AsyncMock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'web'))
from server_directory import RESPONSE, ServerDirectory, parse_servers


def master_response(*servers):
    records = (socket.inet_aton(host) + struct.pack('!H', port) for host, port in servers)
    return RESPONSE + b'\\' + b'\\'.join(records) + b'\\EOT'


class DirectoryTests(unittest.IsolatedAsyncioTestCase):
    def test_only_complete_public_ipv4_addresses_are_admitted(self):
        packet = master_response(('127.0.0.1', 123), ('8.8.8.8', 28960),
                                 ('224.0.0.1', 12), ('1.1.1.1', 0))
        self.assertEqual(list(parse_servers(packet)), [('8.8.8.8', 28960)])
        self.assertEqual(list(parse_servers(RESPONSE + b'\\abc')), [])
        self.assertEqual(list(parse_servers(b'invalid' + packet)), [])

    async def test_master_protocols_and_seed_ports_survive_cached_refresh(self):
        queries = []
        class Master(asyncio.DatagramProtocol):
            def connection_made(self, transport):
                self.transport = transport

            def datagram_received(self, data, peer):
                protocol = int(data.split()[1])
                queries.append(protocol)
                self.transport.sendto(master_response(('8.8.8.8', protocol)), peer)

        loop = asyncio.get_running_loop()
        transport, _ = await loop.create_datagram_endpoint(Master, local_addr=('127.0.0.1', 0))
        try:
            directory = ServerDirectory([('127.0.0.1', 28960), ('127.0.0.1', 28961)],
                                        [transport.get_extra_info('sockname')])
            await asyncio.gather(directory.refresh(), directory.refresh())
            self.assertCountEqual(queries, [118, 120])
            self.assertEqual(directory.servers, {('127.0.0.1', 28960), ('127.0.0.1', 28961),
                                                  ('8.8.8.8', 118), ('8.8.8.8', 120)})
        finally:
            transport.close()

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
