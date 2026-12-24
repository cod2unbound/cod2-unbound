#!/usr/bin/env python3
"""Run the native sun rendering cases with the browser build's types and flags."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from entity_events import ROOT, compile_object, link

SKY = 'src/PC/gfx_d3d/rb_sky.c'
DVARS = 'src/PC/gfx_d3d/r_sky.c'
CASES = ('quad', 'sprite', 'visibility', 'query', 'covered', 'samples', 'flare', 'fade', 'commands')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        (out / 'sun_source.h').write_text(f'#include "{ROOT / SKY}"\n')
        (out / 'sun_dvar_source.h').write_text(f'#include "{ROOT / DVARS}"\n')
        cmd = compile_object(database, SKY, ROOT / 'tests/lp64/renderer/sun.c', out / 'sun.o')
        link(cmd, out, 'sun.js', 'sun.o')
        for case in CASES:
            print(f'Checking sun {case}', flush=True)
            subprocess.run(['node', 'sun.js', case], cwd=out, check=True)


if __name__ == '__main__':
    main()
