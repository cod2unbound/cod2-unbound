#!/usr/bin/env python3
"""Exercise the Linux client's SDL mixer and recorder against private virtual devices."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def build(database, work, prefix):
    rows = json.loads(database.read_text())
    objects = []
    for source in ('macos_voice', 'macos_record', 'macos_audio', 'audio'):
        owner = 'macos_audio' if source == 'audio' else source
        suffix = f'/src/platform/{owner}.c'
        row = next(r for r in rows if r['file'].endswith(suffix))
        command = row.get('arguments') or shlex.split(row['command'])
        old_root = row['file'][:-len(suffix)]
        flags = [arg.replace(old_root, str(ROOT)) for arg in command[:command.index('-o')]
                 if arg != '-c']
        path = ROOT / ('tests/linux' if source == 'audio' else 'src/platform') / f'{source}.c'
        obj = work / (source + '.o')
        subprocess.run([*flags, '-c', str(path), '-o', str(obj)], cwd=ROOT, check=True)
        objects.append(str(obj))
    binary = work / 'audio'
    subprocess.run([flags[0], *objects, '-no-pie', '-Wl,--gc-sections', '-L' + str(prefix / 'lib'),
                    '-lSDL2', '-lm', '-pthread', '-o', str(binary)], check=True)
    return binary


@contextmanager
def private_pulse(work, env):
    # No default.pa, device discovery, user settings or external sound server.
    socket = work / 'native'
    daemon = subprocess.Popen(['pulseaudio', '-n', '--daemonize=no', '--use-pid-file=no',
                               '--exit-idle-time=-1', '--disable-shm=yes', '--log-target=stderr',
                               '--load=module-native-protocol-unix socket=' + str(socket)],
                              cwd=work, env=env)
    env['PULSE_SERVER'] = 'unix:' + str(socket)

    def pactl(*args):
        return subprocess.check_output(['pactl', *args], env=env, cwd=work, timeout=5, text=True).strip()

    def add_source():
        module = pactl('load-module', 'module-remap-source', 'master=output.monitor', 'source_name=input')
        pactl('set-default-source', 'input')
        source = next(line.split()[0] for line in pactl('list', 'short', 'sources').splitlines()
                      if line.split()[1] == 'input')
        print(f'Virtual source {source}, module {module}', flush=True)
        return module, source

    def check_route(opened):
        for _ in range(30):
            routes = pactl('list', 'short', 'source-outputs').splitlines()
            connected = any(row.split()[1] == source for row in routes)
            if connected == opened:
                print(f'Capture connected to source {source} = {connected}', flush=True)
                return
            time.sleep(0.1)
        raise RuntimeError(f'Unexpected capture route for source {source}: {routes}')

    def handle(action):
        nonlocal module, source
        if action == 'CHECK_CLOSED':
            check_route(False)
        elif action == 'REPLACE_SOURCE':
            check_route(True)
            pactl('unload-module', module)
            old = source
            time.sleep(1)
            module, source = add_source()
            if source == old:
                raise RuntimeError('Replacement source has the old device index')
        elif action == 'CHECK_REOPENED':
            check_route(True)

    try:
        for _ in range(100):
            if socket.exists() or daemon.poll() is not None:
                break
            time.sleep(0.05)
        if not socket.exists() or daemon.poll() is not None:
            raise RuntimeError('Private PulseAudio daemon failed to start')
        pactl('load-module', 'module-null-sink', 'sink_name=output', 'channels=2', 'rate=44100')
        pactl('set-default-sink', 'output')
        module, source = add_source()
        print(pactl('list', 'short', 'sinks'), pactl('list', 'short', 'sources'), sep='\n', flush=True)
        yield handle
    finally:
        if daemon.poll() is None:
            daemon.terminate()
            daemon.wait(timeout=5)


def run(binary, env, handle=None):
    with subprocess.Popen([str(binary)], cwd=binary.parent, env=env, text=True,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as test:
        try:
            for line in test.stdout:
                print(line, end='', flush=True)
                if line.strip() in ('CHECK_CLOSED', 'REPLACE_SOURCE', 'CHECK_REOPENED'):
                    handle(line.strip())
                    test.stdin.write('\n')
                    test.stdin.flush()
            if test.wait(timeout=5) != 0:
                raise SystemExit(f'Audio exercise failed with exit {test.returncode}')
        finally:
            if test.poll() is None:
                test.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compile-db', type=Path, required=True)
    parser.add_argument('--driver', choices=('pulseaudio', 'dummy', 'auto'), default='auto')
    args = parser.parse_args()
    driver = args.driver
    if driver == 'auto':
        driver = 'pulseaudio' if shutil.which('pulseaudio') and shutil.which('pactl') else 'dummy'
    prefix = Path(os.environ.get('COD2_PREFIX', '/opt/cod2')).resolve()
    with tempfile.TemporaryDirectory(prefix='linux-audio-') as name:
        work = Path(name)
        binary = build(args.compile_db, work, prefix)
        env = dict(PATH=os.environ['PATH'], HOME=name, XDG_RUNTIME_DIR=name, XDG_CONFIG_HOME=name,
                   LC_ALL='C', LD_LIBRARY_PATH=str(prefix / 'lib'), SDL_AUDIODRIVER=driver,
                   SDL_AUDIO_DRIVER=driver)
        if driver == 'pulseaudio':
            with private_pulse(work, env) as handle:
                run(binary, env, handle)
        else:
            run(binary, env)


if __name__ == '__main__':
    main()
