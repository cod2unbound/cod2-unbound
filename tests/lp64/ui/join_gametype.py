#!/usr/bin/env python3
"""Drive the production Join Server game-type filter and the menu code that reads a list by a setting.

Settings such as ui_joinGametype are saved and accept any non-negative number, so a
value past the end of the list can come from a config file or the console. This
compiles, out of the real source and with the sanitizers, the server list's game-type
filter (both copies), the Join Server Game Type header, the game-type label owner draw
and its width, and both copies of map list selection, then drives each with values inside and
outside the list. Each case runs in its own process, so a baseline shows every case
that reads past a list.
"""
import argparse, json, re, shlex, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--build', type=Path, default=ROOT / 'build-macos')
p.add_argument('--baseline')
a = p.parse_args()
out = a.build.resolve() / ('ui-join-gametype-baseline' if a.baseline else 'ui-join-gametype-tests')
out.mkdir(exist_ok=True)
e = next(e for e in json.loads((a.build / 'compile_commands.json').read_text()) if e['file'].endswith('ui_main_mp.c'))
flags = shlex.split(e['command']); flags = flags[:flags.index('-o')]
flags = [f for f in flags if f != '-DNDEBUG'] + ['-UNDEBUG', '-w', '-fsanitize=address,undefined',
                                                 '-fno-sanitize-recover=all', '-fno-omit-frame-pointer']
path = 'src/PC/ui_mp/ui_main_mp.c'
raw = (subprocess.check_output(['git', 'show', a.baseline + ':' + path], cwd=ROOT) if a.baseline
       else (ROOT / path).read_bytes()).decode()
s = subprocess.run([*flags, '-E', '-P', '-x', 'c', '-'], input=raw.encode(), cwd=ROOT,
                   capture_output=True, check=True).stdout.decode()


def block(text, at):
    """The brace-balanced block that opens at text[at] == '{'."""
    assert text[at] == '{', text[at:at + 40]
    depth = 0
    for token in re.finditer(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]', text[at:]):
        if token[0] == '{':
            depth += 1
        elif token[0] == '}':
            depth -= 1
            if not depth:
                return text[at:at + token.end()]
    raise ValueError(text[at:at + 80])


def function(text, name, nth=0):
    starts = [m.end() - 1 for m in re.finditer(r'^[^;\n]*\b' + name + r'\([^;{]*\)\s*\{', text, re.M)]
    return block(text, starts[nth])


def enclosing(body, marker):
    """The innermost block of body that holds the first marker and starts before it."""
    at = body.index(marker)
    return block(body, body.rfind('{', 0, at))


# Take the second filter from its actual location in this revision. Older
# revisions kept it inline. The current branch includes a hosted seam.
native_filter = enclosing(function(s, 'UI_BuildServerDisplayList'), 'ui_joinGameType')
include = '#include "ui_main_mp/03.inc"'
if include in raw:
    seam = 'src/web/seams/ui_main_mp/03.inc'
    text = (subprocess.check_output(['git', 'show', a.baseline + ':' + seam], cwd=ROOT, text=True)
            if a.baseline else (ROOT / seam).read_text())
    raw = raw.replace(include, text)
copies = [m.end() - 1 for m in re.finditer(r'^static void[^;\n]*\bUI_BuildServerDisplayList\(qboolean force\)\s*\{', raw, re.M)]
assert len(copies) == 2, f'expected two UI_BuildServerDisplayList copies, found {len(copies)}'
browser_filter = enclosing(block(raw, copies[1]), 'ui_joinGameType')
assert '#' not in browser_filter, browser_filter
owner_draw = function(s, 'UI_OwnerDraw')
header = block(owner_draw, owner_draw.index('{', owner_draw.index('case 253:')))
label = block(owner_draw, owner_draw.index('{', owner_draw.index('case 205:')))
width_fn = function(s, 'UI_OwnerDrawWidth')
width = width_fn[width_fn.index('case 0xcd:'):width_fn.index('case 0xdc:')]


def map_selection(body):
    return block(body, body.index('{', body.index('if (feederID == 4.0f)')))


feeder = map_selection(function(s, 'UI_FeederSelection'))
browser_feeder = map_selection(function(raw, 'UI_FeederSelection', 1))

code = r'''#include "common_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
sharedUiInfo_t sharedUiInfo;
static dvar_t join_state, gametype_state, net_map_state, map_state;
static const dvar_t *ui_joinGameType = &join_state, *ui_gametype = &gametype_state;
static const dvar_t *ui_currentNetMap = &net_map_state, *ui_currentMap = &map_state;
static const char *drawn;
static int stopped;
static void Dvar_SetInt(const dvar_t *dvar, int value) { ((dvar_t *)dvar)->current.integer = value; }
static const char *UI_SafeTranslateString(const char *reference) { return reference; }
static void UI_DrawText(const char *text, int maxChars, FontHandle font, float x, float y, int horzAlign,
                        int vertAlign, float scale, const vec_t *color, int style) { drawn = text; }
static const char *Info_ValueForKey(const char *s, const char *key) { return strcmp(key, "gametype") ? "" : s; }
static int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
static e_status CIN_StopCinematic(int handle) { stopped = handle; return (e_status)0; }
static int native_filter(const char *info_buf) {
''' + native_filter + r'''
    return 1;
reject:
    return 0;
}
static int browser_filter(const char *info_buf) {
''' + browser_filter + r'''
    return 1;
reject:
    return 0;
}
static void header(void) {
    float rect[6] = {0}; FontHandle font = 0; float scale = 1; vec_t color[4] = {0}; int textStyle = 0;
    const char *text;
''' + header + r'''
}
static void label(void) {
    float rect[6] = {0}; FontHandle font = 0; float scale = 1; vec_t color[4] = {0}; int textStyle = 0;
    const char *text;
''' + label + r'''
}
static const char *label_width(void) {
    const char *s = NULL;
    switch (0xcd) {
''' + width + r'''
    }
    return s;
}
static void feeder(int index) {
''' + feeder + r'''
}
static void browser_feeder(int index) {
''' + browser_feeder + r'''
}

static const char *join_types[][2] = {
    {"All", ""}, {"ctf", "MPUI_CAPTURE_THE_FLAG"}, {"dm", "MPUI_DEATHMATCH"}, {"hq", "MPUI_HEADQUARTERS"},
    {"sd", "MPUI_SEARCH_AND_DESTROY"}, {"tdm", "MPUI_TEAM_DEATHMATCH"},
};

static void setup(void) {
    int i;
    /* As UI_GetGameTypesList leaves it in a fresh game: All first, the rest of the 32 entries never written. */
    sharedUiInfo.numJoinGameTypes = 6;
    for (i = 0; i < 6; i++) {
        sharedUiInfo.joinGameTypes[i].gameType = join_types[i][0];
        sharedUiInfo.joinGameTypes[i].gameTypeName = join_types[i][1];
    }
    sharedUiInfo.numGameTypes = 5;
    for (i = 0; i < 5; i++) {
        sharedUiInfo.gameTypes[i].gameType = join_types[i + 1][0];
        sharedUiInfo.gameTypes[i].gameTypeName = join_types[i + 1][1];
    }
    /* Three maps, as UI_LoadArenas leaves them: cinematics stopped, all shown. */
    sharedUiInfo.mapCount = 3;
    for (i = 0; i < 3; i++) {
        sharedUiInfo.mapList[i].cinematic = -1;
        sharedUiInfo.mapList[i].active = 1;
    }
}

static int failed;
static void expect(int ok, const char *what) {
    if (!ok) { printf("  wrong: %s\n", what); failed = 1; }
}

/* Join Server: the filter runs with the setting as given, then the header draws. */
static void join(int value, const char *server, int accepted, const char *shown, int after) {
    join_state.current.integer = value;
    expect(native_filter(server) == accepted, "native filter result");
    expect(browser_filter(server) == accepted, "browser filter result");
    expect(join_state.current.integer == value, "the filter left the setting alone");
    drawn = NULL;
    header();
    expect(drawn && !strcmp(drawn, shown), "header text");
    expect(join_state.current.integer == after, "setting after the header");
    expect(native_filter(server) == accepted, "native filter after the header");
}

/* The header alone, as it draws when Join Server opens with the setting already saved. */
static void header_only(int value, const char *shown, int after) {
    join_state.current.integer = value;
    drawn = NULL;
    header();
    expect(drawn && !strcmp(drawn, shown), "header text");
    expect(join_state.current.integer == after, "setting after the header");
}

/* The game-type label owner draw and its width. */
static void game_type_label(int value, const char *shown, const char *measured) {
    const char *s;
    gametype_state.current.integer = value;
    drawn = NULL;
    label();
    expect(drawn && !strcmp(drawn, shown), "label text");
    s = label_width();
    expect(s && !strcmp(s, measured), "label width text");
    expect(gametype_state.current.integer == value, "label left the setting alone");
}

/* Selecting a map in the Create Server list stops the old map's preview cinematic. */
static void select_map(void (*select_fn)(int), int value, int cinematic, int expect_stopped) {
    if (value >= 0 && value < 3)
        sharedUiInfo.mapList[value].cinematic = cinematic;
    net_map_state.current.integer = value;
    stopped = -100;
    map_state.current.integer = -1;
    select_fn(1);
    expect(stopped == expect_stopped, "cinematic stopped");
    if (value >= 0 && value < 3)
        expect(sharedUiInfo.mapList[value].cinematic == (cinematic >= 0 ? -1 : cinematic), "cinematic cleared");
    expect(net_map_state.current.integer == 1 && map_state.current.integer == 1, "selected map");
}

static void map_selection(int value, int cinematic, int expect_stopped) {
    select_map(feeder, value, cinematic, expect_stopped);
    select_map(browser_feeder, value, cinematic, expect_stopped);
}

int main(int argc, char **argv) {
    const char *name = argc > 1 ? argv[1] : "";
    setup();
    if (!strcmp(name, "join-all")) join(0, "sd", 1, "EXE_ALL", 0);
    else if (!strcmp(name, "join-match")) join(5, "tdm", 1, "MPUI_TEAM_DEATHMATCH", 5);
    else if (!strcmp(name, "join-nomatch")) join(5, "sd", 0, "MPUI_TEAM_DEATHMATCH", 5);
    else if (!strcmp(name, "join-first")) join(1, "ctf", 1, "MPUI_CAPTURE_THE_FLAG", 1);
    else if (!strcmp(name, "join-count")) join(6, "sd", 1, "EXE_ALL", 0);
    else if (!strcmp(name, "join-unwritten")) join(31, "sd", 1, "EXE_ALL", 0);
    else if (!strcmp(name, "join-past-array")) join(32, "sd", 1, "EXE_ALL", 0);
    else if (!strcmp(name, "join-large")) join(0x7fffffff, "sd", 1, "EXE_ALL", 0);
    else if (!strcmp(name, "join-negative")) join(-1, "sd", 1, "EXE_ALL", 0);
    else if (!strcmp(name, "header-last")) header_only(5, "MPUI_TEAM_DEATHMATCH", 5);
    else if (!strcmp(name, "header-count")) header_only(6, "EXE_ALL", 0);
    else if (!strcmp(name, "header-large")) header_only(0x7fffffff, "EXE_ALL", 0);
    else if (!strcmp(name, "label-valid")) game_type_label(3, "MPUI_SEARCH_AND_DESTROY", "MPUI_SEARCH_AND_DESTROY");
    else if (!strcmp(name, "label-count")) game_type_label(5, "EXE_ALL", "");
    else if (!strcmp(name, "label-large")) game_type_label(0x7fffffff, "EXE_ALL", "");
    else if (!strcmp(name, "map-valid")) map_selection(2, 7, 7);
    else if (!strcmp(name, "map-no-cinematic")) map_selection(0, -1, -100);
    else if (!strcmp(name, "map-count")) map_selection(3, 0, -100);
    else if (!strcmp(name, "map-large")) map_selection(0x7fffffff, 0, -100);
    else { printf("unknown case %s\n", name); return 2; }
    return failed;
}
'''
source = out / 'join_gametype.c'
source.write_text(code)
exe = out / 'join_gametype'
subprocess.run([*flags, str(source), '-o', str(exe)], cwd=ROOT, check=True)
cases = re.findall(r'!strcmp\(name, "([\w-]+)"\)', code)
failures = []
for case in cases:
    result = subprocess.run([str(exe), case], capture_output=True, text=True,
                            env={'ASAN_OPTIONS': 'detect_leaks=0', 'PATH': '/usr/bin:/bin'})
    report = [line for line in (result.stdout + result.stderr).splitlines()
              if 'runtime error' in line or 'ERROR: AddressSanitizer' in line or line.startswith('  wrong:')]
    if result.returncode:
        failures.append(case)
        print(f'FAIL {case} (exit {result.returncode})')
        for line in report[:3]:
            print('    ' + line.strip())
    else:
        print(f'pass {case}')
if failures:
    sys.exit(f'FAIL Join Server game type and map list bounds: {len(failures)} of {len(cases)} cases: {" ".join(failures)}')
print(f'PASS Join Server game type and map list bounds: {len(cases)} cases')
