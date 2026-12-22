#!/usr/bin/env python3
"""Load damaged and real image files through the production image loader.

The loader sources are compiled whole, with the engine's own flags, against a
stand-in device whose texture levels are blocks of exactly their size. Without
--data it runs built files, each damaged in one way, under AddressSanitizer.
With --data it takes every image out of the licensed archives into a temporary
folder outside the repository and loads them at two texture qualities; with
--against as well, it loads them with the loader of an older commit too and
compares every byte that reaches a texture. --baseline runs the damaged files
against an older commit instead.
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

SOURCES = ['src/PC/gfx_d3d/r_image_load_obj.c', 'src/PC/gfx_d3d/r_image_load_common.c',
           'src/PC/gfx_d3d/r_image_wavelet.c']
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
    files = [str(ROOT / 'tests/lp64/renderer/image_files.c')]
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
                if name.startswith('images/') and name.endswith('.iwi') and '..' not in name:
                    path = Path(folder, name)
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(z.read(info))
                    names.add(name[len('images/'):-len('.iwi')])
    names = sorted(names)
    failed = not names
    new = build('real', a.baseline, '-fsanitize=address')
    old = a.against and build('real-old', a.against)
    for quality in ('0', '2'):
        result = run(new, folder, quality, names=names)
        lines = result.stdout.splitlines()
        wrong = [line for line in lines if '\tloaded\t' not in line]
        print(f'texture quality {quality}: {len(names)} images, {len(lines) - len(wrong)} loaded, {len(wrong)} not')
        print(result.stderr[-2000:], end='')
        failed |= bool(wrong) or len(lines) != len(names) or result.returncode != 0
        if old:
            before = run(old, folder, quality, names=names).stdout.splitlines()
            different = [(x, y) for x, y in zip(before, lines) if x != y]
            print(f'compared with {a.against}: {len(different) + abs(len(before) - len(lines))} different')
            print('\n'.join(map(str, different[:20])))
            failed |= bool(different) or len(before) != len(lines)
raise SystemExit(failed)
