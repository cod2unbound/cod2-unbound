#!/usr/bin/env python3
"""Exercise a Linux dedicated server on loopback with a private home."""

import argparse
import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.game_data import require_archives


def wait_for_bind(process, log, port):
    # A second server could win the port after the preflight check.
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f'exit {process.returncode} during startup')
        startup, complete, _ = log.read_text(errors='replace').partition('--- Common Initialization Complete ---')
        if complete:
            sockets = [line for line in startup.splitlines() if 'Opening IP socket:' in line]
            if sockets != [f'Opening IP socket: 127.0.0.1:{port}'] or 'WARNING: UDP_OpenSocket:' in startup:
                raise RuntimeError(f'server did not bind 127.0.0.1:{port}, see {log}')
            return
        time.sleep(0.1)
    raise TimeoutError('server did not initialize within 120 seconds')


def wait_for_map(process, port, name, hostname):
    deadline = time.monotonic() + 120
    challenge = secrets.token_hex(6).encode()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as link:
        link.settimeout(1)
        link.connect(('127.0.0.1', port))
        while time.monotonic() < deadline:
            if process.poll() is not None:
                raise RuntimeError(f'exit {process.returncode} before {name}')
            time.sleep(0.5)
            try:
                link.send(b'\xff' * 4 + b'getstatus ' + challenge)
                response = link.recv(16384)
            except (TimeoutError, ConnectionRefusedError):
                continue
            if not response.startswith(b'\xff' * 4 + b'statusResponse\n'):
                continue
            fields = response.split(b'\n')[1].split(b'\\')[1:]
            info = dict(zip(fields[::2], fields[1::2]))
            if (info.get(b'challenge') == challenge and info.get(b'mapname') == name.encode()
                    and info.get(b'sv_hostname') == hostname.encode()):
                print(f'PASS: getstatus on 127.0.0.1:{port} returned {name}, hostname and challenge')
                return
    raise TimeoutError(f'no matching status for {name} within 120 seconds')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('--data', type=Path, required=True, help='game folder containing main/')
    parser.add_argument('--output', type=Path, required=True, help='new directory')
    parser.add_argument('--port', type=int, default=29707)
    args = parser.parse_args()
    out = args.output.resolve()
    if not 1024 < args.port < 65536:
        parser.error('port must be between 1025 and 65535')
    data = args.data.resolve()
    require_archives(data / 'main', 'iw_00.iwd')
    if any(ch in str(path) for path in (data, out) for ch in '"+;\n\r'):
        parser.error('game paths cannot contain quotes, plus signs, semicolons or newlines')
    # NET_OpenIP tries the next port when this one is busy. Never send
    # status requests to a different process listening on the requested port.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.bind(('127.0.0.1', args.port))
        except OSError as error:
            parser.error(f'cannot bind 127.0.0.1:{args.port}: {error}')
    out.mkdir(mode=0o700, parents=True)
    home = out / 'home'
    (home / 'main').mkdir(parents=True)
    hostname = 'test-' + secrets.token_hex(5)
    env = dict(os.environ, HOME=str(home), CFFIXED_USER_HOME=str(home),
               COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
               COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
               COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
    command = [str(args.binary.resolve(strict=True)), '+set', 'fs_basepath', f'"{data}"',
               '+set', 'fs_homepath', f'"{home}"', '+set', 'dedicated', '1',
               '+set', 'net_ip', '127.0.0.1', '+set', 'net_port', str(args.port),
               '+set', 'sv_hostname', hostname, '+set', 'g_gametype', 'dm', '+map', 'mp_toujane']
    log = out / 'console.log'
    with log.open('x') as stream, subprocess.Popen(
            command, cwd=out, env=env, stdin=subprocess.PIPE, stdout=stream,
            stderr=subprocess.STDOUT, text=True) as process:
        try:
            wait_for_bind(process, log, args.port)
            wait_for_map(process, args.port, 'mp_toujane', hostname)
            process.stdin.write('map mp_carentan\n')
            process.stdin.flush()
            wait_for_map(process, args.port, 'mp_carentan', hostname)
            process.stdin.write('quit\n')
            process.stdin.flush()
            if process.wait(timeout=30) != 0:
                raise RuntimeError(f'quit returned {process.returncode}')
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
    text = log.read_text(errors='replace')
    # G_ShutdownGame prints a different message in each edition.
    messages = ('==== ShutdownGame ====', 'Shutting down script system (complete: 1)')
    _, quit_marker, final = text.rpartition('quitting...')
    _, server_marker, game = final.partition('----- Server Shutdown -----')
    if not quit_marker or not server_marker or not any(message in game for message in messages):
        raise RuntimeError('missing quit, server or game shutdown')
    print('PASS: quit shut down the server and game with exit 0')


if __name__ == '__main__':
    main()
