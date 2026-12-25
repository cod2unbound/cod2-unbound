/* server_list.py extracts the production menu, directory and status functions. */
#include "common_types.h"
#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static clientStatic_t cls;
static sharedUiInfo_t sharedUiInfo;
static uiInfo_t screen, *uiInfo = &screen;
static int numclean, ui_serverFilterType, valueindex;
static char value1[2][8192], reply[1024];
static const serverFilter_t serverFilters[] = {{"All", ""}, {"Test", "testmod"}};
static const serverStatusDvar_t serverStatusDvars[] = {
    {"sv_hostname", "Server Name", 0}, {"address", "IP Address", 0}, {0}
};

#define SETTING(name) static dvar_t name##_state, *name = &name##_state
SETTING(ui_netSource);
SETTING(ui_joinGameType);
SETTING(ui_browserShowEmpty);
SETTING(ui_browserShowFull);
SETTING(ui_browserShowPassword);
SETTING(ui_browserShowNoPassword);
SETTING(ui_browserShowPure);
SETTING(ui_browserShowDedicated);
SETTING(ui_browserMod);
SETTING(ui_browserFriendlyfire);
SETTING(ui_browserKillcam);
SETTING(ui_browserShowPunkBuster);

#define I_stricmp strcasecmp
#define I_strnicmp_core strncasecmp
#define I_strnicmp strncasecmp
#define Com_sprintf snprintf
#define Com_Error(...) abort()
#define Com_PumpMessageLoop() ((void)0)
#define Menu_SetFeederSelection(...) ((void)0)
static const char *message = "";
static const char *Dvar_GetString(const char *key) { return message; }
static const char *UI_SafeTranslateString(const char *key) { return "Multiplayer"; }
static const char *NET_AdrToString(netadr_t adr) { return "127.0.0.1"; }
static void I_strncpyz(char *out, const char *s, int n) { snprintf(out, n, "%s", s); }

static const char *va(const char *format, int n)
{
    static char buf[32];
    snprintf(buf, sizeof(buf), format, n);
    return buf;
}

static void Info_SetValueForKey(char *s, const char *key, const char *value)
{
    if (!*value)
        return;
    size_t used = strlen(s);
    int n = snprintf(s + used, 1024 - used, "\\%s\\%s", key, value);
    assert(n > 0 && n < 1024 - used);
}

static int LAN_GetServerStatus(char *address, char *out, int size)
{
    if (!out)
        return 0;
    I_strncpyz(out, reply, size);
    return 1;
}

/* Simulate fast replies to a full directory through the real slot scheduler. */
static clientConnection_t connection, *clc = &connection;
static ping_t cl_pinglist[16];
static int now, sent, starts[64];
static int Sys_Milliseconds(void) { return now; }
static int NET_CompareAdr(netadr_t a, netadr_t b) { return a.port == b.port; }

static void NET_OutOfBandPrint(int source, netadr_t adr, const char *request)
{
    assert(source == NS_CLIENT1 && !strcmp(request, "getinfo xxx"));
    assert(sent < 64 && adr.port == sent + 1);
    starts[sent++] = now;
}

static void CL_GetPing(int slot, char *buf, int size, int *time)
{
    ping_t *ping = &cl_pinglist[slot];
    assert(ping->start == now);
    cls.globalServers[ping->adr.port - 1].ping = *time = 1;
}

#if COD2_HOSTED
/* A profile may have been saved while a different mod was selected.
   Exercise the actual browser mode loader, including the fallback names. */
static int modeStringCount;
static char modeStrings[6][8];
static const char *String_Alloc(const char *text)
{
    assert(modeStringCount < 6);
    I_strncpyz(modeStrings[modeStringCount], text, sizeof(modeStrings[0]));
    return modeStrings[modeStringCount++];
}

static int FS_GetFileList(const char *path, const char *ext, int flags, char *out, int size)
{
    static const char modes[] = "_shared.gsc\0dm.gsc\0tdm.gsc\0ctf.gsc\0sd.gsc\0hq.gsc";
    assert(size >= sizeof(modes));
    memcpy(out, modes, sizeof(modes));
    return 6;
}

#define GetMenuBuffer(...) NULL
#define Com_Parse(...) ""
#define Com_Printf(...) ((void)0)
#define Dvar_SetInt(setting, value) ((setting)->current.integer = (value))
#endif

#if COD2_HOSTED
static int previewIndex = -1;
static void UI_FeederSelection(float feeder, int index)
{
    assert(feeder == 2.0f);
    previewIndex = index;
}
#endif
#include "server_list_source.h"

#if COD2_HOSTED
static void check_saved_filter(void)
{
    const int saved[] = {0, 1, 5, 6, 31};
    for (int i = 0; i < 5; ++i) {
        modeStringCount = 0;
        ui_joinGameType->current.integer = saved[i];
        UI_GetGameTypesList();
        assert(sharedUiInfo.numJoinGameTypes == 6);
        assert(ui_joinGameType->current.integer == (saved[i] < 6 ? saved[i] : 0));
        assert(!strcmp(sharedUiInfo.joinGameTypes[0].gameTypeName, ""));
    }
    puts("PASS saved Join Server filter and fallback to All");
}
#endif

static void check_refresh(void)
{
    cls.numglobalservers = 64;
    for (int i = 0; i < 64; ++i) {
        cls.globalServers[i].adr.port = i + 1;
        cls.globalServers[i].dirty = 1;
        cls.globalServers[i].ping = -1;
    }
    /* Cross unsigned clock rollover while an entire batch is waiting. */
    for (now = -500; CL_UpdateDirtyPings_f(1); now += 10)
        assert(now < 3000);
    assert(sent == 64 && starts[15] == -500);
#if COD2_HOSTED
    for (int i = 28; i < sent; ++i)
        assert(starts[i] - starts[i - 28] >= 1050);
#else
    assert(starts[63] == -470);
#endif
    memset(&cls, 0, sizeof(cls));
    puts("PASS 64 server refresh, slot timing and completion");
}

static const struct {
    const char *name, *mode, *fields;
    int count, ping;
} servers[] = {
    {"Alpine", "dm",  "\\pure\\1\\hw\\2\\pb\\12962304", 0, 110},
    {"Beacon", "tdm", "\\pure\\1\\hw\\2\\ff\\1\\kc\\1\\voice\\1\\pb\\0", 4, 75},
    {"Cedar",  "ctf", "\\pure\\1\\hw\\2\\pswrd\\1\\pb\\12962305\\ff\\2", 2, 35},
    {"Dune",   "sd",  "\\pure\\1\\hw\\5\\mod\\1\\game\\testmod\\kc\\1\\ff\\3", 1, 150},
    {"Elm",    "hq",  "\\pure\\0\\hw\\2\\voice\\1\\pb\\1", 2, 55},
};

/* The original servers send the whole integer around a one-byte setting. Join stops at a 1 here. */
static void check_punkbuster(int i)
{
    int on = servers[i].name[0] == 'C' || servers[i].name[0] == 'E';
    char info[1024];
    LAN_GetServerInfo(1, i, info, sizeof(info));
    assert(LAN_GetServerPunkBuster(1, i) == on);
    assert(atoi(Info_ValueForKey(info, "pb")) == on);
}

static void check_roster(int i)
{
    const char *name = servers[i].name;
    serverStatusInfo_t *info = &sharedUiInfo.serverStatusInfo;
    snprintf(reply, sizeof(reply), "\\sv_hostname\\%s\\mapname\\mp_toujane\\", name);
    for (int j = 0; j < servers[i].count; ++j) {
        size_t used = strlen(reply);
        snprintf(reply + used, sizeof(reply) - used, "\\%d %d \"%s%d\"", 10 + j, 26 + j, name, j + 1);
    }
    /* CL_ServerStatusResponse terminates the last player line, even for an empty list. */
    strcat(reply, "\\");
    assert(UI_GetServerStatusInfo("127.0.0.1", info));
    assert(!strcmp(info->lines[0][3], name));
    assert(info->numLines == 5 + servers[i].count);
    assert(!strcmp(info->lines[4][3], "@EXE_SV_INFO_NAME"));
    for (int j = 0; j < servers[i].count; ++j) {
        char expected[64];
        snprintf(expected, sizeof(expected), "\"%s%d\"", name, j + 1);
        const char **row = info->lines[5 + j];
        assert(!strcmp(row[0], va("%d", j)));
        assert(!strcmp(row[1], va("%d", 10 + j)));
        assert(!strcmp(row[2], va("%d", 26 + j)));
        assert(!strcmp(row[3], expected));
        printf("%s %s %s %s\n", row[0], row[1], row[2], row[3]);
    }
}

/* Bits 0 to 4 correspond to the fixture order. Check ping order independently. */
static unsigned displayed(void)
{
    serverStatus_t *status = &sharedUiInfo.serverStatus;
    status->currentServer = -1;
    UI_BuildServerDisplayList(1);
    assert(status->numPlayersOnServers == 9);
    unsigned mask = 0;
    int ping = -1;
    for (int j = 0; j < status->numDisplayServers; ++j) {
        int i = status->displayServers[j];
        assert(i >= 0 && i < 5 && servers[i].ping > ping);
        ping = servers[i].ping;
        mask |= 1u << i;
    }
    return mask;
}

int main(void)
{
    check_refresh();
#if COD2_HOSTED
    check_saved_filter();
#endif
    ui_netSource->current.integer = 1;
    sharedUiInfo.serverStatus.sortKey = 10;
    sharedUiInfo.joinGameTypes[0].gameTypeName = "";
    cls.numglobalservers = 5;
    for (int i = 0; i < 5; ++i) {
        char info[512];
        snprintf(info, sizeof(info), "\\hostname\\%s\\gametype\\%s\\clients\\%d\\sv_maxclients\\4%s",
                 servers[i].name, servers[i].mode, servers[i].count, servers[i].fields);
        CL_SetServerInfo(&cls.globalServers[i], info, servers[i].ping);
        check_punkbuster(i);
#if COD2_HOSTED
        assert(!strcmp(sharedUiInfo.joinGameTypes[i + 1].gameType, servers[i].mode));
        assert(!strcmp(sharedUiInfo.joinGameTypes[i + 1].gameTypeName, servers[i].mode));
#else
        sharedUiInfo.joinGameTypes[i + 1].gameTypeName = servers[i].mode;
        sharedUiInfo.joinGameTypes[i + 1].gameType = servers[i].mode;
#endif
        check_roster(i);
    }
    sharedUiInfo.numJoinGameTypes = 6; /* All and the five above */
    /* Each mask lists the servers allowed by one setting in isolation.
       Intersect masks to check the engine's result for a combination. */
    enum { ALPINE = 1, BEACON = 2, CEDAR = 4, DUNE = 8, ELM = 16, ALL = 31 };
    const struct {
        dvar_t *setting;
        int initial, first, last;
        unsigned masks[5];
    } filters[] = {
        {ui_browserShowEmpty, 1, 0, 1, {ALL ^ ALPINE, ALL}},
        {ui_browserShowFull, 1, 0, 1, {ALL ^ BEACON, ALL}},
        {ui_browserShowPassword, 1, 0, 1, {ALL ^ CEDAR, ALL}},
        {ui_browserShowNoPassword, 1, 0, 1, {CEDAR, ALL}},
        {ui_browserShowPure, 1, 0, 1, {ALL, ALL ^ ELM}},
        {ui_browserShowDedicated, 0, 0, 1, {ALL, ALL ^ DUNE}},
        {ui_browserMod, -1, -1, 1, {ALL, ALL ^ DUNE, DUNE}},
        {ui_browserFriendlyfire, -1, -1, 3, {ALL, ALPINE | ELM, BEACON, CEDAR, DUNE}},
        {ui_browserKillcam, -1, -1, 1, {ALL, ALPINE | CEDAR | ELM, BEACON | DUNE}},
        {ui_browserShowPunkBuster, -1, -1, 1, {ALL, ALPINE | BEACON | DUNE, CEDAR | ELM}},
    };
    const int filterCount = sizeof(filters) / sizeof(filters[0]);
    int combinations = 1;
    for (int i = 0; i < filterCount; ++i) {
        filters[i].setting->current.integer = filters[i].initial;
        combinations *= filters[i].last - filters[i].first + 1;
    }
    assert(combinations == 8640);
#if COD2_HOSTED
    /* One directory answer, two outstanding pings. A timeout is still an
       address, and a late answer must go through the ordinary filters. */
    serverStatus_t *status = &sharedUiInfo.serverStatus;
    cls.numglobalservers = 7;
    cls.globalServers[5].ping = -1;
    cls.globalServers[6].ping = 0;
    status->currentServer = -1;
    /* RefreshServers starts before the asynchronous list arrives. The first
       frame after handoff should display it even with outstanding pings. */
    uiInfo->uiDC.realTime = 1000;
    cls.waitglobalserverresponse = 1;
    UI_BuildServerDisplayList(1);
    assert(status->numDisplayServers == 0);
    cls.waitglobalserverresponse = 0;
    uiInfo->uiDC.realTime += 16;
    UI_BuildServerDisplayList(0);
    assert(status->numDisplayServers == 6 && status->numPlayersOnServers == 9);
    assert(status->displayServers[4] == 5 && status->displayServers[5] == 6);
    assert(LAN_ServerIsDirty(1, 5) && LAN_ServerIsDirty(1, 6));
    status->currentServer = 4;
    status->sortDir = 1;
    qsort(status->displayServers, 6, sizeof(int), UI_ServersQsortCompare);
    assert(status->displayServers[4] == 5 && status->displayServers[5] == 6);
    status->sortDir = 0;
    UI_BuildServerDisplayList(2);
    assert(status->numDisplayServers == 6 && status->numPlayersOnServers == 9);
    CL_SetServerInfo(&cls.globalServers[5], "\\hostname\\Late\\pure\\1\\clients\\2\\sv_maxclients\\4", 1);
    UI_BuildServerDisplayList(2);
    assert(status->currentServer == 0 && status->displayServers[0] == 5 && previewIndex == 0);
    assert(status->numDisplayServers == 6 && status->numPlayersOnServers == 11);
    status->currentServer = 5;
    CL_SetServerInfo(&cls.globalServers[6], "\\hostname\\Filtered\\pure\\0\\clients\\1", 8);
    UI_BuildServerDisplayList(2);
    UI_BuildServerDisplayList(2);
    assert(status->currentServer == -1 && status->numDisplayServers == 5);
    assert(status->numPlayersOnServers == 12 && !LAN_ServerIsDirty(1, 6));
    cls.numglobalservers = 5;
    puts("PASS unanswered addresses, late replies, selection, filtering and totals");
#endif
    assert(displayed() == (ALL ^ ELM));
    printf("Fallback %s\n", sharedUiInfo.serverStatus.motd);
    assert(!strcmp(sharedUiInfo.serverStatus.motd, "Multiplayer - 1.3"));
    message = "Directory notice";
    assert(displayed() == (ALL ^ ELM) && !strcmp(sharedUiInfo.serverStatus.motd, message));
    for (int i = 0; i < 5; ++i) {
        ui_joinGameType->current.integer = i + 1;
        assert(displayed() == (i == 4 ? 0u : (1u << i)));
    }
    ui_joinGameType->current.integer = 0;
    ui_serverFilterType = 1;
    assert(displayed() == DUNE);
    ui_serverFilterType = 0;
    for (int n = 0; n < combinations; ++n) {
        int value = n;
        unsigned expected = ALL;
        for (int i = 0; i < filterCount; ++i) {
            int choices = filters[i].last - filters[i].first + 1;
            int option = value % choices;
            value /= choices;
            filters[i].setting->current.integer = filters[i].first + option;
            expected &= filters[i].masks[option];
        }
        assert(!value);
        unsigned actual = displayed();
        if (actual != expected) {
            fprintf(stderr, "Filter combination %d expected mask %u, got %u\n", n, expected, actual);
            return 1;
        }
    }
    puts("PASS 8640 filter combinations, 5 game types, mod directory and 5 rosters");
}
