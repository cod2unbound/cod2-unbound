#!/usr/bin/env python3
"""Exercise complete production client clock and demo timing with synthetic services."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compile-db', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--baseline')
a = p.parse_args()
a.output = a.output.resolve()
if a.output == ROOT or ROOT in a.output.parents:
    p.error('--output must be outside the checkout')
a.output.mkdir(parents=True, exist_ok=True)
path = 'src/PC/client_mp/cl_cgame_mp.c'
entry = next(r for r in json.loads(a.compile_db.read_text()) if r['file'].endswith('/' + path))
old_root = entry['file'].removesuffix('/' + path)
args = entry.get('arguments') or shlex.split(entry['command'])
flags = []
skip = False
for arg in args:
    if skip:
        skip = False
    elif arg in ('-o', '-MF', '-MT', '-MQ'):
        skip = True
    elif arg not in ('-c', '-MD', '-MMD', '-DNDEBUG', entry['file']):
        flags.append(arg.replace(old_root, str(ROOT)))
source = subprocess.check_output(['git', 'show', f'{a.baseline}:{path}'], cwd=ROOT, text=True) if a.baseline else (ROOT / path).read_text()
(a.output / 'client_time_source.h').write_text(source)
exe = a.output / 'client_time'
sources = [ROOT / 'tests/online/client_time.c']
controlled = 'CL_DemoControlAdvance(' in source
if controlled:
    sources.append(ROOT / 'src/PC/client_mp/cl_demo_control.c')
subprocess.run([*flags, '-UNDEBUG', '-I' + str(a.output), '-iquote', str((ROOT / path).parent),
                '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-omit-frame-pointer',
                '-ffunction-sections', '-Wl,-dead_strip', *(str(path) for path in sources),
                '-o', str(exe)], check=True, cwd=ROOT)
failed = []
cases = ['live-clock', 'demo-clock', 'demo-freeze', 'timedemo', 'timedemo-frozen',
         'timedemo-log-retry', 'extrapolation', 'extrapolation-smoothing',
         'extrapolation-debug', 'demo-read', 'primed', 'gates', 'errors-restart']
if controlled:
    cases += ['controlled-clock', 'controlled-mapchange']
for case in cases:
    result = subprocess.run([str(exe), case], capture_output=True, text=True,
                            env={**os.environ, 'ASAN_OPTIONS': 'symbolize=0', 'UBSAN_OPTIONS': 'halt_on_error=1'})
    (a.output / (case + '.log')).write_text(result.stdout + result.stderr)
    print(f'{case}: {result.returncode}')
    if result.returncode:
        failed.append(case)
if controlled and (ROOT / 'src/PC/client_mp/cl_demo_seek.c').exists() and not a.baseline:
    command = (ROOT / 'src/PC/cgame_mp/cg_servercmds_mp.c').read_text()
    command = re.search(r'^static void __attribute_regparm__\(2\) CG_SetClientDvarFromServer\([^;{]*\)\n\{.*?^\}\n', command, re.M | re.S)[0]
    (a.output / 'demo_settings_command.h').write_text(command)
    weapon = (ROOT / 'src/PC/bgame/bg_weapons.c').read_text()
    start = weapon.index('static void BG_TrackWeaponIdleFactor(')
    end = weapon.index('\n}', weapon.index('static void BG_AddWeaponIdleAngles(', start))
    (a.output / 'demo_weapon_idle.h').write_text(weapon[start:end + 2] + '\n')
    for name, sources in [('demo_places', []), ('demo_seek', []), ('demo_unpack', ['src/PC/qcommon/msg_mp.c', 'src/PC/qcommon/huffman.c']),
                          ('demo_settings', ['src/PC/universal/dvar.c', 'src/PC/qcommon/dvar_cmds.c'])]:
        exe = a.output / name
        # The wire format is unaligned by design, and `-1 << bits` is the engine's sign extension.
        subprocess.run([*flags, '-UNDEBUG', '-I' + str(ROOT), '-I' + str(ROOT / 'src'), '-I' + str(a.output), '-iquote', str((ROOT / path).parent),
                        '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-sanitize=alignment,shift-base',
                        '-fno-omit-frame-pointer', '-ffunction-sections', '-Wl,-dead_strip',
                        *(str(ROOT / s) for s in [f'tests/online/{name}.c', *sources]), '-o', str(exe)], check=True, cwd=ROOT)
        result = subprocess.run([str(exe)], capture_output=True, text=True,
                                env={**os.environ, 'ASAN_OPTIONS': 'symbolize=0', 'UBSAN_OPTIONS': 'halt_on_error=1'})
        (a.output / (name + '.log')).write_text(result.stdout + result.stderr)
        print(f'{name}: {result.returncode}')
        if result.returncode:
            failed.append(name)
if failed:
    raise SystemExit('Failed: ' + ', '.join(failed))
