#!/usr/bin/env python3
"""Check wasm32 muzzle tag pointers and the world transform of a weapon attachment."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from entity_events import ROOT, compile_object, link


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    fx = 'src/PC/EffectsCore/FxUtil.c'
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        sources = (fx, 'src/PC/universal/com_math.c', 'build/web_gen/data.c')
        objects = []
        for source in sources:
            obj = out / (Path(source).stem + '.o')
            compile_object(database, source, ROOT / source, obj)
            objects.append(obj.name)
        cmd = compile_object(database, fx, ROOT / 'tests/browser/fx_attachment.c', out / 'test.o')
        link(cmd, out, 'attachment.js', 'test.o', *objects)
        subprocess.run(['node', 'attachment.js'], cwd=out, check=True)


if __name__ == '__main__':
    main()
