#!/usr/bin/env python3
"""Relay one local UDP client to a local test server with repeatable impairments.

Run before changing network timing, once per profile. For example, start a
private server on loopback port 28960, run this script with --profile burst
and direct the test client to 127.0.0.1:28961. Restart between clients.
Each direction counts packets separately. Stop with Ctrl-C.
"""
import argparse
from collections import deque
from select import select
import socket
from time import monotonic_ns

LOOPBACK = '127.0.0.1'
# One-way delay, discard every Nth packet, delivery interval (milliseconds).
PROFILES = {'delay': (80, 0, 0), 'loss': (40, 10, 0), 'burst': (40, 10, 100)}


class Link:
    def __init__(self, profile):
        self.delay, self.period, self.interval = PROFILES[profile]
        self.pending = deque()
        self.received = self.dropped = 0

    def submit(self, now, data):
        self.received += 1
        if (self.period and self.received % self.period == 0) or len(self.pending) >= 256:
            self.dropped += 1
            return
        due = now + self.delay
        if self.interval:
            due += -due % self.interval
        self.pending.append((due, data))

    def deliver(self, now, send):
        while self.pending and self.pending[0][0] <= now:
            send(self.pending.popleft()[1])


def milliseconds():
    return monotonic_ns() // 1_000_000


class Relay:
    def __init__(self, front, back, profile):
        self.front, self.back = front, back
        self.client = None
        self.up, self.down = Link(profile), Link(profile)

    def step(self, clock=milliseconds):
        now = clock()
        due = min((link.pending[0][0] for link in (self.up, self.down) if link.pending),
                  default=now + 1000)
        readable, _, _ = select([self.front, self.back], [], [], max(0, due - now) / 1000)
        now = clock()
        if self.front in readable:
            data, source = self.front.recvfrom(65535)
            if self.client is None:
                self.client = source
            if source == self.client:
                self.up.submit(now, data)
        if self.back in readable:
            data = self.back.recv(65535)
            if self.client:
                self.down.submit(now, data)
        self.up.deliver(now, self.back.send)
        self.down.deliver(now, lambda data: self.front.sendto(data, self.client))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--listen-port', type=int, default=28961)
    parser.add_argument('--server-port', type=int, default=28960)
    parser.add_argument('--profile', required=True, choices=PROFILES)
    args = parser.parse_args()
    if args.listen_port == args.server_port or not all(
            0 < port <= 65535 for port in (args.listen_port, args.server_port)):
        parser.error('Choose two different ports between 1 and 65535.')
    with socket.socket(type=socket.SOCK_DGRAM) as front, socket.socket(type=socket.SOCK_DGRAM) as back:
        front.bind((LOOPBACK, args.listen_port))
        back.bind((LOOPBACK, 0))
        back.connect((LOOPBACK, args.server_port))
        relay = Relay(front, back, args.profile)
        try:
            while True:
                relay.step()
        except KeyboardInterrupt:
            for name, link in [('up', relay.up), ('down', relay.down)]:
                print(f'{name}: {link.received} received, {link.dropped} dropped, {len(link.pending)} queued')


if __name__ == '__main__':
    main()
