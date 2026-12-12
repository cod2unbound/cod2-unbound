#!/usr/bin/env python3
"""Check spectator instructions and font selection with a wasm32 compile database."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from entity_events import ROOT, compile_object, link

DRAW = 'src/PC/cgame_mp/cg_draw_mp.c'
PLACEMENT = 'src/PC/client_mp/screen_placement_mp.c'
UI = 'src/PC/ui_mp/ui_main_mp.c'


def check_messages(database, out):
    # Reuse the Mac localization, binding and layout checks. Only the unrelated
    # reticle cases need the native draw adapter.
    (out / 'hud_source.h').write_text(f'#include "{ROOT / DRAW}"\n')
    (out / 'draw_adapter.h').touch()
    source = out / 'spectator.c'
    source.write_text(f"""#include <stdlib.h>
#define main hud_main
#include "{ROOT / 'tests/hud/hud.c'}"
#undef main
int main(void)
{{
    reset();
    spectator_gates();
    reset();
    spectator_bindings();
    reset();
    spectator_layout();
    return failures != 0;
}}
""")
    cmd = compile_object(database, DRAW, source, out / 'spectator.o')
    compile_object(database, PLACEMENT, ROOT / PLACEMENT, out / 'placement.o')
    link(cmd, out, 'spectator.js', 'spectator.o', 'placement.o')
    subprocess.run(['node', 'spectator.js'], cwd=out, check=True)
    print('PASS spectator instructions, bindings and layout')


def check_fonts(database, out):
    cmd = compile_object(database, UI, ROOT / UI, out / 'ui.o')
    compile_object(database, UI, ROOT / 'tests/browser/spectator_font.c', out / 'font.o')
    link(cmd, out, 'font.js', 'font.o', 'ui.o')
    subprocess.run(['node', 'font.js'], cwd=out, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    with tempfile.TemporaryDirectory() as tmp:
        check_messages(database, Path(tmp))
        check_fonts(database, Path(tmp))


if __name__ == '__main__':
    main()
