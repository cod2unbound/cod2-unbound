#!/usr/bin/env python3
"""Measure the Linux client's real frame limiter without rendering or game data.

Configure each edition with CMAKE_EXPORT_COMPILE_COMMANDS=ON. Run with
--compile-db BUILD/compile_commands.json --output OUT. Timing distributions
describe this machine only. Assertions check engine tick and wait semantics.
"""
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


def flags_for(source):
    for row in rows:
        if row['file'].endswith('/' + source):
            command = row.get('arguments') or shlex.split(row['command'])
            if '-DCOD2_LINUX_CLIENT=1' in command:
                old_root = row['file'][:-len('/' + source)]
                return [arg.replace(old_root, str(ROOT)) for arg in command[:command.index('-o')]
                        if arg != '-c']
    raise RuntimeError(f'missing Linux client command for {source}')


# Take the actual frame loop up to the point where simulation begins.
common = 'src/PC/qcommon/common.c'
source = (ROOT / common).read_text()
start = source.index('SetAnimCheck(com_animCheck->current.enabled);')
start = source.index('\n', start)
end = source.index('    Cbuf_Execute();', start)
loop = source[start:end]
assert 'Sys_WaitUntilMilliseconds(' in loop and 'MatchSummary_Frame(' in loop
(out / 'frame_loop.h').write_text(loop)
helpers = ''
if '-DCOD2_CODX=1' in flags_for(common):
    for file, function in [('cod2x_protocol.c', 'Cod2x_LimitedFPS'), ('cod2x_runtime.c', 'Cod2x_FrameFPS')]:
        source = (ROOT / 'src/PC/qcommon' / file).read_text()
        start = source.index('int ' + function + '(')
        helpers += source[start:source.index('\n}', start) + 2] + '\n'
(out / 'frame_helpers.h').write_text(helpers)

objects = []
for unit in ('src/unix/linux_system.c', 'src/Mac/Tools/MacWin32.c', 'src/PC/win32/win_shared.c',
             'tests/linux/frame_cap.c'):
    flags = flags_for(unit if unit.startswith('src/') else common)
    obj = out / (Path(unit).stem + '.o')
    subprocess.run([*flags, '-UNDEBUG', '-I', str(out), '-c', str(ROOT / unit), '-o', str(obj)],
                   cwd=ROOT, check=True)
    objects.append(str(obj))

binary = out / 'frame_cap'
subprocess.run([flags[0], *objects, '-no-pie', '-Wl,--gc-sections', '-Wl,--wrap=clock_nanosleep',
                '-Wl,--export-dynamic-symbol=MacFrameProbe_Wait', '-lm', '-ldl', '-pthread',
                '-o', str(binary)], check=True)
subprocess.run([str(binary)], cwd=out, check=True, timeout=60)
