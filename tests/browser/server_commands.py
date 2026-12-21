#!/usr/bin/env python3
"""Exercise the browser host's reliable command queue and snapshot writer in wasm32."""
import argparse
from pathlib import Path
import subprocess

from server_list import ROOT, functions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--cod2x', action='store_true')
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    flags = ['emcc', '-std=gnu11', '-O2', '-UNDEBUG', '-DWEB_BUILD=1', '-I.', '-Isrc',
             '-Isrc/headers', '-Wno-duplicate-decl-specifier', '-Isrc/web/seams', '-I' + str(out), '-sUSE_SDL=2']
    if args.cod2x:
        flags.append('-DCOD2_CODX=1')
    with (out / 'commands.h').open('w') as header:
        for path, name in [
            ('src/PC/universal/q_shared.c', 'I_CleanChar'),
            ('src/PC/qcommon/msg_mp.c', 'MSG_WriteReliableCommandToBuffer'),
            ('src/PC/server_mp/sv_main_mp.c', 'SV_AddServerCommand'),
            ('src/PC/server_mp/sv_snapshot_mp.c', 'SV_UpdateServerCommandsToClient'),
        ]:
            header.writelines(functions(flags, path, name))
    program = out / 'commands.js'
    subprocess.run([*flags, 'tests/browser/server_commands.c', '-o', str(program)],
                   cwd=ROOT, check=True)
    subprocess.run(['node', str(program)], check=True)


if __name__ == '__main__':
    main()
