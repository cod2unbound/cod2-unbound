#!/usr/bin/env python3
"""Check a Linux client's menu, local map and loopback join with a matching server.

Run under xvfb-run or in an existing display session with loopback-only networking.
Supply a clean read-only data directory. Keep the output private, including on failure.
Exit 0 for a working client, 77 for unsupported graphics, 1 for a test failure.
"""

import argparse
from contextlib import contextmanager
import hashlib
import os
from pathlib import Path
import secrets
import signal
import socket
import struct
import subprocess
import sys
import time

from server import wait_for_bind, wait_for_map

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.game_data import require_archives


MAP = 'mp_toujane'
ACTIVE = 'Going from CS_PRIMED to CS_ACTIVE for '
TEST_KEY = '000000000000000086D3'  # Same synthetic value as tools/parity/wire.py.


class UnsupportedGraphics(RuntimeError):
    pass


def refused_graphics(log):
    startup = log.read_text(errors='replace').partition('--- Common Initialization Complete ---')[0]
    lines = startup.splitlines()
    if any(line.startswith(('This graphics chip or driver lacks Vulkan features the game needs.',
                            'Your graphics driver is too old for this game. Vulkan 1.3 or later is required.'))
           for line in lines):
        return True
    # Older builds can terminate inside DXVK. A skip alone is normal on
    # hybrid systems. Require the final refusal as well.
    return ("Skipping: Device does not support required feature '" in startup
            and 'DXVK: No adapters found.' in startup)


def stop_group(process):
    # launch() creates a private session. SDL may still have a dialog helper
    # in that group even after the engine has exited or timed out.
    try:
        os.killpg(process.pid, signal.SIGTERM)
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            process.poll()
            os.killpg(process.pid, 0)
            time.sleep(0.05)
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    process.wait(timeout=5)


def environment(folder, data):
    home = folder / 'home'
    (home / '.cod2').mkdir(parents=True)
    (home / '.cod2/preferences').write_text(f'codkey={TEST_KEY}\n')
    return dict(os.environ, HOME=str(home), CFFIXED_USER_HOME=str(home),
                XDG_CONFIG_HOME=str(home / '.config'), XDG_CACHE_HOME=str(home / '.cache'),
                XDG_DATA_HOME=str(home / '.local/share'), DXVK_LOG_PATH=str(folder),
                COD2_SETUP_NONINTERACTIVE='1', COD2_SETUP_GAME_DIR=str(data),
                COD2_SETUP_CD_KEY=TEST_KEY, NO_PROXY='*', no_proxy='*',
                COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
                COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
                COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')


class Engine:
    def __init__(self, process, log):
        self.process = process
        self.log = log

    def send(self, command):
        self.process.stdin.write(command + '\n')
        self.process.stdin.flush()

    def expect(self, marker, timeout=150):
        deadline = time.monotonic() + timeout
        needle = marker.encode()
        tail = b''
        with self.log.open('rb') as stream:
            while time.monotonic() < deadline:
                chunk = stream.read(65536)
                if chunk:
                    block = tail + chunk
                    if needle in block:
                        return
                    tail = block[-len(needle):]
                elif self.process.poll() is not None:
                    raise RuntimeError(f'exit {self.process.returncode} before {marker}, see {self.log}')
                else:
                    time.sleep(0.1)
        raise TimeoutError(f'missing {marker} after {timeout} seconds, see {self.log}')

    def picture(self, name):
        self.send(f'screenshot {name}')
        relative = f'screenshots/{name}.tga'
        self.expect(f'Wrote {relative}', 30)
        path = self.log.parent / 'game/main' / relative
        raw = path.read_bytes()
        if (len(raw) != 18 + 640 * 480 * 3 or raw[:3] != b'\0\0\2'
                or struct.unpack_from('<HHBB', raw, 12) != (640, 480, 24, 32)):
            raise RuntimeError(f'invalid 640x480 TGA in {path}')
        # A reported write alone cannot distinguish a working readback from a blank buffer.
        colors = {raw[i:i + 3] for i in range(18, len(raw), 3 * 31)}
        if len(colors) < 64:
            raise RuntimeError(f'only {len(colors)} sampled colors in {path}')
        digest = hashlib.sha256(raw).hexdigest()
        print(f'PASS: {name} 640x480, {len(colors)} sampled colors, SHA256 {digest}', flush=True)
        return digest

    def quit(self, dedicated=False):
        self.send('quit')
        if self.process.wait(timeout=30) != 0:
            raise RuntimeError(f'quit returned {self.process.returncode}, see {self.log}')
        text = self.log.read_text(errors='replace')
        _, quit_marker, final = text.rpartition('quitting...')
        if dedicated:
            _, shutdown, game = final.partition('----- Server Shutdown -----')
            messages = ('==== ShutdownGame ====', 'Shutting down script system (complete: 1)')
            clean = shutdown and any(message in game for message in messages)
        else:
            clean = '----- CL_Shutdown -----' in final
        if not quit_marker or not clean:
            raise RuntimeError(f'incomplete shutdown, see {self.log}')
        print(f'PASS: {self.log.parent.name} shut down with exit 0', flush=True)


@contextmanager
def launch(binary, folder, data, port, name, *, dedicated=False, joined=False):
    game = folder / 'game'
    settings = dict(fs_basepath=f'"{data}"', fs_homepath=f'"{game}"', net_ip='127.0.0.1',
                    net_port=port, developer=1, g_gametype='dm')
    if dedicated:
        (game / 'main').mkdir(parents=True)
        settings.update(dedicated=1, sv_hostname=name, sv_pure=1)
    else:
        (game / 'main/players/default').mkdir(parents=True)
        (game / 'main/players/active.txt').write_text('default')
        settings.update(r_fullscreen=0, r_mode='640x480', r_aaSamples=1, com_introPlayed=1,
                        name=name, sv_pure=0, com_maxfps=30, logfile=2)
        if joined:
            settings['cl_shownet'] = 4
    command = [str(binary)]
    for key, value in settings.items():
        command.extend(['+set', key, str(value)])
    if dedicated:
        command.extend(['+map', MAP])
    log = folder / 'console.log'
    with log.open('x') as stream:
        process = subprocess.Popen(command, cwd=folder, env=environment(folder, data),
                                   stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
                                   text=True, start_new_session=True)
        try:
            try:
                wait_for_bind(process, log, port)
            except (RuntimeError, TimeoutError) as error:
                if not dedicated and refused_graphics(log):
                    raise UnsupportedGraphics(str(error)) from error
                raise
            yield Engine(process, log)
        finally:
            stop_group(process)
            process.stdin.close()


def exercise(binary, dedicated, data, out, port):
    player = 'trial' + secrets.token_hex(4)
    hostname = 'test-' + secrets.token_hex(5)
    with launch(binary, out / 'local', data, port + 1, player) as client:
        time.sleep(3)  # Let the first menu frames render after common initialization.
        menu = client.picture('menu')
        client.send(f'devmap {MAP}')
        client.expect(f'Server: {MAP}')
        client.expect(ACTIVE)
        time.sleep(4)
        if client.picture('devmap') == menu:
            raise RuntimeError('devmap still shows the menu frame')
        client.quit()

    with launch(dedicated, out / 'server', data, port, hostname, dedicated=True) as server:
        wait_for_map(server.process, port, MAP, hostname)
        with launch(binary, out / 'client', data, port + 1, player, joined=True) as client:
            time.sleep(3)
            wait_for_map(server.process, port, MAP, hostname)
            client.send(f'connect 127.0.0.1:{port}')
            client.expect('svc_snapshot')
            client.send('set cl_shownet 0')
            server.expect(ACTIVE + player)
            print(f'PASS: client received svc_snapshot and server activated {player}', flush=True)
            time.sleep(4)
            if client.picture('joined') == menu:
                raise RuntimeError('joined client still shows the menu frame')
            client.quit()
        server.quit(dedicated=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path, help='Linux game client')
    parser.add_argument('server', type=Path, help='matching Linux dedicated server')
    parser.add_argument('--data', type=Path, required=True, help='game folder containing main/')
    parser.add_argument('--output', type=Path, required=True, help='new private directory')
    parser.add_argument('--port', type=int, default=29707, help='server port, client uses port + 1')
    args = parser.parse_args()
    if not 1024 < args.port < 65535:
        parser.error('port must be between 1025 and 65534')
    binary, server = args.binary.resolve(), args.server.resolve()
    for path in (binary, server):
        if not path.is_file() or not os.access(path, os.X_OK):
            parser.error(f'not an executable file: {path}')
    data, out = args.data.resolve(), args.output.resolve()
    if any(ch in str(path) for path in (data, out) for ch in '"+;\n\r'):
        parser.error('game paths cannot contain quotes, plus signs, semicolons or newlines')
    if out.exists() or args.output.is_symlink() or data in out.parents:
        parser.error('output must be a new directory outside the data folder')
    require_archives(data / 'main', 'iw_00.iwd')
    for port in (args.port, args.port + 1):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            try:
                probe.bind(('127.0.0.1', port))
            except OSError as error:
                parser.error(f'cannot bind 127.0.0.1:{port}: {error}')
    os.umask(0o077)
    out.mkdir(mode=0o700, parents=True)
    print(f'Private logs and screenshots in {out}', flush=True)
    try:
        exercise(binary, server, data, out, args.port)
        print('PASS: menu, local map and loopback join', flush=True)
    except UnsupportedGraphics as error:
        print(f'SKIP: graphics chip or driver not supported ({error}), see private logs in {out}', flush=True)
        raise SystemExit(77) from None
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        raise SystemExit(f'FAIL: {error}, see private logs in {out}') from None


if __name__ == '__main__':
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(128 + signal.SIGTERM))
    main()
