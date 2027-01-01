#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
#include "com_random.h"
#endif
#include "PC/qcommon/port_debug.h"
#include "common_types.h"
#if COD2_RECONCILED
#define COD2_IMAGE_CONSTANT_4096 4096
#else
#define COD2_IMAGE_CONSTANT_4096 (int)&__mh_execute_header
#endif
#include "imports.h"
#include "bytematch.h"
#include "cod2_feature_config.h"
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "PC/qcommon/cod2x.h"
#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#include "cod2x_udp_operations.h"
#endif
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "cod2x_server.h"
#endif
#include <string.h>
#include <stdlib.h>
/* dvar globals */
extern const dvar_t *cl_paused;
extern const dvar_t *com_dedicated;
extern const dvar_t *com_expectedHunkUsage;
extern const dvar_t *com_sv_running;
#if COD2_CLIENT_AUTOBIND
extern void NET_SetHosting(qboolean active);
#endif
extern const dvar_t *rcon_password;
extern const dvar_t *sv_allowAnonymous;
extern const dvar_t *sv_allowDownload;
extern const dvar_t *sv_allowedClan1;
extern const dvar_t *sv_allowedClan2;
extern const dvar_t *sv_cheats;
extern const dvar_t *sv_debugRate;
extern const dvar_t *sv_debugReliableCmds;
extern const dvar_t *sv_disableClientConsole;
extern const dvar_t *sv_floodProtect;
extern const dvar_t *sv_fps;
extern const dvar_t *sv_gametype;
extern const dvar_t *sv_hostname;
extern const dvar_t *sv_iwdNames;
extern const dvar_t *sv_iwds;
extern const dvar_t *sv_kickBanTime;
extern const dvar_t *sv_mapRotation;
extern const dvar_t *sv_mapRotationCurrent;
extern const dvar_t *sv_mapname;
extern const dvar_t *sv_maxPing;
extern const dvar_t *sv_maxRate;
extern const dvar_t *sv_maxclients;
extern const dvar_t *sv_minPing;
extern const dvar_t *sv_packet_info;
extern const dvar_t *sv_padPackets;
extern const dvar_t *sv_privateClients;
extern const dvar_t *sv_privatePassword;
extern const dvar_t *sv_pure;
extern const dvar_t *sv_reconnectlimit;
extern const dvar_t *sv_referencedIwdNames;
extern const dvar_t *sv_referencedIwds;
extern const dvar_t *sv_serverid;
extern const dvar_t *sv_showAverageBPS;
extern const dvar_t *sv_showCommands;
extern const dvar_t *sv_timeout;
extern const dvar_t *sv_voice;
extern const dvar_t *sv_voiceQuality;
extern const dvar_t *sv_zombietime;

extern int sv_serverId_value;

#if COD2_IS_PATCH_13

const dvar_t *sv_punkbuster;
const dvar_t *sv_wwwDownload;
const dvar_t *sv_wwwBaseURL;
const dvar_t *sv_wwwDlDisconnected;
#endif

extern byte sv_ptr[];
extern byte svs_ptr[];
extern byte *sv_maxclients_dvar;
extern byte *sv_gametype_dvar;
extern byte *sv_dedicated_dvar;
extern byte *sv_running_dvar;
extern byte *sv_serverid_dvar;
extern byte *sv_expectedHunkUsage_dvar;
extern byte *sv_mapname_dvar;
extern byte *sv_privateClients_dvar;
extern byte *sv_hostname_dvar;
extern byte *sv_maxRate_dvar;
extern byte *sv_minPing_dvar;
extern byte *sv_maxPing_dvar;
extern byte *sv_floodProtect_dvar;
extern byte *sv_allowAnonymous_dvar;
extern byte *sv_showCommands_dvar;
extern byte *sv_disableClientConsole_dvar;
extern byte *sv_voice_dvar;
extern byte *sv_voiceQuality_dvar;
extern byte *sv_cheats_dvar;
extern byte *sv_pure_dvar;
extern byte *sv_iwds_dvar;
extern byte *sv_iwdNames_dvar;
extern byte *sv_referencedIwds_dvar;
extern byte *sv_referencedIwdNames_dvar;
extern byte *rcon_password_dvar;
extern byte *sv_privatePassword_dvar;
extern byte *sv_fps_dvar;
extern byte *sv_timeout_dvar;
extern byte *sv_zombietime_dvar;
extern byte *sv_allowDownload_dvar;
extern byte *sv_reconnectlimit_dvar;
extern byte *sv_padPackets_dvar;
extern byte *sv_allowedClan1_dvar;
extern byte *sv_allowedClan2_dvar;
extern byte *sv_packet_info_dvar;
extern byte *sv_showAverageBPS_dvar;
extern byte *sv_kickBanTime_dvar;
extern byte *sv_mapRotation_dvar;
extern byte *sv_mapRotationCurrent_dvar;
extern byte *sv_debugRate_dvar;
extern byte *sv_debugReliableCmds_dvar;
#if defined(COD2_X64)
extern const dvar_t *nextmap;
#else
extern int nextmap;
#endif
extern byte *com_dvarflags_ptr;
extern byte *com_checksumFeed_dvar;
extern void *imp_com_errorEntered;

extern byte *sv_com_dvarDump_ptr;

extern void Com_Error(int code, const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern int I_stricmp(const char *s1, const char *s2);
extern int stricmp(const char *s1, const char *s2);
extern void *Z_MallocInternal(int size);
extern void Z_FreeInternal(void *ptr);
extern void *Z_VirtualAllocInternal(int size);
extern void Z_VirtualFreeInternal(void *ptr);
extern void *Hunk_AllocInternal(int size);
extern void *Hunk_AllocateTempMemoryInternal(int size);
extern void Hunk_FreeTempMemory(void *buf);
extern int FS_FOpenFileByMode(const char *qpath, fileHandle_t *f, int mode);
extern int FS_Read(void *buffer, int len, fileHandle_t f);
extern void FS_FCloseFile(fileHandle_t f);
extern char *Com_Parse(const char **data_p);
extern void ReplaceStringInternal(const char **dest, const char *src);
extern char *CopyStringInternal(const char *in);
extern void SV_SendServerCommand(client_t *client, svscmd_type type, const char *fmt, ...);
#if COD2_HOSTED
#include "sv_init_mp/01.inc"
#else
extern dvar_t *Dvar_RegisterString(const char *dvarName, const char *defaultValue, int flags);
extern dvar_t *Dvar_RegisterInt(const char *dvarName, int defaultValue, int min, int max, int flags);
extern dvar_t *Dvar_RegisterBool(const char *dvarName, qboolean defaultValue, int flags);
extern dvar_t *Dvar_RegisterFloat(const char *dvarName, float defaultValue, float min, float max, int flags);
#endif
extern void Dvar_SetInt(const dvar_t *dvar, int value);
#if !COD2_HOSTED
extern void Dvar_SetBool(dvar_t *dvar, int value);
#endif
extern void Dvar_SetString(const dvar_t *dvar, const char *value);
extern void Dvar_SetStringByName(const char *dvarName, const char *value);
extern void Dvar_ClearModified(const dvar_t *dvar);
extern void Dvar_ResetScriptInfo(void);
extern char *Dvar_InfoString(int bit);
extern char *Dvar_InfoString_Big(int bit);
extern char *Info_ValueForKey(const char *s, const char *key);
extern void Com_Memset(void *dest, const int val, int count);
extern void SV_AddOperatorCommands(void);
extern void SV_RemoveOperatorCommands(void);
extern void SV_MasterShutdown(void);
extern void SV_ShutdownGameProgs(void);
extern void SV_FreeClients(void);
extern void Dvar_SetSizedLimit(const char *dvarName, int limit);
extern void SV_DropClient(client_t *client, const char *reason);
extern void SV_SendClientSnapshot(client_t *client);
extern void SV_RunFrame(void);
extern void SV_Heartbeat_f(void);
extern void SV_MasterGameCompleteStatus(void);
extern void SV_SetConfig(int start, int max, int count);
extern void SV_SetGametype(void);
extern void SV_InitGameProgs(int savepersist);
extern gentity_t * SV_GentityNum(int num);
extern void CL_InitLoad(const char *server, const char *gametype);
extern void CL_MapLoading(const char *server);
extern void CL_ShutdownAll(void);
extern void CL_StartLoading(const char *server, const char *gametype);
extern void CL_Disconnect(void);
extern unsigned char CL_GetLocalClientActive(int localClientNum);
extern void UI_LoadIngameMenus(void);
extern void Com_Restart(void);
extern void Material_PreLoadAllShaderText(void);
extern void Com_LoadBsp(const char *filename);
extern void CM_LoadMap(const char *name, int *checksum);
extern void Com_UnloadBsp(void);
extern void CM_LinkWorld(void);
extern void Com_LoadSoundAliases(const char *filename, const char *name, snd_alias_system_t type);
extern void Com_AbortDObj(void);
extern void DObjAbort(void);
extern void XAnimAbort(void);
extern void Scr_Abort(void);
extern void Scr_ParseGameTypeList(void);
extern void FX_FreeSystem(void);
extern int FX_InitSystem(int dummy);
#if COD2_RECONCILED && !defined(DEDICATED)
extern void Material_LoadForServer(Bool forServer);
#endif
extern void FX_CreateDefaultEffect(void);
extern void FS_Shutdown(int closemfp);
extern void FS_ClearIwdReferences(void);
extern void FS_Restart(int checksumFeed);
extern const char *FS_LoadedIwdChecksums(void);
extern const char *FS_LoadedIwdNames(void);
extern const char *FS_ReferencedIwdChecksums(void);
extern const char *FS_ReferencedIwdNames(void);
extern const char *GetBspExtension(void);
extern int Sys_Milliseconds(void);
extern int Sys_MillisecondsRaw(void);
extern void NET_Sleep(int msec);
extern Bool NET_OutOfBandPrint(int sock, netadr_t adr, const char *data);
extern int G_GetSavePersist(void);
extern char *ClientConnect(int clientNum, int scriptPersId);
extern int __mh_execute_header;

#if COD2_RECONCILED
/* Retail uses the absolute symbol value for DVAR_CHANGEABLE_RESET. The
 * WebAssembly linker assigns an ordinary data address to its stand-in. */
#define SV_RESET_FLAGS 0x1000
#else
#define SV_RESET_FLAGS (int)&__mh_execute_header
#endif

#define SV_STATE_OFF 0x0
#define SV_CHECKSUM_OFF 0x8
#define SV_CONFIGSTRINGS_OFF 0x418
#define SV_NUMENTITIES_OFF 0x5F424

COD2_ASSERT_FIELD(server_t, state,         0x0);
COD2_ASSERT_FIELD(server_t, restarting,    0x4);
COD2_ASSERT_FIELD(server_t, checksumFeed,  0xc);
COD2_ASSERT_FIELD(server_t, configstrings, 0x418);
COD2_ASSERT_FIELD(server_t, num_entities,  0x5f424);
COD2_ASSERT_FIELD(server_t, gametype,      0x5f4f4);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "cod2x_client_identity.h"
#endif

#if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE
#    define SV_CONFIGSTRING_SLOT(svbase, index) (((server_t *)(svbase))->configstrings[(index)])
#else
#    define SV_CONFIGSTRING_SLOT(svbase, index) (*(const char **)((byte *)(svbase) + SV_CONFIGSTRINGS_OFF + (index) * 4))
#endif

/* Retail reads the server_t static global directly (compile-time address); routing
 * through imp_sv adds a runtime pointer load. imp_sv == &sv, so &sv is equivalent
 * and byte-correct (mirrors the imp_->direct-global dvar refactor). */
extern server_t sv;

Bool SV_Loaded(void);
void SV_GetConfigstring(int index, char *buffer, int bufferSize);
const char *SV_GetConfigstringConst(int index);
void SV_SetUserinfo(int index, const char *val);
void SV_GetUserinfo(int index, char *buffer, int bufferSize);
void SV_SetExpectedHunkUsage(char *mapname);
void SV_EnableArchivedSnapshot(qboolean bEnable);
void SV_InitArchivedSnapshot(void);
void SV_InitDvar(void);
void SV_Init(void);
void SV_SetConfigstring(const int index, const char *val);
void SV_SetConfigValueForKey(int start, int max, const char *key, const char *value);
void SV_Shutdown(char *finalmsg);
void SV_Startup(void);
void SV_ChangeMaxClients(void);
void SV_SpawnServer(const char *server);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "cod2x_stop_gametype.h"
void Com_DPrintf(const char *fmt, ...);
#endif

static void SV_ClearServer(void);
static void SV_FreeArchivedSnapshotBuffers(void);
static void SV_FreeServerStructure(void);
static void SV_TouchMemory(void);
static void SV_DropAllClients(void);
static void SV_InitMaxClients(void);
static void SV_SendMapChange(void);

Bool SV_Loaded(void)
{
    return sv.state == 2;
}

void SV_GetConfigstring(int index, char *buffer, int bufferSize)
{
    const char *s;

    if (bufferSize < 1) {
        Com_Error(1, "\025SV_GetConfigstring: bufferSize == %i", bufferSize);
    }
    if ((unsigned int)index > 0x7ff) {
        Com_Error(1, "\025SV_GetConfigstring: bad index %i\n", index);
    }

    s = SV_CONFIGSTRING_SLOT(&sv, index);
    if (!s) {
        *buffer = '\0';
        return;
    }

    I_strncpyz(buffer, s, bufferSize);
}

const char *SV_GetConfigstringConst(int index)
{
    byte *sv;
    const char *s;
    const char *result = "";

    sv = (byte *)imp_sv;
    s = SV_CONFIGSTRING_SLOT(sv, index);
    if (s)
        result = s;
    return result;
}

void SV_SetUserinfo(int index, const char *val)
{
    byte *svs;
    byte *client;
    const char *name;

    if (index < 0 || index >= (sv_maxclients)->current.integer) {
#if COD2_RECONCILED
        Com_Error(1, "\025SV_SetUserinfo: bad index %i\n", index);
#else
        Com_Error(1, "SV_SetUserinfo: bad index %i\n", index);
#endif
    }

    if (!val)
        val = "";

    {
        serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;

        I_strncpyz(svsPtr->clients[index].userinfo, val, 0x400);
        name = (const char *)Info_ValueForKey(val, "name");
        I_strncpyz(svsPtr->clients[index].name, name, 0x20);
    }
}

void SV_GetUserinfo(int index, char *buffer, int bufferSize)
{
    byte *svs;
    byte *client;

    if (bufferSize <= 0) {
        Com_Error(1, "\025SV_GetUserinfo: bufferSize == %i", bufferSize);
    }
    if (index < 0 || index >= (sv_maxclients)->current.integer) {
        Com_Error(1, "\025SV_GetUserinfo: bad index %i\n", index);
    }

    {
        serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
        client_t *cl = &svsPtr->clients[index];

        I_strncpyz(buffer, cl->userinfo, bufferSize);
    }
}

void SV_SetExpectedHunkUsage(char *mapname)
{
    fileHandle_t handle;
    int len;
    char *buf;
    char *buftrav;
    char *token;

    len = FS_FOpenFileByMode("hunkusage.dat", &handle, 0);
    if (len < 0)
        return;

    buf = (char *)Z_MallocInternal(len + 1);
    memset(buf, 0, len + 1);
    FS_Read(buf, len, handle);
    FS_FCloseFile(handle);
    buftrav = buf;

    while (1) {
        token = Com_Parse((const char **)&buftrav);
        if (!token || *token == '\0')
            break;
        if (I_stricmp(token, mapname) == 0) {
            token = Com_Parse((const char **)&buftrav);
            if (!token || *token == '\0')
                continue;
            Dvar_SetInt( (dvar_t *)(com_expectedHunkUsage), atoi(token));
            Z_FreeInternal(buf);
            return;
        }
    }

    Z_FreeInternal(buf);
}

void SV_EnableArchivedSnapshot(qboolean bEnable)
{
    serverStatic_t *svs;

    svs = (serverStatic_t *)imp_svs;
    svs->archiveEnabled = bEnable;

    if (!bEnable)
        return;
    if (svs->archivedSnapshotFrames)
        return;

    *(void **)&svs->cachedSnapshotEntities = Z_MallocInternal(0x450000);
    *(void **)&svs->cachedSnapshotClients = Z_MallocInternal(0x2708000);
    *(void **)&svs->archivedSnapshotFrames = Z_MallocInternal(0x2580);
    svs->archivedSnapshotBuffer = (byte *)(Z_MallocInternal(0x2000000));
    svs->cachedSnapshotFrames = (cachedSnapshot_t *)(Z_MallocInternal(0x3800));
}

void SV_InitArchivedSnapshot(void)
{
    serverStatic_t *svs;

    svs = (serverStatic_t *)imp_svs;
    svs->archiveEnabled = 0;
    svs->nextArchivedSnapshotFrames = 0;
    svs->nextArchivedSnapshotBuffer = 0;
    svs->nextCachedSnapshotEntities = 0;
    svs->nextCachedSnapshotClients = 0;
    svs->nextCachedSnapshotFrames = 0;
}

void SV_InitDvar(void)
{
    Dvar_ResetScriptInfo();
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    Cod2x_ServerSpawn();
#endif
}

void SV_Init(void)
{
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    Cod2x_ServerInit(com_dedicated->current.integer != 0);
    SV_Cod2xUdpInit();
    SV_Cod2xServerInit();
#elif COD2_HOSTED && defined(COD2_CODX) && COD2_CODX
#if COD2_FEATURE_SCRIPT_NET
    Dvar_RegisterString("match_login", "", 0x12);
#endif
    SV_Cod2xServerInit();
#endif
    SV_AddOperatorCommands();

    sv_gametype = Dvar_RegisterString("g_gametype", "dm", 0x1024);
    Dvar_RegisterString("sv_keywords", "", 0x1004);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    {
        int protocol = Cod2x_HostRevision() >= COD2X_HOST_REVISION_MIN ? COD2X_PROTOCOL : COD2X_CONNECT_PROTOCOL;
        Dvar_RegisterInt("protocol", protocol, protocol, protocol, 0x1044);
    }
#else
    Dvar_RegisterInt("protocol", 0x76, 0x76, 0x76, 0x1044);
#endif
    sv_mapname = Dvar_RegisterString("mapname", "", 0x1044);
    sv_privateClients = Dvar_RegisterInt("sv_privateClients", 0, 0, 0x40, 0x1004);
    sv_maxclients = Dvar_RegisterInt("sv_maxclients", 20, 1, 0x40, 0x1025);
    sv_hostname = Dvar_RegisterString("sv_hostname", "CoD2Host", 0x1005);
#if COD2_IS_PATCH_13
#if COD2_SYSTEM_SDK /* No PunkBuster provider on these ports. */
    extern void Dvar_SetBoolByName(const char *, unsigned char);
    sv_punkbuster = Dvar_RegisterBool("sv_punkbuster", 0, 0x1055);
    Dvar_SetBoolByName("sv_punkbuster", 0); /* Never advertise unavailable protection. */
#else
    sv_punkbuster = Dvar_RegisterBool("sv_punkbuster", 0, 0x1015);
#endif
#endif
    sv_maxRate = Dvar_RegisterInt("sv_maxRate", 0, 0, 25000, 0x1005);
    sv_minPing = Dvar_RegisterInt("sv_minPing", 0, 0, 999, 0x1005);
    sv_maxPing = Dvar_RegisterInt("sv_maxPing", 0, 0, 999, 0x1005);
    sv_floodProtect = Dvar_RegisterBool("sv_floodProtect", 1, 0x1005);
    sv_allowAnonymous = Dvar_RegisterBool("sv_allowAnonymous", 0, 0x1004);
    sv_showCommands = Dvar_RegisterBool("sv_showCommands", 0, SV_RESET_FLAGS);
    sv_disableClientConsole = Dvar_RegisterBool("sv_disableClientConsole", 0, 0x1008);
    sv_voice = Dvar_RegisterBool("sv_voice", 0, 0x100d);
    sv_voiceQuality = Dvar_RegisterInt("sv_voiceQuality", 1, 0, 9, 0x1008);
    sv_cheats = Dvar_RegisterBool("sv_cheats", 0, 0x1018);
    sv_serverid = Dvar_RegisterInt("sv_serverid", 0, (int)0x80000000, 0x7fffffff, 0x1048);
    sv_pure = Dvar_RegisterBool("sv_pure", 1, 0x100c);
    sv_iwds = Dvar_RegisterString("sv_iwds", "", 0x1048);
    sv_iwdNames = Dvar_RegisterString("sv_iwdNames", "", 0x1048);
    sv_referencedIwds = Dvar_RegisterString("sv_referencedIwds", "", 0x1048);
    sv_referencedIwdNames = Dvar_RegisterString("sv_referencedIwdNames", "", 0x1048);
    rcon_password = Dvar_RegisterString("rcon_password", "", SV_RESET_FLAGS);
    sv_privatePassword = Dvar_RegisterString("sv_privatePassword", "", SV_RESET_FLAGS);
    sv_fps = Dvar_RegisterInt("sv_fps", 20, 10, 1000, SV_RESET_FLAGS);
    sv_timeout = Dvar_RegisterInt("sv_timeout", 240, 0, 1800, SV_RESET_FLAGS);
    sv_zombietime = Dvar_RegisterInt("sv_zombietime", 2, 0, 1800, SV_RESET_FLAGS);
    sv_allowDownload = Dvar_RegisterBool("sv_allowDownload", 1, 0x1001);
    sv_reconnectlimit = Dvar_RegisterInt("sv_reconnectlimit", 3, 0, 1800, 0x1001);
    sv_padPackets = Dvar_RegisterInt("sv_padPackets", 0, 0, 0x7fffffff, SV_RESET_FLAGS);

    {

        (*(LegacyHacks **)imp_legacyHacks)->sv_killserver = 0;
    }

    sv_allowedClan1 = Dvar_RegisterString("sv_allowedClan1", "", SV_RESET_FLAGS);
    sv_allowedClan2 = Dvar_RegisterString("sv_allowedClan2", "", SV_RESET_FLAGS);
    sv_packet_info = Dvar_RegisterBool("sv_packet_info", 0, SV_RESET_FLAGS);
    sv_showAverageBPS = Dvar_RegisterBool("sv_showAverageBPS", 0, SV_RESET_FLAGS);
    sv_kickBanTime = Dvar_RegisterFloat("sv_kickBanTime", 300.0f, 0.0f, 3600.0f, SV_RESET_FLAGS);
    sv_mapRotation = Dvar_RegisterString("sv_mapRotation", "", SV_RESET_FLAGS);
    sv_mapRotationCurrent = Dvar_RegisterString("sv_mapRotationCurrent", "", SV_RESET_FLAGS);
    sv_debugRate = Dvar_RegisterBool("sv_debugRate", 0, SV_RESET_FLAGS);
    sv_debugReliableCmds = Dvar_RegisterBool("sv_debugReliableCmds", 0, SV_RESET_FLAGS);
#if COD2_IS_PATCH_13 && !defined(COD2_X64)
    sv_wwwDownload = Dvar_RegisterBool("sv_wwwDownload", 0, 0x1001);
    sv_wwwBaseURL = Dvar_RegisterString("sv_wwwBaseURL", "", 0x1001);
    sv_wwwDlDisconnected = Dvar_RegisterBool("sv_wwwDlDisconnected", 0, 0x1001);
#endif
#if defined(COD2_X64)
    nextmap = Dvar_RegisterString("nextmap", "", SV_RESET_FLAGS);
#else
    *(dvar_t **)&nextmap = Dvar_RegisterString("nextmap", "", SV_RESET_FLAGS);
#endif
    com_expectedHunkUsage = Dvar_RegisterInt("com_expectedHunkUsage", 0, 0, 0x7fffffff, 0x1040);
#if defined(COD2_X64) && COD2_IS_PATCH_13
    sv_wwwDownload = Dvar_RegisterBool("sv_wwwDownload", 0, 0x1001);
    sv_wwwBaseURL = Dvar_RegisterString("sv_wwwBaseURL", "", 0x1001);
    sv_wwwDlDisconnected = Dvar_RegisterBool("sv_wwwDlDisconnected", 0, 0x1001);
#endif
}

void SV_SetConfigstring(const int index, const char *val)
{
    byte *sv;
    const char *old;
    int len;
    int maxChunk;
    char buf[0x400];
    int i;
    int sent;
    int remaining;
    byte *client;
    char cmd;

#if COD2_RECONCILED
    if ((unsigned int)index > 0x7ff) {
        Com_Error(1, "\025SV_SetConfigstring: bad index %i\n", index);
#else
    if (index > 0x7ff) {
        Com_Error(1, "SV_SetConfigstring: bad index %i\n", index);
#endif
    }

    if (!val)
        val = "";

    sv = (byte *)imp_sv;
    old = SV_CONFIGSTRING_SLOT(sv, index);
    if (!old)
        return;
    if (strcmp(val, old) == 0)
        return;

    ReplaceStringInternal((const char **)&SV_CONFIGSTRING_SLOT(sv, index), val);

    if (((server_t *)sv)->state != 2) {
        if (((server_t *)sv)->restarting == 0)
            return;
    }

    len = strlen(val);
    sprintf(buf, "%i", index);
#if COD2_RECONCILED
    maxChunk = 0x3fd - (strlen(buf) + 1);
#else
    maxChunk = 0x3fd - strlen(buf);
#endif

    {
        serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
        for (i = 0; i < (sv_maxclients)->current.integer; i++) {
            if (svsPtr->clients[i].state <= 2)
                goto sv_next;

            if (len <= maxChunk) {
                SV_SendServerCommand(&svsPtr->clients[i], SV_CMD_RELIABLE, "%c %i %s", 'd', index, val);
            } else {
                remaining = len;
                sent = 0;
                cmd = 'x';
                while (remaining > 0) {
                    I_strncpyz(buf, val + sent, maxChunk + 1);
                    SV_SendServerCommand(&svsPtr->clients[i], SV_CMD_RELIABLE, "%c %i %s", cmd, index, buf);
                    sent += maxChunk;
                    remaining -= maxChunk;
                    if (remaining <= 0)
                        break;
                    if (sent != 0) {
                        cmd = (maxChunk >= remaining) ? 'z' : 'y';
                    }
                }
            }
        sv_next:;
        }
    }
}

void SV_SetConfigValueForKey(int start, int max, const char *key, const char *value)
{
    byte *sv;
    int i;
    char *cs;

    sv = (byte *)imp_sv;
    for (i = 0; i < max; i++) {
        cs = (char *)SV_CONFIGSTRING_SLOT(sv, start + i);
        if (*cs == '\0') {
            SV_SetConfigstring(start + i, key);
            break;
        }
        if (stricmp(key, cs) == 0)
            break;
    }
    if (i == max) {
#if COD2_RECONCILED
        Com_Error(1, "\025SV_SetConfigValueForKey: overflow");
#else
        Com_Error(1, "SV_SetConfigValueForKey: overflow");
#endif
    }
    SV_SetConfigstring(start + max + i, value);
}

void SV_Shutdown(char *finalmsg)
{
    int savedState;
    serverStatic_t *svs;
    int i, j;
    int maxclients;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    Com_DPrintf("SV_Shutdown(%s)\n", finalmsg);
#endif
#if COD2_RECONCILED
    if (!com_sv_running || !com_sv_running->current.enabled)
        return;
#else
    {
        dvar_t *dvar = (dvar_t *)(com_sv_running);
        byte *dvarVal;
        if (!dvar)
            return;
        dvarVal = *(byte **)dvar;
        if (!dvarVal || *(char *)(dvarVal + 8) == 0)
            return;
    }

#endif

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xBeforeMapChange(1, "shutdown");
#endif
    Com_Printf("----- Server Shutdown -----\n");

    savedState = *(int *)(byte *)imp_sv;

    svs = (serverStatic_t *)imp_svs;
    if (svs->clients) {
        for (j = 0; j < 2; j++) {
            maxclients = (sv_maxclients)->current.integer;
            for (i = 0; i < maxclients; i++) {
                if (svs->clients[i].state <= 1)
                    goto next_client1;

                if (svs->clients[i].netchan.remoteAddress.type != 2) {
                    SV_SendServerCommand(&svs->clients[i], SV_CMD_CAN_IGNORE, "%c \"%s\"", 'e', finalmsg);
                    SV_SendServerCommand(&svs->clients[i], SV_CMD_RELIABLE, "%c \"%s\"", 'w', finalmsg);
                }

                svs->clients[i].nextSnapshotTime = -1;
                SV_SendClientSnapshot(&svs->clients[i]);
            next_client1:;
            }
        }
    }

    SV_RemoveOperatorCommands();
    SV_MasterShutdown();
    SV_ShutdownGameProgs();

    svs = (serverStatic_t *)imp_svs;
    if (svs->clients != NULL && (sv_maxclients) != NULL) {
        maxclients = (sv_maxclients)->current.integer;
        for (i = 0; i < maxclients; i++) {
            if (svs->clients[i].state > 1) {
                SV_DropClient(&svs->clients[i], "EXE_DISCONNECTED");
            }
        }
    }

    {
        byte *svLocal = (byte *)imp_sv;
#if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE

        {
            server_t *svc = (server_t *)svLocal;
            int csi;
            for (csi = 0; csi < 2048; csi++) {
                if (svc->configstrings[csi]) {
                    Z_FreeInternal(svc->configstrings[csi]);
                }
            }
        }
        Com_Memset(svLocal, 0, (int)sizeof(server_t));
#else
        byte *p = svLocal;
        byte *end = svLocal + sizeof(((server_t *)0)->configstrings);
        while (p < end) {
            char *cs = *(char **)(p + SV_CONFIGSTRINGS_OFF);
            if (cs) {
                Z_FreeInternal(cs);
            }
            p += 4;
        }
        Com_Memset(svLocal, 0, 0x5f534);
#endif
    }

    svs = (serverStatic_t *)imp_svs;
    if (svs->clients) {
        SV_FreeClients();
        Dvar_SetSizedLimit(NULL, 0);
    }

    if (svs->cachedSnapshotEntities) {
        Z_FreeInternal(svs->cachedSnapshotEntities);
        *(void **)&svs->cachedSnapshotEntities = 0;
    }
    if (svs->cachedSnapshotClients) {
        Z_FreeInternal(svs->cachedSnapshotClients);
        *(void **)&svs->cachedSnapshotClients = 0;
    }
    if (svs->archivedSnapshotFrames) {
        Z_FreeInternal(svs->archivedSnapshotFrames);
        *(void **)&svs->archivedSnapshotFrames = 0;
    }
    if (svs->archivedSnapshotBuffer) {
        Z_FreeInternal(svs->archivedSnapshotBuffer);
        svs->archivedSnapshotBuffer = 0;
    }
    if (svs->cachedSnapshotFrames) {
        Z_FreeInternal(svs->cachedSnapshotFrames);
        svs->cachedSnapshotFrames = 0;
    }

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xClearIdentities();
#endif
    memset(svs, 0, sizeof(serverStatic_t));

    {
        if ((com_dedicated)->current.integer) {
            FX_FreeSystem();
        }
    }

    Dvar_SetBool( (dvar_t *)(com_sv_running), 0);
#if COD2_CLIENT_AUTOBIND
    NET_SetHosting(0);
#endif
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#if defined(COD2_CODX_147) && COD2_CODX_147
    extern void G_Cod2xScoreHistoryClear(void);
    G_Cod2xScoreHistoryClear();
#endif
    Cod2x_ServerShutdown();
#endif
    Com_Printf("---------------------------\n");

#if !COD2_APPLE_SDK || !defined(DEDICATED)
    if (CL_GetLocalClientActive(0)) {
        CL_Disconnect();
    }
#endif

    if (savedState == 1) {
        Com_AbortDObj();
        DObjAbort();
        XAnimAbort();
        Scr_Abort();
#if COD2_RECONCILED
        *(void **)imp_bgs = NULL;
#else
        *(int *)imp_com_errorEntered = 0;
#endif
    }
}

void SV_Startup(void)
{
    serverStatic_t *svs;
    dvar_t *maxclients;
    int numClients;
    int isDedicated;

    svs = (serverStatic_t *)imp_svs;
    if (svs->initialized) {
#if COD2_RECONCILED
        Com_Error(0, "\025SV_Startup: svs.initialized");
#else
        Com_Error(0, "SV_Startup: svs.initialized");
#endif
    }

    maxclients = Dvar_RegisterInt("sv_maxclients", 20, 1, 0x40, 0x1025);
    sv_maxclients = maxclients;
    Dvar_ClearModified(maxclients);

    maxclients = (dvar_t *)(sv_maxclients);
    if (maxclients->current.integer <= 0) {
        Dvar_SetInt(maxclients, 1);
        maxclients = (dvar_t *)(sv_maxclients);
    }

    numClients = maxclients->current.integer;
    svs->clients = (client_t *)(Z_VirtualAllocInternal(numClients * sizeof(client_t)));
    Dvar_SetSizedLimit("sv_maxclients", numClients);
    if (!svs->clients) {
#if COD2_RECONCILED
        Com_Error(0, "\025SV_Startup: unable to allocate svs.clients");
#else
        Com_Error(0, "SV_Startup: unable to allocate svs.clients");
#endif
    }

    isDedicated = com_dedicated->current.integer;
    maxclients = (dvar_t *)(sv_maxclients);
    numClients = maxclients->current.integer;
    if (isDedicated) {
        svs->numSnapshotEntities = numClients << 11;
        svs->numSnapshotClients = numClients * numClients * 32;
    } else {
        svs->numSnapshotEntities = numClients << 8;
        svs->numSnapshotClients = numClients * numClients * 4;
    }

#if (defined(COD2_X64) || COD2_HOSTED) && COD2_IS_PATCH_13
    svs->sv_lastTimeMasterServerCommunicated = svs->time;
#endif
    svs->initialized = 1;
    Dvar_SetBool( (dvar_t *)(com_sv_running), 1);
#if COD2_CLIENT_AUTOBIND
    NET_SetHosting(1);
#endif
}

void SV_ChangeMaxClients(void)
{
    serverStatic_t *svs;
    int oldMaxClients;
    int minClients;
    client_t *oldClients;
    int i;
    dvar_t *maxclients;
    int numClients;
    int isDedicated;

    oldMaxClients = (sv_maxclients)->current.integer;

    if (oldMaxClients > 0) {
        svs = (serverStatic_t *)imp_svs;
        minClients = 0;
        for (i = 0; i < oldMaxClients; i++) {
            if (svs->clients[i].state > 1) {
                if (i > minClients)
                    minClients = i;
            }
        }
        minClients++;
    } else {
        minClients = 1;
    }

    maxclients = Dvar_RegisterInt("sv_maxclients", 20, 1, 0x40, 0x1025);
    sv_maxclients = maxclients;
    Dvar_ClearModified(maxclients);
    maxclients = (dvar_t *)(sv_maxclients);
    if (maxclients->current.integer < minClients) {
        Dvar_SetInt(maxclients, minClients);
        maxclients = (dvar_t *)(sv_maxclients);
    }

    if (maxclients->current.integer == oldMaxClients)
        return;

    oldClients = (client_t *)Hunk_AllocateTempMemoryInternal(minClients * sizeof(client_t));
    for (i = 0; i < minClients; i++) {
        svs = (serverStatic_t *)imp_svs;
        if (svs->clients[i].state > 1) {
            memcpy(&oldClients[i], &svs->clients[i], sizeof(client_t));
        } else {
            Com_Memset(&oldClients[i], 0, sizeof(client_t));
        }
    }

    svs = (serverStatic_t *)imp_svs;
    Z_VirtualFreeInternal(svs->clients);

    numClients = (sv_maxclients)->current.integer;
    svs->clients = (client_t *)(Z_VirtualAllocInternal(numClients * sizeof(client_t)));
    Dvar_SetSizedLimit("sv_maxclients", numClients);
    if (!svs->clients) {
#if COD2_RECONCILED
        Com_Error(0, "\025SV_Startup: unable to allocate svs.clients");
#else
        Com_Error(0, "SV_Startup: unable to allocate svs.clients");
#endif
    }

    numClients = (sv_maxclients)->current.integer;
    Com_Memset(svs->clients, 0, numClients * sizeof(client_t));

    for (i = 0; i < minClients; i++) {
        if (oldClients[i].state > 1) {
            svs = (serverStatic_t *)imp_svs;
            memcpy(&svs->clients[i], &oldClients[i], sizeof(client_t));
        }
    }

    Hunk_FreeTempMemory(oldClients);

    isDedicated = com_dedicated->current.integer;
    numClients = (sv_maxclients)->current.integer;
    svs = (serverStatic_t *)imp_svs;
    if (isDedicated) {
        svs->numSnapshotEntities = numClients << 11;
        svs->numSnapshotClients = numClients * numClients * 32;
    } else {
        svs->numSnapshotEntities = numClients << 8;
        svs->numSnapshotClients = numClients * numClients * 4;
    }
}

void SV_SpawnServer(const char *server)
{
    serverStatic_t *svsg = (serverStatic_t *)imp_svs;
    server_t *svg = (server_t *)imp_sv;
    byte *sv;
    byte *svs;
    byte *client;
    int i;
    int maxclients;
    int checksum;
    char filename[64];
    int savepersist;
    char systemInfo[0x2000];
    int isDedicated;
    const char *s;
    byte *ent;
    netadr_t addr;

    Scr_ParseGameTypeList();
    SV_SetGametype();

#if !COD2_APPLE_SDK || !defined(DEDICATED)
    CL_InitLoad(server, (sv_gametype)->current.string);
#endif

    if ((com_sv_running)->current.enabled) {
        savepersist = (int)G_GetSavePersist();

        {
            serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
            maxclients = (sv_maxclients)->current.integer;
            for (i = 0; i < maxclients; i++) {
                if (svsPtr->clients[i].state > 2) {
                    Com_sprintf(filename, 64, "loadingnewmap\n%s\n%s",
                                server, (sv_gametype)->current.string);
                    addr = svsPtr->clients[i].netchan.remoteAddress;
                    NET_OutOfBandPrint(1, addr, filename);
                }
            }
        }
        NET_Sleep(250);
    } else {
        savepersist = 0;
    }

    Dvar_SetStringByName("mapname", server);
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    CL_MapLoading(server);
    CL_ShutdownAll();
#endif
    SV_ShutdownGameProgs();

    Com_Printf("------ Server Initialization ------\n");
    Com_Printf("Server: %s\n", server);

    sv = (byte *)imp_sv;
    {
#if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE

        server_t *svc = (server_t *)sv;
        int csi;
        for (csi = 0; csi < 2048; csi++) {
            if (svc->configstrings[csi]) {
                Z_FreeInternal(svc->configstrings[csi]);
            }
        }
        Com_Memset(sv, 0, (int)sizeof(server_t));
#else
        byte *p = sv;
        byte *end = sv + sizeof(((server_t *)0)->configstrings);
        while (p < end) {
            char *cs = *(char **)(p + SV_CONFIGSTRINGS_OFF);
            if (cs) {
                Z_FreeInternal(cs);
            }
            p += 4;
        }
        Com_Memset(sv, 0, 0x5f534);
#endif
    }

    isDedicated = com_dedicated->current.integer;
    if (isDedicated) {
        FX_FreeSystem();
    }

    FS_Shutdown(1);
    FS_ClearIwdReferences();
    Com_Restart();

    if ((com_sv_running)->current.enabled) {
        SV_ChangeMaxClients();
    } else {
        SV_Startup();
    }

    I_strncpyz(svg->gametype,
               (sv_gametype)->current.string, 64);

#if defined(COD2_X64)
    Com_CrtSrand(Sys_MillisecondsRaw());
#elif COD2_HOSTED
    Com_WebSeedRandom(Sys_MillisecondsRaw());
#else
    srand(Sys_MillisecondsRaw());
#endif
    {
#if COD2_RECONCILED
        int r1 = Com_CrtRand();
#else
        int r1 = rand();
#endif
#if COD2_RECONCILED
        int r2 = Com_CrtRand();
#else
        int r2 = rand();
#endif
        int ms = Sys_Milliseconds();
        int checksumFeed = (r1 << 16) ^ r2 ^ ms;
        svg->checksumFeed = checksumFeed;
        FS_Restart(checksumFeed);
    }

    {
        const char *ext = GetBspExtension();
        Com_sprintf(filename, 64, "maps/mp/%s.%s", server, ext);
    }
    SV_SetExpectedHunkUsage(filename);
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    CL_StartLoading(server, svg->gametype);
#if COD2_RECONCILED
    UI_LoadIngameMenus();
#endif
#endif

    {
        extern unsigned char mtlLoadGlob[];
        if (*(int *)mtlLoadGlob == 0)
#if !(COD2_APPLE_SDK && defined(DEDICATED))
            Material_PreLoadAllShaderText();
#else
    ;
#endif
    }

    sv = (byte *)imp_sv;
    {
#if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE

        server_t *svc = (server_t *)sv;
        int csi;
        for (csi = 0; csi < 2048; csi++) {
            svc->configstrings[csi] = CopyStringInternal("");
        }
#else
        byte *p = sv;
        byte *end = sv + sizeof(((server_t *)0)->configstrings);
        while (p < end) {
            *(char **)(p + SV_CONFIGSTRINGS_OFF) = CopyStringInternal("");
            p += 4;
        }
#endif
    }

    Dvar_ResetScriptInfo();
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    Cod2x_ServerSpawn();
#endif

    {
        serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
        int numSnapEnts = svsPtr->numSnapshotEntities;
        svsPtr->snapshotEntities = (entityState_t *)(Hunk_AllocInternal(numSnapEnts * sizeof(entityState_t)));
        svsPtr->nextSnapshotEntities = 0;
        {
            int numSnapClients = svsPtr->numSnapshotClients;
            *(void **)&svsPtr->snapshotClients = Hunk_AllocInternal(numSnapClients * sizeof(clientState_t));
        }
        svsPtr->nextSnapshotClients = 0;

        svsPtr->archiveEnabled = 0;
        svsPtr->nextArchivedSnapshotFrames = 0;
        svsPtr->nextArchivedSnapshotBuffer = 0;
        svsPtr->nextCachedSnapshotEntities = 0;
        svsPtr->nextCachedSnapshotClients = 0;
        svsPtr->nextCachedSnapshotFrames = 0;

        svsPtr->snapFlagServerBit ^= 4;
    }

#if defined(COD2_X64)
    Dvar_SetString(nextmap, "map_restart");
#else
    Dvar_SetString(*(dvar_t **)&nextmap, "map_restart");
#endif

    Dvar_SetInt( (dvar_t *)(cl_paused), 0);

    {
        const char *ext = GetBspExtension();
        Com_sprintf(filename, 64, "maps/mp/%s.%s", server, ext);
    }
    {
        extern void DBG_Hunk_PrintUsage(const char *);
        DBG_Hunk_PrintUsage("SV: before CM_LoadMap");
    }
#if COD2_RECONCILED && !defined(DEDICATED)
    Material_LoadForServer(1);
#endif
    Com_LoadBsp(filename);
    CM_LoadMap(filename, &checksum);
    Com_UnloadBsp();
    CM_LinkWorld();
    {
        extern void DBG_Hunk_PrintUsage(const char *);
        DBG_Hunk_PrintUsage("SV: after CM_LoadMap");
    }

    sv_serverId_value = (sv_serverId_value + 16) & 0xff;
    if (!(sv_serverId_value & 0xf0))
        sv_serverId_value += 16;
    Dvar_SetInt( (dvar_t *)(sv_serverid), sv_serverId_value);

    sv = (byte *)imp_sv;
    *(int *)(sv + SV_CHECKSUM_OFF) = *(int *)imp_com_frameTime;
    *(int *)(sv + SV_STATE_OFF) = 1;

    {
        const char *ext = GetBspExtension();
        Com_sprintf(filename, 64, "maps/mp/%s.%s", server, ext);
    }
    Com_LoadSoundAliases(filename, "all_mp", (snd_alias_system_t)(2));

    {
        extern void DBG_Hunk_PrintUsage(const char *);
        DBG_Hunk_PrintUsage("SV: before SV_InitGameProgs");
    }
    SV_InitGameProgs(savepersist);

    isDedicated = com_dedicated->current.integer;
    if (isDedicated) {
        FX_InitSystem(0);
        FX_CreateDefaultEffect();
    }

    COD2_DEBUG_ONLY(Com_Printf("[ckpt] SV_RunFrame loop start\n");)
    for (i = 0; i < 3; i++) {
        svsg->time += 100;
        SV_RunFrame();
        COD2_DEBUG_ONLY(Com_Printf("[ckpt] SV_RunFrame %d done\n", i);)
    }
    COD2_DEBUG_ONLY(Com_Printf("[ckpt] SV_RunFrame loop done\n");)

#if COD2_RECONCILED
    for (i = 1; i < svg->num_entities; i++) {
        gentity_t *gent = SV_GentityNum(i);
        archivedEntity_t *baseline = &svg->svEntities[i].baseline;
        if (!gent->r.linked)
            continue;
        gent->s.number = i;
        baseline->s = gent->s;
        baseline->r.svFlags = (unsigned char)gent->r.svFlags;
        memcpy(baseline->r.clientMask, gent->r.clientMask, sizeof(baseline->r.clientMask));
        memcpy(baseline->r.absmin, gent->r.absmin, sizeof(baseline->r.absmin));
        memcpy(baseline->r.absmax, gent->r.absmax, sizeof(baseline->r.absmax));
    }
#else
    sv = (byte *)imp_sv;
    if (*(int *)(sv + SV_NUMENTITIES_OFF) > 1) {
        byte *basePtr = sv;
        for (i = 1; i < *(int *)((byte *)imp_sv + SV_NUMENTITIES_OFF); i++) {
            int entOff;
            byte *dest;

            {
                gentity_t *gent = (gentity_t *)SV_GentityNum(i);
                if (gent->r.linked == 0) {
                    sv = (byte *)imp_sv;
                    goto next_baseline;
                }

                gent->s.number = i;

                memcpy(((char *)basePtr + offsetof(server_t, svEntities[1].baseline.s.number)), &gent->s, sizeof(entityState_t));
                ((server_t *)basePtr)->svEntities[1].baseline.r.svFlags = (unsigned char)gent->r.svFlags;
                ((server_t *)basePtr)->svEntities[1].baseline.r.clientMask[0] = gent->r.clientMask[0];
                ((server_t *)basePtr)->svEntities[1].baseline.r.clientMask[1] = gent->r.clientMask[1];

                entOff = i * 0x174;
                sv = (byte *)imp_sv;
                dest = sv + entOff + 0x2500 + 0x18;
                *(float *)dest = gent->r.absmin[0];
                *(int *)(dest + 4) = *(int *)&gent->r.absmin[1];
                *(int *)(dest + 8) = *(int *)&gent->r.absmin[2];

                dest = sv + entOff + 0x2510 + 0x14;
                *(int *)dest = *(int *)&gent->r.absmax[0];
                *(int *)(dest + 4) = *(int *)&gent->r.absmax[1];
                *(int *)(dest + 8) = *(int *)&gent->r.absmax[2];
            }
        next_baseline:
            basePtr += 0x174;
        }
    }

#endif

    COD2_DEBUG_ONLY(Com_Printf("[ckpt] baseline done\n");)
    {
        serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
        maxclients = (sv_maxclients)->current.integer;
        for (i = 0; i < maxclients; i++) {
            if (svsPtr->clients[i].state <= 1)
                continue;

            s = ClientConnect(i, svsPtr->clients[i].scriptId);
            if (s) {
                SV_DropClient(&svsPtr->clients[i], s);
            } else {
                svsPtr->clients[i].state = 2;
            }
        }
    }

    if ((sv_pure)->current.enabled) {
        s = FS_LoadedIwdChecksums();
        Dvar_SetString( (dvar_t *)(sv_iwds), s);
        if (*s == '\0') {
            Com_Printf("WARNING: sv_pure set but no IWD files loaded\n");
        }
        s = FS_LoadedIwdNames();
        Dvar_SetString( (dvar_t *)(sv_iwdNames), s);
    } else {
        Dvar_SetString( (dvar_t *)(sv_iwds), "");
        Dvar_SetString( (dvar_t *)(sv_iwdNames), "");
    }

    s = FS_ReferencedIwdChecksums();
    Dvar_SetString( (dvar_t *)(sv_referencedIwds), s);
    s = FS_ReferencedIwdNames();
    Dvar_SetString( (dvar_t *)(sv_referencedIwdNames), s);

    {
        char *info = Dvar_InfoString_Big(8);
        I_strncpyz(systemInfo, info, 0x2000);
        *(int *)imp_dvar_modifiedFlags &= ~8;
        SV_SetConfigstring(1, systemInfo);
        info = Dvar_InfoString(0x404);
        SV_SetConfigstring(0, info);
        *(int *)imp_dvar_modifiedFlags &= ~0x404;
        SV_SetConfig(0x8e, 0x60, 0x100);
        *(int *)imp_dvar_modifiedFlags &= ~0x100;
    }

    svg->state = (serverState_t)(2);
    SV_Heartbeat_f();

    Com_Printf("-----------------------------------\n");
#if COD2_RECONCILED && !defined(DEDICATED)
    Material_LoadForServer(0);
#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xServerSpawned();
#endif
}
