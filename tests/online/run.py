#!/usr/bin/env python3
"""Exercise connection text using production functions and the engine ABI."""
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
database = Path(sys.argv[1])
entry = next(e for e in json.loads(database.read_text())
             if e['file'].endswith('/src/PC/ui_mp/ui_main_mp.c'))
flags = shlex.split(entry['command'])
flags = flags[:flags.index('-o')]
flags += ['-UNDEBUG', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
suites = [
    ('ui_conversion', 'src/PC/ui_mp/ui_main_mp.c',
     ['UI_ReplaceConversions', 'UI_ReplaceConversionString']),
    ('localization', 'src/PC/stringed/stringed_hooks.c',
     ['SEH_IsDigit', 'SEH_LocalizeTextMessage']),
    ('ui_item_color', 'src/PC/ui_mp/ui_shared_mp.c', ['Script_SetItemColor']),
    ('ui_server_insert', 'src/PC/ui_mp/ui_main_mp.c', ['UI_InsertServerAtPosition', 'UI_BinaryInsertServer']),
    ('ui_text_color', 'src/PC/ui_mp/ui_shared_mp.c', ['Item_TextColor']),
    ('setviewpos', 'src/PC/game_mp/g_cmds_mp.c', ['Cmd_SetViewpos_f']),
    ('callvote', 'src/PC/game_mp/g_cmds_mp.c', ['Cmd_CallVote_f', 'Cmd_Vote_f']),
    ('infostring', 'src/PC/universal/q_shared.c', []),
    ('pure_iwds', 'src/PC/qcommon/files.c', ['FS_PureServerSetLoadedIwds']),
    ('timeout', 'src/PC/client_mp/cl_main_mp.c', ['CL_SetupForNewServerMap', 'CL_WatchFileRequest', 'CL_Frame']),
    ('map_loading', 'src/PC/client_mp/cl_main_mp.c', ['CL_ConnectionlessPacket']),
    ('netchan_decode', 'src/PC/client_mp/cl_net_chan_mp.c', ['CL_Netchan_Decode']),
    ('scheduled_fx', 'src/PC/EffectsCore/FxScheduler.c',
     ['FxScheduler_GetDvar', 'FxScheduler_PlayEffect', 'FxScheduler_Clean']),
    ('server_commands', 'src/PC/client_mp/cl_cgame_mp.c', ['CL_GetServerCommand']),
    ('master_response', 'src/PC/client_mp/cl_main_pc_mp.c', ['CL_ServersResponsePacket']),
    ('lan_query', 'src/PC/win32/win_net.c', []),
    ('time_delta', 'src/PC/client_mp/cl_cgame_mp.c', ['CL_AdjustTimeDelta']),
    ('cgame_init', 'src/PC/client_mp/cl_cgame_mp.c', ['CL_InitCGame']),
    ('download_names', 'src/PC/qcommon/files.c', ['FS_CompareIwds']),
    ('www_download_begin', 'src/PC/client_mp/cl_main_mp.c', ['CL_BeginDownload']),
    ('www_download', 'src/PC/client_mp/cl_parse_mp.c', ['CL_CannotKeepFile', 'CL_ParseWWWDownload', 'CL_WWWDownload']),
    ('mantle', 'src/PC/bgame/bg_mantle.c', []),
    ('md4', 'src/PC/qcommon/md4.c', []),
    ('cdkey_hash', 'src/PC/client_mp/cl_main_mp.c', ['CL_BuildMd5StrFromCDKey']),
    ('challenge_resend', 'src/PC/client_mp/cl_main_mp.c',
     ['CL_BuildMd5StrFromCDKey', 'CL_CheckForResend']),
    ('stream_spatialize', 'src/PC/win32/snd_driver.c',
     ['MSS_SpatializeStreamImpl', 'SND_StartAliasStreamOnChannel']),
    ('sprite_entity', 'src/PC/gfx_d3d/rb_tess.c', ['RB_TessEntity']),
]
if len(sys.argv) > 2:
    suites = [suite for suite in suites if suite[0] in sys.argv[2:]]
with tempfile.TemporaryDirectory(prefix='ws14-online-') as tmp:
    out = Path(tmp)
    # Link the production trace flag: ASan emits a strong reference even when
    # an extracted function includes the weak-import diagnostic accessor.
    trace_obj = out / 'port_debug.o'
    subprocess.run([*flags, '-c', str(root / 'src/PC/qcommon/port_debug.c'),
                    '-o', str(trace_obj)], check=True, cwd=root)
    def run_suite(name, path, names):
        source = (root / path).read_text()
        if '-DCOD2_CODX=1' in flags and name == 'www_download_begin':
            names = ['CL_Cod2xDirectDownload', *names]
        if name == 'mantle':
            source = source[:source.index('#if COD2_HOSTED\n#include "bg_mantle/01.inc"')]
        functions = [] if names else [source]
        if name == 'infostring':
            # Link the actual server builder and message reader/writer with the shared accessors.
            functions = []
        if name == 'lan_query':
            # The whole network file, then the client's refresh that uses it.
            client_source = (root / 'src/PC/client_mp/cl_main_mp.c').read_text()
            start = client_source.index('void CL_LocalServers_f(void)\n{')
            functions.append(client_source[start:client_source.index('\n}\n', start) + 3])
        if name == 'timeout':
            for state in ('cl_mapChange', 'cl_fileRequest'):
                functions.append(re.search(r'^static struct \{\n[^}]+\} ' + state + ';', source, re.M)[0])
        if name == 'www_download':
            functions.append('#include "PC/qcommon/net_hardening.h"')
            client_source = (root / 'src/PC/client_mp/cl_main_mp.c').read_text()
            clear_start = client_source.index('int CL_ClearStaticDownload(void)\n{')
            clear_end = client_source.index('\n}\n', clear_start) + 3
            functions.append(client_source[clear_start:clear_end])
            # The name and retry state both functions share, with their helpers.
            functions.append(source[source.index('static char wwwRemoteName['):
                                    source.index('#endif\n\nvoid CL_ParseWWWDownload(')])
        if name == 'ui_text_color':
            functions.append(source[source.index('#if defined(COD2_X64)'):
                                    source.index('extern commandDef_t')])
        if name == 'scheduled_fx':
            functions.append('#include "PC/EffectsCore/fx_memory.h"')
            # Keep the production native link accessor and its layout assertion.
            functions.append(source[source.index('#if COD2_RECONCILED\n/* Scheduled effects'):
                                    source.index('extern int irand')])
        if '-DCOD2_CODX=1' in flags and name in ('cdkey_hash', 'challenge_resend'):
            identity = (root / 'src/PC/qcommon/cod2x_identity.c').read_text()
            functions.append(identity[identity.index('int Cod2x_CDKeyHash('):identity.rindex('#endif')])
            if name == 'challenge_resend':
                protocol = (root / 'src/PC/qcommon/cod2x_protocol.c').read_text()
                functions.append(protocol[protocol.index('size_t Cod2x_EncodeConnect('):
                                          protocol.index('int Cod2x_HwidValid(')])
        if name in ('netchan_decode', 'scheduled_fx', 'ui_text_color'):
            # These functions have alternative opening braces in native/legacy
            # branches. Resolve them with the engine flags before extraction.
            source = subprocess.check_output(
                [*[flag for flag in flags if flag != '-c'], '-E', '-P', str(root / path)],
                cwd=root, text=True)
        for function in names:
            match = re.search(r'^(?:static )?(?:const char \*|void |dvar_t \*|qboolean |Bool |int )' + function + r'\([^;]*?\)\n\{',
                              source, re.M)
            depth = 0
            for token in re.finditer(r'/\*[\s\S]*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|[{}]',
                                     source[match.start():]):
                if token[0] == '{':
                    depth += 1
                elif token[0] == '}':
                    depth -= 1
                    if not depth:
                        functions.append(source[match.start():match.start() + token.end()])
                        break
        (out / (name + '_source.h')).write_text('#include "PC/qcommon/port_debug.h"\n' + '\n'.join(functions))
        obj = out / (name + '.o')
        subprocess.run([*flags, '-I' + tmp, '-c', str(root / ('tests/online/' + name + '.c')),
                        '-o', str(obj)], check=True, cwd=root)
        exe = out / name
        extra_objects = []
        if name == 'infostring':
            for unit in (path, 'src/PC/qcommon/dvar_cmds.c', 'src/PC/qcommon/msg_mp.c'):
                unit_obj = out / (Path(unit).stem + '.o')
                subprocess.run([*flags, '-c', str(root / unit), '-o', str(unit_obj)], check=True, cwd=root)
                extra_objects.append(str(unit_obj))
            extra_objects.append('-Wl,-dead_strip')
        if name == 'scheduled_fx':
            memory_obj = out / 'fx_memory.o'
            subprocess.run([*flags, '-c', str(root / 'src/PC/EffectsCore/FxMemMgr.c'),
                            '-o', str(memory_obj)], check=True, cwd=root)
            extra_objects.append(str(memory_obj))
        if name == 'www_download':
            # The redirect address and local name pass the production checks.
            hardening_obj = out / 'net_hardening.o'
            subprocess.run([*flags, '-c', str(root / 'src/PC/qcommon/net_hardening.c'),
                            '-o', str(hardening_obj)], check=True, cwd=root)
            extra_objects.append(str(hardening_obj))
        subprocess.run(['clang', '-fsanitize=address,undefined', str(obj), str(trace_obj), *extra_objects, '-o', str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True, timeout=20,
                       env={**os.environ, 'ASAN_OPTIONS': 'symbolize=0'})

    # A suite that does not build or fails counts against the run; the others still run.
    failed = []
    for suite in suites:
        try:
            run_suite(*suite)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
            command = Path(error.cmd[0]).name
            failed.append(suite[0])
            print(f'FAIL {suite[0]}: ' + (f'{command} exited {error.returncode}'
                                          if isinstance(error, subprocess.CalledProcessError)
                                          else f'{command} timed out'), flush=True)
print(f'online: {len(suites) - len(failed)} of {len(suites)} suites pass'
      + (f"; failed: {', '.join(failed)}" if failed else ''))
sys.exit(1 if failed else 0)
