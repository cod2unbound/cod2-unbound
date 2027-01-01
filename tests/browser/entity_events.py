#!/usr/bin/env python3
"""Check client events and recurring effects on the host with a browser build's compiler settings."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/audio'))
from output import extract_function

DRIVER = 'src/PC/win32/snd_driver.c'
EVENTS = 'src/PC/cgame_mp/cg_event_mp.c'
CLIENT = 'src/PC/cgame_mp/cg_main_mp.c'
ENTITIES = 'src/PC/cgame_mp/cg_ents_mp.c'
SCRIPT = 'src/PC/game_mp/g_scr_main_mp.c'
MATH = 'src/PC/universal/com_math.c'
CASES = ('oriented-fx', 'perspective', 'local-actions', 'reload-start', 'reload-end',
         'rechamber', 'quake', 'obituary-icons', 'obituary-message', 'controls')


def compile_command(database, path):
    # The recording reader compiles some of these files too. Only the game's own command counts.
    commands = ((r, list(r['arguments']) if 'arguments' in r else shlex.split(r['command']))
                for r in database if Path(r['file']).resolve() == ROOT / path)
    (row, cmd), = ((r, c) for r, c in commands if 'CMakeFiles/cod2.dir/' in c[c.index('-o') + 1])
    if Path(cmd[0]).stem != 'emcc':
        raise ValueError(f'Expected an Emscripten build for {path}')
    return row, cmd


def compile_object(database, path, source, output):
    row, cmd = compile_command(database, path)
    cmd[cmd.index(row['file'])] = str(source)
    cmd[cmd.index('-o') + 1] = str(output)
    # Keep CMake's working directory for relative include response files.
    cmd.extend(['-UNDEBUG', '-I' + str(output.parent)])
    subprocess.run(cmd, cwd=row['directory'], check=True)
    return cmd


def link(cmd, out, program, *objects):
    threads = ['-pthread'] if '-pthread' in cmd else []
    subprocess.run([cmd[0], '-O3', '-flto', *threads, *objects,
                    '-sENVIRONMENT=node', '-sEXIT_RUNTIME=1', '-sASSERTIONS=1',
                    '-o', program], cwd=out, check=True)


def zoom_timing(database, out):
    # Exercise the loader immediately after config parsing, without game assets.
    loader = 'src/PC/bgame/bg_weapons_load_obj.c'
    source = (ROOT / loader).read_text()
    parsed = source.index('return weapDef;', source.index('if (!ParseConfigStringToStruct('))
    start = source.index('\n#if', parsed)
    end = source.index('\n#endif', start) + len('\n#endif')
    (out / 'zoom_fields.inc').write_text(source[start:end])
    cmd = compile_object(database, loader, ROOT / 'tests/browser/zoom_timing.c', out / 'zoom.o')
    link(cmd, out, 'zoom.js', 'zoom.o')
    subprocess.run(['node', 'zoom.js'], cwd=out, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        zoom_timing(database, out)
        # Reuse the Mac test's stubs, inputs and assertions with the wasm32 layout.
        (out / 'events_source.h').write_text(f'#include "{ROOT / EVENTS}"\n')
        cod2x = '-DCOD2_CODX=1' in compile_command(database, EVENTS)[1]
        if cod2x:
            # Preprocess with the server's own flags, including response files.
            # The two releases define different filters in this translation unit.
            row, cmd = compile_command(database, 'src/PC/server_mp/cod2x_server.c')
            target = cmd.index('-o')
            del cmd[target:target + 2]
            cmd.remove('-c')
            text = subprocess.run([*cmd, '-E', '-P'], cwd=row['directory'], check=True,
                                  capture_output=True, text=True).stdout
            if '-DCOD2_CODX_147=1' in cmd:
                code = '#include "PC/qcommon/cod2x_text147.h"\n'
            else:
                code = extract_function(text, 'SV_Cod2xIsStyleCode') + '\n'
            (out / 'events_text.h').write_text(code + extract_function(text, 'SV_Cod2xStripTextCodes'))
        cmd = compile_object(database, EVENTS, ROOT / 'tests/camera/events.c', out / 'events.o')
        compile_object(database, MATH, ROOT / MATH, out / 'math.o')
        link(cmd, out, 'events.js', 'events.o', 'math.o')
        for case in CASES + ('obituary-cod2x',) * cod2x:
            subprocess.run(['node', 'events.js', case], cwd=out, check=True)

        cmd = compile_object(database, CLIENT, ROOT / CLIENT, out / 'client.o')
        compile_object(database, CLIENT, ROOT / 'tests/browser/local_sound.c', out / 'sound.o')
        link(cmd, out, 'sound.js', 'client.o', 'sound.o')
        subprocess.run(['node', 'sound.js'], cwd=out, check=True)

        body = extract_function((ROOT / DRIVER).read_text(), 'SND_StartAlias3DSample')
        (out / 'sample_body.h').write_text(body + '\n')
        cmd = compile_object(database, DRIVER, ROOT / 'tests/browser/spatial_duration.c', out / 'duration.o')
        link(cmd, out, 'duration.js', 'duration.o')
        subprocess.run(['node', 'duration.js'], cwd=out, check=True)

        cmd = compile_object(database, ENTITIES, ROOT / 'tests/camera/looped_fx.c', out / 'looped.o')
        link(cmd, out, 'looped.js', 'looped.o')
        subprocess.run(['node', 'looped.js'], cwd=out, check=True)

        spawn = 'src/PC/game_mp/g_spawn_mp.c'
        utils = 'src/PC/game_mp/g_utils_mp.c'
        compile_object(database, spawn, ROOT / spawn, out / 'spawn.o')
        compile_object(database, utils, ROOT / utils, out / 'utils.o')
        compile_object(database, spawn, ROOT / 'tests/browser/entity_transforms.c', out / 'transforms.o')
        cmd = compile_object(database, SCRIPT, ROOT / SCRIPT, out / 'script.o')
        compile_object(database, SCRIPT, ROOT / 'tests/browser/looped_fx_host.c', out / 'host.o')
        link(cmd, out, 'transforms.js', 'spawn.o', 'utils.o', 'script.o', 'transforms.o')
        subprocess.run(['node', 'transforms.js'], cwd=out, check=True)

        link(cmd, out, 'host.js', 'script.o', 'host.o')
        subprocess.run(['node', 'host.js'], cwd=out, check=True)


if __name__ == '__main__':
    main()
