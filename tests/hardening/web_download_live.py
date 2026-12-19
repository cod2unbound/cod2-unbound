#!/usr/bin/env python3
"""Custom map and mod downloads in the real game, with a web server that misbehaves.

Starts web_fault_server.py and a dedicated server of ours on 127.0.0.1 with a small
mod (and, for some cases, a custom map in main/), then a client of ours in a game
window that lacks them. For each case the client joins, gets the files from the
server's web address or over the game connection, and plays, or ends with the
reason it shows. The client stays up for the whole session; before each case the
server changes its settings and loads the map again, and the client's copies of
the files are removed.

  run --session NAME --client ENGINE --server DEDICATED --output NEW_FOLDER
      [--data GAME] [--shadergen PATH] [--shader-home DIR] [--screen-flag FILE]
      [--case NAME]... [--limit SECONDS] [--server-set DVAR=VALUE]...
  check RESULT_JSON
      judge a run's result.json again, as `run` does at its end

Each case has an expected outcome: the match, or a named error with no file request.
The run exits 1 when a case does not end as expected, when a requested case is not in
the session, or when the run stops before every selected case has run (the server or
the client did not start or went away); 2 for a case name the session does not have,
before anything starts. The result.json keeps every case with its expectation and
problems.

Sessions:
  web      every web fault (cut, stall, 404, web page, 503, changed file, ...), the
           empty, the trailing-slash and the scheme-less download address, the game
           connection only, and a web failure while the server has disconnected the
           player (error box)
  allow    the player's Allow Downloading choice: off and on, join and rejoin, a
           server script that tries to turn it on, a missing custom map, and a
           server that refuses downloads
  restart  fast_restart and map_restart during a transfer over the game connection
           and during one from the web address, and right after the last block of
           one over the game connection, before the client says it is done
  more     a scheme-less address, an older copy of the mod on the web host, a web
           failure while disconnected (with a reconnect by hand after an error box),
           the second of two files missing on the host, with and without the server
           disconnecting the player, and two files downloaded while disconnected
  large64, large128
           a mod over 64 MB and over 128 MB sent over the game connection only (no web
           address); --server-set sv_fps=200 makes the server send about four times
           faster, so a case takes about 12 or 24 minutes instead of 50 or 100

Every engine gets a private home, the CoD2x stand-in services and a sandbox that
lets it reach only this computer. The client's shaders come from
tools/macos/game_window.py (the original shaders, never approximate ones); its log
is checked for them and the shader record is kept in the output folder. The client
opens a window: run only when the screen is free (--screen-flag takes the shared
flag file while the window is up).
"""
import argparse
from contextlib import ExitStack
import hashlib
import json
import os
from pathlib import Path
import random
import re
import shutil
import signal
import socket
import subprocess
import sys
import time
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT), str(Path(__file__).resolve().parent)]
from tools.macos import game_window  # noqa: E402
from web_fault_server import FaultServer  # noqa: E402

MOD = 'dl1022'
MOD_IWD = f'{MOD}/{MOD}.iwd'
MAP = 'mp_dl1022'
MAP_IWD = 'main/zz_dl1022map.iwd'
KEY = '000000000000000086D3'
STANDINS = {
    'COD2X_TEST_SERVICE_URL': 'http://127.0.0.1:9',
    'COD2X_TEST_UPDATER_ADDRESS': '127.0.0.1:9',
    'COD2X_TEST_UPDATER_URL': 'http://127.0.0.1:9/api/updater/check',
}
NETWORK = ('(version 1)(allow default)(deny network-outbound)'
           '(allow network-outbound (remote ip "localhost:*"))'
           '(deny mach-lookup (global-name "com.apple.mDNSResponder")'
           ' (global-name "com.apple.networkd") (global-name "com.apple.dnssd.service"))')

# A case: the server's settings, the client's, the map, and what happens during it.
#   www: sv_wwwDownload; url: a fault server mode, '' (empty address) or None (www off);
#   slash: the address ends in "/"; noscheme: the address lacks "http://";
#   disc: sv_wwwDlDisconnected; allow: sv_allowDownload;
#   client: cl_allowDownload; keep: the client keeps its files from the case before;
#   again: after an error box, reconnect once by hand, as a player would;
#   restart: a server command sent once the transfer is under way; end: sent instead
#   after the client has answered the last block and before it says it is done (the
#   client is held for that moment); script: 1 makes the
#   mod's script set the player's cl_allowDownload to 1 when they join.
# The cases that end in an error, and the error's text; every other case ends in the match.
EXPECTED_ERRORS = {
    'off-missing-map': "Couldn't load maps/mp/mp_dl1022.d3dbsp",
    'refused': 'because autodownloading is disabled on the server',
}

SESSIONS = {
    'web': [
        dict(name='slow', url='slow', shots=['download', 'match']),
        dict(name='cut', url='cut'),
        dict(name='cutnorange', url='cutnorange'),
        dict(name='change', url='change'),
        dict(name='busy', url='busy'),
        dict(name='stall', url='stall', limit=150),
        dict(name='missing', url='missing'),
        dict(name='page', url='page'),
        dict(name='cutalways', url='cutalways'),
        dict(name='empty-address', url=''),
        dict(name='slash-address', url='whole', slash=True),
        dict(name='noscheme-address', url='whole', noscheme=True),
        dict(name='game-connection', url=None),
        dict(name='missing-disconnected', url='missing', disc=1, shots=['error']),
    ],
    'allow': [
        dict(name='on-join', url='whole', client=1),
        dict(name='on-rejoin', url='whole', client=1, keep=True),
        dict(name='off-has-files', url='whole', client=0, keep=True, script=1),
        dict(name='off-after-script', url='whole', client=None, script=1),
        dict(name='off-missing-map', url='whole', client=0, map=MAP),
        dict(name='on-missing-map', url='whole', client=1, map=MAP),
        dict(name='refused', url=None, allow=0, client=1, shots=['error']),
    ],
    'restart': [
        dict(name='game-fast_restart', url=None, restart='fast_restart', limit=150),
        dict(name='game-map_restart', url=None, restart='map_restart', limit=150),
        dict(name='web-fast_restart', url='slow', restart='fast_restart', limit=150),
        dict(name='web-map_restart', url='slow', restart='map_restart', limit=150),
        dict(name='game-fast_restart-end', url=None, restart='fast_restart', end=True, limit=150),
        dict(name='game-map_restart-end', url=None, restart='map_restart', end=True, limit=150),
    ],
    # More web faults: a refused address, an older copy on the host, the second of two
    # files missing while the server has the player disconnected, and two files in that mode.
    # The custom map (about 9 MB) then comes over the game connection: run with
    # --server-set sv_fps=200, or allow about eight minutes for it.
    'more': [
        dict(name='noscheme-address', url='whole', noscheme=True),
        dict(name='older', url='older'),
        dict(name='missing-disconnected', url='missing', disc=1, again=True, shots=['error']),
        dict(name='second-missing', url='secondmissing', map=MAP, limit=400),
        dict(name='second-missing-disconnected', url='secondmissing', map=MAP, disc=1, again=True,
             shots=['error'], limit=400),
        dict(name='two-disconnected', url='whole', map=MAP, disc=1),
    ],
    # Over the game connection only (no web address); the limits allow about 25 KB/s.
    'large64': [dict(name='game-66mb', url=None, limit=3600)],
    'large128': [dict(name='game-130mb', url=None, limit=7200)],
}


def stored_zip(path, entries):
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_STORED) as z:
        for name, data in entries:
            z.writestr(zipfile.ZipInfo(name, date_time=(2026, 12, 18, 0, 0, 0)), data)


def read_stock(data, name):
    for archive in sorted((data / 'main').glob('*.iwd'), reverse=True):
        with zipfile.ZipFile(archive) as z:
            if name in z.namelist():
                return z.read(name)
    raise SystemExit(f'the game data has no {name}')


# The mod's filler: about 0.75 MB, or over 64 MB and over 128 MB for the sessions that
# check the transfer from the game server past its 16-bit block number (2,048-byte blocks).
FILLER = {'large64': 66 * 1024 * 1024, 'large128': 130 * 1024 * 1024}


def build_content(data, home, filler=768 * 1024):
    """The mod (a script that reports readiness and joins, plus filler) and the custom map."""
    callbacks = read_stock(data, 'maps/mp/gametypes/_callbacksetup.gsc').decode('latin-1')
    # DL1022_JOIN is written when the player is in the match (the engine's "begin"),
    # after any download; the script can then try to change the player's choice.
    for function, line in (('CodeCallback_StartGameType', 'logPrint("DL1022_READY\\n");'),
                           ('CodeCallback_PlayerConnect', 'self thread dl1022_begin();')):
        anchor = re.search(function + r'\(\)\s*\{', callbacks)
        if not anchor:
            raise SystemExit(f'cannot find {function} in the stock callbacks')
        callbacks = callbacks[:anchor.end()] + '\n\t' + line + '\n' + callbacks[anchor.end():]
    callbacks += ('\ndl1022_begin()\n{\n\tself waittill("begin");\n'
                  '\tlogPrint("DL1022_JOIN " + self.name + "\\n");\n'
                  '\tif (getcvar("dl1022_script") == "1")\n\t\tself setClientCvar("cl_allowDownload", "1");\n}\n')
    rng = random.Random(1022)
    mod = home / MOD_IWD
    mod.parent.mkdir(parents=True, exist_ok=True)
    stored_zip(mod, [('maps/mp/gametypes/_callbacksetup.gsc', callbacks.encode('latin-1')),
                     ('dl1022/filler.bin', rng.randbytes(filler))])
    # Another version of the mod with the same size, for the `change` case.
    other = home.parent / 'other-version' / MOD_IWD
    other.parent.mkdir(parents=True, exist_ok=True)
    stored_zip(other, [('maps/mp/gametypes/_callbacksetup.gsc', callbacks.encode('latin-1')),
                       ('dl1022/filler.bin', rng.randbytes(min(filler, 768 * 1024)))])
    custom = home / MAP_IWD
    custom.parent.mkdir(parents=True, exist_ok=True)
    stored_zip(custom, [('maps/mp/mp_dl1022.d3dbsp', read_stock(data, 'maps/mp/mp_decoy.d3dbsp')),
                        ('maps/mp/mp_dl1022.gsc', read_stock(data, 'maps/mp/mp_decoy.gsc')),
                        ('maps/mp/mp_dl1022.csv', read_stock(data, 'maps/mp/mp_decoy.csv'))])
    return {MOD_IWD: mod.read_bytes(), MAP_IWD: custom.read_bytes()}, {MOD_IWD: other.read_bytes()}


class Engine:
    def __init__(self, name, command, env, cwd, log):
        self.name, self.log = name, log
        self.stream = log.open('w')
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=self.stream, stderr=subprocess.STDOUT,
                                        text=True, cwd=cwd, env=env, start_new_session=True, bufsize=1)

    def text(self):
        return self.log.read_text(errors='replace')

    def alive(self):
        return self.process.poll() is None

    def send(self, line):
        if self.alive():
            try:
                self.process.stdin.write(line + '\n')
                self.process.stdin.flush()
            except OSError:
                pass

    def wait_for(self, pattern, limit, start=0, source=None):
        deadline = time.monotonic() + limit
        while time.monotonic() < deadline:
            text = (source or self.text)()
            match = re.search(pattern, text[start:])
            if match:
                return match
            if not self.alive():
                return None
            time.sleep(0.2)
        return None

    def stop(self):
        if self.alive():
            self.send('quit')
            try:
                self.process.wait(timeout=20)
            except subprocess.TimeoutExpired:
                pass
        if self.alive():
            os.killpg(self.process.pid, signal.SIGTERM)
            try:
                self.process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                os.killpg(self.process.pid, signal.SIGKILL)
                self.process.wait()
        self.stream.close()
        return self.process.returncode


def private_env(home, data):
    home.mkdir(parents=True, exist_ok=True)
    (home / '.cod2').mkdir(mode=0o700, exist_ok=True)
    preferences = home / '.cod2/preferences'
    preferences.write_text(f'codkey={KEY}\n')
    preferences.chmod(0o600)
    (home / 'tmp').mkdir(exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COD2_', 'DYLD_'))}
    env.update(STANDINS)
    env.update(HOME=str(home), CFFIXED_USER_HOME=str(home), TMPDIR=str(home / 'tmp'),
               COD2_SETUP_NONINTERACTIVE='1', COD2_SETUP_GAME_DIR=str(data), COD2_SETUP_CD_KEY=KEY)
    return env


def free_udp(start):
    for port in range(start, start + 200):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            try:
                s.bind(('127.0.0.1', port))
                return port
            except OSError:
                continue
    raise SystemExit('no free UDP port')


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.exists() else None


def tga_to_png(tga, png):
    subprocess.run(['sips', '-s', 'format', 'png', str(tga), '--out', str(png)], capture_output=True)
    return png.exists()


def expectation(case):
    error = EXPECTED_ERRORS.get(case['name'])
    return f'error: {error}' if error else 'in the match'


def problems(case, result, session):
    """What is wrong with one case's result, or an empty list."""
    found = []
    label = result['case']
    expected_error = EXPECTED_ERRORS.get(label)
    match = result.get('outcome') == 'in the match'
    if expected_error:
        if expected_error not in (result.get('outcome') or '') or result.get('web_requests'):
            found.append(f"ended '{result.get('outcome')}', expected the error '{expected_error}' with no file request")
    elif not match:
        found.append(f"ended '{result.get('outcome')}', expected the match")
    else:
        client, server = result.get('client_files', {}), result.get('server_files', {})
        if any(digest and digest != server.get(name) for name, digest in client.items()):
            found.append("a downloaded archive differs from the server's")
        if not case.get('keep') and not case.get('script') and (
                not client.get(MOD_IWD) or (case.get('map') and not client.get(MAP_IWD))):
            found.append('a required archive is missing after the join')
    if result.get('leftovers'):
        found.append(f"partial files left: {result['leftovers']}")
    if result.get('first_error'):
        found.append(f"needed a reconnect by hand after: {result['first_error']}")
    if case.get('end') and not result.get('completed_while_held'):
        found.append('the server did not finish the transfer while the client was held')
    if case.get('restart') and not result.get('restart_sent_after'):
        found.append('the restart was not sent')
    if label.startswith('off-') and match and result.get('cl_allowDownload_after') != '0':
        found.append("the server changed the player's Allow Downloading")
    return found


def judge(record):
    """Each selected case judged; the record's verdict and the exit status."""
    session = SESSIONS[record['session']]
    wanted = record.get('selected') or [case['name'] for case in session]
    by_name = {case['name']: case for case in session}
    failures = []
    if record.get('error'):
        failures.append(record['error'])
    for missing in record.get('unknown_cases', []):
        failures.append(f'case {missing} is not in session {record["session"]}')
    ran = [result['case'] for result in record['cases']]
    for name in wanted:
        if name not in ran:
            failures.append(f'case {name} did not run')
    for result in record['cases']:
        case = by_name.get(result['case'], {'name': result['case']})
        result['expected'] = expectation(case)
        result['problems'] = problems(case, result, record['session'])
        failures.extend(f"{result['case']}: {p}" for p in result['problems'])
    record['failures'] = failures
    record['passed'] = not failures
    return 0 if not failures else 1


def run(args):
    out = args.output.resolve()
    if out.exists():
        raise SystemExit(f'{out} exists; use a new folder for each run')
    names = [case['name'] for case in SESSIONS[args.session]]
    unknown = [name for name in args.case or [] if name not in names]
    if unknown:
        print(f'no such case in session {args.session}: {", ".join(unknown)}', file=sys.stderr)
        return 2
    data = args.data.expanduser().resolve()
    out.mkdir(parents=True)
    server_home, client_home = out / 'server-home', out / 'client-home'
    content, other_versions = build_content(data, server_home, FILLER.get(args.session, 768 * 1024))
    record = {'session': args.session, 'label': args.label, 'client': str(args.client), 'server': str(args.server),
              'client_sha256': sha(args.client), 'server_sha256': sha(args.server), 'cases': [],
              'selected': [name for name in names if not args.case or name in args.case]}
    port = free_udp(args.port)
    client_port = free_udp(port + 7)
    with ExitStack() as stack:
        web = stack.enter_context(FaultServer(content, other_versions=other_versions))
        record['web_port'] = web.port
        server_cmd = ['/usr/bin/sandbox-exec', '-p', NETWORK, str(args.server.resolve()),
                      '+set', 'fs_basepath', str(data), '+set', 'fs_homepath', str(server_home),
                      '+set', 'fs_game', MOD, '+set', 'dedicated', '1', '+set', 'net_ip', '127.0.0.1',
                      '+set', 'net_port', str(port), '+set', 'net_lanauthorize', '0', '+set', 'sv_punkbuster', '0',
                      '+set', 'sv_pure', '1', '+set', 'sv_allowDownload', '1', '+set', 'sv_maxclients', '4',
                      '+set', 'developer', '0', '+set', 'logfile', '2', '+set', 'g_logSync', '1',
                      '+set', 'g_gametype', 'dm', '+set', 'sv_wwwDownload', '0',
                      *[part for pair in args.server_set for part in ('+set', *pair.split('=', 1))],
                      '+map', 'mp_toujane']
        server = Engine('server', server_cmd, private_env(out / 'server-user', data), out, out / 'server-console.log')
        stack.callback(server.stop)
        games = server_home / MOD / 'games_mp.log'

        def game_log():
            try:
                return games.read_text(errors='replace')
            except OSError:
                return ''
        if not server.wait_for(r'DL1022_READY', 90, source=game_log):
            record['error'] = 'server did not start'
            return finish(out, record)

        client_dir = out / 'client'
        env = private_env(out / 'client-user', data)
        if args.shader_home:
            env['COD2_SHADER_HOME'] = str(args.shader_home)
        shaders = game_window.prepare(client_dir, data=data, binary=args.client, shadergen=args.shadergen, environ=env)
        shaders.apply(env)
        profile = client_home / 'main/players/dl1022'
        profile.mkdir(parents=True)
        (client_home / 'main/players/active.txt').write_text('dl1022')
        (profile / 'config_mp.cfg').write_text(
            'seta r_mode "1024x768"\nseta r_fullscreen "0"\nseta snd_volume "0"\nseta cl_allowDownload "1"\n'
            'seta cl_wwwDownload "1"\nseta name "Harbor Lantern"\nseta com_introPlayed "1"\n')
        client_cmd = ['/usr/bin/sandbox-exec', '-p', NETWORK, str(args.client.resolve()),
                      '+set', 'fs_basepath', str(data), '+set', 'fs_homepath', str(client_home),
                      '+set', 'r_mode', '1024x768', '+set', 'r_fullscreen', '0', '+set', 'com_introPlayed', '1',
                      '+set', 'snd_volume', '0', '+set', 'cl_allowDownload', '1', '+set', 'cl_wwwDownload', '1',
                      '+set', 'developer', '0', '+set', 'logfile', '2', '+set', 'name', 'Harbor Lantern',
                      '+set', 'net_port', str(client_port), '+set', 'cl_punkbuster', '0']
        (out / 'command.json').write_text(json.dumps({'server': server_cmd, 'client': client_cmd}, indent=2) + '\n')
        flag = None
        if args.screen_flag:
            while True:
                try:
                    with args.screen_flag.open('x') as f:
                        flag = f'e052-dl {args.session} {args.label} {os.getpid()}\n'
                        f.write(flag)
                    break
                except FileExistsError:
                    print(f'screen busy ({args.screen_flag.read_text().strip()}); waiting', flush=True)
                    time.sleep(20)

            def release():
                if args.screen_flag.exists() and args.screen_flag.read_text() == flag:
                    args.screen_flag.unlink()
            stack.callback(release)
        client = Engine('client', client_cmd, env, client_dir, client_dir / 'console.log')
        stack.callback(lambda: shaders.check(client_dir / 'console.log'))
        stack.callback(lambda: record.__setitem__('client_end', client.stop()))
        if not client.wait_for(r'--- Common Initialization Complete ---', 180):
            record['error'] = 'client did not start'
            return finish(out, record)
        time.sleep(2)
        for case in SESSIONS[args.session]:
            if args.case and case['name'] not in args.case:
                continue
            record['cases'].append(play(case, args, out, server, client, game_log, web, port, server_home,
                                        client_home, client_dir))
            (out / 'result.json').write_text(json.dumps(record, indent=2) + '\n')
            if not client.alive() or not server.alive():
                break
        client.send('disconnect')
        time.sleep(1)
    return finish(out, record)


def play(case, args, out, server, client, game_log, web, port, server_home, client_home, client_dir):
    name = case['name']
    limit = args.limit or case.get('limit', 120)
    result = {'case': name, 'settings': {k: v for k, v in case.items() if k not in ('name', 'shots')}}
    print(f'case {name}', flush=True)
    client.send('disconnect')
    time.sleep(1.5)
    # The client's copies go unless the case keeps them.
    if not case.get('keep'):
        for path in [client_home / MOD_IWD, client_home / MAP_IWD] + \
                list(client_home.glob('*/*.tmp')) + list(client_home.glob('*/*.iwd.*')):
            if path.exists() and path.is_file():
                path.unlink()
    if case.get('client') is not None:
        client.send(f'set cl_allowDownload {case["client"]}')
    web.reset()
    url = case.get('url')
    base = '' if url is None or url == '' else web.url(url) + ('/' if case.get('slash') else '')
    if case.get('noscheme'):
        base = base.split('://', 1)[1]
    settings = {'sv_wwwDownload': 0 if url is None else 1, 'sv_wwwBaseURL': base,
                'sv_wwwDlDisconnected': case.get('disc', 0), 'sv_allowDownload': case.get('allow', 1),
                'dl1022_script': case.get('script', 0)}
    for key, value in settings.items():
        server.send(f'set {key} "{value}"')
    result['server_settings'] = settings
    mark_game = len(game_log())
    mark_server = len(server.text())
    server.send(f'map {case.get("map", "mp_toujane")}')
    if not server.wait_for(r'DL1022_READY', 90, mark_game, source=game_log):
        result['outcome'] = 'server did not load the map'
        return result
    mark_game = len(game_log())
    mark_client = len(client.text())
    started = time.monotonic()
    client.send(f'connect 127.0.0.1:{port}')
    shots = list(case.get('shots', []))
    restarted = False
    sync_mark = (server_home / MOD_IWD.split('/')[0] / 'console_mp_server.log').stat().st_size
    outcome = None
    while time.monotonic() - started < limit:
        text = client.text()[mark_client:]
        joined = re.search(r'DL1022_JOIN', game_log()[mark_game:])
        # A dropped connection prints its error between rows of stars.
        error = re.search(r'^\*{20}\n(ERROR: [^\n]*)', text, re.M)
        if 'download' in shots and re.search(r'Need iwds|Downloading', text):
            time.sleep(1.0)
            shoot(client, client_home, client_dir, f'{name}-download')
            shots.remove('download')
        if case.get('end') and not restarted:
            # The client renames the finished file, sends its reply to the last block,
            # then reopens its files before it says "donedl". Hold it there (it is
            # our own process), restart the map once the server has read that reply,
            # and let it go on: its "donedl" now reaches a restarted server.
            sync_log = server_home / MOD_IWD.split('/')[0] / 'console_mp_server.log'
            if (client_home / MOD_IWD).exists():
                os.kill(client.process.pid, signal.SIGSTOP)
                held = time.monotonic()
                result['held_after'] = round(held - started, 2)
                while time.monotonic() - held < 3:
                    if re.search(r'clientDownload: \d+ : file "[^"]+" completed',
                                 sync_log.read_text(errors='replace')[sync_mark:]):
                        break
                    time.sleep(0.01)
                result['completed_while_held'] = bool(re.search(
                    r'clientDownload: \d+ : file "[^"]+" completed', sync_log.read_text(errors='replace')[sync_mark:]))
                server.send(case['restart'])
                time.sleep(1.0)
                os.kill(client.process.pid, signal.SIGCONT)
                restarted = True
                result['restart_sent_after'] = round(time.monotonic() - started, 2)
        elif case.get('restart') and not restarted:
            under_way = re.search(r'clientDownload: \d+ : beginning|Redirecting client', server.text()[mark_server:])
            if under_way:
                time.sleep(2.5)
                server.send(case['restart'])
                restarted = True
                result['restart_sent_after'] = round(time.monotonic() - started, 1)
        if joined:
            outcome = 'in the match'
            break
        if error and case.get('again') and not result.get('first_error'):
            # The player closes the error and reconnects by hand.
            result['first_error'] = error[1].strip()
            if 'error' in shots:
                time.sleep(2.5)
                shoot(client, client_home, client_dir, f'{name}-error')
                shots.remove('error')
            mark_client = len(client.text())
            client.send('reconnect')
            continue
        if error:
            outcome = 'error: ' + error[1].strip()
            break
        if not client.alive():
            outcome = 'client exited'
            break
        time.sleep(0.01 if case.get('end') else 0.25)
    result['seconds'] = round(time.monotonic() - started, 1)
    result['outcome'] = outcome or f'still waiting after {limit} seconds'
    if outcome == 'in the match':
        time.sleep(3)
        client.send('cl_allowDownload')
        if 'match' in shots:
            shoot(client, client_home, client_dir, f'{name}-match')
    elif 'error' in shots:
        time.sleep(2.5)
        shoot(client, client_home, client_dir, f'{name}-error')
    time.sleep(1)
    text = client.text()[mark_client:]
    result['client_lines'] = [line for line in text.splitlines()
                              if re.search(r'download|Download|DL_|wwwdl|redirect|iwd|ERROR|WARNING|missing|'
                                           r'cl_allowDownload|Need|refus|Failed', line)][:80]
    result['server_lines'] = [line for line in server.text()[mark_server:].splitlines()
                              if re.search(r'clientDownload|Redirect|http download|wwwdl|WWW|download|'
                                           r'sv_wwwBaseURL', line, re.I)][:40]
    result['web_requests'] = [{k: r.get(k) for k in ('path', 'range', 'if_range', 'status', 'sent', 'cut', 'stalled')}
                              for r in web.log()]
    result['client_files'] = {rel: sha(client_home / rel) for rel in (MOD_IWD, MAP_IWD)}
    result['server_files'] = {rel: sha(server_home / rel) for rel in (MOD_IWD, MAP_IWD)}
    result['leftovers'] = sorted(str(p.relative_to(client_home)) for p in client_home.glob('*/*.tmp'))
    result['partial_bytes'] = {str(p.relative_to(client_home)): p.stat().st_size for p in client_home.glob('*/*.tmp')}
    allow = re.findall(r'"cl_allowDownload" is: ?"(\d)', text)
    result['cl_allowDownload_after'] = allow[-1] if allow else None
    print(f'  {result["outcome"]} after {result["seconds"]} s; web {[(r["path"].split("/")[1], r["status"], r["range"]) for r in result["web_requests"]]}',
          flush=True)
    return result


def shoot(client, client_home, client_dir, name):
    client.send(f'screenshot {name}')
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        found = sorted(client_home.glob(f'*/screenshots/{name}.tga'))
        if found and found[0].stat().st_size > 18:
            time.sleep(0.7)
            pictures = client_dir / 'pictures'
            pictures.mkdir(exist_ok=True)
            tga_to_png(found[0], pictures / f'{name}.png')
            found[0].unlink()
            return
        time.sleep(0.3)


def finish(out, record):
    status = judge(record)
    record['exit'] = status
    (out / 'result.json').write_text(json.dumps(record, indent=2) + '\n')
    for case in record['cases']:
        print(f'{"PASS" if not case["problems"] else "FAIL"} {case["case"]:22} {case["outcome"]}'
              + (f'  -- {"; ".join(case["problems"])}' if case['problems'] else ''))
    for failure in record['failures']:
        if ':' not in failure or not any(failure.startswith(c['case'] + ':') for c in record['cases']):
            print(f'FAIL {failure}')
    print(f'{record["session"]}: {"passed" if record["passed"] else "failed"} ({out / "result.json"})')
    return status


def main():
    if len(sys.argv) == 3 and sys.argv[1] == 'check':
        path = Path(sys.argv[2])
        record = json.loads(path.read_text())
        status = judge(record)
        for failure in record['failures']:
            print(f'FAIL {failure}')
        print(f'{record["session"]}: {"passed" if record["passed"] else "failed"} ({path})')
        return status
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=['run'])
    parser.add_argument('--session', choices=list(SESSIONS), required=True)
    parser.add_argument('--case', action='append', help='only these cases of the session')
    parser.add_argument('--client', type=Path, required=True)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--data', type=Path, default=Path('~/Games/CoD2'))
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--shadergen', type=Path)
    parser.add_argument('--screen-flag', type=Path)
    parser.add_argument('--shader-home', type=Path, help='private shader home outside the repository')
    parser.add_argument('--label', default='')
    parser.add_argument('--limit', type=int, help='seconds each case may take (default: per case)')
    parser.add_argument('--server-set', action='append', default=[], metavar='DVAR=VALUE',
                        help='also set this on the server at start (for example sv_fps=200 to send faster)')
    parser.add_argument('--port', type=int, default=28960 + 62)
    args = parser.parse_args()
    return run(args)


if __name__ == '__main__':
    sys.exit(main())
