#!/usr/bin/env python3
"""Build a standalone server menu check from the active native or wasm32 functions."""
import argparse
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def functions(flags, source, names):
    text = subprocess.check_output([*flags, '-E', '-P', source], cwd=ROOT, text=True)
    for name in names.split():
        # These top-level definitions close at column zero in both builds.
        signature = re.search(r'^[\w *]+\b' + name + r'\([^;{]*\)\s*\{', text, re.M)
        if not signature:
            raise ValueError(f'{source}: missing {name}')
        # UI_DrawConnectScreen also closes its final labelled block at column zero.
        end = re.search(r'^}(?:\n})*$', text[signature.end():], re.M)
        if not end:
            raise ValueError(f'{source}: unterminated {name}')
        yield text[signature.start():signature.end() + end.end()] + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--wasm', action='store_true')
    parser.add_argument('--cod2x', action='store_true')
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    flags = ['emcc' if args.wasm else 'cc', '-std=gnu11', '-O1', '-UNDEBUG',
             '-Isrc', '-Isrc/headers', '-Isrc/web/seams', '-I' + str(out),
             '-Wno-duplicate-decl-specifier', '-Wno-deprecated-non-prototype']
    if not args.wasm:
        flags.append('-DCOD2_X64=1')
    if args.cod2x:
        flags.append('-DCOD2_CODX=1')
    client = 'src/PC/client_mp/cl_main_mp.c'
    if args.wasm:
        # The linker does not check the size of an extern against a byte array.
        source = subprocess.check_output([*flags, '-E', '-P', client], cwd=ROOT, text=True)
        declaration, = re.findall(r'^extern ping_t cl_pinglist\[\d+\];', source, re.M)
        subprocess.run([*flags, '-x', 'c', '-fsyntax-only', '-'], cwd=ROOT, check=True,
                       input='#include "build/web_gen/bss.c"\n' + declaration + '\n', text=True)
    ui = 'src/PC/ui_mp/ui_main_mp.c'
    with (out / 'server_list_source.h').open('w') as header:
        for path, names in [
            (client, 'Host_TakeServerPing CL_UpdateDirtyPings_f' if args.wasm else 'CL_UpdateDirtyPings_f'),
            ('src/PC/universal/q_shared.c', 'Info_ValueForKey'),
            ('src/PC/client_mp/cl_main_pc_mp.c', 'CL_SetServerInfo'),
            (ui, 'UI_GetMapDisplayName'),
            ('src/PC/client_mp/cl_ui_mp.c',
             'LAN_GetServerCount LAN_WaitServerResponse LAN_GetServerInfo LAN_GetServerPing '
             'LAN_MarkServerDirty LAN_ServerIsDirty LAN_CompareHostname LAN_CompareServers'),
            (ui, 'UI_ServersQsortCompare UI_InsertServerAtPosition UI_RemoveDuplicateFromFavorites '
             'UI_BinaryInsertServer UI_BuildServerDisplayList UI_AddServerStatusDvarRows UI_GetServerStatusInfo'),
        ]:
            header.writelines(functions(flags, path, names))
    with (out / 'connect_screen_source.h').open('w') as header:
        header.writelines(functions(flags, ui, 'UI_DrawConnectScreen'))
    if args.wasm:
        flags += ['-sSINGLE_FILE=1', '-sWASM_ASYNC_COMPILATION=0', '-sASSERTIONS=1']
    else:
        flags += ['-fsanitize=address,undefined']
    for test in ('server_list', 'connect_screen'):
        exe = out / (test + '.js' if args.wasm else test)
        subprocess.run([*flags, f'tests/browser/{test}.c', '-o', exe], cwd=ROOT, check=True)
        subprocess.run(['node', exe] if args.wasm else [exe], check=True)


if __name__ == '__main__':
    main()
