#!/usr/bin/env python3
"""Run the launcher process checks on a private, loopback-only Linux desktop."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from client import environment
from tools.game_data import require_archives


def require_standins(env):
    """Refuse to start either process if the shared test environment changes."""
    expected = {
        'COD2X_TEST_SERVICE_URL': 'http://127.0.0.1:9',
        'COD2X_TEST_UPDATER_ADDRESS': '127.0.0.1:9',
        'COD2X_TEST_UPDATER_URL': 'http://127.0.0.1:9/api/updater/check',
    }
    for name, local in expected.items():
        if env.get(name) != local:
            raise RuntimeError(f'{name} must point to the local test service')


def check_closed_output(engine, data, out, env):
    """Simulate a launcher exiting after spawn. Keep stdin for an orderly quit."""
    game = out / 'detached'
    (game / 'main/players/default').mkdir(parents=True)
    (game / 'main/players/active.txt').write_text('default')
    args = [engine]
    for name, value in dict(fs_basepath=f'"{data}"', fs_homepath=f'"{game}"', net_ip='127.0.0.1',
                            developer=1, com_introPlayed=1, r_fullscreen=0, r_mode='640x480',
                            com_maxfps=30, name='trial').items():
        args.extend(['+set', name, str(value)])
    frame = game / 'main/screenshots/detached.tga'
    with subprocess.Popen(args, cwd=out, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as child:
        try:
            child.stdout.close()
            child.stdin.write(b'echo closed-output\nscreenshot detached\n')
            child.stdin.flush()
            deadline = time.monotonic() + 60
            while child.poll() is None and time.monotonic() < deadline:
                if frame.is_file() and frame.stat().st_size == 18 + 640 * 480 * 3:
                    break
                time.sleep(0.1)
            else:
                raise RuntimeError(f'No frame after launcher closed output pipes (exit {child.poll()})')
            child.stdin.write(b'quit\n')
            child.stdin.flush()
            if child.wait(timeout=20) != 0:
                raise RuntimeError(f'Detached game exited with {child.returncode}')
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
    print('PASS: closed output pipes, 640x480 game readback and normal quit')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path, help='Linux x86-64 self-contained test executable')
    parser.add_argument('kind', choices=['client', 'server', 'join'])
    parser.add_argument('edition', choices=['plain', 'codx'])
    parser.add_argument('engine', type=Path)
    parser.add_argument('--server', type=Path, help='matching dedicated executable for the join check')
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    suite, engine, data = args.suite.resolve(), args.engine.resolve(), args.data.resolve()
    out = args.output.resolve()
    if sys.platform != 'linux' or {dev.name for dev in Path('/sys/class/net').iterdir()} != {'lo'}:
        parser.error('run in an isolated Linux environment with only the loopback interface')
    if (args.kind == 'join') != (args.server is not None):
        parser.error('specify --server only for a join check')
    engines = [engine]
    if args.server is not None:
        engines.append(args.server.resolve())
    if not all(path.is_file() and os.access(path, os.X_OK) for path in (suite, *engines)):
        parser.error('both the test suite and the engine must be executable files')
    if out.exists() or args.output.is_symlink() or data in out.parents:
        parser.error('choose a new output directory outside the game folder')
    require_archives(data / 'main', 'iw_00.iwd')
    os.umask(0o077)
    out.mkdir(mode=0o700, parents=True)
    env = environment(out, data)
    require_standins(env)
    env.update(XDG_STATE_HOME=str(out / 'home/.local/state'), DOTNET_EnableDiagnostics='0')
    # Preserve the private compositor's runtime directory when using Wayland.
    if not env.get('WAYLAND_DISPLAY'):
        env['XDG_RUNTIME_DIR'] = tempfile.mkdtemp(dir=out)
    print(f'Private launcher test results in {out}', flush=True)
    result = subprocess.run([suite, '--check-' + args.kind, args.edition, *engines, data],
                            cwd=out, env=env, stdin=subprocess.DEVNULL)
    if result.returncode == 0 and args.kind == 'client':
        check_closed_output(engine, data, out, env)
    return result.returncode


if __name__ == '__main__':
    sys.exit(main())
