#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static game_hudelem_t g_hudelems[1024];
static level_locals_t level;
static char values[256][1024];
static int sends, warnings;
const char *SV_GetConfigstringConst(int index) { return values[index-0x51e]; }
void SV_SetConfigstring(int index, const char *s)
{
    assert(index > 0x51e && index <= 0x51e + 255 && *s && strlen(s) < sizeof(values[0]));
    strcpy(values[index-0x51e], s);
    ++sends;
}
void Com_Printf(const char *format, ...) { (void)format; ++warnings; }
#include "PC/game_mp/g_cod2x_hud147.inc"

static void show(int slot, const char *s)
{
    game_hudelem_t *hud = &g_hudelems[slot];
    hud->elem.type = HE_TYPE_TEXT;
    hud->elem.duration = hud->elem.text = 0;
    HudSetMessage147(hud, 1, s);
}

int main(void)
{
    G_ResetHudStrings147(0);
    strcpy(values[1], "KEY");
    show(0, "KEY\x15one");
    show(1, "KEY\x15one");
    assert(sends == 1 && g_hudelems[1].elem.text == 2);
    show(0, "KEY\x15One");
    assert(sends == 2 && g_hudelems[0].elem.text == 3);
    show(0, "KEY\x15two");
    assert(sends == 3 && !strcmp(values[2], "KEY\x15one") && !strcmp(values[3], "KEY\x15two"));
    for (int i = 0; i < 29; ++i) {
        char value[64];
        snprintf(value, sizeof(value), "KEY\x15%d", i);
        show(0, value);
    }
    assert(sends == 32 && !values[4][0]);
    show(0, "KEY\x15waiting");
    show(0, "KEY\x15newest");
    show(2, "KEY\x15other");
    assert(!g_hudelems[0].elem.text && hudStrings147.pending == 2);
    memset(&g_hudelems[2], 0, sizeof(g_hudelems[2]));
    g_hudelems[2].elem.type = HE_TYPE_TEXT;
    level.time = 31;
    G_FlushHudStrings147();
    assert(sends == 32);
    ++level.time;
    G_FlushHudStrings147();
    assert(sends == 33 && !strcmp(values[3], "KEY\x15newest") && !hudStrings147.pending);
    assert(!g_hudelems[2].elem.text && !warnings);

    memset(g_hudelems, 0, sizeof(g_hudelems));
    G_ResetHudStrings147(1);
    show(3, "KEY\x15" "again");
    assert(g_hudelems[3].elem.text < 4 && !values[4][0]);
    memset(g_hudelems, 0, sizeof(g_hudelems));
    memset(values+2, 0, sizeof(values)-2*sizeof(values[0]));
    G_ResetHudStrings147(0);
    for (int i = 0; i < 65; ++i) {
        char large[1024];
        snprintf(large, sizeof(large), "KEY\x15%01019d", i);
        level.time += 40;
        show(i, large);
    }
    assert(hudStrings147.bytes == 65536 && warnings == 1 && g_hudelems[64].elem.text == 1);
    assert(!strcmp(values[1], "KEY"));
    puts("PASS shared HUD text, case, reuse, burst, refill, stale slot, restart and byte budget");
}
