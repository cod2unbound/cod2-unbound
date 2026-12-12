#!/usr/bin/env python3
"""Run the native entity event cases with a browser build's compiler settings."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
EVENTS = 'src/PC/cgame_mp/cg_event_mp.c'
MATH = 'src/PC/universal/com_math.c'
CASES = ('oriented-fx', 'perspective', 'local-actions', 'reload-start', 'reload-end',
         'rechamber', 'quake', 'obituary-icons', 'obituary-message', 'controls')


def compile_object(database, path, source, output):
    row, = (r for r in database if Path(r['file']).resolve() == ROOT / path)
    cmd = list(row['arguments']) if 'arguments' in row else shlex.split(row['command'])
    if Path(cmd[0]).stem != 'emcc':
        raise ValueError(f'Expected an Emscripten build for {path}')
    cmd[cmd.index(row['file'])] = str(source)
    cmd[cmd.index('-o') + 1] = str(output)
    # Keep CMake's working directory for relative include response files.
    cmd.extend(['-UNDEBUG', '-I' + str(output.parent)])
    subprocess.run(cmd, cwd=row['directory'], check=True)
    return cmd


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        # Reuse the Mac test's stubs, inputs and assertions with the wasm32 layout.
        (out / 'events_source.h').write_text(f'#include "{ROOT / EVENTS}"\n')
        cmd = compile_object(database, EVENTS, ROOT / 'tests/camera/events.c', out / 'events.o')
        compile_object(database, MATH, ROOT / MATH, out / 'math.o')
        threads = ['-pthread'] if '-pthread' in cmd else []
        subprocess.run([cmd[0], '-O3', '-flto', *threads, 'events.o', 'math.o',
                        '-sENVIRONMENT=node', '-sEXIT_RUNTIME=1', '-sASSERTIONS=1',
                        '-o', 'events.js'], cwd=out, check=True)
        for case in CASES:
            subprocess.run(['node', 'events.js', case], cwd=out, check=True)


if __name__ == '__main__':
    main()
