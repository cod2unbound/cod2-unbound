#!/usr/bin/env python3
"""Check spectator instructions, chat, fonts and the FPS overlay with a wasm32 compile database."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from entity_events import ROOT, compile_object, link

DRAW = 'src/PC/cgame_mp/cg_draw_mp.c'
PLACEMENT = 'src/PC/client_mp/screen_placement_mp.c'
UI = 'src/PC/ui_mp/ui_main_mp.c'
TEXT = 'src/PC/qcommon/cod2x_text.c'


def check_messages(database, out):
    # Capture the chat material before the renderer applies screen placement.
    (out / 'hud_source.h').write_text(f'#include "{ROOT / DRAW}"\n')
    (out / 'draw_adapter.h').write_text("""
void CL_DrawStretchPic(float x, float y, float w, float h, int horz, int vert,
                       float s1, float t1, float s2, float t2,
                       const vec_t *color, MaterialHandle material)
{
    R_AddCmdDrawStretchPic(x, y, w, h, s1, t1, s2, t2, color, material);
}
""")
    source = out / 'spectator.c'
    source.write_text(f"""#include <stdlib.h>
#define main hud_main
#include "{ROOT / 'tests/hud/hud.c'}"
#undef main

static dvar_t chat_height, chat_time, chat_position;
const dvar_t *cg_chatHeight = &chat_height;
const dvar_t *cg_chatTime = &chat_time;
const dvar_t *cg_hudChatPosition = &chat_position;

void CL_LookupColor(int code, vec_t *color)
{{
    CHECK(0); /* The test line has no color code. */
}}

static void chat_bar(void)
{{
    static struct Material bar;
    vec2_t position = {{ 4, 150 }};
    chat_position.current.vector = position;
    chat_height.current.integer = 1;
    chat_time.current.integer = 1000;
    cgs->media.teamStatusBar = &bar;
    cgs->teamChatPos = 1;
    cgs->teamChatMsgTimes[0] = cg->time;
    strcpy(cgs->teamChatMsgs[0], "Ready");
    CG_DrawChatMessages();
    CHECK(picture_count == 1);
    CHECK(pictures[0].material == &bar);
    CHECK(text_count == 1 && !strcmp(texts[0].text, "Ready"));
}}

int main(void)
{{
    reset();
    spectator_gates();
    reset();
    spectator_bindings();
    reset();
    spectator_layout();
    reset();
    chat_bar();
    return failures != 0;
}}
""")
    cmd = compile_object(database, DRAW, source, out / 'spectator.o')
    compile_object(database, PLACEMENT, ROOT / PLACEMENT, out / 'placement.o')
    objects = ['spectator.o', 'placement.o']
    if any(Path(row['file']).resolve() == ROOT / TEXT for row in database):
        compile_object(database, TEXT, ROOT / TEXT, out / 'text.o')
        objects.append('text.o')
    link(cmd, out, 'spectator.js', *objects)
    subprocess.run(['node', 'spectator.js'], cwd=out, check=True)
    print('PASS spectator instructions, bindings and layout')


def check_fonts(database, out):
    cmd = compile_object(database, UI, ROOT / UI, out / 'ui.o')
    compile_object(database, UI, ROOT / 'tests/browser/spectator_font.c', out / 'font.o')
    link(cmd, out, 'font.js', 'font.o', 'ui.o')
    subprocess.run(['node', 'font.js'], cwd=out, check=True)


def check_fps(database, out):
    cmd = compile_object(database, DRAW, ROOT / 'tests/browser/fps_overlay.c', out / 'fps.o')
    link(cmd, out, 'fps.js', 'fps.o')
    subprocess.run(['node', 'fps.js'], cwd=out, check=True)


def check_icons(database, out):
    players = 'src/PC/cgame_mp/cg_players_mp.c'
    spectator = 'src/PC/cgame_mp/cg_cod2x_spectator.c'
    cmd = compile_object(database, players, ROOT / 'tests/browser/head_icons.c', out / 'icons.o')
    objects = ['icons.o']
    if any(Path(row['file']).resolve() == ROOT / spectator for row in database):
        compile_object(database, spectator, ROOT / spectator, out / 'controls.o')
        objects.append('controls.o')
    if '-DCOD2_CODX_147=1' in cmd:
        data = 'src/PC/client_mp/cl_cod2x_data147.c'
        compile_object(database, data, ROOT / data, out / 'data.o')
        objects.append('data.o')
    link(cmd, out, 'icons.js', *objects)
    subprocess.run(['node', 'icons.js'], cwd=out, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    with tempfile.TemporaryDirectory() as tmp:
        check_fps(database, Path(tmp))
        check_messages(database, Path(tmp))
        check_fonts(database, Path(tmp))
        check_icons(database, Path(tmp))


if __name__ == '__main__':
    main()
