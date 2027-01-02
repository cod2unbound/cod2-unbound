#include "common_types.h"
#include "cod2x.h"
#include "cod2x_features.h"
#include "cod2x_http.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#if defined(COD2_CODX_147) && COD2_CODX_147
static clientStatic_t cls;
static clientConnection_t downloadPeer;
static int stopSent, startResult;
static int NetHardening_ValidDownloadName(const char *s, int iwd)
{
    return iwd && !strncmp(s,"main/",5) && !strstr(s,"..");
}
static void CL_AddReliableCommand(const char *s)
{
    assert(!strcmp(s,"stopdl"));
    ++downloadPeer.reliableSequence;
    ++stopSent;
}
static int CL_Cod2xDirectDownload(const char *file, const char *remote)
{
    char url[256];
    assert(!strcmp(file,"main/zpam411.0001.iwd") && !strcmp(remote,"main/zpam411.iwd"));
    if (!Cod2x_ZpamDirectURL(remote,1,url,sizeof(url)))
        return 0;
    strcpy(cls.downloadName,url);
    cls.wwwDlInProgress = startResult;
    cls.wwwDlDisconnected = 0;
    if (!startResult) Cod2x_ZpamDirectEnd(0);
    return startResult;
}
#include "PC/client_mp/cl_cod2x_zpam147.inc"

static void testDownloadOrder(void)
{
    clientConnection_t *peer = &downloadPeer;
    strcpy(peer->downloadTempName,"main/zpam411.0001.iwd.tmp");
    CL_RememberDownload("main/zpam411.0001.iwd","main/zpam411.iwd");
    assert(!Cod2x_ZpamDirectActive() && !stopSent);
    startResult = 1;
    peer->demoplaying = 1;
    assert(!CL_ZpamAlternative147(peer,0,0));
    peer->demoplaying = 0;
    assert(CL_ZpamAlternative147(peer,0,0) && !CL_ZpamRedirect147() && stopSent == 1);
    assert(CL_SkippingDownload147(peer));
    peer->reliableAcknowledge = peer->reliableSequence;
    assert(!CL_SkippingDownload147(peer));
    Cod2x_ZpamDirectEnd(0);
    cls.wwwDlInProgress = 0;
    assert(!CL_ZpamAlternative147(peer,0,0));
    Cod2x_ZpamJoined();
    assert(CL_ZpamAlternative147(peer,0,1) && stopSent == 1);
    Cod2x_ZpamJoined();
    cls.wwwDlDisconnected = 1;
    strcpy(cls.downloadName,"server");
    startResult = 0;
    assert(!CL_ZpamAlternative147(peer,1,0) && !strcmp(cls.downloadName,"server") && cls.wwwDlDisconnected);
    Cod2x_ZpamJoined();
    startResult = 1;
    assert(CL_ZpamAlternative147(peer,1,0) && CL_ZpamRedirect147() && cls.wwwDlDisconnected && stopSent == 1);
    Cod2x_ZpamJoined();
    CL_ForgetDownload147();
    assert(!CL_ZpamAlternative147(peer,1,0));
}

#endif
static dvar_t variables[32];
static char stringValues[32][2048];
static uint64_t serviceTicks;
static int failHttpStart, httpStarts, udpSends, resolveUpdate;
static int variableCount, argc, setterCalls;
static int stateLogs, stateDebugLogs, legacyNotices, versionNotices;
static char stateMessage[128];
static char *argv[3];
static struct { const char *name; void (*function)(void); } commands[4];
static int commandCount;

const dvar_t *Dvar_FindVar(const char *name)
{
    int i;
    for (i = 0; i < variableCount; ++i)
        if (!strcmp(variables[i].name, name))
            return &variables[i];
    return NULL;
}

const char *Dvar_GetString(const char *name)
{
    const dvar_t *var = Dvar_FindVar(name);
    return var && var->current.string ? var->current.string : "";
}

static dvar_t *add(const char *name, unsigned short flags, byte type)
{
    dvar_t *var = (dvar_t *)Dvar_FindVar(name);
    if (!var) {
        assert(variableCount < 32);
        var = &variables[variableCount++];
    }
    var->name = name;
    var->flags = flags;
    var->type = type;
    return var;
}

const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags)
{
    dvar_t *var = add(name, flags, 5);
    var->current.integer = value;
    var->domain.integer.min = min;
    var->domain.integer.max = max;
    return var;
}

const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags)
{
    dvar_t *var = add(name, flags, 0);
    var->current.enabled = value;
    return var;
}

const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, unsigned short flags)
{
    dvar_t *var = add(name, flags, 1);
    (void)min;
    (void)max;
    var->current.value = value;
    return var;
}

const dvar_t *Dvar_RegisterString(const char *name, const char *value, unsigned short flags)
{
    dvar_t *var = add(name, flags, 7);
    var->current.string = value;
    return var;
}

/* CoD2x's increase/decrease set the value internally, without the console's source checks. */
void Dvar_SetInt(const dvar_t *var, int value)
{
    ++setterCalls;
    if (((dvar_t *)var)->current.integer != value)
        ((dvar_t *)var)->modified = 1;
    ((dvar_t *)var)->current.integer = value;
}

void Dvar_SetFloat(const dvar_t *var, float value)
{
    ++setterCalls;
    ((dvar_t *)var)->current.value = value;
}

void Dvar_SetBool(const dvar_t *var, unsigned char value)
{
    ((dvar_t *)var)->current.enabled = value;
}

void Dvar_SetString(const dvar_t *var, const char *value)
{
    size_t index = (size_t)(var - variables);
    assert(index < 32);
    snprintf(stringValues[index], sizeof(stringValues[index]), "%s", value);
    ((dvar_t *)var)->current.string = stringValues[index];
}

void Cmd_AddCommand(const char *name, void (*function)(void))
{
    assert(commandCount < 4);
    commands[commandCount].name = name;
    commands[commandCount++].function = function;
}

int Cmd_Argc(void) { return argc; }
char *Cmd_Argv(int i) { return i < argc ? argv[i] : ""; }
void Com_Printf(const char *format, ...)
{
    if (strstr(format, "Changes turned off")) ++legacyNotices;
    if (strstr(format, "Changes turned on")) ++versionNotices;
}
static int errorCount;
static char lastError[1024], openedURL[256];
void Com_Error(int code, const char *format, ...)
{
    va_list args;
    (void)code;
    ++errorCount;
    va_start(args, format);
    vsnprintf(lastError, sizeof(lastError), format, args);
    va_end(args);
}
void Sys_OpenURL(const char *url, int activate)
{
    assert(activate);
    snprintf(openedURL, sizeof(openedURL), "%s", url);
}
char *Info_ValueForKey(const char *s, const char *key)
{
    return !strcmp(key, "sv_hideServerIp") && !strcmp(s, "\\sv_hideServerIp\\1") ? (char *)"1" : (char *)"";
}
#if defined(COD2_CODX_147) && COD2_CODX_147
static int listenRevision;
int Cod2x_ServerGameVersion(void) { return listenRevision; }
#endif
static int serverRevision = 6;
int Cod2x_GameVersion(void) { return serverRevision; }
/* The revision this build runs as. The text codes are tested as the build that has them (7);
   one block below checks that a build running as 1.4.6.8 reads none. */
static int buildRevision = 7;
int Cod2x_HostRevision(void) { return buildRevision; }
void Cod2x_PoseInit(void) {}
static int radarInitializations, radarFrames;
void CG_Cod2xRadarInit(void) { ++radarInitializations; }
void CG_Cod2xRadarFrame(void) { ++radarFrames; }
void CG_Cod2xSpectatorInit(void) {}
void CG_Cod2xSpectatorReset(void) {}
/* vMix and the update check's links to the client, the platform and the network: none here. */
void Cod2x_VmixInit(void) {}
void Cod2x_VmixFrame(int clientState) { (void)clientState; }
cg_t cgArray[1];
void CL_Cod2xCDKeyHash(char hash[34]) { hash[0] = '\0'; }
void Sys_Cod2xMachineHistory(Cod2xMachineHistory *out) { memset(out, 0, sizeof(*out)); }
void Sys_Cod2xMachineHistoryClear(void) {}
void Cod2x_Log(const char *format, ...)
{
    if (strncmp(format, "Client state changed", 20)) return;
    va_list args; va_start(args, format);
    vsnprintf(stateMessage, sizeof(stateMessage), format, args); va_end(args);
    ++stateLogs;
}
void Com_DPrintf(const char *format, ...)
{ if (!strncmp(format, "Client state changed", 20)) ++stateDebugLogs; }
int Sys_Milliseconds(void) { return (int)(uint32_t)serviceTicks; }
uint64_t Cod2x_Milliseconds64(void) { return serviceTicks; }
void Cod2x_HttpFrameFor(Cod2xHttpDone done) { (void)done; }
const char *NET_AdrToString(netadr_t a) { (void)a; return ""; }
qboolean NET_StringToAdr(const char *s, netadr_t *a) { (void)s; memset(a, 0, sizeof(*a)); a->type = NA_IP; return resolveUpdate; }
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b) { (void)a, (void)b; return 0; }
Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t adr, const char *data) { (void)sock, (void)adr, (void)data; ++udpSends; return 1; }
#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_news147.h"
#include "PC/qcommon/cod2x_json.h"
#endif
static Cod2xHttpDone updateDone;
static void *updateContext;
int Cod2x_HttpStart(const Cod2xHttpRequest *request, Cod2xHttpDone done, void *context)
{
    (void)request;
    ++httpStarts;
    updateDone = done;
    updateContext = context;
    return !failHttpStart;
}

static void execute(const char *cmd, const char *a, const char *b)
{
    int i;
    argv[0] = (char *)cmd; argv[1] = (char *)a; argv[2] = (char *)b;
    argc = b ? 3 : a ? 2 : 1;
    for (i = 0; i < commandCount; ++i)
        if (!strcmp(commands[i].name, cmd)) {
            commands[i].function();
            return;
        }
    assert(0);
}

#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_text147.h"

static void testNames(void)
{
    short feed[] = {0x0aff,0x0bb0,0x0c00,0x07c3,0x07a9,0x132d,0x112d,0x12ff,0x0741};
    assert(Cod2x_KillfeedWidth(feed, 9) == 5);
    assert(Cod2x_KillfeedWidth(feed, 4) == 1);
    char name[32], line[] = "^$19&1@+Tom@- #1";
    unsigned int c;
    char wire[64];
    const char *chat = "say René 50%";
    assert(!strcmp(Cod2x_ChatWire(chat, 4, 1, wire, sizeof(wire)), "say \"René 50" COD2X_PERCENT "\""));
    assert(!strcmp(Cod2x_ChatWire(chat, 4, 0, wire, sizeof(wire)), "say \"René 50%\""));
    assert(Cod2x_ChatWire(chat, 4, 1, wire, 8) == chat);
    assert(!strcmp(Cod2x_ChatWire("userinfo \"20%\"", 0, 1, wire, sizeof(wire)), "userinfo \"20" COD2X_PERCENT "\""));
    Cod2x_StripCodes(line, line, sizeof(line));
    assert(!strcmp(line, "Tom #1"));
    Cod2x_CleanName("  ^0René    10%&&1\x14", name);
    assert(!strcmp(name, "^0René   10" COD2X_PERCENT "&1."));
    Cod2x_CleanName("$1@+&_&-^2", name);
    assert(!strcmp(name, "UnnamedPlayer"));
    Cod2x_CleanName("123456789012345678901234567890é", name);
    assert(strlen(name) == 30);
    Cod2x_CleanName("a\x92%", name);
    assert(!strcmp(name, "a\x92."));
    assert(Cod2x_ReadScalar("\xf0\x9f\x90\x92", &c) == 4 && c == 0x1f412);
    assert(!Cod2x_IsUtf8("\xc0\x80") && !Cod2x_IsUtf8("\xed\xa0\x80"));
    assert(!Cod2x_IsUtf8("\xf4\x90\x80\x80") && !Cod2x_IsUtf8("\xf0\x9f\x90"));
}
#endif

int main(void)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    testNames();
#endif
    const dvar_t *integer = Dvar_RegisterInt("test_int", 7, -100, 100, 0);
    const dvar_t *number = Dvar_RegisterFloat("test_float", .25f, -100, 100, 0);
    dvar_t *cheats = (dvar_t *)Dvar_RegisterBool("sv_cheats", 0, 0);
    dvar_t *debug;
    Cod2x_FeaturesInit();
    assert(radarInitializations == 1);
    /* These controls must have their game defaults before the first map. */
#if defined(COD2_CODX_147) && COD2_CODX_147
    const dvar_t *hints = Dvar_FindVar("cg_cursorHints");
    const dvar_t *size = Dvar_FindVar("cg_hudCompassSize");
    assert(hints && hints->type == 5 && hints->flags == 0x1001 && hints->current.integer == 4);
    assert(hints->domain.integer.min == 0 && hints->domain.integer.max == 4);
    assert(size && size->type == 1 && size->flags == 0x1001 && size->current.value == 1);
#else
    assert(!Dvar_FindVar("cg_cursorHints") && !Dvar_FindVar("cg_hudCompassSize"));
#endif
    execute("increase", "test_int", NULL);
    assert(integer->current.integer == 8);
    execute("decrease", "test_float", NULL);
    assert(number->current.value == -.75f);
    execute("increase", "sv_cheats", NULL);
    assert(setterCalls == 2 && !cheats->current.enabled);
    execute("increase", "missing_dvar", NULL);
    execute("increase", NULL, NULL);
    assert(setterCalls == 2);
    debug = (dvar_t *)Dvar_FindVar("cg_debugBullets");
    assert(debug->flags & 0x80);
    debug->current.enabled = 1;
    assert(!Cod2x_DebugBullets());
    cheats->current.enabled = 1;
    assert(Cod2x_DebugBullets());
    cheats->current.enabled = 0;
    assert(!Cod2x_DebugBullets());
    /* "match login" is the match service's (cod2x_match.c); the client registers the dvar. */
    Dvar_SetString(Dvar_FindVar("match_login"), "match-player-id");
    assert(Dvar_FindVar("match_login")->flags == 0x12);
    assert(Dvar_FindVar("com_autoaffinity")->flags == 0x1001 && Dvar_FindVar("com_autoaffinity")->current.enabled);
    Cod2x_FeaturesFrame(0, 0);
    assert(!strcmp(Dvar_FindVar("match_login")->current.string, "match-player-id"));
    Cod2x_FeaturesFrame(1, 1);
    assert(Cod2x_FeaturesDemo());
    Cod2x_FeaturesFrame(0, 0);
    assert(!Cod2x_FeaturesDemo());
    assert(radarFrames == 0); /* Radar follows the shared service phase. */
    {
        /* Revision notices occur on changes, and stock is announced at active. */
        dvar_t *game = (dvar_t *)Dvar_RegisterInt("g_cod2x", 6, 0, 6, 0x18);
        game->modified = 1;
        Cod2x_FeaturesClientState(CA_ACTIVE);
        assert(stateLogs == 1 && stateDebugLogs == 1 && versionNotices == 1);
        assert(!strcmp(stateMessage, "Client state changed from -1:UNKNOWN to 8:ACTIVE"));
        Cod2x_FeaturesClientState(CA_ACTIVE);
        assert(stateLogs == 1 && versionNotices == 1);
        Cod2x_FeaturesClientState(CA_DISCONNECTED);
        assert(game->current.integer == 0 && !game->modified);
        assert(stateLogs == 2 && stateDebugLogs == 2 && legacyNotices == 1);
        for (int state = 2; state <= CA_PRIMED; ++state) {
            Cod2x_FeaturesClientState(state);
            assert(game->current.integer == 0 && !game->modified && legacyNotices == 1);
        }
        Cod2x_FeaturesClientState(CA_ACTIVE);
        assert(legacyNotices == 2);
        Cod2x_FeaturesClientState(CA_ACTIVE);
        assert(legacyNotices == 2);
        game->current.integer = 6; game->modified = 1;
        Cod2x_FeaturesClientState(CA_ACTIVE);
        assert(versionNotices == 2 && !game->modified);
        for (int state = CA_DISCONNECTED; state <= CA_CONNECTED; ++state) {
            game->current.integer = 6;
            Cod2x_FeaturesClientState(state);
            assert(game->current.integer == 0 && !game->modified);
        }
#if defined(COD2_CODX_147) && COD2_CODX_147
        listenRevision = game->current.integer = 7;
        Cod2x_FeaturesClientState(CA_CONNECTING);
        Cod2x_FeaturesClientState(CA_CONNECTED);
        assert(game->current.integer == 7);
        listenRevision = 0;
        Cod2x_FeaturesClientState(CA_DISCONNECTED);
        assert(!game->current.integer);
#endif
        dvar_t *join = (dvar_t *)Dvar_RegisterInt("ui_joinGametype", 3, 0, 10, 0);
        int priorSets = setterCalls;
        Cod2x_IwdFrame(CA_DISCONNECTED); /* First observed disconnected frame counts. */
        assert(join->current.integer == 0 && setterCalls == priorSets + 1);
        join->current.integer = 3;
        Cod2x_IwdFrame(CA_DISCONNECTED);
        assert(join->current.integer == 3 && setterCalls == priorSets + 1);
        for (int state = CA_CONNECTING; state <= CA_ACTIVE; ++state)
            Cod2x_IwdFrame(state);
        assert(join->current.integer == 3 && setterCalls == priorSets + 1);
        Cod2x_IwdFrame(CA_DISCONNECTED);
        assert(join->current.integer == 0 && setterCalls == priorSets + 2);
        Cod2x_IwdFrame(CA_ACTIVE);
        Cod2x_IwdFrame(CA_DISCONNECTED); /* Already zero must not call the setter. */
        assert(setterCalls == priorSets + 2);
        puts("CoD2x IWD phase: initial/changed disconnected reset, stable and zero-valued frames untouched");
        puts("CoD2x client states: transition logs, revision clears, stock-active notice and stable frames pass");
    }
    {
        char code, line[80], buffer[80];
        int revision;
        const char *doubleName = "^^11Alice";
        for (revision = 0; revision <= 7; revision += revision ? 1 : 6) {
            Cod2x_FeaturesClientState(CA_ACTIVE);
            serverRevision = revision;
#if defined(COD2_CODX_147) && COD2_CODX_147
            assert(!Cod2x_TextCode("#1", &code));
            assert(Cod2x_TextCode("&1", &code) == (revision >= 7 ? 2 : 0));
            assert(Cod2x_TextCode("&_", &code) == (revision >= 7 ? 2 : 0));
            assert(!Cod2x_TextCode("$$11", &code) && !Cod2x_TextCode("@@++", &code));
#else
            assert(Cod2x_TextCode("#1", &code) == (revision >= 7 ? 2 : 0));
#endif
            assert(Cod2x_TextCode("$5", &code) == (revision >= 7 ? 2 : 0));
            assert(Cod2x_TextCode("^1", &code) == 2);
            strcpy(line, "^2^1Alice^7: Rank #1");
            Cod2x_StripChatName(line);
            assert(!strcmp(line, revision >= 7 ? "^2Alice^7: Rank #1" : "^2^1Alice^7: Rank #1"));
            assert(!strcmp(Cod2x_ResolveDoubleColors(doubleName, buffer, sizeof(buffer)),
                           revision >= 7 ? "^1Alice" : doubleName));
        }
        serverRevision = 0;
        Cod2x_FeaturesClientState(CA_DISCONNECTED);
#if defined(COD2_CODX_147) && COD2_CODX_147
        assert(Cod2x_TextCode("&1", &code) == 2);
#else
        assert(Cod2x_TextCode("#1", &code) == 2);
#endif
        /* Running as 1.4.6.8, which has no text codes of its own: none in the menus, none in a game. */
        buildRevision = 6;
        assert(!Cod2x_TextEnabled() && Cod2x_TextCode("#1", &code) == 0 && Cod2x_TextCode("^1", &code) == 2);
        Cod2x_FeaturesClientState(CA_ACTIVE); serverRevision = 7;
        assert(!Cod2x_TextEnabled() && Cod2x_TextCode("$5", &code) == 0);
        serverRevision = 0; Cod2x_FeaturesClientState(CA_DISCONNECTED);
        buildRevision = 7;
    }
    {
        const char *address = "^1127.0.0.1:28960";
        char hidden[1024], longAddress[1025];
        short cells[16], masked[16];
        int i;
        Dvar_SetBool(Dvar_FindVar("cl_hideServerIp"), 0);
        Cod2x_HideServerIpFrame(NULL);
        assert(!Cod2x_HideServerIp());
        assert(Cod2x_HideIpText(address, hidden, sizeof(hidden)) == address);
        Cod2x_HideServerIpFrame("\\sv_hideServerIp\\1");
        assert(Cod2x_HideServerIp());
        assert(!strcmp(Cod2x_HideIpText(address, hidden, sizeof(hidden)), "^1***.*.*.*:*****"));
        Cod2x_HideServerIpFrame(NULL);
        assert(!Cod2x_HideServerIp());
        Dvar_SetBool(Dvar_FindVar("cl_hideServerIp"), 1);
        Cod2x_HideServerIpFrame(NULL);
        assert(Cod2x_HideServerIp());
        assert(!strcmp(Cod2x_HideIpText("connect example.invalid:28960", hidden, sizeof(hidden)),
                       "connect *******.*******:*****"));
        memset(longAddress, ' ', sizeof(longAddress));
        memcpy(longAddress, "127.0.0.1", 9);
        longAddress[1023] = 0;
        assert(Cod2x_HideIpText(longAddress, hidden, sizeof(hidden)) == hidden);
        assert(!memcmp(hidden, "***.*.*.*", 9));
        longAddress[1023] = ' ';
        longAddress[1024] = 0;
        assert(Cod2x_HideIpText(longAddress, hidden, sizeof(hidden)) == longAddress);
        for (i = 0; i < 9; ++i) cells[i] = (short)(0x4100 | "127.0.0.1"[i]);
        cells[9] = 0x0e31; /* A killfeed control cell remains byte-for-byte unchanged. */
        assert(Cod2x_HideIpCells(cells, 10, masked, 16) == masked);
        for (i = 0; i < 9; ++i) assert(masked[i] == (short)(0x4100 | "***.*.*.*"[i]));
        assert(masked[9] == cells[9]);
        Dvar_SetBool(Dvar_FindVar("cl_hideServerIp"), 0);
        Cod2x_HideServerIpFrame(NULL);
        assert(Cod2x_HideIpCells(cells, 10, masked, 16) == cells);
    }
    {
        char remote[80], url[1200];
        int i;
        assert(!Cod2x_ZpamDirectURL("main/zpam1.iwd", 0, url, sizeof(url)));
        assert(!Cod2x_ZpamDirectURL("mod/zpam1.iwd", 1, url, sizeof(url)));
        assert(!Cod2x_ZpamDirectURL("main/zpam1.tmp", 1, url, sizeof(url)));
        for (i = 0; i < 70; ++i) {
            snprintf(remote, sizeof(remote), "main/zpam%d.iwd", i);
            int started = Cod2x_ZpamDirectURL(remote, 1, url, sizeof(url));
            if (!started) { printf("zPAM direct unique attempt %d refused\n", i + 1); fflush(stdout); }
            assert(started);
            assert(Cod2x_ZpamDirectActive() && !strcmp(Cod2x_ZpamDirectRemote(), remote));
            assert(strstr(url, remote));
            Cod2x_ZpamDirectEnd(0);
            assert(!Cod2x_ZpamDirectActive());
        }
        for (i = 0; i < 70; ++i) {
            snprintf(remote, sizeof(remote), "main/zpam%d.iwd", i);
            assert(!Cod2x_ZpamDirectURL(remote, 1, url, sizeof(url)));
        }
        assert(Cod2x_ZpamDirectURL("main/zpam_maps_v999.iwd", 1, url, sizeof(url)));
        Cod2x_ZpamDirectEnd(1);
        assert(!Cod2x_ZpamDirectActive());
        assert(Cod2x_ZpamDirectURL("main/zpam_maps_v999.iwd", 1, url, sizeof(url)));
        Cod2x_ZpamDirectEnd(0);
        assert(!Cod2x_ZpamDirectURL("main/zpam_maps_v999.iwd", 1, url, sizeof(url)));
#if defined(COD2_CODX_147) && COD2_CODX_147
        Cod2x_ZpamJoined();
        assert(Cod2x_ZpamDirectURL("main/zpam_maps_v999.iwd", 1, url, sizeof(url)));
        Cod2x_ZpamJoined();
        testDownloadOrder();
#endif
    }
    {
        Cod2xHttpResponse response = {0};
        response.status = 200;
        response.body = "{\"update\":{\"available\":2,\"url\":\"https://example.invalid/upstream.dll\",\"version\":\"9.0\"}}";
#if defined(COD2_CODX_147) && COD2_CODX_147
        response.body = "{\"update\":{\"available\":2,\"url\":\"https://example.invalid/release\",\"version\":\"9.0\","
                        "\"changeList\":[\"Fix one\",\"Fix two\"]},\"announcements\":[{},"
                        "{\"title\":\"Today\",\"url\":\"https://example.invalid/news\"}],"
                        "\"events\":[{\"body\":\"Cup\",\"startsAt\":\"2027-01-02T00:00:00Z\"}]}";
#endif
        Cod2x_FeaturesUpdateFrame();
        assert(updateDone);
        updateDone(updateContext, &response);
#if defined(COD2_CODX_147) && COD2_CODX_147
        char nested[4097];
        memset(nested, '[', 2048);
        memset(nested+2048, ']', 2048);
        nested[4096] = 0;
        assert(!Cod2x_JsonFind(nested, "$", NULL));
        const Cod2xNews *news = Cod2x_MenuNews(401);
        assert(news->events == 1 && news->posts == 1 && !strcmp(news->post[0].title, "Today"));
        assert(!strcmp(news->event[0].body, "Cup") && !strcmp(news->changes, "Fix one\nFix two\n"));
        Cod2xHttpDone savedDone = updateDone;
        void *savedContext = updateContext;
        int requests = httpStarts;
        Cod2x_MenuNews(403);
        Cod2x_MenuNews(403);
        assert(httpStarts == requests+1);
        response.body = "{\"versions\":[{\"version\":\"9.0\",\"notes\":\"New\"},"
                        "{\"version\":\"" COD2X_RELEASE "\",\"notes\":\"Current\"}]}";
        updateDone(updateContext, &response);
        assert(strstr(news->versions, "Current") && strstr(news->versions, "New") &&
               strstr(news->versions, "Current") < strstr(news->versions, "New"));
        Cod2x_MenuNews(403);
        assert(httpStarts == requests+1);
        updateDone = savedDone;
        updateContext = savedContext;
#endif
        errorCount = 0;
        Cod2x_FeaturesClientState(CA_CONNECTING);
        assert(errorCount == 0);
        Cod2x_UpdateConfirmed();
#if !defined(COD2_ENGINE_ONLY)
        assert(strstr(openedURL, "github.com/cod2unbound/cod2-unbound/releases"));
        assert(strstr(lastError, "CoD2 Unbound") && strstr(lastError, "launcher"));
        assert(strstr(lastError, "Until then, servers that have moved to the new CoD2x will refuse this version. "
                                 "Servers still on this CoD2x version and Original 1.3 servers work as before."));
        assert(!strstr(lastError, "native Mac build")); /* Windows players read it too. */
#else
        assert(!openedURL[0] && strstr(lastError, "does not download"));
#endif
    }
    {
        char version[601], body[800];
        Cod2xHttpResponse response = {0};
        memset(version, 'v', sizeof(version) - 1); version[sizeof(version) - 1] = 0;
        snprintf(body, sizeof(body), "{\"update\":{\"available\":1,\"url\":\"https://example.invalid/update\",\"version\":\"%s\"}}", version);
        response.status = 200; response.body = body;
        updateDone(updateContext, &response);
        assert(!strcmp(Dvar_FindVar("cl_updateversion")->current.string, version));
        puts("updater preserves600-byte version text");
        serviceTicks = (UINT64_C(1) << 32) - 1000;
        resolveUpdate = 1; failHttpStart = 1;
        int initial = httpStarts;
        Cod2x_FeaturesRenderer();
        Cod2x_FeaturesClientState(CA_DISCONNECTED);
        Cod2x_FeaturesUpdateFrame();
        assert(httpStarts == initial + 1 && udpSends == 1);
        serviceTicks += 5000; Cod2x_FeaturesUpdateFrame();
        assert(httpStarts == initial + 1);
        ++serviceTicks; Cod2x_FeaturesUpdateFrame();
        assert(httpStarts == initial + 2 && udpSends == 2);
        serviceTicks += (UINT64_C(1) << 32) + 1000; Cod2x_FeaturesUpdateFrame();
        assert(httpStarts == initial + 2 && udpSends == 2); /* Upstream GetTickCount is modulo32 bits. */
        serviceTicks += 4001; Cod2x_FeaturesUpdateFrame();
        assert(httpStarts == initial + 3 && udpSends == 3);
        puts("updater start failure falls back UDP;5000/5001ms across32bit wrap and49-day modulo behavior pass");
    }
    puts("cod2x client feature command integration: passed");
    return 0;
}
