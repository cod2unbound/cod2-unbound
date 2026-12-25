"""How many players one relay carries. Loopback only, with made-up players, servers and matches.

    python -B tests/browser/relay_load.py                    steps up until the relay is too slow
    python -B tests/browser/relay_load.py --players 200 --matches 4 --seconds 60

Every player sends and receives what a game does at the rates below. A packet
carries its time of sending, so the figures are what the relay adds on the way
from player to server and back, and what it lost. Run it on the machine that
will serve the site: a relay uses one processor, and its speed decides.
"""
import argparse
import asyncio
import json
import multiprocessing
import os
from pathlib import Path
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time

from aiohttp import ClientError, ClientSession, UnixConnector, WSMsgType

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import game_relay as relay

LOCAL = '127.0.0.1'
ORIGIN = 'https://play.example.org'
PER_SERVER = 32
PER_PROCESS = 40
MATCH_GUESTS = 11  # with the host, a match of twelve
STAMP = struct.Struct('!Id')
# A step is good while the relay adds no more than a player can feel.
SLOW = 0.02
LOST = 0.001


def person(number):
    return '198.18.%d.%d' % (number // 250, number % 250 + 1)


def udp(port=0):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
    sock.setblocking(False)
    sock.bind((LOCAL, port))
    return sock


class Tally:
    """What arrived at one side, and how long it took."""

    def __init__(self):
        self.delays = []
        self.sent = 0

    def packet(self, size):
        self.sent += 1
        return STAMP.pack(1, time.monotonic()) + bytes(size - STAMP.size)

    def take(self, data):
        self.delays.append(time.monotonic() - STAMP.unpack_from(data)[1])


async def every(rate, until, send):
    """Call `send` at a steady rate, and catch up after a stall as a game does not."""
    due = time.monotonic()
    while due < until:
        await asyncio.sleep(max(0, due - time.monotonic()))
        await send()
        due = max(due + 1 / rate, time.monotonic() - 1 / rate)


async def game(sock, begin, until, down):
    """A server that sends every player a snapshot."""
    loop, up, out, peers = asyncio.get_running_loop(), Tally(), Tally(), set()

    async def listen():
        while True:
            data, address = await loop.sock_recvfrom(sock, 4096)
            peers.add(address)
            if not data.startswith(relay.OOB) and time.monotonic() >= begin:
                up.take(data)

    async def snapshots():
        for address in list(peers):
            await loop.sock_sendto(sock, out.packet(down[1]), address)

    listening = asyncio.create_task(listen())
    await asyncio.sleep(max(0, begin - time.monotonic()))
    await every(down[0], until, snapshots)
    await asyncio.sleep(1)
    listening.cancel()
    return up, out


async def player(http, number, target, begin, until, up, challenge=False):
    out, down = Tally(), Tally()
    await asyncio.sleep(number % 50 * .02)
    async with http.ws_connect('http://localhost/route', origin=ORIGIN, protocols=['cod2.route.v1'],
                               headers={'X-Real-IP': person(number)}) as ws:
        header = relay.BrowserMatch.header(target)
        if challenge:
            # As a game does: its key first, then the question to be let in with the hash of that key.
            key = b'LOAD%012d' % number
            digest = relay.game_messages.key_hash(key)
            async with http.ws_connect('http://localhost/authorize', origin=ORIGIN, protocols=['cod2.auth.v1'],
                                       headers={'X-Real-IP': person(number)}) as shown:
                await shown.send_bytes(relay.OOB + b'getKeyAuthorize 0 ' + key + b' PB ' + digest)
                await asyncio.sleep(.2)
            await ws.send_bytes(header + relay.OOB + b'getchallenge 0 "' + digest + b'"')
            await ws.receive_bytes(timeout=10)
            await ws.send_bytes(header + relay.OOB + b'connect "\\name\\a\\challenge\\-77\\qport\\1"')
            await ws.receive_bytes(timeout=10)
        else:
            await ws.send_bytes(header + STAMP.pack(1, 0))

        async def listen():
            async for message in ws:
                # The relay itself speaks in text: the word for the player's place.
                if message.type == WSMsgType.BINARY and time.monotonic() >= begin:
                    down.take(message.data[6:])

        async def move():
            await ws.send_bytes(header + out.packet(up[1]))

        listening = asyncio.create_task(listen())
        # Players do not send in step.
        await asyncio.sleep(max(0, begin - time.monotonic()) + number % 97 / 97 / up[0])
        await every(up[0], until, move)
        await asyncio.sleep(1)
        listening.cancel()
    return out, down


async def match(http, number, found, begin, until, down):
    """A page that hosts. It answers who asks and sends every guest a snapshot."""
    up, out, peers = Tally(), Tally(), set()
    async with http.ws_connect('http://localhost/match', origin=ORIGIN, protocols=['cod2.host.v1'],
                               headers={'X-Real-IP': person(number)}) as ws:
        ip, port = (await ws.receive_json(timeout=10))['address'].split(':')
        found.set_result((ip, int(port)))

        async def listen():
            async for message in ws:
                header, data = message.data[:6], message.data[6:]
                if data.startswith(relay.OOB + b'getchallenge'):
                    await ws.send_bytes(header + relay.OOB + b'challengeResponse -77')
                elif data.startswith(relay.OOB + b'connect'):
                    await ws.send_bytes(header + relay.OOB + b'connectResponse')
                    peers.add(header)
                elif time.monotonic() >= begin:
                    up.take(data)

        async def snapshots():
            for header in list(peers):
                await ws.send_bytes(header + out.packet(down[1]))

        listening = asyncio.create_task(listen())
        await asyncio.sleep(max(0, begin - time.monotonic()))
        await every(down[0], until, snapshots)
        await asyncio.sleep(1)
        listening.cancel()
    return up, out


def summary(pairs):
    """Join (sent, arrived) tallies of one direction."""
    sent = sum(out.sent for out, _ in pairs)
    delays = sorted(delay for _, taken in pairs for delay in taken.delays)
    return sent, delays


def work(path, job, begin, until, up, down, results):
    async def run():
        async with ClientSession(connector=UnixConnector(path=path, limit=0)) as http:
            tasks, order = [], []
            if job['kind'] == 'servers':
                for port in job['ports']:
                    tasks.append(game(udp(port), begin, until, down))
            elif job['kind'] == 'players':
                for number, target in job['players']:
                    tasks.append(player(http, number, target, begin, until, up))
            else:
                loop = asyncio.get_running_loop()
                found = loop.create_future()
                tasks.append(asyncio.create_task(match(http, job['host'], found, begin, until, down)))
                target = await asyncio.wait_for(found, 10)
                for number in job['guests']:
                    tasks.append(player(http, number, target, begin, until, up, True))
            return await asyncio.gather(*tasks)

    try:
        done = asyncio.run(run())
        if job['kind'] == 'servers':
            results.put(('server', [t[0].delays for t in done], sum(t[1].sent for t in done)))
        elif job['kind'] == 'players':
            results.put(('player', [t[1].delays for t in done], sum(t[0].sent for t in done)))
        else:
            results.put(('server', [done[0][0].delays], done[0][1].sent))
            results.put(('player', [t[1].delays for t in done[1:]], sum(t[0].sent for t in done[1:])))
    except (ClientError, OSError, TimeoutError, TypeError) as error:
        results.put(('failed', type(error).__name__ + ' ' + str(error)[:200], 0))


def serve(options):
    """The relay itself, alone in its process, with a key server and directory that are only sockets here."""
    args = argparse.Namespace(**json.loads(options))
    args.browser_matches, args.match_ports = args.browser_matches and LOCAL, args.match_ports
    relay.HOST_AUTHORITY = LOCAL, args.authority
    args.list_server = [tuple(server) for server in args.list_server]
    asyncio.run(relay.run_cli(args))


def used(pid):
    """Processor seconds and resident MiB of one process, on any Unix."""
    clock, size = subprocess.run(['ps', '-o', 'time=,rss=', '-p', str(pid)], capture_output=True, text=True,
                                 check=True).stdout.split()
    days, _, clock = clock.rpartition('-')
    seconds = 0
    for part in clock.split(':'):
        seconds = seconds * 60 + float(part)
    return seconds + 86400 * int(days or 0), int(size) / 1024


def newcomer(path):
    """What the relay tells somebody who arrives now."""
    async def ask():
        async with ClientSession(connector=UnixConnector(path=path)) as http:
            async with http.post('http://localhost/servers', data=b'127.0.0.1:1', headers={
                    'Origin': ORIGIN, 'X-Real-IP': '198.19.255.1'}) as reply:
                return (await reply.json())['result']

    return asyncio.run(ask())


def step(players, matches, seconds, up, down, busy_at=None):
    """One relay, `players` on servers and `matches` full matches hosted by browsers."""
    with tempfile.TemporaryDirectory(prefix='relay-load-') as folder:
        path = str(Path(folder) / 'relay.sock')
        held = [udp() for _ in range(1 + -(-players // PER_SERVER) + 2 * matches)]
        ports = [sock.getsockname()[1] for sock in held]
        authority = held[0]
        servers = ports[1:1 + -(-players // PER_SERVER)]
        rooms = ports[1 + len(servers):]
        for sock in held[1:]:
            sock.close()
        options = {'origin': ORIGIN, 'proxy_socket': path, 'bind': LOCAL, 'listen': 0, 'server': None, 'port': 0,
                   'host_port': None, 'list_server': [(LOCAL, port) for port in servers], 'master': [],
                   'any_server': True, 'server_downloads': True, 'local_cod2x_identity': None, 'download_base': None,
                   'forward_authorization': bool(matches), 'browser_matches': bool(matches), 'match_ports': rooms,
                   'authority': ports[0], 'connections': 100000, 'busy_at': busy_at}
        process = subprocess.Popen([sys.executable, '-B', __file__, '--serve', json.dumps(options)])
        workers, context = [], multiprocessing.get_context('spawn')
        results = context.Queue()
        try:
            for _ in range(100):
                if os.path.exists(path):
                    break
                time.sleep(.1)
            jobs = []
            for start in range(0, len(servers), 4):
                jobs.append({'kind': 'servers', 'ports': servers[start:start + 4]})
            everybody = [(n, (LOCAL, servers[n // PER_SERVER])) for n in range(players)]
            for start in range(0, players, PER_PROCESS):
                jobs.append({'kind': 'players', 'players': everybody[start:start + PER_PROCESS]})
            for n in range(matches):
                first = players + n * (MATCH_GUESTS + 1)
                jobs.append({'kind': 'match', 'host': first, 'guests': list(range(first + 1, first + 1 + MATCH_GUESTS))})
            begin = time.monotonic() + 5 + len(jobs) * .15
            until = begin + seconds
            for job in jobs:
                worker = context.Process(target=work, args=(path, job, begin, until, up, down, results))
                worker.start()
                workers.append(worker)
            time.sleep(max(0, begin - time.monotonic()))
            before = used(process.pid)[0]
            time.sleep(max(0, until - time.monotonic() - 1))
            door = newcomer(path)
            time.sleep(max(0, until - time.monotonic()))
            after, memory = used(process.pid)
            sent = {'player': 0, 'server': 0}
            taken = {'player': [], 'server': []}
            for _ in range(len(jobs) + matches):
                side, delays, count = results.get(timeout=30)
                if side == 'failed':
                    raise RuntimeError(delays)
                sent[side] += count
                taken[side] += [delay for one in delays for delay in one]
        finally:
            for worker in workers:
                worker.join(5)
                if worker.is_alive():
                    worker.terminate()
            process.send_signal(signal.SIGTERM)
            process.wait(10)
            authority.close()
    # What players sent arrives at servers, and the other way round.
    everything = sorted(taken['player'] + taken['server'])
    count = sent['player'] + sent['server']
    return {'players': players, 'matches': matches, 'people': players + matches * (MATCH_GUESTS + 1),
            'packets_per_second': round(count / seconds), 'processor': round(100 * (after - before) / seconds),
            'memory_mib': round(memory), 'full': door == 'full', 'median_ms': round(1000 * everything[len(everything) // 2], 2),
            'p99_ms': round(1000 * everything[int(len(everything) * .99)], 2),
            'lost': round(max(0, 1 - len(everything) / count), 5)}


def good(result):
    return result['p99_ms'] <= 1000 * SLOW and result['lost'] <= LOST


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--players', type=int, action='append', help='Players on game servers (repeatable)')
    parser.add_argument('--matches', type=int, default=0, help='Matches of twelve hosted by browsers')
    parser.add_argument('--seconds', type=float, default=10)
    parser.add_argument('--up', type=float, default=60, help='Packets a second from a player')
    parser.add_argument('--down', type=float, default=20, help='Snapshots a second to a player')
    parser.add_argument('--up-size', type=int, default=70)
    parser.add_argument('--down-size', type=int, default=500)
    parser.add_argument('--busy-at', type=int, metavar='PERCENT', help='As the option of the relay')
    parser.add_argument('--serve', help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.serve:
        serve(args.serve)
        return
    print('people  players  matches  packets/s  processor  memory  median  99 of 100   lost')
    for players in args.players or (50, 100, 150, 200, 300, 400, 600, 800):
        result = step(players, args.matches, args.seconds, (args.up, args.up_size), (args.down, args.down_size),
                      args.busy_at)
        print('%6d  %7d  %7d  %9d  %8d%%  %3d MB  %3.1f ms  %6.1f ms  %4.1f%%%s' % (
            result['people'], result['players'], result['matches'], result['packets_per_second'], result['processor'],
            result['memory_mib'], result['median_ms'], result['p99_ms'], 100 * result['lost'],
            ('' if good(result) else '  too slow') + ('  full for newcomers' if result['full'] else '')), flush=True)
        if not args.players and not good(result):
            break


if __name__ == '__main__':
    main()
