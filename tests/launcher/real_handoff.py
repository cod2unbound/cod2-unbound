#!/usr/bin/env python3
"""Real-engine hand-offs through LaunchServices Play, Launch and cold/warm URLs."""
import argparse
from itertools import product
import json
import os
from pathlib import Path
import re
import signal
import shutil
import socket
import subprocess
import time
import plistlib
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/macos'))
from bench_state import snapshot
from game_window import APPROXIMATE_LINES, REFUSAL_LINE

# A CoD2x engine asks CoD2x's own services at every start; a test points it at a local stand-in.
os.environ.setdefault('COD2X_TEST_SERVICE_URL', 'http://127.0.0.1:9')
os.environ.setdefault('COD2X_TEST_UPDATER_ADDRESS', '127.0.0.1:9')
os.environ.setdefault('COD2X_TEST_UPDATER_URL', 'http://127.0.0.1:9/api/updater/check')

def interrupted(signum, frame):
    raise KeyboardInterrupt('Owned hand-off test interrupted')

signal.signal(signal.SIGTERM, interrupted)

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('app', type=Path)
p.add_argument('--game', type=Path, required=True)
p.add_argument('--mac-binary', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--cycles', type=int, default=2)
a = p.parse_args()
app, out = a.app.resolve(), a.output.expanduser().resolve()
if out == ROOT or ROOT in out.parents or not 1 <= a.cycles <= 5:
    p.error('Use an external capture directory and 1–5 cycles')
out.mkdir(parents=True, exist_ok=False)
# An installed launcher may remain open. Give this packaged test copy its
# own identity so Cocoa activation cannot select that existing application.
test_app = out / 'Handoff.app'
shutil.copytree(app, test_app)
identifier = f'com.cod2unbound.app.handoff{os.getpid()}'
for bundle, bundle_id in ((test_app, identifier),
                          (test_app / 'Contents/Helpers/CoD2 Game.app', identifier + '.game')):
    plist = bundle / 'Contents/Info.plist'
    info = plistlib.loads(plist.read_bytes())
    info['CFBundleIdentifier'] = bundle_id
    plist.write_bytes(plistlib.dumps(info))
helper = test_app / 'Contents/Helpers/CoD2 Game.app'
# The helper's signature covers its main CoD2x executable. Sign the separate
# Original 1.3 executable ad hoc as well so it can load the test cursor probe.
for component in (helper / 'Contents/MacOS/cod2_macos_stock', helper, test_app):
    subprocess.run(['codesign', '--force', '--sign', '-', str(component)], check=True)
app = test_app
probe, state_tool = out / 'launch-probe.dylib', out / 'window-state'
subprocess.run(['taskpolicy', '-b', 'nice', '-n', '19', 'clang', '-dynamiclib', '-fobjc-arc', '-mmacosx-version-min=26.0',
                str(ROOT / 'tests/launcher/launch_probe.m'), '-framework', 'AppKit', '-o', str(probe)], check=True)
subprocess.run(['taskpolicy', '-b', 'nice', '-n', '19', 'swiftc', str(ROOT / 'tests/platform/window_state.swift'), '-o', str(state_tool)], check=True)
unregister = '/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister'
results = []
try:
    for cycle, edition in product(range(a.cycles), ('original', 'cod2x')):
        for route in ('url', 'url-warm', 'play', 'launch'):
            if subprocess.run(['pgrep', '-x', 'cod2_macos(_stock)?(_metal)?'], capture_output=True).returncode != 1:
                raise RuntimeError('A game is already running; no process was changed')
            case = out / f'{edition}-{route}-{cycle}'
            case.mkdir()
            before = snapshot(case, 'before')
            if before['screen_locked'] is not False:
                raise RuntimeError('Screen is locked or lock state is unknown; no game was launched')
            home = case / 'home'
            home.mkdir()
            log, cursor = case / 'console.log', case / 'cursor.json'
            # The launcher keeps the game's output in a private session log in its home, not on its console.
            apphome = home / 'Library/Application Support/CoD2 Unbound'
            apphome.mkdir(parents=True)
            (apphome / 'launcher-settings.json').write_text(json.dumps({
                'engine': edition, 'renderer': 'openGL', 'usageConsent': 'no',
                'crashReportsAsked': True, 'checkUpdatesAutomatically': False,
            }))
            engines = app / 'Contents/Helpers/CoD2 Game.app/Contents/MacOS'
            executable = engines / ('cod2_macos_stock' if edition == 'original' else 'cod2_macos')
            def game_log():
                return ''.join(path.read_text(errors='replace') for path in sorted((apphome / 'logs').glob('game-*.log')))
            def joined():
                library = apphome / 'launcher-library.json'
                return library.read_text(errors='replace') if library.is_file() else ''
            environment = dict(os.environ, CFFIXED_USER_HOME=str(home), HOME=str(home),
                               COD2_SETUP_NONINTERACTIVE='1', COD2_SETUP_GAME_DIR=str(a.game.resolve()),
                               COD2_SETUP_MAC_BINARY=str(a.mac_binary.resolve()),
                               COD2_SETUP_CD_KEY='000000000000000086D3',
                               COD2_QA_WINDOW_TRACE=str(case / 'launcher-windows.jsonl'),
                               COD2_QA_CURSOR_PATH=str(cursor), DYLD_INSERT_LIBRARIES=str(probe))
            environment.pop('COD2_MAC_SHADER_CACHE', None)
            if route == 'launch': environment['COD2_QA_LAUNCH'] = '1'
            forwarded = ['--', '+set', 'r_fullscreen', '1', '+set', 'r_borderless', '1',
                         '+set', 'r_mode', '1280x720', '+set', 'developer', '1',
                         '+set', 'com_introPlayed', '1', '+set', 'net_port', '29936']
            writer, launcher_pid, child, listener = None, None, None, None
            log.touch()
            def owns_launcher(pid):
                try:
                    executable = subprocess.check_output(['ps', '-ww', '-p', str(pid), '-o', 'comm='], text=True).strip()
                    return executable == str(app / 'Contents/MacOS/CoD2Launcher')
                except subprocess.CalledProcessError:
                    return False
            def find_launcher():
                rows = subprocess.check_output(['ps', '-ww', '-A', '-o', 'pid=,comm='], text=True).splitlines()
                matches = [int(parts[0]) for row in rows if len(parts := row.strip().split(None, 1)) == 2
                           and parts[1] == str(app / 'Contents/MacOS/CoD2Launcher')]
                assert len(matches) <= 1, 'Multiple launchers use this private executable'
                return matches[0] if matches else None
            def owns_child(pid):
                try:
                    command = subprocess.check_output(['ps', '-ww', '-p', str(pid), '-o', 'args='], text=True)
                    binary = subprocess.check_output(['ps', '-ww', '-p', str(pid), '-o', 'comm='], text=True).strip()
                    status = subprocess.check_output(['ps', '-p', str(pid), '-o', 'stat='], text=True).strip()
                except subprocess.CalledProcessError:
                    return False
                if status.startswith('Z'): return False
                if str(home) not in command or Path(binary).parent != engines:
                    raise RuntimeError('Refusing to stop a PID without this launch\'s helper and private home')
                return True
            try:
                def wait_for(predicate, seconds=45, what='startup'):
                    deadline = time.monotonic() + seconds
                    while not predicate():
                        if time.monotonic() > deadline:
                            raise RuntimeError(f'Timed out waiting for {what}; inspect {log}')
                        time.sleep(.1)
                # The engine sends getchallenge when it actually runs connect. A passive
                # loopback listener distinguishes receipt in the game from launcher history.
                listener = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                listener.bind(('127.0.0.1', 0))
                listener.setblocking(False)
                address = f'127.0.0.1:{listener.getsockname()[1]}'
                def connection_requested():
                    try:
                        return listener.recv(4096).startswith(b'\xff\xff\xff\xffgetchallenge')
                    except BlockingIOError:
                        return False
                link = 'cod2x://connect/' + address
                fifo = case / 'stdin.fifo'
                os.mkfifo(fifo)
                writer = os.fdopen(os.open(fifo, os.O_RDWR | os.O_NONBLOCK), 'w', buffering=1)
                command = ['open', '-n', '-a', str(app), '--stdin', str(fifo),
                           '--stdout', str(log), '--stderr', str(log)]
                for key in ('CFFIXED_USER_HOME', 'HOME', 'COD2_SETUP_NONINTERACTIVE',
                            'COD2_SETUP_GAME_DIR', 'COD2_SETUP_MAC_BINARY', 'COD2_SETUP_CD_KEY',
                            'COD2_QA_CURSOR_PATH', 'COD2_QA_WINDOW_TRACE', 'COD2_QA_LAUNCH',
                            'DYLD_INSERT_LIBRARIES', 'COD2X_TEST_SERVICE_URL',
                            'COD2X_TEST_UPDATER_ADDRESS', 'COD2X_TEST_UPDATER_URL'):
                    if key in environment: command += ['--env', key + '=' + environment[key]]
                if route == 'url': command.append(link)
                command += ['--args', *(['--play'] if route in ('play', 'url-warm') else []), *forwarded]
                subprocess.run(command, check=True, timeout=22)
                wait_for(find_launcher, 10)
                launcher_pid = find_launcher()
                wait_for(lambda: 'Common Initialization Complete' in game_log())
                child = int(re.search(r'game started \(pid (\d+)\)', log.read_text(errors='replace'))[1])
                launcher_pid = int(subprocess.check_output(['ps', '-p', str(child), '-o', 'ppid='], text=True))
                assert owns_launcher(launcher_pid), 'Game parent is not this test launcher'
                child_executable = subprocess.check_output(['ps', '-ww', '-p', str(child), '-o', 'comm='], text=True).strip()
                assert child_executable == str(executable), child_executable
                startup = game_log() + log.read_text(errors='replace')
                cache = apphome / 'shaders/manifest.json'
                assert cache.is_file() and not any(line in startup for line in (*APPROXIMATE_LINES, REFUSAL_LINE))
                verified = [line for line in startup.splitlines() if 'shader/constant files with SHA-256' in line]
                assert verified, 'The launcher did not log shader cache verification'
                (case / 'shaders.txt').write_text('shaders=original (OpenGL cache)\n' + '\n'.join(verified) + '\n')
                if route == 'url-warm':
                    assert not connection_requested(), 'The menu started with a server'
                    subprocess.run(['open', '-a', str(app), link], check=True, timeout=22)
                if route.startswith('url'):
                    wait_for(connection_requested, 12, 'the engine to send getchallenge on loopback')
                    wait_for(lambda: address in joined(), 10, 'the launcher to record the Join')
                    print(f'PASS: {edition} {route}, engine requested a connection on loopback', flush=True)
                else:
                    assert not connection_requested() and address not in joined(), 'Launch must not join a server'
                def state(pid):
                    return json.loads(subprocess.check_output([str(state_tool), str(pid)], text=True))
                def focused():
                    value = state(child)
                    (case / 'game-state.json').write_text(json.dumps(value, indent=2))
                    return value['active'] and cursor.exists()
                wait_for(focused, 10, 'game focus and cursor capture')
                game_state = state(child)
                assert game_state['windows'], 'Active game has no visible window'
                assert json.loads(cursor.read_text()) == dict(system_cursor_hidden=True, relative_mouse=True)
                if route == 'launch':
                    assert '[launch-probe] invoked Launch menu action' in log.read_text(errors='replace')
                # Launch (and --play) starts the game at its own menu with no server address; Join, here a
                # cod2x:// link, carries one, handed over as an Apple event rather than on the command line.
                game_arguments = subprocess.check_output(['ps', '-ww', '-p', str(child), '-o', 'args='], text=True)
                assert '+connect' not in game_arguments and address not in game_arguments, game_arguments
                subprocess.run(['screencapture', '-x', '-C', str(case / 'game.png')], check=True)
                writer.write('quit\n')
                writer.flush()
                wait_for(lambda: 'returned to launcher (game exit 0)' in log.read_text(errors='replace'), 15)
                def return_state():
                    value = state(launcher_pid)
                    (case / 'return-state.json').write_text(json.dumps(value, indent=2))
                    return value['active'] and bool(value['windows'])
                wait_for(return_state, 10)
                result = dict(edition=edition, route=route, cycle=cycle, game=game_state, launcher=state(launcher_pid),
                              system_cursor_hidden=True, relative_mouse=True, game_exit=0,
                              machine_state=dict(before=before, after=snapshot(case, 'after')))
                assert result['machine_state']['after']['screen_locked'] is False
                results.append(result)
                (out / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
                print('PASS:', edition, route, cycle, 'game focus, captured single cursor, launcher return', flush=True)
            finally:
                # Only PIDs from this launch's child record or its process group
                # are owned. Leave existing installed launchers untouched.
                if launcher_pid is None:
                    launcher_pid = find_launcher()
                if child is None:
                    match = re.search(r'game started \(pid (\d+)\)', log.read_text(errors='replace'))
                    if match:
                        child = int(match[1])
                        try:
                            parent = int(subprocess.check_output(['ps', '-p', str(child), '-o', 'ppid='], text=True))
                            if owns_launcher(parent): launcher_pid = parent
                        except subprocess.CalledProcessError: pass
                if child and owns_child(child):
                    try: os.kill(child, signal.SIGTERM)
                    except ProcessLookupError: pass
                    deadline = time.monotonic() + 5
                    while owns_child(child) and time.monotonic() < deadline: time.sleep(.1)
                    if owns_child(child):
                        try: os.kill(child, signal.SIGKILL)
                        except ProcessLookupError: pass
                if launcher_pid and owns_launcher(launcher_pid):
                    try: os.kill(launcher_pid, signal.SIGTERM)
                    except ProcessLookupError: pass
                if writer: writer.close()
                if listener: listener.close()
finally:
    for bundle in (app, app / 'Contents/Helpers/CoD2 Game.app'):
        subprocess.run([unregister, '-u', str(bundle)], check=False)
