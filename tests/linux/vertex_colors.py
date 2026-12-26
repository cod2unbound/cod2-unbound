#!/usr/bin/env python3
"""Exercise the Linux client's dynamic D3D9 uploads without a window or GPU."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compile-db', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
rows = json.loads(args.compile_db.read_text())
objects = []
for source in ('src/PC/gfx_d3d/rb_tess.c', 'src/Mac/DirectX_9/CColorConverter.c',
               'src/PC/gfx_d3d/rb_shade.c', 'tests/linux/vertex_colors.c'):
    # Use the actual per-file CMake options, and the upload unit's flags for the fixture.
    owner = source if source.startswith('src/') else 'src/PC/gfx_d3d/rb_shade.c'
    row = next(r for r in rows if r['file'].endswith('/' + owner))
    command = row.get('arguments') or shlex.split(row['command'])
    old_root = row['file'][:-len('/' + owner)]
    flags = [arg.replace(old_root, str(ROOT)) for arg in command[:command.index('-o')]
             if arg != '-c']
    obj = out / (Path(source).stem + '.o')
    subprocess.run([*flags, '-UNDEBUG', '-c', str(ROOT / source), '-o', str(obj)],
                   cwd=ROOT, check=True)
    objects.append(str(obj))

binary = out / 'vertex_colors'
# An uncached surface must never flush the batch or take the cached draw path here.
subprocess.run([flags[0], *objects, '-no-pie', '-Wl,--gc-sections',
                '-Wl,--wrap=RB_EndSurface', '-Wl,--wrap=RB_DrawTechnique',
                '-lm', '-o', str(binary)], check=True)
subprocess.run([str(binary)], cwd=out, check=True)
