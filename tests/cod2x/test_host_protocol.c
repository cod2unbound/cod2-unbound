#include "com_random.h"
#include "common_types.h"
#include "PC/qcommon/cod2x.h"
#include "PC/qcommon/net_hardening.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int revision, failures, argc, connects, banned, cracked;
static const char *argv[8];
static char packet[32768];
static netadr_t recipient;
static client_t clients[2];
static gentity_t entities[2];
serverStatic_t svs;
void *imp_svs = &svs;
static dvar_t settings[24];
static const dvar_t *pointers[24];
const dvar_t *sv_maxclients = &settings[0], *sv_hostname = &settings[1];
const dvar_t *sv_mapname = &settings[2], *sv_privateClients = &settings[3];
const dvar_t *sv_gametype = &settings[4], *sv_pure = &settings[5];
const dvar_t *sv_allowAnonymous = &settings[6], *sv_disableClientConsole = &settings[7];
const dvar_t *com_dedicated = &settings[8];
const dvar_t *rcon_password = &settings[9];
const dvar_t *sv_minPing = &settings[12], *sv_maxPing = &settings[13];
const dvar_t *sv_voice = &settings[16];
const dvar_t *sv_punkbuster = &settings[17];
void *imp_net_lanauthorize = &pointers[10], *imp_sv_reconnectlimit = &pointers[11];
void *imp_sv_minPing = &pointers[12], *imp_sv_maxPing = &pointers[13];
void *imp_sv_privatePassword = &pointers[14], *imp_sv_privateClients = &pointers[3];
void *imp_sv_kickBanTime = &pointers[15], *imp_com_dedicated = &pointers[8];
static int numIwds;
static const char *gameDirectory = "";
static const char *referencedIwd = "";
void *imp_fs_numServerIwds = &numIwds;
qboolean gameInitialized;

char *Info_ValueForKey(const char *, const char *);
void Info_SetValueForKey(char *, const char *, const char *);
int Cod2x_ServerGameVersion(void) { return revision; }
int Cod2x_HostRevision(void) { return revision ? revision : COD2X_REVISION; }
#if defined(COD2_CODX) && COD2_CODX
const char *ConfiguredCod2x_HostRelease(void);
const char *Cod2x_HostRelease(void) { return revision == 6 ? "1.4.6.8" : ConfiguredCod2x_HostRelease(); }
#endif
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b) { return a.type == b.type && !memcmp(a.ip, b.ip, 4); }
qboolean NET_CompareAdr(netadr_t a, netadr_t b) { return NET_CompareBaseAdr(a, b) && a.port == b.port; }
qboolean NET_IsLocalAddress(netadr_t a) { return a.type == NA_LOOPBACK || a.type == NA_BOT; }
qboolean Sys_IsLANAddress(netadr_t a) { return NET_IsLocalAddress(a) || a.ip[0] == 192; }
const char *NET_AdrToString(netadr_t a) { (void)a; return "fixture address"; }
qboolean NET_StringToAdr(const char *s, netadr_t *a) { (void)s; a->type = NA_IP; a->ip[0] = 10; return 1; }
Bool NET_OutOfBandPrint(netsrc_t s, netadr_t a, const char *p) { (void)s; recipient = a; snprintf(packet, sizeof(packet), "%s", p); return 1; }
static netadr_t master = {NA_IP, {10,0,0,2}, 123};
const netadr_t *SV_MasterAddress(void) { return &master; }
int SV_Cod2xCracked(void) { return cracked; }
int SV_Cod2xIsMasterAddress(netadr_t from) { return NET_CompareBaseAdr(from, master); }
const char *va(const char *format, ...);
void Com_Printf(const char *format, ...) { (void)format; }
void Com_DPrintf(const char *format, ...) { (void)format; }
void Com_Error(int code, const char *format, ...) { (void)code; (void)format; abort(); }
void *Sys_GetValue(int index) { assert(index == 1); static va_info_t info; return &info; }
char *SV_Cmd_Argv(int n) { return (char *)(n < argc ? argv[n] : ""); }
int SV_Cmd_Argc(void) { return argc; }
int I_stricmp(const char *a, const char *b);
void I_strncpyz(char *a, const char *b, int n);
Bool Dvar_GetBool(const char *name) { (void)name; return 0; }
int Dvar_GetInt(const char *name) { (void)name; return 0; }
const char *Dvar_GetString(const char *name)
{
    if (!strcmp(name, "fs_game")) return gameDirectory;
    if (!strcmp(name, "sv_referencedIwdNames")) return referencedIwd;
    return "";
}
const dvar_t *Dvar_RegisterString(const char *n, const char *v, int f) { (void)n; (void)v; (void)f; static dvar_t d; d.current.string=""; return &d; }
const char *Dvar_InfoString(int bit) { (void)bit; return "\\protocol\\118\\hostname\\fixture"; }
int SV_IsBannedGuid(int guid) { return banned && guid == -2033168971; }
void Netchan_Setup(netsrc_t s, netchan_t *n, netadr_t a, int q) { (void)s; n->remoteAddress=a; n->qport=q; }
gentity_t *SV_GentityNum(int n) { return &entities[n]; }
unsigned int Scr_AllocArray(void) { return 1; }
char *ClientConnect(int n, int id) { (void)n; (void)id; ++connects; return NULL; }
void SV_FreeClient(client_t *cl) { (void)cl; }
void SV_FreeClientScriptId(client_t *cl) { (void)cl; }
void SV_Heartbeat_f(void) {}
void SV_Cmd_TokenizeString(const char *s)
{
    if (s == referencedIwd) { argv[0] = s; argc = 1; }
}
qboolean FS_iwIwd(char *s, char *base) { return !strcmp(base, "main") && !strcmp(s, "main/iw_00"); }
playerState_t *SV_GameClientNum(int n) { (void)n; return NULL; }
int G_GetClientScore(int n) { assert(gameInitialized && n >= 0 && n < 2); return n ? -7 : 12; }
void LargeLocal_LargeLocal(const LargeLocal *l, int s) { (void)l; (void)s; }
void *LargeLocal_GetBuf(const LargeLocal *l) { (void)l; static char b[MAX_MSGLEN]; return b; }
void ZN10LargeLocalD1Ev(LargeLocal *l) { (void)l; }
int Com_sprintf(char *b, int n, const char *f, ...);
void I_strncat(char *b, int n, const char *s);

/* The identity harness reuses admission with its own script VM and stubs.
   The complete host harness also exercises scripts, shots and updates. */
#if defined(COD2_CODX_147) && COD2_CODX_147 && !defined(COD2X_SCRIPT_IDENTITY_FIXTURE)
#include "PC/game_mp/g_cod2x_wallbang.h"
#include "PC/qcommon/cod2x_json.h"
#include "PC/server_mp/cod2x_server.h"

static int scriptParams, scriptType, scriptClient, scriptErrors, scriptUndefined, scriptDrops;
static const char *scriptReason;
static char scriptResult[1024], scriptBroadcast[512], scriptCommand[64];

unsigned int Scr_GetNumParam(void) { return scriptParams; }
static int scriptInt;
static float scriptVector[3];
static gclient_t scriptPlayers[2];
static int messageTypes[10], messageMode;
static const char *args147[10];
int G_ShaderIndex(const char *name) { return atoi(name); }
int G_GetWeaponIndexForName(const char *name) { assert(!strcmp(name, "rifle")); return 18; }
#define g_entities entities
static level_locals_t level;
unsigned char scrMemTreeGlob[16];
void * const imp_scrVarPub = NULL;
int Scr_GetType(unsigned int n) { assert(n < 10); return messageMode ? messageTypes[n] : scriptType; }
int Scr_GetPointerType(unsigned int i) { return i == 2 ? 0x16 : 0x15; }
gentity_t *Scr_GetEntity(unsigned int i) { (void)i; return entities; }
const char *Scr_GetIString(unsigned int i) { return args147[i]; }
unsigned int Scr_GetObject(unsigned int i) { assert(i == 2); return 42; }
unsigned int GetArraySize(unsigned int id) { assert(id == 42); return 3; }
unsigned int FindArrayVariable(unsigned int id, int i) { assert(id == 42); return i+1; }
int GetVarType(unsigned int id) { return id == 1 ? 2 : id == 2 ? 6 : 0; }
VariableUnion *GetVariableValueAddress(unsigned int id)
{
    static VariableUnion data[3] = {{0}, {.stringValue=1}, {.intValue=17}};
    return &data[id];
}
const char *SL_ConvertToString(unsigned int value) { assert(value == 1); return "side"; }
unsigned int Scr_GetEntityIdRef(unsigned int id) { (void)id; return 0; }
void Scr_GetVector(unsigned int n, float *v) { assert(!n); memcpy(v, scriptVector, sizeof(scriptVector)); }
void Scr_AddVector(const float *v) { memcpy(scriptVector, v, sizeof(scriptVector)); }
void Scr_AddInt(int value) { scriptInt = value; }
void Scr_ParamError(unsigned int n, const char *why) { (void)n; (void)why; ++scriptErrors; }
const char *Scr_GetString(unsigned int n) { if (messageMode) return args147[n]; assert(n == 1); return scriptReason; }
int Scr_GetInt(unsigned int n) { assert(n == 0); return scriptClient; }
void Scr_Error(const char *text) { (void)text; ++scriptErrors; }
void Scr_AddUndefined(void) { ++scriptUndefined; }
void Scr_AddString(const char *text) { snprintf(scriptResult, sizeof(scriptResult), "%s", text); }
void Cbuf_ExecuteText(int mode, const char *text)
{
    assert(mode == 2);
    snprintf(scriptCommand, sizeof(scriptCommand), "%s", text);
}
void SV_DropClient(client_t *client, const char *reason);
const char *SEH_StringEd_GetString(const char *key) { (void)key; return NULL; }
void SV_Cod2xStripTextCodes(const char *text, char *out, size_t size)
{
    snprintf(out, size, "%s", text);
}
void SV_SendServerCommand(client_t *client, svscmd_type type, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    if (client == &clients[0] && type == SV_CMD_RELIABLE) {
        ++scriptDrops;
        vsnprintf(scriptResult, sizeof(scriptResult), format, args);
    } else if (!client && type == SV_CMD_CAN_IGNORE) {
        vsnprintf(scriptBroadcast, sizeof(scriptBroadcast), format, args);
    }
    va_end(args);
}

static int wallTraceCount, wallSecondFace, wallContinues;
void *imp_g_entities = entities;
static dvar_t wallDvars[32];
static int wallDvarCount;

const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags)
{
    (void)flags;
    dvar_t *var = &wallDvars[wallDvarCount++];
    var->current.enabled = value || !strcmp(name, "sv_wallbang");
    return var;
}
const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, unsigned short flags)
{
    (void)name; (void)min; (void)max; (void)flags;
    dvar_t *var = &wallDvars[wallDvarCount++];
    var->current.value = value;
    return var;
}
const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags)
{
    (void)name; (void)min; (void)max; (void)flags;
    dvar_t *var = &wallDvars[wallDvarCount++];
    var->current.integer = value;
    return var;
}
void SV_Trace(trace_t *result, const vec_t *start, const vec_t *mins, const vec_t *maxs, const vec_t *end,
              int pass, int mask, qboolean locational, unsigned char *map, qboolean models)
{
    (void)start; (void)mins; (void)maxs; (void)end; (void)pass; (void)mask; (void)locational; (void)map; (void)models;
    memset(result, 0, sizeof(*result));
    result->normal[0] = -1;
    result->fraction = 0.125f;
    if (++wallTraceCount == 1)
        result->surfaceFlags = wallSecondFace;
    if (wallTraceCount == 2)
        result->startsolid = 1;
}
gentity_t *G_TempEntity(const vec_t *origin, int event)
{
    (void)origin; (void)event;
    return &entities[1];
}
const byte DirToByte(const vec_t *direction) { (void)direction; return 0; }
void CL_AddDebugLine(const vec_t *start, const vec_t *end, const vec_t *color, qboolean depth,
                     int duration, qboolean fromServer)
{
    (void)start; (void)end; (void)color; (void)depth; (void)duration; (void)fromServer;
}
static void fixture_wall_fire(const gentity_t *source, gentity_s (*attacker)[16], vec_t *start, vec_t *end,
                              float spread, int recursion, const weaponParms *wp, const gentity_t *weaponEnt,
                              int gametime)
{
    (void)source; (void)attacker; (void)start; (void)end; (void)spread; (void)recursion;
    (void)wp; (void)weaponEnt; (void)gametime;
    ++wallContinues;
}

static int zpamWorker, zpamSwitchPending, zpamReports;
static uint64_t zpamIdleSince;
static char zpamWorkerError[512], zpamWorkerInstalled[512];
static const dvar_t *com_sv_running = &settings[10];
static int ZPAM_MainFolder(char *out, size_t size, const char *dvar)
{
    (void)out; (void)size; (void)dvar;
    return 0;
}
static void ZPAM_UpdateSwitchPending(const char *folder) { (void)folder; }
static int ZPAM_CanAutoUpdate(void) { return 0; }
static int ZPAM_ServerEmpty(void) { return 0; }
void Cbuf_AddText(const char *text) { (void)text; }
void Cod2x_Lock(void) {}
void Cod2x_Unlock(void) {}
uint64_t Cod2x_Milliseconds64(void) { return 0; }
void Cod2x_ReportError(const char *kind, const char *message)
{
    assert(!strcmp(kind, "zpam-update") && strstr(message, "fixture update error"));
    ++zpamReports;
}
#include "host_zpam_source.h"
#endif

#if defined(COD2_CODX) && COD2_CODX && __has_include("PC/server_mp/cod2x_host_protocol.h")
#include "PC/server_mp/cod2x_host_protocol.h"
#endif
#if COD2_X64 && defined(DEDICATED) && !defined(COD2_ENGINE_ONLY)
#include "PC/qcommon/private_invite.h"
#endif
#include "host_protocol_source.h"

static void Verify(int ok, const char *what)
{
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}

static void reset(void)
{
    memset(&svs,0,sizeof(svs)); memset(clients,0,sizeof(clients)); memset(settings,0,sizeof(settings));
    for (int i=0;i<24;++i) pointers[i]=&settings[i];
    svs.clients=clients; svs.time=1000; settings[0].current.integer=2;
    settings[1].current.string="fixture"; settings[2].current.string="mp_fixture";
    settings[4].current.string="dm"; settings[14].current.string="";
    settings[9].current.string=""; settings[15].current.value=10;
    gameInitialized=0; gameDirectory=""; referencedIwd="";
    packet[0]=0; argc=0; connects=0; banned=0; cracked=0;
}

static const netadr_t remote = {NA_IP, {8,7,6,5}, 100};
static const char *digest = "00112233445566778899aabbccddeeff";
static const char *hwid = "0123456789abcdef0123456789abcdef";

#if defined(COD2_CODX_147) && COD2_CODX_147 && !defined(COD2X_SCRIPT_IDENTITY_FIXTURE)
static void script_147(void)
{
    scr_entref_t player = {0};
    reset();
    clients[0].state = 4;
    clients[0].netchan.remoteAddress = remote;
    strcpy(clients[0].name, "fixture player");
    entities[0].client = scriptPlayers;
    entities[0].r.inuse = 1;
    const char *languages[] = {"german", "abcdefghijklmno", "", "German", "de2", "abcdefghijklmnop"};
    for (unsigned int i = 0; i < sizeof(languages) / sizeof(languages[0]); ++i) {
        scriptUndefined = 0;
        scriptResult[0] = '\0';
        snprintf(clients[0].userinfo, sizeof(clients[0].userinfo), "\\cl_language\\%s", languages[i]);
        PlayerCmd_Cod2xGetLanguage(player);
        Verify(i < 2 ? !strcmp(scriptResult, languages[i]) : scriptUndefined == 1, "script player language result");
    }
    scriptUndefined = 0;
    strcpy(clients[0].userinfo, "\\cl_language\\german");
    clients[0].netchan.remoteAddress.type = NA_BOT;
    PlayerCmd_Cod2xGetLanguage(player);
    Verify(scriptUndefined == 1, "bot language is undefined");
    player.entnum = 64;
    PlayerCmd_Cod2xGetLanguage(player);
    Verify(scriptErrors == 1 && scriptUndefined == 2, "nonplayer language reports a script error");

    scriptClient = 0;
    scriptParams = 1;
    GScr_KickPlayer();
    Verify(!strcmp(scriptCommand, "tempBanClient 0\n"), "one-argument kick keeps the temporary ban");
    scriptCommand[0] = '\0';
    scriptParams = 2;
    scriptType = 6;
    GScr_KickPlayer();
    Verify(!strcmp(scriptCommand, "tempBanClient 0\n"), "nonstring kick keeps the temporary ban");
    scriptCommand[0] = '\0';
    scriptType = 2;
    scriptReason = "";
    GScr_KickPlayer();
    Verify(!strcmp(scriptCommand, "tempBanClient 0\n"), "empty reason keeps the temporary ban");
    scriptCommand[0] = '\0';
    scriptReason = "was kicked for \"AFK\"";
    scriptClient = 2;
    GScr_KickPlayer();
    Verify(scriptErrors == 2, "bad kick client number reports a script error");
    scriptClient = 0;
    clients[0].netchan.remoteAddress.type = NA_LOOPBACK;
    GScr_KickPlayer();
    SV_Cod2xRunScriptKicks();
    Verify(scriptDrops == 0, "script cannot kick the listen host");
    clients[0].netchan.remoteAddress = remote;
    GScr_KickPlayer();
    Verify(scriptDrops == 0 && !scriptCommand[0], "reason kick defers without banning");
    SV_Cod2xRunScriptKicks();
    Verify(scriptDrops == 1 && !strcmp(scriptResult, "w \"fixture player^7 was kicked for 'AFK'\" PB"),
           "deferred kick sends the client a disconnect reason");
    Verify(!strcmp(scriptBroadcast, "e \"\x15" "fixture player^7 was kicked for 'AFK'\""),
           "deferred kick broadcasts the reason to the other players");
    SV_Cod2xRunScriptKicks();
    Verify(scriptDrops == 1, "pending reason is sent once");
    clients[0].state = 4;
    GScr_KickPlayer();
    SV_Cod2xClearClientIdentity(&clients[0]);
    SV_Cod2xRunScriptKicks();
    Verify(scriptDrops == 1, "slot cleanup cancels a reason queued for its previous client");

    messageMode = 1;
    messageTypes[0] = 3;
    messageTypes[1] = 2;
    messageTypes[2] = 1;
    messageTypes[3] = 0;
    messageTypes[4] = 2;
    args147[0] = "SCORE";
    args147[1] = "";
    args147[4] = "\x17" "ROUND\x15" "4\x18";
    scriptParams = 5;
    GScr_LocalizedMessage();
    Verify(!strcmp(scriptResult, "\x17SCORE\x15\x15side\x15" "17\x17ROUND\x15" "4\x18\x18"),
           "nested messages preserve empty values, array order and missing arguments");
    char tiny[6] = "unch";
    int beforeErrors = scriptErrors;
    Scr_ConstructMessageString(0, 1, "test", tiny, sizeof(tiny));
    Verify(!tiny[0] && scriptErrors == beforeErrors+1, "a marker cannot displace the terminator");
    args147[1] = "\x17\x17\x17\x17X\x18\x18\x18\x18";
    GScr_LocalizedMessage();
    Verify(scriptErrors == beforeErrors+2, "excessive nesting rejected");
    clients[0].state = 4;
    messageTypes[1] = 3;
    messageTypes[2] = 2;
    args147[1] = "AFK";
    args147[2] = "60";
    scriptParams = 3;
    GScr_KickPlayer();
    SV_Cod2xRunScriptKicks();
    Verify(scriptDrops == 2 && !strcmp(scriptResult, "w \"\x17" "AFK\x15" "60\x18\""),
           "localized kick dialog receives separate translation arguments");
    Verify(!strcmp(scriptBroadcast, "e \"\x15" "fixture player^7 \x17" "AFK\x15" "60\x18\""),
           "the other players receive a name and a nested translation");
    scriptParams = 10;
    args147[2] = "rifle";
    for (int i = 4; i < 10; ++i)
        messageTypes[i] = 2;
    args147[4] = "5";
    args147[5] = "";
    args147[6] = "21";
    args147[7] = "79";
    args147[8] = "255";
    args147[9] = "1";
    GScr_Cod2xObituaryIcons(entities);
    Verify((unsigned)entities[0].s.dmgFlags == 0xff4f1505u && entities[0].s.weapon == 18,
           "kill feed preserves four icons including shader 255, skips empty slots and caps extras");
    messageMode = 0;

    reset();
    for (int i = 0; i < 2; ++i) {
        entities[i].client = &scriptPlayers[i];
        entities[i].r.inuse = 1;
        scriptPlayers[i].ps.clientNum = i;
        scriptPlayers[i].sess.cs.team = 1;
        clients[i].state = 4;
    }
    player.entnum = 1;
    clients[1].ping = 89;
    PlayerCmd_Cod2xGetPing(player);
    Verify(scriptInt == 89, "active ping");
    clients[1].state = 3;
    PlayerCmd_Cod2xGetPing(player);
    Verify(scriptInt == -1, "connecting ping");
    clients[1].state = 4;
    clients[1].ping = 999;
    clients[1].bIsTestClient = 1;
    PlayerCmd_Cod2xGetPing(player);
    Verify(scriptInt == 999, "bot ping");
    scriptParams = 1;
    scriptType = 4;
    scriptVector[0] = 2;
    scriptVector[1] = -1;
    scriptVector[2] = .5f;
    PlayerCmd_Cod2xSetPlayerColor(player);
    PlayerCmd_Cod2xGetPlayerColor(player);
    Verify(scriptVector[0] == 1 && !scriptVector[1] && scriptVector[2] == .5f, "script RGB clamp");
    scriptDrops = 0;
    clients[0].reliableSequence = 65;
    SV_Cod2xColorFrame();
    Verify(!scriptDrops, "wait for reliable queue space");
    clients[0].reliableAcknowledge = 1;
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 1 && !strcmp(scriptResult, "S 7 0 1 0 1 1.ff0080"), "teammate colour");
    clients[0].reliableAcknowledge = 65;
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 1, "unchanged colours stay quiet");
    scriptPlayers[0].sess.cs.team = 2;
    scriptPlayers[0].ps.clientNum = 1;
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 2 && !strcmp(scriptResult, "S 7 0 2 0 1 "), "no enemy colour for a dead player");
    scriptPlayers[0].sess.cs.team = 3;
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 3 && strstr(scriptResult, "1.ff0080"), "spectator follows target");
    SV_Cod2xShutdownColors(0);
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 4 && strstr(scriptResult, "1.ff0080"), "fast restart keeps colours");
    SV_Cod2xShutdownColors(0);
    SV_Cod2xShutdownColors(0);
    SV_Cod2xForgetColors(1);
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 5 && strstr(scriptResult, "S 7 0 "), "clear the pre-restart colour with a full value");
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 5 && !strstr(scriptResult, "1.ff0080"), "leave clears colour");
    int errors = scriptErrors;
    entities[1].r.inuse = 0;
    PlayerCmd_Cod2xSetPlayerColor(player);
    Verify(scriptErrors == errors + 1 && !SV_Cod2xGetPlayerColor(1, scriptVector), "no writes after disconnect");
    entities[1].r.inuse = 1;
    PlayerCmd_Cod2xSetPlayerColor(player);
    scriptType = 0;
    PlayerCmd_Cod2xSetPlayerColor(player);
    Verify(!SV_Cod2xGetPlayerColor(1, scriptVector), "undefined clears colour");
    scriptType = 4;
    PlayerCmd_Cod2xSetPlayerColor(player);
    SV_Cod2xShutdownColors(1);
    Verify(!SV_Cod2xGetPlayerColor(1, scriptVector), "map change clears colours");
    char payload[4300];
    memset(payload, 'z', sizeof(payload)-1);
    payload[sizeof(payload)-1] = 0;
    scriptDrops = 0;
    Verify(SV_Cod2xPublish(0, COD2X_DATA_TABLE, payload), "queue a long table");
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 4 && strstr(scriptResult, " 3 5 zzz"), "only four parts at a time");
    payload[4] = 'a';
    Verify(SV_Cod2xPublish(0, COD2X_DATA_TABLE, payload), "queue changed table before last part");
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 6 && strstr(scriptResult, " 0 1 zzzza$"), "publish previous end then a short delta");
    Verify(!SV_Cod2xPublish(0, 0, "bad\nline") && !SV_Cod2xPublish(0, 19, "bad"), "reject invalid data");
    SV_Cod2xColorFrame();
    Verify(scriptDrops == 6, "unchanged table sends nothing");
    SV_Cod2xShutdownColors(1);
    memset(entities, 0, sizeof(entities));
}

static void wallbang_147(void)
{
    WeaponDef weapon = {0};
    weaponParms wp = {.weapDef = &weapon};
    vec3_t start = {0, 0, 0}, end = {80, 0, 0}, hit = {4, 0, 0};
    trace_t entry = {.fraction = 0.05f, .normal = {-1, 0, 0}};
    weapon.bRifleBullet = 1;
    G_Cod2xWallbangInit();
    for (int sky = 0; sky <= 1; ++sky) {
        wallTraceCount = wallContinues = 0;
        wallSecondFace = sky ? 4 : 0;
        G_Cod2xWallbangStart(start);
        G_Cod2xWallbangPenetrate(fixture_wall_fire, &entities[0], &entities[0], start, end, hit,
                                 &entry, 1, 0, &wp, &entities[0], 0);
        Verify(wallTraceCount == (sky ? 2 : 4) && wallContinues == !sky,
               sky ? "a sky face behind a wall stops a rifle bullet" : "a second ordinary solid can be penetrated");
    }
    for (int material = 23; material <= 31; ++material) {
        wallTraceCount = wallContinues = 0;
        entry.surfaceFlags = material << 20;
        G_Cod2xWallbangStart(start);
        G_Cod2xWallbangPenetrate(fixture_wall_fire, &entities[0], &entities[0], start, end, hit,
                                 &entry, 1, 0, &wp, &entities[0], 0);
        Verify(!wallTraceCount && !wallContinues, "unknown entry material stops a rifle bullet");
        wallSecondFace = entry.surfaceFlags;
        entry.surfaceFlags = 0;
        G_Cod2xWallbangStart(start);
        G_Cod2xWallbangPenetrate(fixture_wall_fire, &entities[0], &entities[0], start, end, hit,
                                 &entry, 1, 0, &wp, &entities[0], 0);
        Verify(wallTraceCount == 4 && wallContinues, "unknown internal material keeps the entry material");
    }
}

static void zpam_147(void)
{
    ZpamState state;
    const char stateTail[] = "\"zpam\":\"zpam409.iwd\",\"block\":[\"zpam408.iwd\"],\"updated\":42}";
    FILE *file = fopen("zpam.json", "wb");
    assert(file);
    fputc('{', file);
    for (size_t i = 1; i < 8191 - strlen(stateTail); ++i)
        fputc(' ', file);
    fputs(stateTail, file);
    fputc('\n', file);
    assert(fclose(file) == 0);
    Verify(ZPAM_ReadState(".", &state) && !strcmp(state.zpam, "zpam409.iwd") &&
           state.updated == 42 && state.blockedCount == 1 && !strcmp(state.blocked[0], "zpam408.iwd"),
           "zPAM reads a full buffer and terminates it before parsing");
    free(state.blocked);
    assert(remove("zpam.json") == 0);

    zpamWorker = 2;
    strcpy(zpamWorkerError, "fixture update error");
    settings[8].current.integer = 0;
    SV_Cod2xZpamFrame();
    Verify(!zpamReports, "listen mode leaves zPAM worker state alone");
    settings[8].current.integer = 2;
    SV_Cod2xZpamFrame();
    Verify(zpamReports == 1 && zpamWorker == 0, "dedicated 2 processes zPAM worker completion");
}
#endif

static void challenge_forwarding(void)
{
    reset(); revision=0; argc=3; argv[0]="getchallenge"; argv[1]="0"; argv[2]=digest;
    SV_GetChallenge(remote);
#if defined(COD2_CODX) && COD2_CODX
    Verify(strstr(packet,"PB \"00112233445566778899aabbccddeeff\"") != NULL, "real getchallenge forwards digest");
    Verify(svs.authorizeAddress.port == (unsigned short)((20700 >> 8) | (20700 << 8)), "CoD2x host authorization port");
#else
    /* As Mac 1.3: the key server tells two players behind one address apart by it. */
    Verify(strstr(packet,"PB \"00112233445566778899aabbccddeeff\"") != NULL, "stock getchallenge forwards digest");
#endif
#if defined(COD2_CODX) && COD2_CODX && WS69_HAS_CHALLENGE_METADATA
    /* CoD2x forwards the supplied hash as sent, and nothing without one. */
    argv[2] = "short";
    SV_GetChallenge(remote);
    Verify(strstr(packet," PB \"short\"") != NULL, "supplied hash forwarded unchecked");
    argv[2] = "00112233445566778899AABBCCDDEEFF";
    SV_GetChallenge(remote);
    Verify(strstr(packet," PB \"00112233445566778899AABBCCDDEEFF\"") != NULL, "uppercase hex digest forwards unchanged");
    argc = 1;
    SV_GetChallenge(remote);
    Verify(strstr(packet," PB ") == NULL, "missing digest creates no supplied identity");
    /* A silent authorization server: admitted after 5 s, unless asked by a master. */
    SV_GetChallenge(master);
    svs.time += 5001;
    SV_GetChallenge(remote);
    Verify(!strncmp(packet, "challengeResponse ", 18), "5 s authorization timeout admits");
    SV_GetChallenge(master);
    Verify(!strncmp(packet, "getIpAuthorize ", 15), "a master server is never timed out");
#endif
}

static void prepare_connect(int host, int protocol, int extension, const char *id, netadr_t from)
{
    reset(); revision=host;
    static char info[1024];
    snprintf(info,sizeof(info),"\\protocol\\%d\\protocol_cod2x\\%d\\cl_hwid2\\%s\\challenge\\19\\qport\\20\\name\\fixture\\snaps\\40\\rate\\25000",protocol,extension,id);
    argc=2; argv[0]="connect"; argv[1]=info;
    svs.challenges[5].adr=from; svs.challenges[5].challenge=19; svs.challenges[5].guid=123; svs.challenges[5].pingTime=7;
}

static void connect_case(int host, int protocol, int extension, const char *id, netadr_t from, int expected, int expectedGuid)
{
    prepare_connect(host, protocol, extension, id, from);
    SV_DirectConnect(from);
    Verify(connects == expected, "production DirectConnect admission result");
    if (expected) Verify(clients[0].guid == expectedGuid, "production client GUID identity");
}

static void reject_host_case(int host, int protocol, int extension, const char *id, const char *expected)
{
    prepare_connect(host, protocol, extension, id, remote);
    SV_DirectConnect(remote);
    Verify(!connects && !strcmp(packet, expected), "CoD2x connect rejection text");
}

static void reject_case(int protocol, int extension, const char *id, const char *expected)
{
    reject_host_case(COD2X_REVISION, protocol, extension, id, expected);
}

static void authorization_replies(void)
{
    static const struct { const char *status, *reason, *message; int retained; } cases[] = {
        {"deny", "BAD_CDKEY", "needcdkey", 0},
        {"deny", "CLIENT_UNKNOWN_TO_AUTH", "needcdkey", 0},
        {"deny", "INVALID_CDKEY", "error\nEXE_ERR_CDKEY_IN_USE", 0},
        {"deny", "BANNED_CDKEY", "error\nEXE_ERR_BAD_CDKEY", 0},
        {"demo", "", "error\nEXE_ERR_NOT_A_DEMO_SERVER", 0},
        {"unexpected", "", "error\nEXE_ERR_BAD_CDKEY", 0},
        {"accept", "KEY_IS_GOOD", "challengeResponse 19", 1}
    };
    for (int host = 0; host <= COD2X_REVISION; host += COD2X_REVISION) {
        for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
            reset(); revision = host;
            svs.authorizeAddress = master;
            svs.challenges[5].adr = remote;
            svs.challenges[5].challenge = 19;
            svs.challenges[5].guid = -2033168971;
            argc = 5; argv[0] = "ipAuthorize"; argv[1] = "19";
            argv[2] = cases[i].status; argv[3] = cases[i].reason; argv[4] = "123";
            SV_AuthorizeIpPacket(master);
            Verify(!strcmp(packet, cases[i].message), "authorization response preserves acceptance/denial");
            Verify(svs.challenges[5].challenge == (cases[i].retained ? 19 : 0), "denied authorization clears challenge");
            if (!cases[i].retained) {
                char info[256];
                snprintf(info, sizeof(info), "\\protocol\\118\\protocol_cod2x\\%d\\cl_hwid2\\%s\\challenge\\19", COD2X_REVISION, hwid);
                argc = 2; argv[0] = "connect"; argv[1] = info;
                packet[0] = 0;
                SV_DirectConnect(remote);
#if defined(COD2_CODX) && COD2_CODX
                if (host == COD2X_REVISION)
                    Verify(!connects && !packet[0], "authorization denial cannot progress to ClientConnect");
                else
#endif
                Verify(!connects && strstr(packet, "EXE_BAD_CHALLENGE"), "authorization denial cannot progress to ClientConnect");
            }
            if (cases[i].retained) {
#if defined(COD2_CODX) && COD2_CODX
                Verify(svs.challenges[5].guid == (host == COD2X_REVISION ? -2033168971 : 123), "late authorization cannot overwrite host HWID");
#else
                Verify(svs.challenges[5].guid == 123, "stock authorized GUID remains original");
#endif
            }
        }
    }
#if defined(COD2_CODX) && COD2_CODX
    /* An unknown denial gets no answer; sv_cracked turns every reply into an accept. */
    reset(); revision = COD2X_REVISION; svs.authorizeAddress = master;
    svs.challenges[5].adr = remote; svs.challenges[5].challenge = 19;
    argc = 5; argv[0] = "ipAuthorize"; argv[1] = "19"; argv[2] = "deny"; argv[3] = "SOMETHING_ELSE"; argv[4] = "123";
    SV_AuthorizeIpPacket(master);
    Verify(!packet[0] && svs.challenges[5].challenge == 0, "unknown denial clears silently");
    reset(); revision = COD2X_REVISION; svs.authorizeAddress = master; cracked = 1;
    svs.challenges[5].adr = remote; svs.challenges[5].challenge = 19;
    argc = 5; argv[0] = "ipAuthorize"; argv[1] = "19"; argv[2] = "deny"; argv[3] = "BAD_CDKEY"; argv[4] = "123";
    SV_AuthorizeIpPacket(master);
    Verify(!strcmp(packet, "challengeResponse 19"), "sv_cracked accepts a denied key");
#endif
    reset(); revision = COD2X_REVISION; svs.authorizeAddress = master;
    svs.challenges[5].adr = remote; svs.challenges[5].challenge = 19;
    argc = 5; argv[0] = "ipAuthorize"; argv[1] = "19"; argv[2] = "accept"; argv[3] = "KEY_IS_GOOD"; argv[4] = "123";
    SV_AuthorizeIpPacket(remote);
    Verify(!packet[0] && svs.challenges[5].guid == 0, "untrusted authorization source cannot accept");
    argv[1] = "20";
    SV_AuthorizeIpPacket(master);
    Verify(!packet[0] && svs.challenges[5].guid == 0, "unmatched authorization challenge cannot accept");
}

static void discovery(void)
{
    /* No CoD2x host, a host run as the released 1.4.6.8 (sv_cod2xRevision 6), and the current one. */
    static const int hosts[] = {0, 6, COD2X_REVISION};
    for (unsigned h = 0; h < sizeof(hosts) / sizeof(hosts[0]); ++h) {
        int host = hosts[h];
        reset(); revision=host; argc=2; argv[0]="getinfo"; argv[1]="nonce";
        void (*responses[])(netadr_t) = {SVC_Info, SVC_Status, SVC_GameCompleteStatus};
        for (unsigned i = 0; i < sizeof(responses) / sizeof(responses[0]); ++i) {
            /* getinfo keeps the stock 118, as in CoD2x; the others carry the protocol dvar. */
            const char *expected = "118";
#if defined(COD2_CODX) && COD2_CODX
            if (host >= 6 && responses[i] != SVC_Info) expected = "120";
#endif
            responses[i](remote);
            const char *info = strchr(packet, '\n');
            char line[8192] = "";
            if (info) {
                size_t n = strcspn(info + 1, "\n");
                assert(n < sizeof(line));
                memcpy(line, info + 1, n);
                line[n] = '\0';
            }
            Verify(info && !strcmp(Info_ValueForKey(line,"protocol"),expected), "discovery/status protocol follows owned host");
            Verify(info && !strcmp(Info_ValueForKey(line,"challenge"),"nonce"), "discovery challenge echoed");
        }
    }
}

static void status_roster(void)
{
    const netadr_t local = { .type = NA_LOOPBACK };
    reset();
    clients[1].state = 4;
    clients[1].ping = 19;
    strcpy(clients[1].name, "Guest");
    SVC_Status(local);
    Verify(strstr(packet, "\n0 19 \"Guest\"\n") != NULL, "score before game initialization");
    gameInitialized = 1;
    clients[0].state = 4;
    clients[0].ping = 8;
    strcpy(clients[0].name, "Host");
    settings[5].current.enabled = 1;
    SVC_Status(local);
    Verify(strstr(packet, "\n12 8 \"Host\"\n-7 19 \"Guest\"\n") != NULL, "signed scores by client slot");
    Verify(strstr(packet, "\\mod\\0\n") != NULL, "pure base game status");
    referencedIwd = "main/iw_00";
    SVC_Status(local);
    Verify(strstr(packet, "\\mod\\0\n") != NULL, "pure stock archive status");
    referencedIwd = "main/custom_map";
    SVC_Status(local);
    Verify(strstr(packet, "\\mod\\1\n") != NULL, "pure custom archive status");
    referencedIwd = "";
    gameDirectory = "testmod";
    SVC_Status(local);
    Verify(strstr(packet, "\\mod\\1\n") != NULL, "custom game directory status");
    gameDirectory = "";
    settings[5].current.enabled = 0;
    SVC_Status(local);
    Verify(strstr(packet, "\\mod\\1\n") != NULL, "impure server status");
}

static void admission_bans(void)
{
#if defined(COD2_CODX) && COD2_CODX
    for (int local = 0; local <= 1; ++local) {
        netadr_t from = remote;
        if (local) from.type = NA_LOOPBACK;
        for (int kind = 1; kind <= 2; ++kind) {
            prepare_connect(COD2X_REVISION,118,COD2X_REVISION,hwid,from);
            if (kind == 1) banned = 1;
            else { svs.tempBans[0].guid = -2033168971; svs.tempBans[0].banTime = 500; }
            SV_DirectConnect(from);
            Verify(connects == 0 && NET_CompareAdr(recipient,from), "HWID bans reject actual incoming address");
            Verify(strstr(packet,kind == 1 ? "permanently" : "temporarily") != NULL, "ban error class");
            if (!local) Verify(svs.challenges[5].challenge == 0, "banned remote challenge cleared");
        }
    }
    prepare_connect(COD2X_REVISION,118,COD2X_REVISION,hwid,remote);
    svs.tempBans[0].guid = -2033168971; svs.tempBans[0].banTime = -20000;
    SV_DirectConnect(remote);
    Verify(connects == 1, "expired HWID temp ban permits connection");
    prepare_connect(COD2X_REVISION,118,COD2X_REVISION,hwid,remote);
    svs.challenges[5].challenge = 20;
    SV_DirectConnect(remote);
    Verify(!connects && svs.challenges[5].guid == 123 && !packet[0], "invalid challenge is ignored without a reply");
#endif
}

#if defined(TEST_INVITATION) && !defined(COD2_ENGINE_ONLY)
static void invitations(int host)
{
    const char *first = "11111111111111111111111111111111", *next = "22222222222222222222222222222222";
    prepare_connect(host, 118, host, hwid, remote);
    const char *info = argv[1];
    argv[0] = "inviteOpen"; argv[1] = first;
    SV_Invitation_f();
    argc = 3; argv[0] = "invited"; argv[1] = info; argv[2] = next;
    SV_DirectConnect(remote);
    Verify(!connects && strstr(packet, "invitation has ended"), "unknown invitation refused");
    argv[2] = first;
    SV_DirectConnect(remote);
    Verify(connects == 1 && sv_invitation.guest[0] && !strstr(clients[0].userinfo, first), "admitted guest, no invitation in userinfo");
    clients[1].state = 4;
    argc = 2; argv[0] = "inviteClose"; argv[1] = next;
    SV_Invitation_f();
    Verify(clients[0].state == 2, "stale close leaves current guest");
    argv[1] = first;
    SV_Invitation_f();
    Verify(clients[0].state == 1 && clients[1].state == 4, "only guests leave");
    argv[0] = "inviteOpen"; argv[1] = next;
    SV_Invitation_f();
    argc = 3; argv[0] = "invited"; argv[1] = info; argv[2] = first;
    SV_DirectConnect(remote);
    Verify(connects == 1 && strstr(packet, "invitation has ended"), "old invitation stays closed");
    argv[2] = next;
    SV_DirectConnect(remote);
    Verify(connects == 2 && sv_invitation.guest[0], "fresh invitation works");
    argc = 2; argv[0] = "connect";
    SV_DirectConnect(remote);
    Verify(connects == 3 && !sv_invitation.guest[0], "direct reconnect clears membership");
    argv[0] = "inviteClose"; argv[1] = next;
    SV_Invitation_f();
    Verify(clients[0].state == 2 && clients[1].state == 4, "direct player in reused slot stays");
}
#endif

int main(void)
{
#if defined(TEST_INVITATION) && !defined(COD2_ENGINE_ONLY)
    invitations(0);
#if defined(COD2_CODX) && COD2_CODX
    invitations(COD2X_REVISION);
#endif
#endif
    challenge_forwarding();
    authorization_replies();
    admission_bans();
    connect_case(0,118,0,"",remote,1,123);
#if defined(COD2_CODX) && COD2_CODX
    connect_case(COD2X_REVISION,118,0,"",remote,0,0);
    connect_case(COD2X_REVISION,118,COD2X_REVISION-1,hwid,remote,0,0);
    connect_case(COD2X_REVISION,118,COD2X_REVISION,"short",remote,0,0);
    connect_case(COD2X_REVISION,118,COD2X_REVISION,"0123456789abcdef0123456789abcde",remote,0,0);
    connect_case(COD2X_REVISION,118,COD2X_REVISION,"0123456789abcdef0123456789abcdef0",remote,0,0);
    connect_case(COD2X_REVISION,120,COD2X_REVISION,hwid,remote,0,0);
    connect_case(COD2X_REVISION,118,COD2X_REVISION,hwid,remote,1,-2033168971);
    connect_case(COD2X_REVISION,118,COD2X_REVISION+1,hwid,remote,1,-2033168971);
    connect_case(COD2X_REVISION,118,COD2X_REVISION,"XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX",remote,1,1032264773);
    connect_case(COD2X_REVISION,118,COD2X_REVISION,"00000000000000000000000000000000",remote,1,-255302587);
    /* Independent FNV-1a zero vector: 28 'a' bytes, then 7c a6 75 82. */
    connect_case(COD2X_REVISION,118,COD2X_REVISION,"aaaaaaaaaaaaaaaaaaaaaaaaaaaa\x7c\xa6\x75\x82",remote,1,1);
    netadr_t local = remote;
    local.type = NA_LOOPBACK;
    connect_case(COD2X_REVISION,118,COD2X_REVISION,hwid,local,1,0);
    local.type = NA_BOT;
    connect_case(COD2X_REVISION,118,0,"",local,1,0);
    reject_case(115,COD2X_REVISION,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" COD2X_RELEASE "\n\nYour version is 1.0\nYou need version 1.3 and CoD2x\n");
    reject_case(116,COD2X_REVISION,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" COD2X_RELEASE "\n\nYour version is 1.1\nYou need version 1.3 and CoD2x\n");
    reject_case(117,COD2X_REVISION,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" COD2X_RELEASE "\n\nYour version is 1.2\nYou need version 1.3 and CoD2x\n");
    reject_case(120,COD2X_REVISION,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" COD2X_RELEASE "\n\nYour CoD2 version is unknown\n");
    reject_case(118,0,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" COD2X_RELEASE "\n\nDownload CoD2x at:\nhttp://cod2x.me/\n");
    reject_case(118,COD2X_REVISION,"short","error\n\x15You have invalid HWID2");
    /* A server run as the released 1.4.6.8 (sv_cod2xRevision 6) takes its players and newer ones,
       refuses older ones, and names 1.4.6.8 in every refusal. */
    connect_case(6,118,6,hwid,remote,1,-2033168971);
    connect_case(6,118,COD2X_REVISION,hwid,remote,1,-2033168971);
    connect_case(6,118,5,hwid,remote,0,0);
    connect_case(6,118,0,"",remote,0,0);
    connect_case(6,118,6,"short",remote,0,0);
    reject_host_case(6,118,5,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" "1.4.6.8\n\nUpdate CoD2x to version 1.4.6.8 or above\n");
    reject_host_case(6,118,0,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" "1.4.6.8\n\nDownload CoD2x at:\nhttp://cod2x.me/\n");
    reject_host_case(6,115,6,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15" "1.4.6.8\n\nYour version is 1.0\nYou need version 1.3 and CoD2x\n");
#if defined(COD2_CODX_147) && COD2_CODX_147
    Verify(ConfiguredCod2x_HostRevision() == 7, "opt-in host revision is seven");
    Verify(COD2X_REVISION == 7, "opt-in client revision is seven");
    Verify(!strcmp(ConfiguredCod2x_HostRelease(), COD2X_RELEASE), "client and host pins agree");
    connect_case(0,118,7,hwid,remote,1,123);
    reject_host_case(7,118,6,hwid,"error\nEXE_SERVER_IS_DIFFERENT_VER\x15"
                     "1.4.7.1-test.3\n\nUpdate CoD2x to version 1.4.7.1-test.3 or above\n");
    connect_case(7,118,7,hwid,remote,1,-2033168971);
    connect_case(7,118,8,hwid,remote,1,-2033168971);
#if !defined(COD2X_SCRIPT_IDENTITY_FIXTURE)
    script_147();
    wallbang_147();
    reset();
    zpam_147();
#endif
#else
    Verify(ConfiguredCod2x_HostRevision() == 6 &&
           !strcmp(ConfiguredCod2x_HostRelease(), "1.4.6.8"), "default host stays on the stable release");
#endif
#else
    connect_case(COD2X_REVISION,118,0,"",remote,1,123);
#endif
    discovery();
    status_roster();
    printf("host admission/auth/discovery: %d failures\n",failures);
    return failures != 0;
}
