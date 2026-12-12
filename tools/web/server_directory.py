"""Discover CoD2 IPv4 servers from operator-selected UDP masters."""
import asyncio
import ipaddress
import socket
import struct
from contextlib import closing

OOB = b'\xff' * 4
RESPONSE = OOB + b'getserversResponse'
MAX_SERVERS = 20000
MASTER_GRACE_SECONDS = 60


def _parse_reply(packet):
    """Return the usable addresses and end marker, or None for an incomplete reply."""
    if not packet.startswith(RESPONSE):
        return None
    start = packet.find(b'\\', len(RESPONSE))
    if start < 0:
        return None
    servers = []
    pos = start
    while pos + 7 < len(packet) and packet[pos + 7] == ord('\\'):
        ip = ipaddress.IPv4Address(packet[pos + 1:pos + 5])
        port = struct.unpack_from('!H', packet, pos + 5)[0]
        if ip.is_global and not ip.is_multicast and port:
            servers.append((str(ip), port))
        pos += 7
    # A complete record can be filtered out. Only an explicit end marker
    # makes a packet with no complete records an authoritative empty list.
    tail = packet[pos:].rstrip(b'\0')
    if tail == b'\\EOT':
        return servers, True
    if tail == b'\\' and pos != start:
        return servers, False
    return None


def parse_servers(packet):
    reply = _parse_reply(packet)
    if reply is not None:
        yield from reply[0]


async def ipv4(host, port):
    addresses = await asyncio.get_running_loop().getaddrinfo(
        host, port, family=socket.AF_INET, type=socket.SOCK_DGRAM)
    return addresses[0][4]


class ServerDirectory:
    def __init__(self, seeds, masters):
        self.seeds = seeds
        self.masters = masters
        self.servers = set()
        self.master_replies = {}
        self.lock = asyncio.Lock()
        self.next_refresh = 0

    async def query(self, master, protocol):
        loop = asyncio.get_running_loop()
        found = set()
        received_reply = False
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            udp.setblocking(False)
            await loop.sock_connect(udp, master)
            await loop.sock_sendall(udp, OOB + f'getservers {protocol} full empty'.encode())
            deadline = loop.time() + 2
            for _ in range(128):
                try:
                    packet = await asyncio.wait_for(loop.sock_recv(udp, 65535), deadline - loop.time())
                except asyncio.TimeoutError:
                    break
                reply = _parse_reply(packet)
                if reply is None:
                    continue
                servers, final = reply
                received_reply = True
                found.update(servers)
                if final:
                    break
        if not received_reply:
            raise TimeoutError("No master directory reply")
        return found

    async def refresh(self):
        async with self.lock:
            now = asyncio.get_running_loop().time()
            if now < self.next_refresh:
                return
            seed_results = await asyncio.gather(*(ipv4(*s) for s in self.seeds), return_exceptions=True)
            queries = [(master, protocol) for master in self.masters for protocol in (118, 120)]
            replies = await asyncio.gather(*(self.query(*query) for query in queries),
                                           return_exceptions=True)
            # Reserve slots for configured endpoints before filling from the masters.
            seeds = dict.fromkeys(s for s in seed_results if isinstance(s, tuple))
            current = set(list(seeds)[:MAX_SERVERS])
            discovered = set()
            for query, result in zip(queries, replies):
                if isinstance(result, set):
                    self.master_replies[query] = now, set(sorted(result)[:MAX_SERVERS])
                cached = self.master_replies.get(query)
                if cached is None:
                    continue
                timestamp, endpoints = cached
                if now - timestamp >= MASTER_GRACE_SECONDS:
                    del self.master_replies[query]
                    continue
                discovered.update(endpoints - current)
            current.update(sorted(discovered)[:MAX_SERVERS - len(current)])
            self.servers = current
            self.next_refresh = now + 15
