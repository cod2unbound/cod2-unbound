#!/usr/bin/env python3
"""Load damaged and real model and animation files through the production loaders.

The loader sources are compiled whole, with the engine's own flags, against
small stand-ins for the engine services. Without --data it runs built files,
each damaged in one way, under AddressSanitizer. With --data it takes every
model and animation out of the licensed archives into a temporary folder
outside the repository and loads them; with --against as well, it loads them
with the loaders of an older commit too and compares every loaded byte.
--baseline runs the damaged files against an older commit instead.
"""
import argparse
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.game_data import require_archives

SOURCES = ['src/PC/xanim/xmodel_load_obj.c', 'src/PC/xanim/xanim_load_obj.c', 'src/PC/xanim/xmodel.c',
           'src/PC/gfx_d3d/r_xsurface_load_obj.c', 'src/PC/xanim/dobj.c']
KINDS = ('xmodel/', 'xmodelparts/', 'xmodelsurfs/', 'xanim/')
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compile-db', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--baseline', help='an older commit')
p.add_argument('--data', type=Path, help='licensed game folder (the parent of main/)')
p.add_argument('--against', help='with --data: an older commit to compare with')
a = p.parse_args()
out = a.output.resolve()
out.mkdir(parents=True, exist_ok=True)
rows = json.loads(a.compile_db.read_text())


def build(name, revision, *extra):
    entry = next(row for row in rows if row['file'].endswith('/' + SOURCES[0]) and
                 'cod2_macos.dir' in (row.get('command') or ' '.join(row['arguments'])))
    words = entry.get('arguments') or shlex.split(entry['command'])
    root = entry['file'][:-len('/' + SOURCES[0])]
    flags = [word.replace(root, str(ROOT)) for word in words[:words.index('-o')] if word not in ('-DNDEBUG', '-c')]
    files = [str(ROOT / 'tests/lp64/xanim/model_files.c')]
    for source in SOURCES:
        path = ROOT / source
        if revision:
            path = out / f'{name}-{Path(source).name}'
            path.write_text(subprocess.check_output(['git', 'show', f'{revision}:{source}'], cwd=ROOT, text=True))
        files.append(str(path))
    exe = out / name
    subprocess.run([*flags, '-UNDEBUG', '-w', '-fno-omit-frame-pointer', *extra, *files, '-o', str(exe),
                    '-Wl,-undefined,dynamic_lookup'], cwd=ROOT, check=True)
    return exe


def run(exe, *args, names=()):
    return subprocess.run([str(exe), *args], input=''.join(f'{name}\n' for name in names), capture_output=True, text=True)


if not a.data:
    result = run(build('damaged' + ('-old' if a.baseline else ''), a.baseline, '-fsanitize=address'))
    print(result.stdout + result.stderr[-2000:], end='')
    raise SystemExit(result.returncode != 0)

with tempfile.TemporaryDirectory() as folder:
    names = set()
    for archive in require_archives(a.data / 'main'):
        with zipfile.ZipFile(archive) as z:
            for info in z.infolist():
                name = info.filename.lower().replace('\\', '/')
                if name.startswith(KINDS) and not name.endswith('/') and '..' not in name:
                    path = Path(folder, name)
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(z.read(info))
                    names.add(name)
    names = sorted(name for name in names if name.startswith(('xmodel/', 'xanim/')))
    result = run(build('real', a.baseline, '-fsanitize=address'), 'use', folder, names=names)
    used = result.stdout.splitlines()
    wrong = [line for line in used if not line.endswith(' loaded')]
    print(f'{sum(n.startswith("xmodel/") for n in names)} models, {sum(n.startswith("xanim/") for n in names)} animations:',
          f'{len(used) - len(wrong)} loaded and read, {len(wrong)} not')
    print('\n'.join(wrong[:20]))
    for reason in sorted(set(re.findall(r'OUTSIDE: .*|AddressSanitizer: [a-z-]+', result.stderr))):
        print(f'{result.stderr.count(reason)} times {reason}')
    failed = bool(wrong) or len(used) != len(names) or not names
    if a.against:
        digests = []
        for name, revision in (('digest', None), ('digest-old', a.against)):
            exe = build(name, revision)
            first, second = (run(exe, 'digest', folder, names=names).stdout.splitlines() for _ in range(2))
            if first != second or len(first) != len(names):
                raise SystemExit(f'the digest of {name} is not steady')
            digests.append(first)
        new, old = digests
        different = [(x, y) for x, y in zip(old, new) if x != y]
        print(f'compared with {a.against}: {len(new)} files, {len(different) + abs(len(old) - len(new))} different')
        print('\n'.join(map(str, different[:20])))
        failed |= bool(different) or len(old) != len(new)
raise SystemExit(failed)
