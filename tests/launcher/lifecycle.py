#!/usr/bin/env python3
"""Real app/Apple-event/child-crash test, with synthetic game content only."""
import base64, http.server, json, os, pathlib, re, subprocess, threading, time
root = pathlib.Path(__file__).resolve().parents[2]
out = pathlib.Path(os.environ.get('COD2_LAUNCHER_TEST_OUTPUT', str(root/'output/ws25'))) / 'lifecycle.noindex';out.mkdir(parents=True, exist_ok=True)
fixture = out/'fixture'
for variant, flags in [(fixture, []), (out/'fixture-stock', ['-DLIFECYCLE_STOCK'])]:
    subprocess.run(['taskpolicy','-b','nice','-n','19','clang','-fobjc-arc','-mmacosx-version-min=26.0','-DCOD2_X64=1','-DCOD2_CODX=1',*flags,str(root/'tests/launcher/lifecycle.m'),str(root/'src/PC/qcommon/cod2x_url.c'),'-framework','AppKit','-o',str(variant)],check=True)
app = out/'Lifecycle.app'
# A stand-in crash report receiver on this Mac; the bundle names it as its build-time Sentry DSN.
received = []
class Receiver(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        received.append((self.path, dict(self.headers), self.rfile.read(int(self.headers['Content-Length']))))
        self.send_response(200); self.send_header('Content-Length', '2'); self.end_headers(); self.wfile.write(b'{}')
    def log_message(self, *args): pass
receiver = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Receiver)
threading.Thread(target=receiver.serve_forever, daemon=True).start()
launcher_binary = os.environ.get('COD2_LAUNCHER_BINARY')
if not launcher_binary:
    subprocess.run(['taskpolicy', '-b', 'nice', '-n', '19', str(root/'scripts/build-launcher.sh'), str(out/'launcher')], check=True)
    launcher_binary = str(out/'launcher/CoD2Launcher')
subprocess.run(['python3',str(root/'tools/cod2x/make_macos_app.py'),str(fixture),str(app),'--replace','--bundle-id','com.cod2unbound.app.ws25fixture','--launcher',launcher_binary,'--stock-engine',str(out/'fixture-stock'),
                '--sentry-dsn',f'http://lifecyclekey@127.0.0.1:{receiver.server_address[1]}/7'],check=True)
home = out/'home';home.mkdir(exist_ok=True)
game = home/'Games/CoD2/main';game.mkdir(parents=True,exist_ok=True)
for i in range(16):(game/f'iw_{i:02}.iwd').touch()
apphome = home/'Library/Application Support/CoD2 Unbound'
apphome.mkdir(parents=True, exist_ok=True)
(apphome/'main').mkdir(exist_ok=True)
(apphome/'main/config_mp.cfg').write_bytes(b'seta sensitivity "2"\r\n')
(apphome/'launcher-settings.json').write_text(json.dumps({'resolution': '6016x3384', 'advanced': 'net_port 29972'}))
# Settings › Game › CoD2x files: a kept (synthetic) archive goes into the app home's main for CoD2x only.
kept = b'synthetic CoD2x archive'
(apphome/'cod2x').mkdir(exist_ok=True); (apphome/'cod2x/iw_CoD2x_01.iwd').write_bytes(kept)
placed = apphome/'main/iw_CoD2x_01.iwd'
# An inherited CoD2x report switch never reaches the game unless the player turned it on.
env = {**os.environ,'CFFIXED_USER_HOME':str(home),'HOME':str(home),'COD2_SETUP_NONINTERACTIVE':'1','COD2_SETUP_CD_KEY':'000000000000000086D3','WS25_FIXTURE_HOME':str(apphome),
       'COD2_UNBOUND_COD2X_REPORTS':'1'}
exitfile = apphome/'exit-fixture'
exitfile.unlink(missing_ok=True)
log = out/'console.log'
# MARK: - ship-play: the fixture receipt survives loss of the launcher log reader.
fixture_events = apphome / 'fixture-events.log'
fixture_events.unlink(missing_ok=True)
def output_text():
    return (log.read_text(errors='replace') if log.exists() else '') + (fixture_events.read_text(errors='replace') if fixture_events.exists() else '')

with log.open('w') as stream:
    launcher = subprocess.Popen([str(app/'Contents/MacOS/CoD2Launcher'),'cod2x://connect%20localhost%3A28963%20password%20%22p%2Bquit%20%22'],stdout=stream,stderr=stream,env=env,cwd=out)
    child = None
    def wait(predicate):
        deadline=time.monotonic()+25
        while not predicate():
            assert launcher.poll() is None, f"launcher exit {launcher.returncode}: " + output_text()
            assert time.monotonic()<deadline, output_text()
            time.sleep(.05)
    try:
        wait(lambda: 'fixture ready' in output_text())
        wait(lambda: 'fixture link localhost:28963' in output_text())
        child=int(re.search(r'fixture ready (\d+)',output_text()).group(1))
        assert placed.read_bytes() == kept and not (game/'iw_CoD2x_01.iwd').exists(), 'CoD2x starts with the kept archive in the app home only'
        assert (apphome/'fixture-reports-consent.txt').read_text() == 'unset', 'CoD2x reports are off until turned on'
        assert (apphome/'fixture-safe-mode-question.txt').read_text() == '0', 'Home says when a game ended badly, so the game asks nothing'
        wait(lambda: (apphome/'fixture-arguments.json').is_file())
        arguments = json.loads((apphome/'fixture-arguments.json').read_text())
        assert 'sensitivity' not in arguments and 'com_maxfps' not in arguments
        # The display size belongs to the loadout (archived there once); the command line carries only
        # the display and mode, which the game has no control for, and the forwarded values.
        assert 'r_mode' not in arguments and 'r_swapInterval' not in arguments, arguments
        assert 'r_fullscreen' in arguments and 'r_borderless' in arguments and 'net_port' in arguments, arguments
        # A link reaches the game as an Apple event, never as a server address on the command line.
        assert '+connect' not in arguments and not any('28963' in a for a in arguments), arguments
        active = (apphome/'main/players/active.txt').read_text().strip()
        assert active == 'Main'
        main_loadout = (apphome/f'main/players/{active}/config_mp.cfg').read_text()
        assert 'seta sensitivity "5.0"' in main_loadout
        effective = json.loads((apphome/'launcher-settings.json').read_text())['resolution']
        assert f'seta r_mode "{effective}"' in main_loadout, 'saved and loadout size must agree'
        assert (apphome/'main/players/.studio-game-session.json').is_file()
        def policy(pid):return subprocess.check_output([str(fixture),'policy',str(pid)],text=True).strip()
        def visible(pid):return int(subprocess.check_output([str(fixture),'visible-windows',str(pid)],text=True))
        # The launcher keeps its Dock tile (and Dock menu) while the game plays, with its windows hidden.
        wait(lambda: visible(launcher.pid) == 0)
        assert policy(launcher.pid)=='0' and policy(child)=='0'
        subprocess.run([str(fixture), 'quit', str(launcher.pid)], check=True)
        wait(lambda: visible(launcher.pid) > 0)
        assert launcher.poll() is None and policy(launcher.pid) == '0'
        print('PASS: Quit during play asks first, over a visible launcher window, and quits nothing on its own')
        for address in ['127.0.0.1:28960','localhost:28961']:
            subprocess.run([str(fixture),'event',str(launcher.pid),'cod2x://connect/'+address],check=True)
            wait(lambda: 'fixture link '+address in output_text())
        assert output_text().count('fixture ready')==1
        # A launcher crash must not cause a duplicate game on relaunch.
        launcher.kill(); launcher.wait(timeout=5)
        launcher = subprocess.Popen([str(app/"Contents/MacOS/CoD2Launcher"), "--play"], stdout=stream, stderr=stream, env=env, cwd=out)
        wait(lambda: "reconnected to existing game" in output_text())
        subprocess.run([str(fixture), "event", str(launcher.pid), "cod2x://connect/localhost:28962"], check=True)
        wait(lambda: "fixture link localhost:28962" in output_text())
        assert output_text().count("fixture ready") == 1
        wait(lambda: visible(launcher.pid) == 0)
        exitfile.touch()
        wait(lambda:'returned to launcher (game exit unavailable)' in output_text())
        wait(lambda: visible(launcher.pid) > 0)
        assert launcher.poll() is None and policy(launcher.pid)=='0'
        assert (apphome/'cod2_crash_fixture.txt').is_file()
        snapshots = [json.loads(path.read_text()) for path in (apphome/f'main/players/{active}/history').glob('*.json')]
        sessions = [entry for entry in snapshots if entry['source'] == 'gameSession']
        assert len(sessions) == 1
        assert b'seta sensitivity "5.0"' in base64.b64decode(sessions[0]['beforeData'])
        assert b'seta sensitivity "6"' in base64.b64decode(sessions[0]['data'])
        assert not (apphome/'main/players/.studio-game-session.json').exists()
        # Settings › Game version: Original 1.3 starts its own engine, which takes links like CoD2x's,
        # passworded ones included, never +connect or a password in argv, and is found again after a
        # launcher force-quit. The unknown server is asked for its version first (no answer).
        launcher.terminate(); launcher.wait(timeout=5)
        settings = json.loads((apphome/'launcher-settings.json').read_text()); settings['engine'] = 'original'; settings['sendCoD2xReports'] = True
        (apphome/'launcher-settings.json').write_text(json.dumps(settings))
        (apphome/'fixture-arguments.json').unlink(); (apphome/'fixture-safe-mode-question.txt').unlink(); exitfile.unlink()
        loadout = apphome/f'main/players/{active}/config_mp.cfg'
        loadout.write_text(loadout.read_text() + 'seta cl_maxpackets "125"\n')
        launcher = subprocess.Popen([str(app/'Contents/MacOS/CoD2Launcher'), 'cod2x://connect%20localhost%3A28964%20password%20%22s3cret%2Bx%22'], stdout=stream, stderr=stream, env=env, cwd=out)
        wait(lambda: output_text().count('fixture ready') == 2 and (apphome/'fixture-arguments.json').is_file())
        wait(lambda: 'fixture link localhost:28964 password s3cret+x' in output_text())
        stock = int(re.findall(r'fixture ready (\d+)', output_text())[-1])
        assert not placed.exists() and (apphome/'cod2x/iw_CoD2x_01.iwd').read_bytes() == kept, 'Original 1.3 starts without the CoD2x archive'
        assert (apphome/'fixture-reports-consent.txt').read_text() == 'unset', 'only a CoD2x game gets the CoD2x report switch'
        assert (apphome/'fixture-safe-mode-question.txt').read_text() == '0', 'Original 1.3 leaves out its safe mode question'
        assert subprocess.check_output(['ps', '-o', 'comm=', '-p', str(stock)], text=True).strip().endswith('/MacOS/cod2_macos_stock')
        arguments = json.loads((apphome/'fixture-arguments.json').read_text())
        assert '+connect' not in arguments and not any('s3cret' in a or 'password' in a.lower() for a in arguments), arguments
        launcher.kill(); launcher.wait(timeout=5)
        launcher = subprocess.Popen([str(app/'Contents/MacOS/CoD2Launcher'), '--play'], stdout=stream, stderr=stream, env=env, cwd=out)
        wait(lambda: output_text().count('reconnected to existing game') == 2)
        subprocess.run([str(fixture), 'event', str(launcher.pid), 'cod2x://connect/localhost:28965'], check=True)
        wait(lambda: 'fixture link localhost:28965' in output_text())
        assert output_text().count('fixture ready') == 2
        exitfile.touch()
        wait(lambda: output_text().count('returned to launcher') == 2)
        assert launcher.poll() is None
        assert 'seta cl_maxpackets "30"' in loadout.read_text() and 'seta cl_maxpackets "125"' not in loadout.read_text()
        print('PASS: Original 1.3 starts cod2_macos_stock without the CoD2x archive, takes a passworded cold link and a live link as Apple events (never in argv) and is reattached after a force-quit')
        # Back to CoD2x: the 125 the original couldn't keep is in the loadout before the CoD2x engine starts,
        # and the original's own change (sensitivity 6) stays.
        launcher.terminate(); launcher.wait(timeout=5)
        settings['engine'] = 'cod2x'; settings['sendCrashReports'] = True; (apphome/'launcher-settings.json').write_text(json.dumps(settings))
        exitfile.unlink(); (apphome/'fixture-arguments.json').unlink()
        links = output_text().count('fixture link')
        # --play is Launch: the game starts at its own menu, with no server address and no link.
        launcher = subprocess.Popen([str(app/'Contents/MacOS/CoD2Launcher'), '--play'], stdout=stream, stderr=stream, env=env, cwd=out)
        wait(lambda: output_text().count('fixture ready') == 3 and (apphome/'fixture-arguments.json').is_file())
        cod2x = int(re.findall(r'fixture ready (\d+)', output_text())[-1])
        arguments = json.loads((apphome/'fixture-arguments.json').read_text())
        assert '+connect' not in arguments and not any('connect' in a or '2896' in a for a in arguments), arguments
        time.sleep(1)
        assert output_text().count('fixture link') == links, 'Launch hands the game no link'
        print('PASS: Launch (--play) starts the game at its menu: no server address on the command line and no link')
        assert placed.read_bytes() == kept and sorted(p.name for p in game.iterdir()) == [f'iw_{i:02}.iwd' for i in range(16)]
        assert subprocess.check_output(['ps', '-o', 'comm=', '-p', str(cod2x)], text=True).strip().endswith('/MacOS/cod2_macos')
        text = loadout.read_text()
        assert 'seta cl_maxpackets "125"' in text and 'seta cl_maxpackets "30"' not in text and text.rstrip().endswith('seta sensitivity "6"'), text
        summaries = [json.loads(path.read_text())['summary'] for path in (apphome/f'main/players/{active}/history').glob('*.json')]
        assert summaries.count('Put back CoD2x values that Original 1.3 can’t keep') == 1, summaries
        print('PASS: the CoD2x value Original 1.3 wrote over (cl_maxpackets 125 to 30) is back before the next CoD2x game, the original\'s own change kept')
        # Settings › Privacy: CoD2x's switch reaches the CoD2x game; with sending on, the crash report goes once, shortened.
        assert (apphome/'fixture-reports-consent.txt').read_text() == '1'
        assert not received, 'nothing was sent while sending was off'
        exitfile.touch()
        wait(lambda: output_text().count('returned to launcher') == 3 and received)
        time.sleep(1)
        assert len(received) == 1, received
        path, headers, body = received[0]
        assert path == '/api/7/envelope/' and headers['X-Sentry-Auth'].startswith('Sentry sentry_version=7, sentry_client=cod2-unbound-launcher/') \
            and headers['X-Sentry-Auth'].endswith(', sentry_key=lifecyclekey') and headers['Content-Type'] == 'application/x-sentry-envelope', headers
        lines = body.split(b'\n')
        event = json.loads(lines[2])
        assert event['level'] == 'fatal' and event['logentry']['formatted'] == 'SIGSEGV (synthetic)' and 'user' not in event and event['sdk']['settings'] == {'infer_ip': 'never'}
        assert json.loads(lines[3])['filename'] == 'cod2_crash_fixture.txt'
        text = body.decode()
        assert 'command' not in text and 'fs_homepath' not in text and str(home) not in text and str(pathlib.Path.home()) not in text and 'executable : ~/fixture' in text, text
        assert len(json.loads((apphome/'crash-reports-sent.json').read_text())) == 1
        print('PASS: crash reports: CoD2x\'s report switch only for a CoD2x game with it on (an inherited value removed), nothing sent while off, one shortened envelope to the build\'s receiver once on')
        session_logs = list((apphome/'logs').glob('game-*.log'))
        assert len(session_logs) == 3, session_logs
        kept_output = ''.join(path.read_text() for path in session_logs)
        assert 'fixture ready' in kept_output and '[Private connection or key details omitted]' in kept_output
        assert 's3cret' not in kept_output and 'p+quit' not in kept_output
        assert all(path.stat().st_mode & 0o777 == 0o600 for path in session_logs)
        print('PASS: all three game starts kept private filtered logs; credential echoes never reached them; launcher force-quit did not kill either engine')
        print('PASS: launcher→nested child, Dock handoff, two live cod2x Apple events, no duplicate engine, launcher force-quit/reconnect, game crash→live launcher/Dock restoration/report')
        # Force Quit during a game, then a start: the launcher comes back with its window once no game runs.
        def gone(pid): return subprocess.run(['ps', '-p', str(pid)], capture_output=True).returncode != 0
        for number, ends_first in enumerate((True, False, True), 4):
            launcher.terminate(); launcher.wait(timeout=5)
            exitfile.unlink(missing_ok=True)
            launcher = subprocess.Popen([str(app/'Contents/MacOS/CoD2Launcher'), '--play'], stdout=stream, stderr=stream, env=env, cwd=out)
            wait(lambda: output_text().count('fixture ready') == number)
            played = int(re.findall(r'fixture ready (\d+)', output_text())[-1])
            reconnects = output_text().count('reconnected to existing game')
            wait(lambda: visible(launcher.pid) == 0)
            launcher.kill(); launcher.wait(timeout=5)
            if ends_first:
                exitfile.touch()
                deadline = time.monotonic() + 10
                while not gone(played): assert time.monotonic() < deadline, 'the game ends'; time.sleep(.05)
            launcher = subprocess.Popen([str(app/'Contents/MacOS/CoD2Launcher')], stdout=stream, stderr=stream, env=env, cwd=out)
            if not ends_first:
                wait(lambda: output_text().count('reconnected to existing game') > reconnects and visible(launcher.pid) == 0)
                exitfile.touch()
            wait(lambda: visible(launcher.pid) > 0)
        print('PASS: after Force Quit during a game the next start shows the launcher window, with the game gone or once it ends, three times')
        print('PASS: real launch migration and machine argv, personal config ownership, persisted before-session archive and exactly one snapshot after reattachment/exit')
    finally:
        receiver.shutdown()
        launcher.terminate()
        try:launcher.wait(timeout=5)
        except subprocess.TimeoutExpired:launcher.kill();launcher.wait()
        if child is None:
            match = re.search(r'fixture ready (\d+)', output_text())
            if match: child = int(match.group(1))
        for owned in {int(pid) for pid in re.findall(r"fixture ready (\d+)", output_text())}:
            try:os.kill(owned,15)
            except ProcessLookupError:pass
        unregister='/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister'
        for bundle in [app,app/'Contents/Helpers/CoD2 Game.app']:
            subprocess.run([unregister,'-u',str(bundle)],check=False)
