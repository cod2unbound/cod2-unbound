#!/usr/bin/env python3
"""Drive the production server list build for Join Game > Favorites with controlled answers.

A favourite that has not answered yet is still listed by the Favorites view, with an
empty row. This compiles the Mac and Windows copy of UI_BuildServerDisplayList out of
the real source, with the sanitizers, and drives it the way a Refresh does: every row
is marked to be asked and its ping is reset, the list is built at once, the client then
asks every row that is still marked and has never answered (the rule of
CL_UpdateDirtyPings), the answers arrive, and the list is built again. Each case runs
in its own process, so a baseline shows every case that differs.
"""
import argparse, json, re, shlex, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--build', type=Path, default=ROOT / 'build-macos')
p.add_argument('--baseline')
a = p.parse_args()
out = a.build.resolve() / ('ui-favorites-baseline' if a.baseline else 'ui-favorites-tests')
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


def function(text, name):
    starts = [m.end() - 1 for m in re.finditer(r'^[^;\n]*\b' + name + r'\([^;{]*\)\s*\{', text, re.M)]
    return block(text, starts[0])


# The preprocessed text holds only the copy the Mac and Windows builds compile.
build = function(s, 'UI_BuildServerDisplayList')
helpers = ''.join('static void ' + name + '(int serverIndex' + (', int position' if name == 'UI_InsertServerAtPosition' else '')
                  + ')\n' + function(s, name) + '\n'
                  for name in ('UI_InsertServerAtPosition', 'UI_RemoveDuplicateFromFavorites', 'UI_BinaryInsertServer'))
dvars = sorted(set(re.findall(r'\bui_(?:browser\w+|netSource|joinGameType)\b', build)))

code = r'''#include "common_types.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
sharedUiInfo_t sharedUiInfo;
static uiInfo_t ui_info_storage;
static uiInfo_t *uiInfo = &ui_info_storage;
static int numclean;
static int ui_serverFilterType;
static const serverFilter_t serverFilters[2] = { { "EXE_ALL", "" }, { 0, 0 } };
'''
for name in dvars:
    code += f'static dvar_t state_{name}; static const dvar_t *{name} = &state_{name};\n'
code += r'''
/* The favourites the client keeps: what each row holds and what its server answers. */
#define SERVERS 4
static struct { int dirty, ping, clients, asked; int answer_ping, answer_clients; } row[SERVERS];
static int row_count;

static int LAN_GetServerCount(int source) { (void)source; return row_count; }
static int LAN_WaitServerResponse(int source) { (void)source; return 0; }
static int LAN_ServerIsDirty(int source, int n) { (void)source; return row[n].dirty; }
static int LAN_GetServerPing(int source, int n) { (void)source; return row[n].ping; }
static void LAN_MarkServerDirty(int source, int n, int dirty) {
    (void)source;
    if (n == -1) { for (int i = 0; i < SERVERS; i++) row[i].dirty = dirty; }
    else row[n].dirty = dirty;
}
static void LAN_GetServerInfo(int source, int n, char *buf, int len) { (void)source; snprintf(buf, len, "%d", n); }
static int LAN_CompareServers(int source, int key, int dir, int s1, int s2) { (void)source; (void)key; (void)dir; return s1 - s2; }
/* Every key reads as an ordinary pure dedicated server with room; "clients" from the row. */
static const char *Info_ValueForKey(const char *s, const char *key) {
    static char text[16];
    int n = atoi(s);
    if (!strcmp(key, "clients")) { snprintf(text, sizeof(text), "%d", row[n].clients); return text; }
    if (!strcmp(key, "addr")) return "127.0.0.1:28960";
    if (!strcmp(key, "sv_maxclients")) return "16";
    if (!strcmp(key, "pure") || !strcmp(key, "hw")) return "1";
    if (!strcmp(key, "gametype") || !strcmp(key, "game")) return "";
    return "0";
}
static const char *Dvar_GetString(const char *name) { (void)name; return "Welcome"; }
static void I_strncpyz(char *d, const char *s, int n) { snprintf(d, n, "%s", s); }
static int UI_JoinMatch(const char *info) { (void)info; return 1; } /* Empty search. */
static int I_strnicmp(const char *a, const char *b, int n) { return strncasecmp(a, b, n); }
static int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
static const char *UI_SafeTranslateString(const char *reference) { return reference; }
static int Com_sprintf(char *d, int n, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int r = vsnprintf(d, n, fmt, ap); va_end(ap); return r;
}
static void Menu_SetFeederSelection(displayContextDef_t *dc, menuDef_t *menu, int feeder, int index, const char *name) {
    (void)dc; (void)menu; (void)feeder; (void)index; (void)name;
}
static int UI_ServersQsortCompare(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
''' + helpers + r'''
static void build(qboolean force)
''' + build + r'''

/* What Refresh does before the first build (UI_StartServerRefresh(1)). */
static void refresh(void) {
    for (int i = 0; i < SERVERS; i++) { row[i].dirty = 1; row[i].ping = -1; row[i].asked = 0; }
    uiInfo->uiDC.realTime = 1000;
    sharedUiInfo.serverStatus.nextDisplayRefresh = 2000;
    build(1);
}
/* The client asks every row still marked and never answered, as CL_UpdateDirtyPings does. */
static void ask(void) {
    for (int i = 0; i < row_count; i++)
        if (row[i].dirty && row[i].ping == -1) { row[i].asked = 1; row[i].ping = 0; }
}
/* Asked servers answer (ping above 0) or time out: CL_GetPing then leaves ping 0 and the
 * ping slot's info, empty on a slot's first use. */
static void answers(void) {
    for (int i = 0; i < row_count; i++)
        if (row[i].asked) { row[i].ping = row[i].answer_ping; row[i].clients = row[i].answer_ping > 0 ? row[i].answer_clients : 0; }
}
/* The periodic build while the refresh runs, then the last one when it ends. */
static void later(void) { uiInfo->uiDC.realTime = 3000; build(0); build(2); }

static int listed(int n) {
    for (int i = 0; i < sharedUiInfo.serverStatus.numDisplayServers; i++)
        if (sharedUiInfo.serverStatus.displayServers[i] == n) return 1;
    return 0;
}
static int failed;
static void expect(int ok, const char *what) { if (!ok) { printf("  wrong: %s\n", what); failed = 1; } }

static void setup(int source, int show_empty) {
    sharedUiInfo.numJoinGameTypes = 1;
    sharedUiInfo.joinGameTypes[0].gameType = "All";
    sharedUiInfo.joinGameTypes[0].gameTypeName = "";
    sharedUiInfo.serverStatus.currentServer = -1;
    state_ui_netSource.current.integer = source;
    state_ui_browserShowEmpty.current.enabled = show_empty;
    state_ui_browserShowFull.current.enabled = 1;
    state_ui_browserShowPassword.current.enabled = 1;
    state_ui_browserShowNoPassword.current.enabled = 1;
    state_ui_browserMod.current.integer = -1;
    state_ui_browserFriendlyfire.current.integer = -1;
    state_ui_browserKillcam.current.integer = -1;
'''
if 'ui_browserShowPunkBuster' in dvars:
    code += '    state_ui_browserShowPunkBuster.current.integer = -1;\n'
code += r'''}

/* A new favourite (an empty row) beside an older one that had players at the last refresh;
 * "show empty servers" off. Both answer with players. */
static void new_favorite(void) {
    setup(2, 0);
    row_count = 2;
    row[0].clients = 3; row[0].answer_ping = 30; row[0].answer_clients = 2;
    row[1].clients = 0; row[1].answer_ping = 40; row[1].answer_clients = 5;
    refresh();
    expect(row[1].dirty, "the new favourite is still to be asked after the first build");
    ask();
    expect(row[1].asked, "the new favourite was asked");
    answers();
    later();
    expect(listed(0), "the older favourite is listed");
    expect(listed(1), "the new favourite is listed once it answers with players");
    expect(sharedUiInfo.serverStatus.numPlayersOnServers == 7, "players counted on both favourites");
}

/* Until a favourite answers, its row's player number is old or empty: the total leaves it out,
 * however often the list is built. */
static void total_before_answers(void) {
    setup(2, 1);
    row_count = 2;
    row[0].clients = 4; row[0].answer_ping = 30; row[0].answer_clients = 1;
    row[1].clients = 6; row[1].answer_ping = 0;
    refresh();
    expect(sharedUiInfo.serverStatus.numPlayersOnServers == 0, "no players counted before any answer");
    ask();
    uiInfo->uiDC.realTime = 3000;
    build(0); build(0);
    expect(sharedUiInfo.serverStatus.numPlayersOnServers == 0, "no players counted while servers are asked");
    answers();
    build(0); build(0); build(2);
    expect(sharedUiInfo.serverStatus.numPlayersOnServers == 1, "only the answering server's players counted, once");
    expect(listed(0) && listed(1), "both favourites listed with show empty on, as before");
}

/* A favourite that answers with nobody on it is still hidden when "show empty servers" is off. */
static void answered_empty(void) {
    setup(2, 0);
    row_count = 1;
    row[0].clients = 0; row[0].answer_ping = 25; row[0].answer_clients = 0;
    refresh(); ask(); answers(); later();
    expect(!listed(0), "an empty favourite is hidden");
    expect(!row[0].dirty, "and is done with");
    expect(sharedUiInfo.serverStatus.numPlayersOnServers == 0, "no players");
}

/* A favourite listed on its players from the last refresh answers with nobody on it now:
 * with "show empty servers" off it leaves the list. */
static void now_empty(void) {
    setup(2, 0);
    row_count = 1;
    row[0].clients = 5; row[0].answer_ping = 35; row[0].answer_clients = 0;
    refresh();
    ask(); answers(); later();
    expect(!listed(0), "a favourite that is empty now is hidden");
    expect(!row[0].dirty, "and is done with");
}

/* A favourite that never answers stays out of the list and out of the total. */
static void no_answer(void) {
    setup(2, 0);
    row_count = 1;
    row[0].clients = 9; row[0].answer_ping = 0;
    refresh();
    ask(); answers(); later();
    expect(!listed(0), "a silent favourite is hidden with show empty off");
    expect(sharedUiInfo.serverStatus.numPlayersOnServers == 0, "no players from a silent favourite");
}

/* The Internet list skips rows that have not answered and is unchanged. */
static void internet(void) {
    setup(1, 0);
    row_count = 2;
    row[0].clients = 0; row[0].answer_ping = 30; row[0].answer_clients = 0;
    row[1].clients = 0; row[1].answer_ping = 50; row[1].answer_clients = 3;
    refresh();
    expect(row[0].dirty && row[1].dirty, "unanswered Internet rows are left to be asked");
    ask(); answers(); later();
    expect(!listed(0) && listed(1), "only the server with players is listed");
    expect(!row[0].dirty && !row[1].dirty, "both are done with");
    expect(sharedUiInfo.serverStatus.numPlayersOnServers == 3, "players counted");
}

int main(int argc, char **argv) {
    const char *name = argc > 1 ? argv[1] : "";
    if (!strcmp(name, "new-favorite")) new_favorite();
    else if (!strcmp(name, "total-before-answers")) total_before_answers();
    else if (!strcmp(name, "answered-empty")) answered_empty();
    else if (!strcmp(name, "now-empty")) now_empty();
    else if (!strcmp(name, "no-answer")) no_answer();
    else if (!strcmp(name, "internet")) internet();
    else { printf("unknown case %s\n", name); return 2; }
    return failed;
}
'''
source = out / 'favorites.c'
source.write_text(code)
exe = out / 'favorites'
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
        for line in report[:4]:
            print('    ' + line.strip())
    else:
        print(f'pass {case}')
if failures:
    sys.exit(f'FAIL Join Game favourites list: {len(failures)} of {len(cases)} cases: {" ".join(failures)}')
print(f'PASS Join Game favourites list: {len(cases)} cases')
