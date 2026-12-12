#!/usr/bin/env python3
"""Drive the production Join Server game-type filter with an out-of-range index.

Extracts the game-type block of UI_BuildServerDisplayList from the preprocessed
source and wraps it in a fixture, the same way browser_filter.py extracts the
PunkBuster block. An index outside the join game-type list (a saved setting or
the console can leave one there) must behave like "All" and must not read past
the array.
"""
import argparse, subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--out', type=Path, default=ROOT / 'build-linux/ui-jointype-tests')
a = p.parse_args()
out = a.out.resolve()
out.mkdir(parents=True, exist_ok=True)

path = 'src/PC/ui_mp/ui_main_mp.c'
pre = ['gcc', '-w', '-I', 'src/PC', '-I', 'src/headers', '-I', 'src', '-x', 'c', '-E', '-P']
raw = (ROOT / path).read_bytes()
s = subprocess.run([*pre, '-'], input=raw, cwd=ROOT, capture_output=True, check=True).stdout.decode()

start = s.index('int joinGTIdx = (ui_joinGameType)->current.integer;')
end = s.index('if (ui_serverFilterType > 0)', start)
end = s.rfind('}', start, end)
fragment = s[start:end]

code = '''#include <stdio.h>
#include <string.h>

typedef struct dvar_s { struct { int integer; } current; } dvar_t;
typedef struct { const char *gameType; const char *gameTypeName; } gameTypeInfo;
typedef struct { int numJoinGameTypes; gameTypeInfo joinGameTypes[32]; } sharedUi_t;

static dvar_t join_type_state;
static const dvar_t *ui_joinGameType = &join_type_state;
static sharedUi_t sharedUiInfo;
static const char *server_gametype = "tdm";

static const char *Info_ValueForKey(const char *s, const char *key)
{
    return strcmp(key, "gametype") ? "" : server_gametype;
}

static int I_stricmp(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a;
        int cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;
        if (ca != cb) return ca - cb;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static int accepts(void)
{
    char info_buf[1] = {0};
''' + fragment + '''
    return 1;
reject:
    return 0;
}

static void reset(void)
{
    int i;
    memset(&sharedUiInfo, 0, sizeof(sharedUiInfo));
    joined_count();
    for (i = 0; i < 32; i++) {
        sharedUiInfo.joinGameTypes[i].gameType = "gt";
        sharedUiInfo.joinGameTypes[i].gameTypeName = "Name";
    }
    sharedUiInfo.joinGameTypes[0].gameType = "All";
    sharedUiInfo.joinGameTypes[0].gameTypeName = "";
}
'''

# reset() is written after accepts(); define the counter helper before it.
code = code.replace('joined_count();', 'sharedUiInfo.numJoinGameTypes = 32;')
code = code.replace('static void reset(void)', 'static void reset(void)', 1)

code += '''
int main(void)
{
    reset();

    join_type_state.current.integer = 0;             /* All */
    server_gametype = "tdm";
    if (!accepts()) { puts("FAIL: All must accept any game type"); return 1; }

    join_type_state.current.integer = 2;             /* a real game type */
    server_gametype = "gt";
    if (!accepts()) { puts("FAIL: matching game type was rejected"); return 1; }
    server_gametype = "ctf";
    if (accepts()) { puts("FAIL: a server with another game type was accepted"); return 1; }

    join_type_state.current.integer = 32;            /* one past the last entry */
    server_gametype = "ctf";
    if (!accepts()) { puts("FAIL: an index one past the list was not treated as All"); return 1; }

    join_type_state.current.integer = 4096;          /* far outside the array */
    if (!accepts()) { puts("FAIL: a large out-of-range index was not treated as All"); return 1; }

    join_type_state.current.integer = -1;
    if (!accepts()) { puts("FAIL: a negative index was not treated as All"); return 1; }

    puts("PASS out-of-range join game-type filter is treated as All");
    return 0;
}
'''

source = out / 'join_gametype_filter.c'
source.write_text(code)
exe = out / 'join_gametype_filter'
flags = ['gcc', '-w', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
         '-I', 'src/PC', '-I', 'src/headers', '-I', 'src']
subprocess.run([*flags, str(source), '-o', str(exe)], cwd=ROOT, check=True)
subprocess.run([str(exe)], cwd=ROOT, check=True)
