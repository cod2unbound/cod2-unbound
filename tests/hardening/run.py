#!/usr/bin/env python3
"""Run the input-validation tests against production C; no engine link or network.

Each test compiles production functions with the engine's own flags from a
compile database, plus small stand-ins for the engine services around them,
under AddressSanitizer and UndefinedBehaviorSanitizer. --baseline extracts the
production code from an older local commit instead, to show a test failing
before its fix. --data extracts every map from the licensed game folder into a
temporary folder outside the repository and loads each one through Com_LoadBsp.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.game_data import require_archives
from tools.worker_limit import workers

ROOT = Path(__file__).resolve().parents[2]
TESTS = ['net_hardening', 'bsp', 'mover', 'packet', 'download', 'download_block', 'download_parse',
         'download_names', 'download_record', 'web_address', 'www_redirect', 'client_message',
         'connect', 'commands', 'format_text', 'format_compat', 'menu_source', 'demo', 'demo_camera', 'demo_bar', 'file_read',
         'fx_memory', 'test_clients', 'saved_config', 'server_id', 'report_console',
         'max_clients', 'file_copy', 'fx_nesting', 'map_tables', 'server_numbers',
         'far_cells', 'csv_text', 'server_twice', 'files',
         'scheduling', 'display_mode', 'demo_facts', 'archive']
# export-begin: app
TESTS.append('map_plan')
# export-end
FORMAT_BASELINE = '7cac1520'

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build', type=Path, required=True, help='a configured COD2_X64 build directory')
parser.add_argument('--test', action='append', choices=TESTS)
parser.add_argument('--baseline', help='extract production code from this local git commit')
parser.add_argument('--data', type=Path, help='licensed game folder (the parent of main/) for map and text checks')
parser.add_argument('--recordings', type=Path, help='folder with .dm_1 files, further seeds of the demo_facts test')
parser.add_argument('--changed-files', type=int, default=55000, help='files the demo_facts test tries; one in 32 is left unchanged as a control')
args = parser.parse_args()
archives = require_archives(args.data / 'main') if args.data else []

suffix = ''
if args.baseline:
    suffix = '-baseline-' + subprocess.check_output(
        ['git', 'rev-parse', '--short', args.baseline], cwd=ROOT, text=True).strip()
out = args.build.resolve() / ('hardening-tests' + suffix)
out.mkdir(parents=True, exist_ok=True)
database = args.build / 'compile_commands.json'
entries = json.loads(database.read_text())
entry = next(e for e in entries if e['file'].endswith('/src/PC/server_mp/sv_client_mp.c'))
flags = shlex.split(entry['command'])
flags = flags[:flags.index('-o')]
old_root = str(Path(entry['file']).parents[3])
flags = [f.replace(old_root, str(ROOT)) for f in flags if f not in ('-DNDEBUG', '-c')]
flags += ['-UNDEBUG', '-I' + str(out), '-fsanitize=address,undefined',
          '-fno-sanitize-recover=undefined', '-fno-omit-frame-pointer']
codx = '-DCOD2_CODX=1' in flags
preprocessed = {}


def source_text(path, revision=None):
    revision = revision or args.baseline
    if revision:
        return subprocess.check_output(['git', 'show', f'{revision}:{path}'], text=True, cwd=ROOT)
    return (ROOT / path).read_text()


def active(path, revision=None):
    key = (path, revision, tuple(flags))
    if key not in preprocessed:
        preprocessed[key] = subprocess.run(
            [*flags, '-iquote', str((ROOT / path).parent), '-E', '-P', '-x', 'c', '-'],
            input=source_text(path, revision), capture_output=True, text=True, cwd=ROOT, check=True).stdout
    return preprocessed[key]


def function(path, name, revision=None):
    source = active(path, revision)
    match = re.search(r'^[^\n;]*\b' + name + r'\([^;{]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError(f'function {name} missing in {path}')
    tokens = re.finditer(r'/\*[\s\S]*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\x27(?:\\.|[^\x27\\])*\x27|[{}]',
                         source[match.start():])
    depth = 0
    for token in tokens:
        if token[0] == '{':
            depth += 1
        elif token[0] == '}':
            depth -= 1
            if depth == 0:
                return source[match.start():match.start() + token.end()] + '\n'
    raise ValueError('unterminated function')


def link_with_stubs(name, objects):
    """Link; any engine function the test does not stand in for aborts if called."""
    exe = out / name
    command = ['clang', '-fsanitize=address,undefined', *objects, '-o', str(exe)]
    if sys.platform == 'darwin':
        # The engine's file layer (com_fileaccess.c) names case-insensitive files with CoreFoundation.
        command[2:2] = ['-framework', 'CoreFoundation']
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode:
        missing = sorted(set(re.findall(r'^\s+"_(\w+)", referenced from:', result.stderr, re.M)))
        if not missing:
            print(result.stderr)
            raise SystemExit(f'FAIL {name}: link')
        stubs = out / f'{name}_stubs.c'
        stubs.write_text('#include <stdio.h>\n#include <stdlib.h>\n' + ''.join(
            f'void {symbol}(void) {{ fprintf(stderr, "unexpected call to {symbol}\\n"); abort(); }}\n'
            for symbol in missing))
        stub_obj = out / f'{name}_stubs.o'
        subprocess.run(['clang', '-c', str(stubs), '-o', str(stub_obj)], check=True)
        result = subprocess.run([*command[:-2], str(stub_obj), '-o', str(exe)], capture_output=True, text=True)
        if result.returncode:
            print(result.stderr)
            raise SystemExit(f'FAIL {name}: link')
    return exe


def compile_and_run(name, generated, sources=(), run_args=(), options=(), libraries=()):
    (out / f'{name}_source.h').write_text(generated)
    objects = []
    for index, source in enumerate([*sources, f'tests/hardening/{name}.c']):
        obj = out / f'{name}_{index}.o'
        log = out / f'{name}_{index}.log'
        extra = [*options, *(['-DHARDENING_CODX=1'] if codx else [])]
        if index < len(sources) and args.baseline and not subprocess.run(
                ['git', 'cat-file', '-e', f'{args.baseline}:{source}'], cwd=ROOT, stderr=subprocess.DEVNULL).returncode:
            # A whole production file is taken from the baseline commit too, if it had it.
            text = source_text(source)
            source_path = out / f'{name}_{index}_baseline.c'
            source_path.write_text(text)
            command = [*flags, '-iquote', str((ROOT / source).parent), *extra, '-c', str(source_path), '-o', str(obj)]
        else:
            command = [*flags, *extra, '-c', str(ROOT / source), '-o', str(obj)]
        with log.open('w') as handle:
            result = subprocess.run(command, cwd=ROOT, stdout=handle, stderr=handle)
        if result.returncode:
            print(log.read_text())
            raise SystemExit(f'FAIL {name}: compile')
        objects.append(str(obj))
    exe = link_with_stubs(name, [*objects, *libraries])
    isolated_keys = ('HOME', 'CFFIXED_USER_HOME', 'TMPDIR', 'COD2X_TEST_SERVICE_URL',
                     'COD2X_TEST_UPDATER_ADDRESS', 'COD2X_TEST_UPDATER_URL')
    env = {key: os.environ[key] for key in isolated_keys if key in os.environ}
    env.update(COD2_TEST_JOBS=str(workers(os.cpu_count() or 1)), ASAN_OPTIONS='symbolize=0', PATH='/usr/bin:/bin')
    result = subprocess.run([str(exe), *run_args], env=env)
    if result.returncode:
        print(f'FAIL {name}', flush=True)
        return False
    print(f'PASS {name}', flush=True)
    return True


def selected(name):
    return not args.test or name in args.test


results = []
if selected('net_hardening'):
    if args.baseline:
        print('SKIP net_hardening: the checks it tests did not exist before this change')
    else:
        results.append(compile_and_run('net_hardening', '', ['src/PC/qcommon/net_hardening.c']))

if selected('bsp') or selected('map_tables'):
    with tempfile.TemporaryDirectory(prefix='cod2-hardening-maps-') as maps:
        count = 0
        if args.data:
            for iwd in archives:
                with zipfile.ZipFile(iwd) as archive:
                    for info in archive.infolist():
                        if info.filename.lower().endswith('.d3dbsp'):
                            target = Path(maps) / Path(info.filename).name
                            target.write_bytes(archive.read(info))
                            count += 1
            if not count:
                raise SystemExit('No BSP maps found in the supplied game archives')
            print(f'bsp: {count} maps from {args.data}')
        paths = sorted(str(p) for p in Path(maps).glob('*.d3dbsp'))
        if selected('bsp'):
            results.append(compile_and_run('bsp', '', ['src/PC/qcommon/com_bsp_load_obj.c'], paths))
        if selected('map_tables'):
            results.append(compile_and_run('map_tables', '', [
                'src/PC/qcommon/com_bsp_load_obj.c', 'src/PC/qcommon/cm_load_obj.c', 'src/PC/qcommon/cm_mesh.c',
                'src/PC/qcommon/cm_test.c', 'src/PC/gfx_d3d/r_loadworld_new.c', 'src/PC/gfx_d3d/r_bsp_load_obj.c',
                'src/PC/universal/q_parse.c'], paths))

if selected('mover'):
    mover = 'src/PC/game_mp/g_scr_mover_mp.c'
    bg = 'src/PC/bgame/bg_misc.c'
    generated = ''.join(function(bg, n) for n in
                        ['BG_Vec3Clear', 'BG_Vec3Copy', 'BG_Vec3Scale', 'BG_Vec3Mad',
                         'BG_EvaluateTrajectory', 'BG_EvaluateTrajectoryDelta'])
    if 'ScriptMover_TimeToMsec(' in active(mover):
        generated += function(mover, 'ScriptMover_TimeToMsec')
    else:
        # Before the fix every site converted with (int)(seconds * 1000.0f).
        generated += 'static int ScriptMover_TimeToMsec(float seconds) { return (int)(seconds * 1000.0f); }\n'
    results.append(compile_and_run('mover', generated))

if selected('packet'):
    results.append(compile_and_run('packet', '', ['src/PC/server_mp/sv_main_mp.c',
                                                  'src/PC/qcommon/net_hardening.c']))

def present(path, name, revision=None):
    return re.search(r'^[^\n;]*\b' + name + r'\([^;{]*\)\s*\{', active(path, revision), re.M) is not None


if selected('download'):
    path = 'src/PC/server_mp/sv_client_mp.c'
    generated = function(path, 'SV_DownloadNameTooLong') if present(path, 'SV_DownloadNameTooLong') else ''
    results.append(compile_and_run('download', generated + function(path, 'SV_WriteDownloadToClient'),
                                   ['src/PC/qcommon/net_hardening.c']))

if selected('download_names'):
    path = 'src/PC/server_mp/sv_client_mp.c'
    generated = function(path, 'SV_DownloadNameTooLong') if present(path, 'SV_DownloadNameTooLong') else ''
    if present(path, 'SV_DownloadWait'):
        generated += re.search(r'typedef struct\s*\{[^}]*\} downloadWait_t;', active(path))[0] + '\n'
        generated += function(path, 'SV_DownloadWait')
    generated += ''.join(function(path, n) for n in
                         ['SV_WriteDownloadToClient', 'SV_WWWRedirectClient', 'SV_BeginDownload_f'])
    results.append(compile_and_run('download_names', generated, ['src/PC/qcommon/net_hardening.c']))

if selected('download_parse'):
    path = 'src/PC/client_mp/cl_parse_mp.c'
    # Exercise the older layout independently of the 1.3 redirect path.
    # This tests the parser only. It does not negotiate a live connection.
    client_flags = flags
    for extra in ([[]] if codx or args.baseline else [[], ['-DCOD2_PATCH_10=1']]):
        flags = [*client_flags, *extra]
        generated = function(path, 'CL_DownloadBlockNumber')
        generated += ''.join(function(path, n) for n in ['CL_DiskLacks', 'CL_CannotKeepFile'] if present(path, n))
        if present(path, 'CL_RefuseDownload'):
            generated += function(path, 'CL_RefuseDownload')
        generated += function(path, 'CL_ParseDownload')
        results.append(compile_and_run('download_parse', generated, ['src/PC/qcommon/net_hardening.c']))
    flags = client_flags

if selected('web_address'):
    results.append(compile_and_run('web_address', '', ['src/PC/client_mp/cl_web_address.c']))

if selected('www_redirect'):
    path = 'src/PC/client_mp/cl_parse_mp.c'
    generated = ''.join(function(path, n) for n in ['CL_CannotKeepFile', 'CL_SameWWWRetry', 'CL_ReportWWWRetry',
                                                    'CL_ParseWWWDownload'] if present(path, n))
    results.append(compile_and_run('www_redirect', generated, [
        'src/PC/qcommon/net_hardening.c', *(f'src/PC/client_mp/cl_{n}.c' for n in ('web_address', 'web_question', 'box'))]))

if selected('download_record'):
    path = 'src/PC/qcommon/files.c'
    if not present(path, 'FS_RecordDownload'):
        print('SKIP download_record: the record did not exist before this change')
    else:
        generated = ''.join(function(path, n) for n in
                            ['FS_SV_BuildOSPath', 'FS_SV_DownloadProblem', 'FS_RecordDownload'])
        if present(path, 'FS_SameFiles'):
            generated += function(path, 'FS_SameFiles') + '\n#define HAVE_SAME_FILES 1\n'
        with tempfile.TemporaryDirectory(prefix='cod2-hardening-record-') as folder:
            results.append(compile_and_run('download_record', generated, ['src/PC/qcommon/com_fileaccess.c'],
                                           [str(Path(folder) / 'home')]))

if selected('download_block'):
    results.append(compile_and_run('download_block',
                                   function('src/PC/client_mp/cl_parse_mp.c', 'CL_DownloadBlockNumber')))

if selected('client_message'):
    results.append(compile_and_run('client_message', '', ['src/PC/server_mp/sv_client_mp.c',
                                                           'src/PC/qcommon/net_hardening.c']))

if selected('connect'):
    results.append(compile_and_run('connect', '', ['src/PC/server_mp/sv_client_mp.c',
                                                    'src/PC/qcommon/net_hardening.c']))

if selected('commands'):
    results.append(compile_and_run('commands', '', ['src/PC/game_mp/g_cmds_mp.c']))

if selected('menu_source'):
    results.append(compile_and_run('menu_source', '', ['src/PC/botlib/l_precomp.c', 'src/PC/botlib/l_script.c',
                                                        'src/PC/botlib/l_memory.c']))

if selected('demo'):
    msg = 'src/PC/qcommon/msg_mp.c'
    generated = function('src/PC/qcommon/com_fileaccess.c', 'FS_FileRead')
    generated += function('src/PC/universal/com_files.c', 'FS_Read')
    generated += function(msg, 'MSG_ReadLong_core') + function(msg, 'MSG_ReadLong')
    generated += function('src/PC/client_mp/cl_main_mp.c', 'CL_ReadDemoMessage')
    results.append(compile_and_run('demo', generated))

if selected('demo_camera'):
    camera_source = 'src/PC/cgame_mp/cg_demo_camera.c'
    if args.baseline and subprocess.run(
            ['git', 'cat-file', '-e', f'{args.baseline}:{camera_source}'], cwd=ROOT,
            capture_output=True).returncode:
        print('SKIP demo_camera: recording cameras did not exist in this baseline')
    else:
        angles = function('src/PC/universal/com_math.c', 'AngleVectors')
        results.append(compile_and_run('demo_camera', angles, [
            camera_source, 'src/PC/client_mp/cl_demo_control.c', 'src/PC/cgame_mp/cg_demo_bar_layout.c']))

if selected('demo_bar'):
    if args.baseline:
        print('SKIP demo_bar: the recording bar did not exist in this baseline')
    else:
        results.append(compile_and_run('demo_bar', '', ['src/PC/cgame_mp/cg_demo_bar_layout.c']))

if selected('file_read'):
    generated = function('src/PC/qcommon/com_fileaccess.c', 'FS_FileRead')
    generated += function('src/PC/universal/com_files.c', 'FS_Read')
    results.append(compile_and_run('file_read', generated, ['src/PC/universal/com_sndalias_load_obj.c',
                                                             'src/PC/game_mp/g_combat_mp.c',
                                                             'src/PC/bgame/bg_weapons_load_obj.c',
                                                             'src/PC/game/g_weapon_load_obj.c']))

if selected('fx_memory'):
    scheduler = 'src/PC/EffectsCore/FxScheduler.c'
    generated = function(scheduler, 'FX_GetBoltingFrame') + function(scheduler, 'FxScheduler_CreateEffect')
    results.append(compile_and_run('fx_memory', generated, ['src/PC/EffectsCore/FxPrimitives.c',
                                                             'src/PC/EffectsCore/FxMemMgr.c']))

if selected('fx_nesting'):
    scheduler = 'src/PC/EffectsCore/FxScheduler.c'
    generated = 'static int effectTemplateArrayCount;\nstatic EffectTemplate *effectTemplateArray[256];\n'
    # The state kept while effects load each other, absent before this change.
    generated += ''.join(re.findall(r'^static (?:const char \*effectsLoading\[\d+\]|int effectDepth);\n',
                                    active(scheduler), re.M))
    generated += function(scheduler, 'FX_ErrorCleanup') if present(scheduler, 'FX_ErrorCleanup') else (
        'void FX_ErrorCleanup(void) { }\n')
    generated += function(scheduler, 'FX_InitTemplates') + function(scheduler, 'FX_TryRegisterEffect')
    results.append(compile_and_run('fx_nesting', generated, ['src/PC/EffectsCore/FxScheduler_load_obj.c',
                                                              'src/PC/EffectsCore/GenericParser2.c']))

if selected('server_numbers'):
    game = 'src/PC/cgame_mp/'
    results.append(compile_and_run('server_numbers', function(game + 'cg_weapons.c', 'CG_SetupWeaponDef'),
                                   [game + 'cg_ents_mp.c', game + 'cg_snapshot_mp.c', game + 'cg_event_mp.c',
                                    game + 'cg_servercmds_mp.c']))

if selected('far_cells'):
    results.append(compile_and_run('far_cells', active('src/PC/gfx_d3d/r_dpvs.c')))

if selected('csv_text'):
    results.append(compile_and_run('csv_text', '', ['src/PC/universal/q_parse.c']))

if selected('server_twice'):
    client = 'src/PC/client_mp/cl_main_pc_mp.c'
    generated = ''.join(re.findall(r'^static char localServerRuns[^;]*;\n', active(client), re.M))
    generated += function('src/PC/server_mp/sv_main_mp.c', 'SVC_Info') + function(client, 'CL_ServerInfoPacket')
    results.append(compile_and_run('server_twice', generated, ['src/PC/universal/q_shared.c',
                                                                'src/PC/qcommon/net_hardening.c']))

# Two older tests with their own runners; they read the same compile database.
for name, script in [('files', 'tests/platform/run_files.py'), ('scheduling', 'tests/input/run_scheduling.py')]:
    if selected(name) and sys.platform == 'darwin':
        with tempfile.TemporaryDirectory(prefix=f'{name}-', dir=out) as folder:
            status = subprocess.run([sys.executable, '-B', str(ROOT / script), '--compile-db', str(database.resolve()),
                                     '--output', folder, *(['--baseline', args.baseline] if args.baseline else [])],
                                    cwd=ROOT).returncode
        print(('FAIL ' if status else 'PASS ') + name, flush=True)
        results.append(not status)

if selected('test_clients'):
    results.append(compile_and_run('test_clients', '', ['src/PC/server_mp/sv_main_mp.c',
                                                        'src/PC/qcommon/net_hardening.c']))

if selected('saved_config'):
    files = 'src/PC/universal/com_files.c'
    client_flags = flags
    # The player's file, then the dedicated server's.
    for flags in ([f for f in client_flags if f != '-DDEDICATED'],
                  [*(f for f in client_flags if f != '-DDEDICATED'), '-DDEDICATED']):
        preprocessed.clear()
        generated = ''.join(function(files, n) for n in ['FS_IsSavedConfig'] if present(files, n))
        generated += ''.join(function(files, n) for n in ['FS_SanitizeFilename', 'FS_BuildOSPath_Internal',
                                                          'FS_FOpenFileRead_Internal', 'FS_FOpenFileWrite', 'FS_Restart'])
        with tempfile.TemporaryDirectory(prefix='cod2-hardening-config-') as folder:
            results.append(compile_and_run('saved_config', generated, ['src/PC/qcommon/cod2x_policy.c'] if codx else [],
                                           [folder]))
    flags = client_flags
    preprocessed.clear()

if selected('server_id'):
    path = 'src/PC/client_mp/cl_parse_mp.c'
    if present(path, 'CL_ServerIdWhileConnected'):
        generated = function(path, 'CL_SystemInfoFromCommand') + function(path, 'CL_ServerIdWhileConnected')
    else:
        # Before the fix the command was only stored.
        generated = 'static void CL_ServerIdWhileConnected(const char *command) { (void)command; }\n'
    results.append(compile_and_run('server_id', generated, ['src/PC/universal/q_shared.c']))

if selected('max_clients'):
    generated = ''.join(function('src/PC/server_mp/sv_init_mp.c', n) for n in ['SV_Startup', 'SV_ChangeMaxClients'])
    generated += function('src/PC/server_mp/sv_ccmds_mp.c', 'SV_MapRestart')
    generated += ''.join(function('src/PC/game_mp/g_scr_main_mp.c', n) for n in ['GScr_CleanDvarValue', 'GScr_SetDvar'])
    results.append(compile_and_run('max_clients', generated, ['src/PC/universal/dvar.c']))

if selected('file_copy'):
    generated = function('src/PC/universal/com_files.c', 'FS_CopyFile')
    generated += function('src/PC/universal/com_sndalias_load_obj.c', 'Com_CopyFinalStringEdFile')
    generated += function('src/Mac/Main/mac_common.c', 'Sys_StreamedRead')
    results.append(compile_and_run('file_copy', generated))

if selected('archive'):
    com_files = 'src/PC/universal/com_files.c'
    generated = ''.join(function(com_files, n) for n in [
        'FS_HashFileName', 'FS_FilenameCompare', 'FS_filelength', 'FS_ListFilteredFilesDepth',
        'FS_ListFilteredIwdFile', 'FS_LoadIwd', 'FS_Read', 'FS_Seek', 'FS_ReadFile'])
    results.append(compile_and_run('archive', generated, ['src/PC/zlib/unzip.c'], libraries=['-lz']))

if selected('report_console'):
    if not codx:
        print('SKIP report_console: only the CoD2x edition sends these reports')
    else:
        # The Windows console's own function, raw: its conditions are the build's.
        syscon = source_text('src/PC/win32/win_syscon.c')
        start = syscon.index('void Conbuf_AppendText(const char *pMsg)\n{')
        report = source_text('src/PC/qcommon/cod2x_report.c')
        generated = report[report.index("/* ---- The console's text"):report.index('/* ---- Error reports')]
        generated += syscon[start:syscon.index('\n}\n', start) + 3]
        results.append(compile_and_run('report_console', generated))

if selected('display_mode'):
    # The Windows adapter list's own functions, raw: their conditions are the build's.
    renderer = source_text('src/PC/gfx_d3d/r_init.c')
    start = renderer.index('static const dvar_t *R_SaveAdapterEnum(')
    generated = renderer[start:renderer.index('#endif', start)]
    if present('src/PC/universal/dvar.c', 'Dvar_FinishStartup'):
        generated = 'void Dvar_FinishStartup(void);\n' + generated
    else:
        generated = 'static void Dvar_FinishStartup(void) {}\n' + generated
    # Run the actual early registration and hardware enumeration against the same registry.
    dvars = active('src/PC/gfx_d3d/r_dvars.c')
    early = re.search(r'^ *r_displayRefresh = ri[.]Dvar_RegisterEnum.*;', dvars, re.M)
    if early:
        generated += re.search(r'static const char \*s_displayRefreshNames\[\] = \{[^}]*\};', dvars)[0]
    generated += 'static void EarlyRefresh(void) {\n' + (early[0] if early else '') + '\n}\n'
    path = 'src/PC/gfx_d3d/r_init.c'
    for name in ['R_DisplayModeLess', 'R_InitNativeDisplayModes', 'R_ChooseNativeRefresh']:
        generated += function(path, name)
    hardware = function(path, 'R_InitNativeHardware')
    start = hardware.index('sscanf(ri.Dvar_EnumToString((dvar_t *)r_displayRefresh)')
    generated += 'static int DeviceRefresh(int width, int height, int fullscreen) { int refresh = 60;\n'
    generated += hardware[start:hardware.index('ri.Printf(', start)] + 'return refresh; }\n'
    results.append(compile_and_run('display_mode', generated, ['src/PC/universal/dvar.c']))

if selected('demo_facts'):
    if not (ROOT / 'src/PC/qcommon/demo_facts.c').exists() or args.baseline:
        print('SKIP demo_facts: the reader of recordings did not exist before this change')
    else:
        seeds = sorted(str(p) for p in args.recordings.rglob('*.dm_1')) if args.recordings else []
        # The wire format is unaligned by design, and `-1 << bits` is the engine's sign extension.
        results.append(compile_and_run('demo_facts', '', ['src/PC/qcommon/msg_mp.c', 'src/PC/qcommon/huffman.c',
                                                         'tools/demofacts/confined.c'],
                                       [str(args.changed_files), str(os.cpu_count() or 1), *seeds],
                                       ['-UDEDICATED', '-O1', '-fno-sanitize=alignment,shift-base']))

# export-begin: app
if selected('map_plan') and not args.baseline:
    with tempfile.TemporaryDirectory(prefix='cod2-hardening-plans-') as folder:
        for number, iwd in enumerate(archives):
            with zipfile.ZipFile(iwd) as archive:
                for name in archive.namelist():
                    if re.fullmatch(r'maps/mp/\w+\.d3dbsp', name):
                        (Path(folder) / f'{number}-{Path(name).name}').write_bytes(archive.read(name))
        seeds = sorted(str(p) for p in Path(folder).iterdir())
        results.append(compile_and_run('map_plan', '', ['tools/demofacts/confined.c'],
                                       [str(args.changed_files), str(os.cpu_count() or 1), *seeds],
                                       ['-O1', '-I' + str(ROOT)], ['-lz']))
# export-end

if selected('format_text'):
    if args.baseline:
        print('SKIP format_text: use format_calls.py for the pre-fix source check')
    else:
        shared = 'src/PC/universal/q_shared.c'
        stringed = 'src/PC/stringed/stringed_ingame.c'
        localized = 'src/PC/stringed/stringed_hooks.c'
        generated = ''.join(function(shared, n) for n in ['I_strncpyz_core', 'I_strncpyz', 'Com_sprintf'])
        generated += re.search(r'enum\s*\{\s*STRINGED_LINE_SIZE\s*=\s*[^}]+\};', active(stringed))[0] + '\n'
        generated += ''.join(function(stringed, n) for n in ['SE_CopyLine', 'CStringEdPackage_ReadLine'])
        generated += function(localized, 'SEH_LocalizeTextMessage')
        scoreboard = 'src/PC/game_mp/g_cmds_mp.c'
        max_clients = re.search(r'GCMDS_MAX_CLIENTS\s*=\s*\d+', active(scoreboard))[0]
        generated += f'enum {{ {max_clients} }};\n'
        generated += function(scoreboard, 'DeathmatchScoreboardMessage')
        generated += function('src/PC/ui_mp/ui_shared_mp.c', 'Script_GameTypeMenuName')
        results.append(compile_and_run('format_text', generated))

if selected('format_compat'):
    if args.baseline:
        print('SKIP format_compat: this test compiles both revisions in the current-source run')
    elif subprocess.run(['git', 'cat-file', '-e', f'{FORMAT_BASELINE}^{{commit}}'], cwd=ROOT,
                        capture_output=True).returncode:
        print(f'SKIP format_compat: commit {FORMAT_BASELINE} is not in the local history')
    else:
        shared = 'src/PC/universal/q_shared.c'
        stringed = 'src/PC/stringed/stringed_ingame.c'
        localized = 'src/PC/stringed/stringed_hooks.c'
        ui = 'src/PC/ui_mp/ui_main_mp.c'
        generated = ''.join(function(shared, name) for name in
                            ['I_strncpyz_core', 'I_strncpyz', 'Com_sprintf'])
        generated += re.search(r'enum\s*\{\s*STRINGED_LINE_SIZE\s*=\s*[^}]+\};', active(stringed))[0] + '\n'
        generated += function(stringed, 'SE_CopyLine')
        for path, name in [(stringed, 'CStringEdPackage_ReadLine'),
                           (localized, 'SEH_LocalizeTextMessage'), (ui, 'UI_ReplaceConversions')]:
            generated += function(path, name)
            if path == ui:
                generated += '#define va baseline_ui_output\n'
            generated += function(path, name, FORMAT_BASELINE).replace(name + '(', 'Baseline_' + name + '(', 1)
            if path == ui:
                generated += '#undef va\n'

        with tempfile.TemporaryDirectory(prefix='cod2-hardening-strings-') as strings:
            files = []
            if args.data:
                for iwd in sorted((args.data / 'main').glob('localized*.iwd')):
                    with zipfile.ZipFile(iwd) as archive:
                        for info in archive.infolist():
                            if info.filename.lower().startswith('localizedstrings/') and info.filename.lower().endswith('.str'):
                                target = Path(strings) / f'{len(files)}-{Path(info.filename).name}'
                                target.write_bytes(archive.read(info))
                                files.append(str(target))
                if not files:
                    raise SystemExit(f'FAIL format_compat: no stock .str files under {args.data / "main"}')
            else:
                print('format_compat: pass --data to compare the licensed stock string tables')
            results.append(compile_and_run('format_compat', generated, run_args=files))

if not all(results):
    sys.exit(1)
