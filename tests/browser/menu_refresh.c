/* Capture the actual Join Server commands and menu callbacks without a network. */
#include "common_types.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uiInfo_t screen, *uiInfo = &screen;
static sharedUiInfo_t sharedUiInfo;
static menuDef_t menu, *focused;
static qboolean g_editingField;
static dvar_t source, warnings;
static const dvar_t *ui_netSource = &source, *loc_warnings = &warnings, *loc_warningsAsErrors = &warnings;
static char errorString[1024], command[128], lastName[64], lastValue[128];
static const char *MonthAbbrev[12] = {"JAN"};
static const char *protocol = "";
static int lookups, resets, dirty, waiting;
static char drawn[128];

static const char *SEH_StringEd_GetString(const char *s)
{
    ++lookups;
    if (!strcmp(s, "EXE_REFRESHTIME")) return "Time &&1";
    if (!strcmp(s, "EXE_WAITINGFORMASTERSERVERRESPONSE")) return "Waiting";
    if (!strcmp(s, "EXE_GETTINGINFOFORSERVERS")) return "Info for &&1 servers";
    return !strcmp(s, "JAN") ? "Jan" : NULL;
}

static const char *va(const char *format, ...)
{
    static char buf[128];
    va_list ap;
    va_start(ap, format);
    vsnprintf(buf, sizeof(buf), format, ap);
    va_end(ap);
    return buf;
}

static void Dvar_SetStringByName(const char *name, const char *value)
{
    snprintf(lastName, sizeof(lastName), "%s", name);
    snprintf(lastValue, sizeof(lastValue), "%s", value);
}

static void Com_RealTime(qtime_t *t)
{
    *t = (qtime_t){.tm_year = 126, .tm_mday = 2, .tm_hour = 8, .tm_min = 5};
}

#define Menu_GetFocused(dc) focused
#define Com_Error(...) abort()
#define Com_Printf(...) abort()
#define I_strncat(...) abort()
#define LAN_GetServerCount(s) 7
#define LAN_ResetPings(s) (++resets)
#define LAN_MarkServerDirty(s, i, v) (++dirty)
#define Dvar_GetVariantString(name) (!strcmp(name, "debug_protocol") ? protocol : lastValue)
#define Cbuf_ExecuteText(mode, text) snprintf(command, sizeof(command), "%s", text)

#include "menu_refresh_source.h"

#define LAN_WaitServerResponse(src) waiting
#define UI_DrawText(label, ...) snprintf(drawn, sizeof(drawn), "%s", label)
#define I_strncpyz(dest, src, size) snprintf(dest, size, "%s", src)

static void drawRefresh(void)
{
    const char *text;
    vec_t color[] = {1, 1, 1, 1};
    drawn[0] = 0;
#include "refresh_label.h"
}

static void checkRefresh(int src, int full, const char *expected)
{
    command[0] = 0;
    resets = dirty = 0;
    source.current.integer = src;
    screen.uiDC.realTime = 500;
    sharedUiInfo.serverStatus.numDisplayServers = 3;
    UI_StartServerRefresh(full);
    assert(!strcmp(command, expected));
    assert(!strcmp(lastName, va("ui_lastServerRefresh_%d", src)));
    assert(!strcmp(lastValue, "Jan 2, 2026   8:05"));
    assert(resets == 1 && dirty == full);
    assert(sharedUiInfo.serverStatus.refreshActive);
    assert(sharedUiInfo.serverStatus.refreshtime == (full && src ? 5500 : 1500));
    assert(sharedUiInfo.serverStatus.numDisplayServers == (full ? 0 : 3));
    if (full)
        assert(sharedUiInfo.serverStatus.serverCount == 7);
}

int main(void)
{
    checkRefresh(0, 1, "localservers\n");
    checkRefresh(1, 1, "globalservers 0 118 full empty\n");
    checkRefresh(2, 1, "");
    checkRefresh(1, 0, "");
    protocol = "120";
    checkRefresh(1, 1, "globalservers 0 120 full empty\n");

    waiting = 1;
    drawRefresh();
    assert(!strcmp(drawn, "Waiting"));
    waiting = 0;
    drawRefresh();
    assert(!strcmp(drawn, "Info for 7 servers"));
    sharedUiInfo.serverStatus.refreshActive = 0;
    drawRefresh();
    assert(!strcmp(drawn, "Time Jan 2, 2026   8:05"));

    lookups = 0;
    assert(!strcmp(UI_SafeTranslateString("\025JAN"), "JAN") && !lookups);
    assert(!strcmp(UI_SafeTranslateString("JAN"), "Jan") && lookups == 1);

    ItemKeyHandler tail = {.key = 13};
    ItemKeyHandler head = {.key = 9, .next = (intptr_t)&tail};
    assert(!UI_CheckExecKey(13));
    focused = &menu;
    for (int key = 0; key < 256; ++key)
        assert(!UI_CheckExecKey(key));
    menu.onKey = &head;
    for (int key = 0; key < 256; ++key)
        assert(UI_CheckExecKey(key) == (key == 9 || key == 13));
    g_editingField = 1;
    assert(UI_CheckExecKey('a'));
    puts("Join Server refresh, literal labels and menu key routing passed");
    return 0;
}
