#!/usr/bin/env python3
"""Exercise complete production g_main vote/rank/exit code with engine flags."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[3]
CASES = ['rank-counts', 'rank-comparator', 'vote-execute', 'vote-early',
         'vote-expiry', 'vote-rollover-pending', 'vote-rollover-expired',
         'vote-rollover-schedule-early', 'vote-rollover-schedule-expiry',
         'exit-level']
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compile-db', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--baseline', help='Read production source from this local revision')
p.add_argument('--case', action='append', choices=CASES + ['allocator'])
a = p.parse_args()
out = a.output.resolve()
out.mkdir(parents=True, exist_ok=False)
source = 'src/PC/game_mp/g_main_mp.c'
rows = json.loads(a.compile_db.read_text())
entry = next(row for row in rows if row['file'].endswith('/' + source))
command = entry.get('arguments') or shlex.split(entry['command'])
old_root = entry['file'][:-len('/' + source)]
flags = [arg.replace(old_root, str(ROOT)) for arg in command[:command.index('-o')]
         if arg not in ('-c', '-DNDEBUG')]
flags += ['-UNDEBUG', '-I' + str(out), '-I' + str((ROOT / source).parent), '-ffunction-sections', '-fdata-sections',
          '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-omit-frame-pointer']
production = out / 'g_main_mp.c'
production_text = subprocess.check_output(['git', 'show', a.baseline + ':' + source], cwd=ROOT) if a.baseline else (ROOT / source).read_bytes()
if a.case and 'allocator' in a.case:
    # The assertion must see the production definition, not a fixture redeclaration.
    # Keep this opt-in so historical vote baselines can still compile independently.
    flags += ['-DMAIN_VOTES_ALLOCATOR=1', '-fsanitize=function']
    production_text += b'\n_Static_assert(__builtin_types_compatible_p(__typeof__(&Hunk_AllocXAnimServer), Alloc_t), "Hunk_AllocXAnimServer must match Alloc_t");\n'
if b'Com_SortLikeWindows(level.sortedClients' in production_text:
    # The ranking uses the original's own sort: read its header first, then send the call to the fixture's.
    production_text = (b'#include "PC/universal/win_sort.h"\n'
                       b'void RankSort(void *, size_t, size_t, int (*)(const void *, const void *));\n'
                       b'#define Com_SortLikeWindows RankSort\n#line 1\n') + production_text
production.write_bytes(production_text)
objects = []
for path in [production, ROOT / 'tests/lp64/game/main_votes.c']:
    obj = out / (path.stem + '.o')
    with (out / (path.stem + '.compile.log')).open('w') as log:
        subprocess.run([*flags, '-c', str(path), '-o', str(obj)], cwd=ROOT,
                       stdout=log, stderr=log, check=True)
    objects.append(str(obj))
exe = out / 'main_votes'
subprocess.run([flags[0], '-arch', 'arm64', '-fsanitize=address,undefined,function',
                '-Wl,-dead_strip', *objects, '-o', str(exe)], check=True)
failed = []
for case in a.case or CASES:
    with (out / (case + '.log')).open('w') as log:
        result = subprocess.run([str(exe), case], stdout=log, stderr=log, cwd=out)
    print(case + ': ' + ('FAIL' if result.returncode else 'pass'))
    if result.returncode:
        failed.append(case)
if failed:
    raise SystemExit('Failed main vote/rank/exit cases: ' + ', '.join(failed))
