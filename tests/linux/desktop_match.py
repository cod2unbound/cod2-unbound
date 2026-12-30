#!/usr/bin/env python3
"""Exercise a packaged launcher and matching client and server on a private X11 desktop.

Run in a Linux guest with only loopback, using the same dependencies as desktop.py.
Provide a read-only stock game directory at --data. Keep --output private.
CoD2x requires a machine that passes its normal hardware checks.
"""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import secrets
import signal
import socket
import subprocess as sp
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
from client import ACTIVE, Engine, MAP, TEST_KEY
from desktop import Controls, XDisplay, capture
from server import wait_for_bind, wait_for_map
from tools.game_data import require_archives


# Package subdirectory -> saved launcher preference, desktop URI scheme, UI title.
EDITIONS = {
    'plain': ('original', 'cod2', 'Original 1.3'),
    'codx': ('cod2x', 'cod2x', 'CoD2x'),
}

STANDINS = dict(COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
                COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
                COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')


def require_loopback():
    if sys.platform != 'linux' or {dev.name for dev in Path('/sys/class/net').iterdir()} != {'lo'}:
        raise SystemExit('Run in an isolated Linux guest with only the loopback interface.')


def prepare(home, data, edition):
    config = home / '.config/cod2-unbound'
    config.mkdir(parents=True)
    (config / '.launcher-setup-complete').write_text('prepared\n')
    (config / 'data-path.txt').write_text(f'{data}\n')
    (config / 'launcher-settings.json').write_text(json.dumps(dict(
        engine=EDITIONS[edition][0], resolution='640x480', fullscreen='windowed', fps=30,
        hideWhilePlaying=False, introFilmsPlayed=True, refreshServersOnOpen=False,
        checkUpdatesAutomatically=False, matchSummariesEnabled=True)))
    # Only the existing local test fixture, never an input from the environment or disk.
    with (config / 'multiplayer').open('x', encoding='ascii') as entry:
        os.fchmod(entry.fileno(), 0o600)
        entry.write(f'codkey={TEST_KEY}\n')


@contextmanager
def local_server(binary, data, port, hostname):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(('127.0.0.1', port))
    folder = Path.cwd() / 'server'
    (folder / 'game/main').mkdir(parents=True)
    settings = dict(fs_basepath=f'"{data}"', fs_homepath=f'"{folder / "game"}"', dedicated=1,
                    net_ip='127.0.0.1', net_port=port, sv_hostname=hostname, developer=1,
                    g_gametype='dm', sv_pure=1, sv_allowDownload=0)
    args = [binary]
    for name, value in settings.items():
        args.extend(['+set', name, str(value)])
    args.extend(['+map', MAP])
    env = dict(os.environ, HOME=str(folder), CFFIXED_USER_HOME=str(folder),
               LD_LIBRARY_PATH=str(binary.parents[2] / 'lib'))
    log = folder / 'console.log'
    with log.open('x') as stream, sp.Popen(args, cwd=folder, env=env, stdin=sp.PIPE,
                                           stdout=stream, stderr=sp.STDOUT, text=True) as process:
        try:
            wait_for_bind(process, log, port)
            if Path(f'/proc/{process.pid}/exe').readlink() != binary:
                raise RuntimeError('Expected the packaged dedicated server of the selected edition')
            wait_for_map(process, port, MAP, hostname)
            yield Engine(process, log)
        finally:
            if process.poll() is None:
                process.kill()


def client_pid(app, binary):
    # Verify a direct child of this launcher, without examining command lines.
    for children in Path(f'/proc/{app.pid}/task').glob('*/children'):
        try:
            ids = children.read_text().split()
        except FileNotFoundError:
            continue
        for pid in ids:
            try:
                if Path(f'/proc/{pid}/exe').readlink() == binary:
                    return pid
            except FileNotFoundError:
                continue
    raise RuntimeError('No matching packaged client owned by the launcher')


def verify_match(home, address):
    history = home / '.local/share/cod2-unbound/main/stats/matches.jsonl'
    records = history.read_text().splitlines()
    if len(records) != 1:
        raise RuntimeError('Expected exactly one private match summary')
    match = json.loads(records[0])
    if (match['map'] != MAP or match['mode'] != 'dm' or match['serverAddress'] != address
            or match['endReason'] != 'disconnect' or match['snapshotsReceived'] <= 0 or match['frameCount'] <= 0):
        raise RuntimeError('Missing active loopback play or normal disconnect in match summary')
    logs = list((home / '.local/state/cod2-unbound/logs').glob('engine-*.log'))
    if len(logs) != 1 or b'----- CL_Shutdown -----' not in logs[0].read_bytes().partition(b'quitting...')[2]:
        raise RuntimeError('Missing ordered client quit and shutdown markers')
    print(f"PASS: {MAP} dm on {address}, {match['snapshotsReceived']} snapshots, "
          f"{match['frameCount']} frames, client disconnect and shutdown", flush=True)


def exercise(root, data, port, edition):
    require_loopback()
    if any(os.environ.get(key) != value for key, value in STANDINS.items()):
        raise RuntimeError('Missing loopback stand-ins')
    controls = Controls()
    home = Path(os.environ['HOME'])
    _, scheme, title = EDITIONS[edition]
    engine = root / 'lib/cod2-unbound/engine' / edition
    exe = root / 'bin/cod2-unbound'
    address = f'127.0.0.1:{port}'
    hostname = 'test-' + secrets.token_hex(5)
    with local_server(engine / 'cod2_lnxded', data, port, hostname) as server:
        with sp.Popen([exe], start_new_session=True) as app:
            try:
                controls.wait(app, 'Launch', 'Find a Server')
                wait_for_map(server.process, port, MAP, hostname)
                sp.run([exe, '--', f'{scheme}://{address}'], check=True, timeout=18)
                controls.wait(app, 'Connect to Address', address, f'Requested version · {title}', 'Review')
                controls.wait(app, button='Review')
                controls.wait(app, hostname, f'{address} · {title}', 'Join')
                time.sleep(.4)
                capture('Join')
                if server.process.poll() is not None:
                    raise RuntimeError('Local server stopped before confirmation')
                print(f'PASS: reviewed the private {title} server in the packaged launcher', flush=True)
                controls.wait(app, button='Join')
                server.expect(ACTIVE)
                time.sleep(4)
                pid = client_pid(app, engine / 'cod2_linux')
                capture('Active')
                print(f'PASS: {title} server transitioned the packaged {title} client to CS_ACTIVE', flush=True)
                # The client now has focus. Close the launcher through its window shortcut.
                display = XDisplay()
                display.focus(app)
                display.key('alt+F4')
                controls.wait(app, 'Call of Duty 2 is still running', 'Close Both')
                controls.wait(app, button='Close Both')
                if app.wait(timeout=30) != 0 or Path(f'/proc/{pid}/exe').exists():
                    raise RuntimeError('Launcher and game did not close together')
                verify_match(home, address)
                print('PASS: Close Both exited the launcher cleanly', flush=True)
            except BaseException:
                try:
                    capture('Fault')
                finally:
                    # Only this fixture's private launcher group, including any client.
                    try:
                        os.killpg(app.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                raise
        server.quit(dedicated=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path, help='extracted installation prefix with bin/cod2-unbound')
    parser.add_argument('--data', type=Path, required=True, help='read-only stock folder containing main/')
    parser.add_argument('--output', type=Path, required=True, help='new private results directory')
    parser.add_argument('--port', type=int, default=29717)
    parser.add_argument('--edition', choices=EDITIONS, default='plain',
                        help='use the same edition for both roles (default: plain)')
    args = parser.parse_args()
    require_loopback()
    if not 1024 < args.port < 65536:
        parser.error('port must be between 1025 and 65535')
    root, data, out = args.root.resolve(), args.data.resolve(), args.output.resolve()
    engine = root / 'lib/cod2-unbound/engine' / args.edition
    for binary in (root / 'bin/cod2-unbound', engine / 'cod2_linux', engine / 'cod2_lnxded'):
        if not binary.is_file() or not os.access(binary, os.X_OK):
            parser.error(f'missing packaged executable: {binary}')
    if out.exists() or args.output.is_symlink() or root in out.parents or data in out.parents:
        parser.error('choose a new output directory outside the package and game folders')
    if any(ch in str(path) for path in (data, out) for ch in '"+;\n\r'):
        parser.error('game paths cannot contain quotes, plus signs, semicolons or newlines')
    require_archives(data / 'main', 'iw_00.iwd')
    main = data / 'main'
    if any(os.access(path, os.W_OK) for path in (data, main, *main.glob('*.iwd'))):
        parser.error('the test user must have read-only access to the stock game directory and archives')
    os.umask(0o077)
    out.mkdir(mode=0o700, parents=True)
    print(f'Private launcher match captures and server log in {out}', flush=True)
    with tempfile.TemporaryDirectory(dir=out) as name:
        home = Path(name)
        (home / 'run').mkdir()
        (home / 'tmp').mkdir()
        prepare(home, data, args.edition)
        env = dict(PATH='/usr/bin:/bin', HOME=name, CFFIXED_USER_HOME=name, TMPDIR=str(home / 'tmp'),
                   LANG='C.UTF-8', TZ='UTC', GDK_BACKEND='x11', GDK_SCALE='1', GSETTINGS_BACKEND='memory',
                   XDG_RUNTIME_DIR=str(home / 'run'), XDG_CONFIG_HOME=str(home / '.config'),
                   XDG_CACHE_HOME=str(home / '.cache'), XDG_DATA_HOME=str(home / '.local/share'),
                   XDG_STATE_HOME=str(home / '.local/state'), DOTNET_EnableDiagnostics='0',
                   SDL_VIDEODRIVER='x11', SDL_VIDEO_DRIVER='x11', SDL_AUDIODRIVER='dummy', SDL_AUDIO_DRIVER='dummy',
                   DXVK_CONFIG='dxvk.numCompilerThreads = 2', DXVK_LOG_LEVEL='warn', DXVK_STATE_CACHE='0',
                   DXVK_LOG_PATH=name, LP_NUM_THREADS='2', **STANDINS)
        if os.environ.get('VK_DRIVER_FILES'):
            env['VK_DRIVER_FILES'] = os.environ['VK_DRIVER_FILES']
        result = sp.run(['xvfb-run', '-a', '-s', '-screen 0 1440x900x24 -noreset -nolisten tcp -fbdir .',
                         'dbus-run-session', '--', sys.executable, '-IB', '-c',
                         'import runpy, sys; from pathlib import Path; '
                         'runpy.run_path(sys.argv[1])["exercise"](Path(sys.argv[2]), Path(sys.argv[3]), int(sys.argv[4]), sys.argv[5])',
                         Path(__file__).resolve(), root, data, str(args.port), args.edition],
                        cwd=out, env=env, stdin=sp.DEVNULL)
        return result.returncode


if __name__ == '__main__':
    sys.exit(main())
