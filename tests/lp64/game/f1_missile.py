#!/usr/bin/env python3
"""Check production missile branch boundaries with engine flags and sanitizers."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[3]
CASES = ['smoke', 'tangent', 'threshold', 'downtrace', 'landing', 'trigger', 'deadline', 'type', 'angle', 'impact-grenade', 'impact-rocket', 'impact-world', 'impact-inert',
         'impact-event', 'impact-splash', 'inner-sign', 'impact-owner', 'grenade-pass', 'bounce-nan']
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compile-db', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--baseline', help='Read production missile source from this local revision')
p.add_argument('--case', action='append', choices=CASES)
a = p.parse_args()
out = a.output.resolve()
out.mkdir(parents=True, exist_ok=False)
rows = json.loads(a.compile_db.read_text())
source = 'src/PC/game_mp/g_missile_mp.c'
entry = next(row for row in rows if row['file'].endswith('/' + source))
command = entry.get('arguments') or shlex.split(entry['command'])
old_root = entry['file'][:-len('/' + source)]
flags = [arg.replace(old_root, str(ROOT)) for arg in command[:command.index('-o')]
         if arg not in ('-c', '-DNDEBUG')]
flags += ['-UNDEBUG', '-I' + str(out), '-ffunction-sections', '-fdata-sections',
          '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-omit-frame-pointer']
(out / 'ws40_g_utils.c').write_bytes((ROOT / 'src/PC/game_mp/g_utils_mp.c').read_bytes())
missile_source = out / 'g_missile_mp.c'
missile_source.write_bytes(subprocess.check_output(['git', 'show', a.baseline + ':' + source], cwd=ROOT)
                           if a.baseline else (ROOT / source).read_bytes())
objects = []
for path in [missile_source, ROOT / 'src/PC/bgame/bg_misc.c', ROOT / 'src/PC/universal/com_math.c', ROOT / 'src/PC/universal/com_random.c', ROOT / 'src/PC/qcommon/port_debug.c',
             ROOT / 'tests/lp64/game/f1_missile.c']:
    obj = out / (path.stem + '.o')
    with (out / (path.stem + '.compile.log')).open('w') as log:
        subprocess.run([*flags, '-c', str(path), '-o', str(obj)], cwd=ROOT,
                       stdout=log, stderr=log, check=True)
    objects.append(str(obj))
exe = out / 'f1_missile'
subprocess.run([flags[0], '-arch', 'arm64', '-fsanitize=address,undefined',
                '-Wl,-dead_strip', *objects, '-o', str(exe)], check=True)
failed = []
for case in a.case or CASES:
    with (out / (case + '.log')).open('w') as log:
        result = subprocess.run([str(exe), case], stdout=log, stderr=log, cwd=out)
    print(case + ': ' + ('FAIL' if result.returncode else 'pass'))
    if result.returncode:
        failed.append(case)
if failed:
    raise SystemExit('Failed missile cases: ' + ', '.join(failed))
