#include "../fidelity/dvar_services.h"
#include "cod2x.h"
#include <assert.h>

#if defined(COD2_CODX) && COD2_CODX
#define EXPECTED_HOST_REVISION COD2X_HOST_REVISION
#define EXPECTED_PROTOCOL COD2X_PROTOCOL
#else
#define EXPECTED_HOST_REVISION 0
#define EXPECTED_PROTOCOL 118
#endif

#include "host_globals.h"
const dvar_t *sv_punkbuster, *sv_wwwDownload, *sv_wwwBaseURL, *sv_wwwDlDisconnected;
const dvar_t *net_lanauthorize;
server_t sv;
serverStatic_t svs;
void *imp_sv = &sv, *imp_svs = &svs;
static LegacyHacks legacy;
static LegacyHacks *legacyPointer = &legacy;
void *imp_legacyHacks = &legacyPointer;
static void *bgsPointer;
void *imp_bgs = &bgsPointer;
int sv_serverId_value, com_frameTime = 1000, com_errorEntered;
void *imp_com_frameTime = &com_frameTime, *imp_com_errorEntered = &com_errorEntered;
void *imp_dvar_modifiedFlags = &dvar_modifiedFlags;
void *imp_com_sv_running = &com_sv_running, *imp_sv_gametype = &sv_gametype;
void *imp_sv_maxclients = &sv_maxclients, *imp_sv_serverid = &sv_serverid;
void *imp_sv_serverId_value = &sv_serverId_value;
unsigned char mtlLoadGlob[4];
static clientActive_t client;
void *cl = &client;
static clientConnection_t connection;
static byte *connectionPointer = (byte *)&connection;
byte **clc_ptr = &connectionPointer;
int cl_connectedToPureServer;
static cg_t clientGame;
cg_t *cg = &clientGame;
static gentity_t entities[2];
static client_t hostClients[64];
static int begins, publications, clientResets, allResets, identityReads, gameplayStarts;
static int identityClears;
static char published[128], serialized[128];
static int valueindex;
static char value1[2][8192];
static int tracingFrame;
static char frameTrace[64];
static void frame_event(char event)
{
    if (tracingFrame) {
        size_t length = strlen(frameTrace);
        assert(length < sizeof(frameTrace) - 1);
        frameTrace[length] = event; frameTrace[length + 1] = 0;
    }
}

extern void Dvar_SetInt(const dvar_t *, int);
extern void Dvar_SetString(const dvar_t *, const char *);
extern void Dvar_SetStringByName(const char *, const char *);
extern void Dvar_SetFromStringByName(const char *, const char *);
extern Bool Dvar_GetBool(const char *);
extern void Dvar_SetCheatState(void);
extern void Dvar_ResetScriptInfo(void);
extern void Dvar_ClearModified(const dvar_t *);
extern const char *Dvar_GetString(const char *);

#if defined(COD2_CODX_147) && COD2_CODX_147
void G_Cod2xScoreHistoryClear(void) {}
#endif
void Cod2x_ResetAnimation(void) { ++allResets; }
void Cod2x_ResetClientAnimation(void) { ++clientResets; }
int Cod2x_ReadMachineHwid(char id[33]) { ++identityReads; memset(id, 'a', 32); id[32] = 0; return 1; }
int Cod2x_LimitedFPS(int fps, int limited) { return limited && (fps < 125 || fps > 250) ? 250 : fps; }
void Cod2x_FeaturesInit(void) {}
void Cod2x_FeaturesFrame(int active, int demo) { (void)active; (void)demo; frame_event('F'); }
void Cod2x_IwdSystemInfo(const char *names) { (void)names; }
void Cod2x_ReportInit(void) {}
void Cod2x_PoseInit(void) {}
int Cod2x_ShortHwid(void) { return 1; }
const char *Cod2x_HwidError(unsigned int *code) { *code = 0; CHECK(0); return "unexpected identity failure"; }
int Sys_Cod2xHwidRetry(unsigned int code, const char *error) { (void)code; (void)error; CHECK(0); return 0; }
/* Server service setup is outside this fixture; revision ownership uses the
   production Cod2x_ServerInit/Spawn/Shutdown bodies linked below. */
void SV_Cod2xServerInit(void) {}
void SV_Cod2xServerSpawned(void) {}
void GScr_Cod2xNetBeforeMapChange(int shutdown) { (void)shutdown; }
void GScr_Cod2xDropCallbacks(void) {}
void SV_Cod2xMatchBeforeMapChange(int shutdown) { (void)shutdown; }
void UI_LoadIngameMenus(void) {}
#if !defined(COD2_CODX) || !COD2_CODX
int Cod2x_GameVersion(void) { return 0; }
void Cod2x_Disconnect(void) {}
#endif
/* A jump in a recording puts back what the server set; no recording runs here. */
void CL_DemoRememberDvar(const char *name) { (void)name; }
void CL_DemoDvarChanged(const char *name) { (void)name; }

void Com_DPrintf(const char *format, ...) { (void)format; }
void Com_Memset(void *p, int value, int size) { memset(p, value, size); }
void SV_AddOperatorCommands(void) {}
void SV_RemoveOperatorCommands(void) {}
void SV_MasterShutdown(void) {}
void SV_ShutdownGameProgs(void) {}
void SV_FreeClients(void) { svs.clients = NULL; }
/* WS76's separate identity fixture executes the actual sidecar clear. */
void SV_Cod2xClearIdentities(void) { ++identityClears; }
void SV_DropClient(client_t *client_, const char *reason) { (void)reason; client_->state = 0; }
void SV_SendClientSnapshot(client_t *client_) { (void)client_; }
void SV_SendServerCommand(client_t *client_, svscmd_type type, const char *format, ...)
{
    va_list args;
    CHECK(client_ == &svs.clients[0]);
    CHECK(type == SV_CMD_RELIABLE);
    va_start(args, format);
    vsnprintf(published, sizeof(published), format, args);
    va_end(args);
    ++publications;
    CHECK(begins == publications); /* Original gameplay begin precedes publication. */
}
void ClientBegin(int num) { CHECK(num == 0); ++begins; }
gentity_t *SV_GentityNum(int num) { assert(num >= 0 && num < 2); return &entities[num]; }
void SV_RunFrame(void) { CHECK(Cod2x_GameVersion() == EXPECTED_HOST_REVISION); }
void SV_Heartbeat_f(void) {}
void SV_SetConfig(int start, int max, int count) { (void)start; (void)max; (void)count; }
void SV_SetGametype(void) {}
void SV_InitGameProgs(int savepersist)
{
    (void)savepersist;
    ++gameplayStarts;
    CHECK(Cod2x_GameVersion() == EXPECTED_HOST_REVISION);
}
void SV_RestartGameProgs(qboolean savepersist) { SV_InitGameProgs(savepersist); }
void SV_AddServerCommand(client_t *client_, svscmd_type type, const char *cmd)
{
    CHECK(client_ == &svs.clients[0] && type == SV_CMD_RELIABLE);
    CHECK(!strcmp(cmd, "B"));
}
void G_SetSavePersist(qboolean savepersist) { (void)savepersist; }
void FS_ConvertPath(char *path) { (void)path; }
void CL_InitLoad(const char *map, const char *game) { (void)map; (void)game; }
void CL_MapLoading(const char *map) { (void)map; Cod2x_Disconnect(); }
void CL_ShutdownAll(void) {}
void CL_StartLoading(const char *map, const char *game) { (void)map; (void)game; }
void CL_Disconnect(void) { Cod2x_Disconnect(); }
unsigned char CL_GetLocalClientActive(int num) { (void)num; return 0; }
void Com_Restart(void) {}
void Material_PreLoadAllShaderText(void) {}
void Com_LoadBsp(const char *path) { (void)path; }
void CM_LoadMap(const char *path, int *checksum) { (void)path; *checksum = 1; }
void Com_UnloadBsp(void) {}
void CM_LinkWorld(void) {}
void Material_LoadForServer(Bool forServer) {}
void Com_LoadSoundAliases(const char *path, const char *name, snd_alias_system_t type) { (void)path; (void)name; (void)type; }
void Com_AbortDObj(void) {}
void DObjAbort(void) {}
void XAnimAbort(void) {}
void Scr_Abort(void) {}
void Scr_ParseGameTypeList(void) {}
void FX_FreeSystem(void) {}
int FX_InitSystem(int num) { (void)num; return 0; }
void FX_CreateDefaultEffect(void) {}
void FS_Shutdown(int close) { (void)close; }
void FS_ClearIwdReferences(void) {}
void FS_Restart(int feed) { (void)feed; }
const char *FS_LoadedIwdChecksums(void) { return ""; }
const char *FS_LoadedIwdNames(void) { return ""; }
const char *FS_ReferencedIwdChecksums(void) { return ""; }
const char *FS_ReferencedIwdNames(void) { return ""; }
const char *GetBspExtension(void) { return "d3dbsp"; }
int Sys_Milliseconds(void) { return 1000; }
int Sys_MillisecondsRaw(void) { return 1000; }
int Com_CrtRand(void) { return 1; }
void Com_CrtSrand(unsigned int seed) { (void)seed; }
void NET_Sleep(int ms) { (void)ms; }
Bool NET_OutOfBandPrint(int source, netadr_t address, const char *text) { (void)source; (void)address; (void)text; return 1; }
int G_GetSavePersist(void) { return 0; }
const char *ClientConnect(int num, unsigned short id) { (void)num; (void)id; return NULL; }
void DBG_Hunk_PrintUsage(const char *text) { (void)text; }
void *Hunk_AllocInternal(int size) { (void)size; return NULL; }
void SV_Startup(void) { svs.clients = hostClients; Dvar_SetBool(com_sv_running, 1); }
void SV_ChangeMaxClients(void) {}
void SV_SetExpectedHunkUsage(char *map) { (void)map; }
char *Dvar_InfoString_Big(int flags)
{
    CHECK(flags == 8);
    const dvar_t *version = Dvar_FindVar("g_cod2x");
    snprintf(serialized, sizeof(serialized), "\\g_cod2x\\%d", version ? version->current.integer : 0);
    return serialized;
}
char *Dvar_InfoString(int flags) { (void)flags; return ""; }
void SV_SetConfigstring(int index, const char *text)
{
    if (index == 1)
        CHECK(strstr(text, va("\\g_cod2x\\%d", EXPECTED_HOST_REVISION)) != NULL);
}
void LargeLocal_LargeLocal(const LargeLocal *local, int size) { (void)local; CHECK(size == 0x2000); }
void *LargeLocal_GetBuf(const LargeLocal *local)
{
    static char buffers[2][8192];
    static int next;
    (void)local;
    return buffers[(next++) & 1];
}
void ZN10LargeLocalD1Ev(const LargeLocal *local) { (void)local; }
void FS_PureServerSetLoadedIwds(const char *sums, const char *names) { (void)sums; (void)names; }
void FS_PureServerSetReferencedIwds(const char *sums, const char *names) { (void)sums; (void)names; }
int NetHardening_ServerMaySetCvar(const char *name) { (void)name; return 1; }

#if HOST_HAS_MAP_CHANGE_GUARD
/* Callback absence for lifecycle tests; WS81 executes real callback/VM paths. */
qboolean GScr_Cod2xBeforeMapChange(qboolean shutdown, const char *source)
{
    (void)shutdown; (void)source; return 1;
}
char *SV_Cmd_Argv(int arg) { (void)arg; return ""; }
#endif
#include "host_map_change_source.h"
#include "host_info_source.h"
#include "host_server_source.h"
#include "host_begin_source.h"
#include "host_restart_source.h"
#include "host_systeminfo_source.h"
#include "host_reliable_source.h"

clientConnection_t *clientConnections = &connection;
LegacyHacks *legacyHacks = &legacy;
snd_local_t g_snd;
void Cod2x_FeaturesClientState(int state) { (void)state; frame_event('C'); }
void Cod2x_HideServerIpFrame(const char *info) { (void)info; frame_event('I'); }
const char *CL_GetConfigString(int index) { (void)index; return ""; }
void CG_Cod2xSpectatorFrame(void) { frame_event('X'); }
void Cod2x_FeaturesUpdateFrame(void) { frame_event('U'); }
void SV_Cod2xUpdaterFrame(void) { frame_event('S'); }
void GScr_Cod2xHttpFrame(void) { frame_event('H'); }
void GScr_Cod2xWebSocketFrame(void) { frame_event('W'); }
void SV_Cod2xMatchFrame(void) { frame_event('M'); }
void SV_Cod2xZpamFrame(void) { frame_event('Z'); }
void Cod2x_IwdFrame(int state) { (void)state; frame_event('J'); }
void CG_Cod2xRadarFrame(void) { frame_event('R'); }
static void Cod2x_DemoClientFrame(void) { frame_event('D'); }
void Cod2x_VmixFrame(int state) { (void)state; frame_event('V'); }
#include "host_frame_source.h"

static void systemInfo(const char *text, int demo)
{
    client.gameState.stringOffsets[1] = 0;
    strcpy(client.gameState.stringData, text);
    connection.demoplaying = demo;
    CL_SystemInfoChanged();
}

#ifndef DEDICATED
static void checkDownloadPreference(void)
{
    const dvar_t *downloads = Dvar_RegisterBool("cl_allowDownload", 1, 0x1001);
    Dvar_SetFromStringByName("cl_allowDownload", "0");
    CHECK(!downloads->current.enabled);
    systemInfo("\\cl_allowDownload\\1\\sv_allowDownload\\1\\sv_serverid\\21", 0);
    CHECK(!downloads->current.enabled);
    CHECK(client.serverId == 21 && Dvar_GetBool("sv_allowDownload"));
    CG_SetClientDvarFromServer("CL_ALLOWDOWNLOAD", "1");
    CHECK(!downloads->current.enabled);

    Dvar_SetFromStringByName("cl_allowDownload", "1");
    systemInfo("\\CL_ALLOWDOWNLOAD\\0\\sv_allowDownload\\0", 0);
    CHECK(downloads->current.enabled && !Dvar_GetBool("sv_allowDownload"));
    CG_SetClientDvarFromServer("cl_allowDownload", "0");
    CHECK(downloads->current.enabled);
}
#endif

static void checkHost(void)
{
    CHECK(Cod2x_GameVersion() == EXPECTED_HOST_REVISION);
    CHECK(Dvar_FindVar("g_cod2x")->current.integer == EXPECTED_HOST_REVISION);
#ifdef COD2X_HOST_REVISION
    CHECK(Cod2x_ServerActive());
    CHECK(Cod2x_ServerGameVersion() == EXPECTED_HOST_REVISION);
#endif
}

int main(void)
{
    Dvar_Init();
#ifdef DEDICATED
    com_dedicated = Dvar_RegisterInt("dedicated", 1, 0, 2, 0);
#else
    com_dedicated = Dvar_RegisterInt("dedicated", 0, 0, 2, 0);
#endif
    com_sv_running = Dvar_RegisterBool("sv_running", 0, 0);
    cl_paused = Dvar_RegisterInt("cl_paused", 0, 0, 1, 0);
    SV_Init();
    CHECK(Dvar_FindVar("protocol")->current.integer == EXPECTED_PROTOCOL);
    CHECK(Dvar_FindVar("protocol")->domain.integer.min == EXPECTED_PROTOCOL);
    CHECK(Dvar_FindVar("protocol")->domain.integer.max == EXPECTED_PROTOCOL);
#if !defined(COD2_CODX) || !COD2_CODX
    CHECK(Dvar_FindVar("g_cod2x") == NULL);
    SV_SpawnServer("stock_fixture");
    static client_t stockClient;
    svs.clients = &stockClient;
    Dvar_SetInt(sv_maxclients, 1);
    usercmd_t stockCmd = {0};
    SV_ClientEnterWorld(&stockClient, (const dvar_t *(*)[4])&stockCmd);
    CHECK(begins == 1 && publications == 0);
    stockClient.state = 0;
    svs.clients = NULL;
    SV_Shutdown("stock fixture shutdown");
    CHECK(identityReads == 0 && clientResets == 0 && allResets == 0);
#ifndef DEDICATED
    checkDownloadPreference();
#endif
    Dvar_Shutdown();
    FINISH("stock native lifecycle control");
#else
    CHECK(Dvar_FindVar("g_cod2x") != NULL); /* Dedicated registration is not client-owned. */
    CHECK(identityReads == 0 && Dvar_FindVar("cl_hwid2") == NULL);
    if (!Dvar_FindVar("g_cod2x"))
        FINISH("host lifecycle: missing dedicated registration");
    const dvar_t *shared = Dvar_FindVar("g_cod2x");
#ifdef DEDICATED
    CHECK(Dvar_FindVar("g_competitive")->flags == 0x1008);
    CHECK(shared->current.integer == EXPECTED_HOST_REVISION);
    CHECK(shared->domain.integer.min == EXPECTED_HOST_REVISION);
    CHECK(shared->domain.integer.max == EXPECTED_HOST_REVISION);
    CHECK(!shared->modified);
#else
    CHECK(Dvar_FindVar("g_competitive")->flags == 0x1018);
#endif
    CHECK(Dvar_FindVar("sv_playerBroadcastLimit")->current.integer == 15);
    CHECK(Dvar_FindVar("g_shotgun_spread_fix")->current.enabled);
#if HOST_HAS_FRAME_DISPATCH
    static snd_channelvolgroup channelVolume;
    g_snd.channelvol = &channelVolume;
    legacy.cl_running = 1;
    tracingFrame = 1;
    Com_Cod2xFrame();
    tracingFrame = 0;
#ifdef DEDICATED
    CHECK(!strcmp(frameTrace, "SHWMZ"));
#else
    CHECK(!strcmp(frameTrace, "FCIXUSHWMZJRDV"));
#endif
    printf("extension frame trace before engine: %s\n", frameTrace);
#endif
    SV_SpawnServer("fixture");
    checkHost();
    CHECK(gameplayStarts == 1);
    CHECK(identityReads == 0);
    CHECK(shared->domain.integer.min == EXPECTED_HOST_REVISION && shared->domain.integer.max == EXPECTED_HOST_REVISION);
    Dvar_SetInt(shared, 0);
    checkHost();

#ifndef DEDICATED
    Dvar_SetInt(com_dedicated, 0);
    Cod2x_Init();
    Cod2x_PrepareConnect();
    const dvar_t *version = Dvar_FindVar("protocol_cod2x");
    CHECK(version && (version->flags & 2) && version->current.integer == COD2X_REVISION);
    CHECK(version->domain.integer.min == COD2X_REVISION && version->domain.integer.max == COD2X_REVISION);
    CHECK(!strcmp(Dvar_FindVar("cl_cod2x_version")->current.string, COD2X_VERSION));
    CHECK(Dvar_FindVar("g_cod2x") == shared && identityReads == 1);
    CHECK(Cod2x_GameVersion() == EXPECTED_HOST_REVISION);

    /* Explicit defaults and the generic systeminfo loop must respect ownership. */
    systemInfo("\\g_cod2x\\6\\g_competitive\\1\\sv_serverid\\17", 0);
    checkHost();
    CHECK(!Dvar_FindVar("g_competitive")->current.enabled);
    CG_SetClientDvarFromServer("G_COD2X", "6");
    checkHost();
    systemInfo("\\sv_serverid\\18", 0);
    checkHost();
    Dvar_SetBool(Dvar_FindVar("g_competitive"), 1);
    systemInfo("\\g_cod2x\\6\\g_competitive\\0", 0);
    CHECK(Dvar_FindVar("g_competitive")->current.enabled);
    Cod2x_Disconnect();
    checkHost();
    CHECK(!Dvar_FindVar("g_competitive")->current.enabled);
    Dvar_SetBool(Dvar_FindVar("g_competitive"), 0);
    CHECK(clientResets == 0 && allResets == 0);
#endif

    /* Soft restart reasserts before gameplay; full spawn republishes systeminfo. */
    ((dvar_t *)shared)->current.integer = 0;
    SV_InitDvar();
    checkHost();
    SV_SpawnServer("fixture_restart");
    checkHost();
    CHECK(gameplayStarts == 2);

    static client_t hostClient;
    svs.clients = &hostClient;
    Dvar_SetInt(sv_maxclients, 1);
    usercmd_t cmd = {0};
    SV_ClientEnterWorld(&hostClient, (const dvar_t *(*)[4])&cmd);
    CHECK(begins == 1 && publications == 1);
    CHECK(!strcmp(published, va("v g_cod2x \"%d\"", EXPECTED_HOST_REVISION)));
    Dvar_ClearModified(sv_maxclients);
    ++com_frameTime;
    ((dvar_t *)shared)->current.integer = 0;
    SV_MapRestart(1);
    checkHost();
    CHECK(begins == 2 && publications == 2);
    CHECK(!strcmp(published, va("v g_cod2x \"%d\"", EXPECTED_HOST_REVISION)));
    CHECK(gameplayStarts == 3);
    SV_MapRestart(0);
    checkHost();
    CHECK(gameplayStarts == 4);
    SV_ClientEnterWorld(&hostClient, (const dvar_t *(*)[4])&cmd);
    CHECK(begins == 3 && publications == 3);
    hostClient.state = 0;
    svs.clients = NULL;
    SV_Shutdown("fixture shutdown");
    CHECK(identityClears == HOST_HAS_IDENTITY_CLEANUP);
    CHECK(Cod2x_GameVersion() ==
#ifdef DEDICATED
          EXPECTED_HOST_REVISION
#else
          0
#endif
    );
#ifdef COD2X_HOST_REVISION
    CHECK(!Cod2x_ServerActive() && Cod2x_ServerGameVersion() == 0);
    CHECK(shared->domain.integer.min ==
#ifdef DEDICATED
          EXPECTED_HOST_REVISION
#else
          0
#endif
          && shared->domain.integer.max == COD2X_REVISION);
#endif

#ifndef DEDICATED
#if defined(COD2_CODX_147) && COD2_CODX_147
    systemInfo("\\g_cod2x\\7", 0);
    CHECK(Cod2x_GameVersion() == 7);
    systemInfo("\\g_cod2x\\6", 0);
    CHECK(Cod2x_GameVersion() == 6);
    systemInfo("\\g_cod2x\\7", 1);
    CHECK(Cod2x_GameVersion() == 7);
    systemInfo("\\sv_serverid\\18", 1);
    CHECK(Cod2x_GameVersion() == 0);
    systemInfo("\\g_cod2x\\8", 1);
    CHECK(Cod2x_GameVersion() == 7);
    Cod2x_Disconnect();
    CHECK(Cod2x_GameVersion() == 0);
#endif
    /* Actual systeminfo/reliable dispatch drives remote 0 -> 6 -> 0 transitions. */
    const dvar_t *fps = Dvar_RegisterInt("com_maxfps", 333, 0, 1000, 1);
    systemInfo("\\sv_serverid\\19", 0);
    CHECK(Cod2x_GameVersion() == 0);
    systemInfo("\\g_cod2x\\6\\g_competitive\\1", 0);
    CHECK(Cod2x_GameVersion() == 6);
    Cod2x_Frame(1, 0);
    CHECK(Cod2x_Competitive() && fps->domain.integer.min == 125);
    ((dvar_t *)Dvar_FindVar("g_competitive"))->modified = 1;
    Cod2x_Frame(1, 1);
    CHECK(!Cod2x_Competitive() && fps->domain.integer.min == 0);
    CG_SetClientDvarFromServer("g_cod2x", "3");
    CHECK(Cod2x_GameVersion() == 3);
    systemInfo("\\sv_serverid\\20", 0);
    Cod2x_Frame(1, 0);
    CHECK(Cod2x_GameVersion() == 0 && !Cod2x_Competitive());
    CHECK(fps->domain.integer.max == 1000);
    systemInfo("\\g_cod2x\\6\\g_competitive\\1", 1);
    Cod2x_Frame(1, 1);
    CHECK(Cod2x_GameVersion() == 6 && !Cod2x_Competitive());
    Cod2x_Disconnect();
    CHECK(Cod2x_GameVersion() == 0 && !Cod2x_Competitive());
    systemInfo("\\g_cod2x\\6\\g_competitive\\1", 0);
    SV_SpawnServer("fixture_after_remote");
    checkHost();
    CHECK(!Dvar_FindVar("g_competitive")->current.enabled);
    SV_Shutdown("fixture final shutdown");
    CHECK(identityClears == 2 * HOST_HAS_IDENTITY_CLEANUP);
#endif
#ifndef DEDICATED
    checkDownloadPreference();
#endif
    Dvar_Shutdown();
    FINISH("native host lifecycle, revision ownership, begin, restart and remote policy");
#endif
}
