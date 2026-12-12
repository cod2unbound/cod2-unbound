#!/usr/bin/env python3
"""Record a bounded deterministic local-server run with an isolated homepath."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import signal
import subprocess
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.game_data import require_archives
# export-begin: app
from tools.macos import game_window
# export-end

from compare import read_players, read_trace, validate_players

STOCK_GAMETYPES = ('dm', 'tdm', 'sd', 'ctf', 'hq')
TEST_SCRIPT_ARCHIVE = 'zzz_oracle.iwd'

# A CoD2x engine asks CoD2x's own services at every start; a test points it at a local stand-in.
os.environ.setdefault('COD2X_TEST_SERVICE_URL', 'http://127.0.0.1:9')
os.environ.setdefault('COD2X_TEST_UPDATER_ADDRESS', '127.0.0.1:9')
os.environ.setdefault('COD2X_TEST_UPDATER_URL', 'http://127.0.0.1:9/api/updater/check')


def sha256(path):
    with path.open('rb') as stream:
        digest = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def testclients_bootstrap(iwds, gametype='dm', fixture_script=None):
    """Enable the stock gametype's dormant helper using the installed archives."""
    if gametype not in STOCK_GAMETYPES:
        raise ValueError(f'Unsupported stock gametype: {gametype}')
    def installed(member):
        for path in reversed(iwds):
            with zipfile.ZipFile(path) as archive:
                if member in archive.namelist():
                    return archive.read(member)
        raise ValueError(f'Missing {member} for test-client helper bootstrap')

    member = f'maps/mp/gametypes/{gametype}.gsc'
    script = installed(member)
    helper = re.compile(rb'(?m)^([ \t]*)//[ \t]*(thread[ \t]+maps\\mp\\gametypes\\_teams::'
                        rb'addTestClients\(\);[ \t]*\r?)$')
    activation = rb'\1\2'
    if fixture_script is not None:
        activation += rb'\n\1thread oracleFixture();'
    script, count = helper.subn(activation, script)
    if count != 1:
        raise ValueError(f'Expected exactly one commented test-client helper call; found {count}')
    if fixture_script is not None:
        script += b'\n' + fixture_script + b'\n'
    teams_member = 'maps/mp/gametypes/_teams.gsc'
    teams = installed(teams_member)
    # Use the gametype's normal selection callbacks directly. The dormant
    # helper relies on menu listeners that are not reliable for test clients.
    teams, count = re.subn(rb'\bthread TestClient\(team\);',
                           b'thread oracleTestClient(team);', teams)
    if count != 1:
        raise ValueError(f'Expected one test-client entry point; found {count}')
    teams += b'''
oracleTestClient(team)
{
    self endon("disconnect");
    wait 0.25;
    if(team == "allies")
        self [[level.allies]]();
    else
        self [[level.axis]]();
    wait 0.5;
    if(team == "allies")
        self [[level.weapon]]("thompson_mp");
    else
        self [[level.weapon]]("mp40_mp");
}
'''
    return [(member, script), (teams_member, teams)]


def pack_test_scripts(path, scripts):
    """Use fixed ZIP entry metadata so both engines can load the same archive."""
    with zipfile.ZipFile(path, 'x') as archive:
        for member, script in scripts:
            archive.writestr(zipfile.ZipInfo(member), script, compress_type=zipfile.ZIP_DEFLATED)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, required=True)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='new directory; never reused')
    parser.add_argument('--home', type=Path, help='override the new writable game folder')
    parser.add_argument('--frames', type=int, default=1000)
    parser.add_argument('--seed', type=int, default=12345)
    parser.add_argument('--map', default='mp_toujane')
    parser.add_argument('--gametype', choices=STOCK_GAMETYPES, default='dm')
    parser.add_argument('--timeout', type=float, default=180)
    parser.add_argument('--port', type=int, default=28960)
    parser.add_argument('--dedicated', action='store_true', help='use with a headless dedicated server binary')
    parser.add_argument('--windowed', action='store_true', help='bounded 640x480 desktop QA using timeout -k')
    parser.add_argument('--players', action='store_true', help='record raw player fields in players.txt')
    parser.add_argument('--clients', type=int, metavar='N', help='request N test clients; requires --players')
    parser.add_argument('--fixture-script', type=Path, help='local GSC defining oracleFixture for the test clients')
    parser.add_argument('--pack-test-scripts', action='store_true',
                        help='load test-client overrides from an IWD; requires --clients')
    commands = parser.add_mutually_exclusive_group()
    commands.add_argument('--commands-record', action='store_true', help='record commands in usercmds.txt')
    commands.add_argument('--replay', type=Path, help='replay commands from this file')
    args = parser.parse_args()
    if args.frames < 1 or not 0 <= args.seed <= 2147483647 or args.timeout <= 0:
        parser.error('positive frames/timeout and a nonnegative int32 seed are required')
    if not 1024 <= args.port <= 65535:
        parser.error('port must be unprivileged and fit a UDP port')
    if not re.fullmatch(r'mp_[A-Za-z0-9_]+', args.map):
        parser.error('expected an mp_ map name')
    if args.clients is not None and (not args.players or not 1 <= args.clients <= 64):
        parser.error('--clients requires --players and a count from 1 to 64')
    if args.fixture_script is not None and args.clients is None:
        parser.error('--fixture-script requires --clients')
    if args.pack_test_scripts and args.clients is None:
        parser.error('--pack-test-scripts requires --clients')
    replay = args.replay.resolve() if args.replay else None
    if replay is not None and (not replay.is_file() or not replay.stat().st_size):
        parser.error('--replay needs a nonempty command stream')
    binary, data, out = args.binary.resolve(), args.data.resolve(), args.output.resolve()
    if not binary.is_file() or not os.access(binary, os.X_OK):
        parser.error('need an executable binary')
    iwds = require_archives(data / 'main')
    home = args.home.resolve() if args.home else out / 'home'
    if any(c in str(data) + str(out) + str(home) for c in '";+\n\r'):
        parser.error('paths cannot contain quotes, semicolons, + or newlines')
    fixture_script = args.fixture_script.read_bytes() if args.fixture_script is not None else None
    bootstrap = testclients_bootstrap(iwds, args.gametype, fixture_script) if args.clients is not None else None
    out.mkdir(parents=True, exist_ok=False)
    home.mkdir(parents=True)
    # A client's map commands require a selected profile; a dedicated server ignores it.
    profile = home / 'main' / 'players' / 'default'
    profile.mkdir(parents=True)
    (profile.parent / 'active.txt').write_text('default\n')
    if bootstrap is not None:
        main = home / 'main'
        if args.pack_test_scripts:
            pack_test_scripts(main / TEST_SCRIPT_ARCHIVE, bootstrap)
            bootstrap_files = [TEST_SCRIPT_ARCHIVE]
        else:
            bootstrap_files = [member for member, _ in bootstrap]
            for member, script in bootstrap:
                target = main / member
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(script)
    command = [str(binary), '+set', 'fs_basepath', f'"{data}"', '+set', 'fs_homepath', f'"{home}"',
               '+set', 'fs_game', '""', '+set', 'dedicated', '1' if args.dedicated else '0',
               '+set', 'logfile', '2', '+set', 'sv_punkbuster', '0',
               '+set', 'net_ip', '127.0.0.1',
               '+set', 'net_port', str(args.port),
               '+set', 'sv_fps', '20', '+set', 'fixedtime', '50',
               '+set', 'g_gametype', args.gametype]
    if args.clients is not None:
        command += ['+set', 'scr_testclients', str(args.clients), '+set', 'sv_pure', '0']
    if fixture_script is not None:
        command += ['+set', 'g_logSync', '1']
    command += ['+map', args.map]
    if args.windowed:
        command[1:1] = ['+set', 'r_fullscreen', '0', '+set', 'r_mode', '640x480',
                        '+set', 'com_maxfps', '60']
        command = ['timeout', '-k', '5', str(args.timeout), *command]
    env = dict(os.environ, SYSDIFF_SEED=str(args.seed), SYSDIFF_MAXFRAMES=str(args.frames),
               SYSDIFF_STATEHASH=str(out / 'statehash.txt'), SYSDIFF_DUMP=str(out / 'entities.txt'))
    for name in ('SYSDIFF_PLAYERS', 'SYSDIFF_CLIENTS', 'SYSDIFF_USERCMDS', 'SYSDIFF_REPLAY'):
        env.pop(name, None)
    if args.players:
        env['SYSDIFF_PLAYERS'] = str(out / 'players.txt')
    if args.clients is not None:
        env['SYSDIFF_CLIENTS'] = str(args.clients)
    if args.commands_record:
        env['SYSDIFF_USERCMDS'] = str(out / 'usercmds.txt')
    if replay is not None:
        env['SYSDIFF_REPLAY'] = str(replay)
    metadata = dict(command=command, platform=platform.platform(), binary_sha256=sha256(binary),
                    seed=args.seed, frames=args.frames,
                    iwd_sha256={str(p.relative_to(data)): sha256(p) for p in iwds})
    if args.players:
        metadata['players'] = 'players.txt'
    if args.clients is not None:
        metadata['clients'] = args.clients
        bootstrap_root = home if args.home else Path('home')
        metadata['testclients_bootstrap'] = [str(bootstrap_root / 'main' / member) for member in bootstrap_files]
    if args.fixture_script is not None:
        metadata['fixture_script_sha256'] = sha256(args.fixture_script)
    if args.commands_record:
        metadata['commands_record'] = 'usercmds.txt'
    if replay is not None:
        metadata['replay'] = str(replay)
    (out / 'run.json').write_text(json.dumps(metadata, indent=2) + '\n')
    # export-begin: app
    # A client that draws uses the original shaders, from a private home; shaders.txt says which.
    shaders = None if args.dedicated else game_window.prepare(out, data=data, binary=binary)
    if shaders:
        shaders.apply(env)
    # export-end
    with (out / 'console.log').open('w') as log:
        process = subprocess.Popen(command, env=env, cwd=out, stdout=log, stderr=subprocess.STDOUT,
                                   start_new_session=True)
        try:
            code = process.wait(timeout=args.timeout + (6 if args.windowed else 0))
        except (subprocess.TimeoutExpired, KeyboardInterrupt):
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
            raise ValueError(f'Run interrupted or exceeded {args.timeout}s; inspect {out}')
    if code:
        raise ValueError(f'Engine exited {code}; inspect {out / "console.log"}')
    # export-begin: app
    if shaders:
        shaders.check(out / 'console.log')
    # export-end
    rows = read_trace(out / 'statehash.txt')
    if len(rows) != args.frames or not any(row[2] > 0 for row in rows):
        raise ValueError('Incomplete or empty-world trace; refusing a false pass')
    if not (out / 'entities.txt').is_file() or not (out / 'entities.txt').stat().st_size:
        raise ValueError('Missing final entity dump')
    if args.players:
        players = read_players(out / 'players.txt')
        validate_players(players, rows, out / 'players.txt', args.clients)
    if args.commands_record and (not (out / 'usercmds.txt').is_file()
                                or not (out / 'usercmds.txt').stat().st_size):
        raise ValueError('Missing command recording')
    print(f'Recorded {len(rows)} frames in {out}')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        sys.exit(str(error))
