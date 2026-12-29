"""Test the timing with a manual clock and the routing with private UDP sockets."""
import importlib.util
from pathlib import Path
import socket
import unittest

spec = importlib.util.spec_from_file_location('relay', Path(__file__).resolve().parents[1] / 'loopback_relay.py')
relay = importlib.util.module_from_spec(spec)
spec.loader.exec_module(relay)


class RelayTest(unittest.TestCase):
    def test_schedule(self):
        for profile in relay.PROFILES:
            with self.subTest(profile=profile):
                link = relay.Link(profile)
                delivered = []
                for i in range(20):
                    link.submit(5 * i, i)
                for now in range(201):
                    link.deliver(now, lambda value: delivered.append((now, value)))
                if profile == 'delay':
                    expected = [(80 + 5 * i, i) for i in range(20)]
                elif profile == 'loss':
                    expected = [(40 + 5 * i, i) for i in range(20) if i not in (9, 19)]
                else:
                    expected = [(100 if i <= 12 else 200, i) for i in range(19) if i != 9]
                self.assertEqual(delivered, expected)
                self.assertEqual(link.dropped, 20 - len(expected))

    def test_bounded_queue(self):
        link = relay.Link('delay')
        for i in range(300):
            link.submit(0, i)
        self.assertEqual((len(link.pending), link.dropped), (256, 44))

    def local_socket(self):
        sock = socket.socket(type=socket.SOCK_DGRAM)
        self.addCleanup(sock.close)
        sock.settimeout(1)
        sock.bind((relay.LOOPBACK, 0))
        return sock

    def test_bidirectional(self):
        client, front, back, server, stranger = [self.local_socket() for _ in range(5)]
        back.connect(server.getsockname())
        pipe = relay.Relay(front, back, 'delay')
        client.sendto(b'\x00request', front.getsockname())
        pipe.step(lambda: 0)
        stranger.sendto(b'other', front.getsockname())
        pipe.step(lambda: 1)
        self.assertEqual(len(pipe.up.pending), 1)
        pipe.step(lambda: 80)
        request, source = server.recvfrom(32)
        self.assertEqual((request, source), (b'\x00request', back.getsockname()))
        server.sendto(b'reply\xff', source)
        pipe.step(lambda: 100)
        self.assertEqual(len(pipe.down.pending), 1)
        pipe.step(lambda: 180)
        self.assertEqual(client.recvfrom(32), (b'reply\xff', front.getsockname()))
