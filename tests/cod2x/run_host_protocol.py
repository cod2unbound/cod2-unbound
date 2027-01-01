#!/usr/bin/env python3
"""Exercise real native admission/auth/discovery with engine ABI and flags."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[2]
CLIENT = 'src/PC/server_mp/sv_client_mp.c'
MAIN = 'src/PC/server_mp/sv_main_mp.c'


def function(source, name):
    match = re.search(r'^.*\b' + re.escape(name) + r'\([^;{]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('missing production function: ' + name)
    depth = 0
    for token in re.finditer(r'/\*[\s\S]*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\x27(?:\\.|[^\x27\\])*\x27|[{}]', source[match.start():]):
        if token[0] == '{':
            depth += 1
        elif token[0] == '}':
            depth -= 1
            if depth == 0:
                return source[match.start():match.start() + token.end()] + '\n'
    raise ValueError('unterminated production function: ' + name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compile-db', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--baseline', help='characterize this Git commit')
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    rows = json.loads(args.compile_db.read_text())
    failures = []
    for target in ('cod2_macos', 'cod2_macos_ded'):
        row = next(row for row in rows if row['file'].endswith('/' + CLIENT) and
                   target + '.dir/' in (row.get('command') or ' '.join(row['arguments'])))
        original = row['file'][:-len('/' + CLIENT)]
        flags = row.get('arguments') or shlex.split(row['command'])
        flags = [x.replace(original, str(ROOT)) for x in flags[:flags.index('-o')]]
        flags = [x for x in flags if x not in ('-DNDEBUG', '-c')]
        flags += ['-UNDEBUG', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                  '-fno-omit-frame-pointer', '-I' + str(out)]

        def active(path):
            source = (subprocess.check_output(['git', 'show', args.baseline + ':' + path],
                                              cwd=ROOT, text=True) if args.baseline else
                      (ROOT / path).read_text())
            return subprocess.run([*flags, '-iquote', str((ROOT / path).parent),
                                   '-E', '-P', '-x', 'c', '-'], input=source, cwd=ROOT,
                                  text=True, capture_output=True, check=True).stdout

        client, main = active(CLIENT), active(MAIN)
        runtime = active('src/PC/qcommon/cod2x_runtime.c')
        generated = '#define WS69_HAS_CHALLENGE_METADATA ' + str(int('cod2xChallengeIdentities' in client)) + '\n'
        if '-DCOD2_CODX=1' in flags:
            for name in ('Cod2x_HostRevision', 'Cod2x_HostRelease'):
                generated += function(runtime, name).replace(name, 'Configured' + name)
        # export-begin: app
        script147 = '-DCOD2_CODX_147=1' in flags
        if '-DCOD2_CODX=1' in flags:
            player = active('src/PC/game_mp/g_client_script_cmd_mp.c')
            methods = function(player, 'Player_Cod2xGetMethod')
            assert ('"getLanguage"' in methods) == script147, 'getLanguage registration must follow the opt-in'
        if script147:
            generated += re.search(r'^enum \{ COD2X_SCRIPT_CLIENTS[^\n]*\nstatic char scriptKickReasons[^\n]*\n',
                                   client, re.M)[0]
            generated += '#include "PC/server_mp/sv_cod2x_colors147.inc"\n'
            for name in ('SV_Cod2xClientLanguage', 'SV_Cod2xQueueScriptKick', 'SV_Cod2xRunScriptKicks'):
                generated += function(client, name)
            frame = function(main, 'SV_Frame')
            assert frame.index('SV_Cod2xRunScriptKicks();') < frame.index('G_RunFrame(')
            for name in ('PlayerCmd_Cod2xPlayer', 'PlayerCmd_Cod2xLivePlayer', 'PlayerCmd_Cod2xGetLanguage',
                         'PlayerCmd_Cod2xGetPing', 'PlayerCmd_Cod2xSetPlayerColor', 'PlayerCmd_Cod2xGetPlayerColor'):
                generated += function(player, name)
            script = active('src/PC/game_mp/g_scr_main_mp.c')
            generated += '#include "PC/game_mp/g_cod2x_local147.inc"\n'
            generated += function(script, 'Scr_ConstructMessageString')
            generated += function(script, 'GScr_KickPlayer')
            generated += function(script, 'GScr_Cod2xObituaryIcons')
            zpam = active('src/PC/server_mp/cod2x_zpam.c')
            source = re.search(r'^typedef struct \{\n    char zpam\[.*?\} ZpamState;', zpam, re.M | re.S)[0] + '\n'
            source += ''.join(function(zpam, name) for name in ('ZPAM_Path', 'ZPAM_ReadState', 'SV_Cod2xZpamFrame'))
            (out / 'host_zpam_source.h').write_text(source)
        # export-end
        if 'cod2xChallengeIdentities' in client:
            generated += function(client, 'SV_ClientNumForClient')
            start = client.index('typedef struct Cod2x_ChallengeIdentity')
            end = client.index('\nvoid SV_AuthorizeRequest', start)
            generated += client[start:end] + '\n'
        # export-begin: app
        if script147:
            generated += function(client, 'SV_DropClient')
        # export-end
        names = ['SV_AuthorizeRequest', 'SV_AuthorizeIpPacket', 'SV_GetChallenge', 'SV_UserinfoChanged']
        if 'SV_Cod2xAdmitConnect' in client:
            names += ['SV_Cod2xTempBanned', 'SV_Cod2xAdmitConnect']
        for name in names + ['SV_DirectConnect']:
            generated += function(client, name)
        # export-begin: app
        if 'void SV_Invitation_f(void)' in client:
            generated += '#define TEST_INVITATION 1\n'
            generated += 'static void DropGuest(client_t *guest, const char *why) { (void)why; guest->state = 1; }\n'
            generated += function(client, 'SV_Invitation_f').replace('SV_DropClient(', 'DropGuest(')
        # export-end
        if 'enum { SV_MAX_CHALLENGE' in main:
            generated += re.search(r'^enum \{ SV_MAX_CHALLENGE[^\n]*', main, re.M)[0] + '\n'
        for name in ('SVC_Info', 'SVC_Status', 'SVC_GameCompleteStatus'):
            generated += function(main, name)
        (out / 'host_protocol_source.h').write_text(generated)
        exe = out / target
        sources = ['tests/cod2x/test_host_protocol.c', 'src/PC/universal/q_shared.c',
                   'src/PC/universal/com_random.c', 'src/PC/qcommon/net_hardening.c']
        # export-begin: app
        if script147:
            sources += ['src/PC/game_mp/g_cod2x_wallbang.c', 'src/PC/qcommon/cod2x_json.c']
        # export-end
        home = out / 'home'
        home.mkdir(exist_ok=True)
        env = dict(os.environ, HOME=str(home), CFFIXED_USER_HOME=str(home),
                   COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
                   COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
                   COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
        log = out / (target + '-compile.log')
        compile_fixture(flags, sources, exe, log)
        result = subprocess.run([str(exe)], cwd=out, env=env, text=True, capture_output=True)
        (out / (target + '-result.log')).write_text(result.stdout + result.stderr)
        print(target + ': ' + result.stdout + result.stderr, flush=True)
        if result.returncode:
            failures.append(target)
        random_exe = out / (target + '-random')
        compile_fixture(flags, ['tests/cod2x/challenge_random.c', 'src/PC/universal/q_shared.c'],
                        random_exe, out / (target + '-random-compile.log'))
        result = subprocess.run([str(random_exe)], cwd=out, env=env, text=True, capture_output=True)
        (out / (target + '-random-result.log')).write_text(result.stdout + result.stderr)
        print(target + ' random: ' + result.stdout + result.stderr, flush=True)
        if result.returncode:
            failures.append(target + '-random')
    if failures:
        raise SystemExit('Failed production fixtures: ' + ', '.join(failures))


def compile_fixture(flags, sources, exe, log):
    objects = []
    with log.open('w') as transcript:
        for source in sources:
            obj = exe.with_name(exe.name + '-' + Path(source).stem + '.o')
            subprocess.run([*flags, '-c', str(ROOT / source), '-o', str(obj)],
                           cwd=ROOT, stdout=transcript, stderr=transcript, check=True)
            objects.append(str(obj))
        subprocess.run([*flags, '-Wl,-dead_strip', *objects, '-o', str(exe)],
                       cwd=ROOT, stdout=transcript, stderr=transcript, check=True)


if __name__ == '__main__':
    main()
