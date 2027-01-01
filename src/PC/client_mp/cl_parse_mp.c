#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_data147.h"
#endif
#include "PC/qcommon/port_debug.h"
#if defined(COD2_CODX) && COD2_CODX
#include "../qcommon/cod2x.h"
#if ((defined(COD2_X64) && COD2_X64) || defined(__EMSCRIPTEN__))
#include "../qcommon/cod2x_policy.h"
#if !defined(DEDICATED)
#include "../qcommon/cod2x_features.h"
#endif
#endif
#endif
#include "common_types.h"
#include "../qcommon/match_summary.h"
#include "../qcommon/last_minute.h"
#include "cl_demo_control.h"
#include "imports.h"
#include "www_download.h"
#include "cod2_feature_config.h"
#if ((COD2_APPLE_SDK && COD2_X64) || COD2_WINDOWS_NATIVE) && !defined(DEDICATED)
#include "platform/macos_audio.h"
#endif
#include "PC/qcommon/net_hardening.h"
#include "PC/client_mp/cl_web_question.h"
#include <stdlib.h>

#if COD2_IS_PATCH_13
extern struct clientStatic_t cls;
extern const dvar_t *com_developer;
extern char *Dvar_GetString(const char *dvarName);
extern void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity);
extern void Cbuf_ExecuteText(int execWhen, const char *text);
extern void Sys_OpenURL(const char *url, int activate);
extern int FS_ReadFile(const char *qpath, void **buffer);
extern void FS_FreeFile(void *buffer);
extern void FS_CopyFile(char *fromOSPath, char *toOSPath);
extern void Dvar_SetStringByName(const char *dvarName, const char *value);
void CL_WWWDownload(void);
void CL_ParseWWWDownload(msg_t *msg);
extern int CL_ClearStaticDownload(void);
#if defined(COD2_X64)
extern long long Sys_DiskFreeBytes(const char *path);
#endif
#endif

extern int cl_connectedToPureServer;

/* svc_strings: server-command name table. Migrated from the ILP32 data blob
 * (build/native_gen/data32.c) to a typed C definition so it re-lays-out per
 * target -- 256 char* is 1024 B on x86 (byte-identical to the old blob) and
 * 2048 B on x64. The 8 live entries point at the reconstructed string literals
 * in common.c; entries [8..255] are NULL. (x64 port Stage 2 pilot; cf. the
 * noticeErrors / holdrand typed-data migrations.) */
char *svc_strings[256] = {
    "svc_nop",
    "svc_gamestate",
    "svc_configstring",
    "svc_baseline",
    "svc_serverCommand",
    "svc_download",
    "svc_snapshot",
    "svc_EOF",
    /* [8 .. 255] implicitly NULL */
};

extern void *cl;
extern byte cls_ptr[];
extern byte **clc_ptr;
extern dvar_t *com_dedicated;
extern const dvar_t *cl_paused;
extern const dvar_t *net_lanauthorize;
extern byte **cl_packetdelay;
extern byte **download_ui_ptr;
extern const dvar_t *cl_shownet;
extern const dvar_t *cl_shownuments;

void CL_SystemInfoChanged(void);
void CL_ParseGamestate(msg_t *msg);
void CL_ParseDownload(msg_t *msg);
void CL_ParseSnapshot(msg_t *msg);
void CL_ParseServerMessage(msg_t *msg);

extern void LargeLocal_LargeLocal(const LargeLocal *_this, int size);
extern void *LargeLocal_GetBuf(const LargeLocal *_this);
extern void ZN10LargeLocalD1Ev(LargeLocal *_this);
extern fileHandle_t FS_SV_FOpenDownloadWrite(const char *filename);
extern const char *FS_SV_DownloadProblem(const char *filename, int expectedSize);
extern void FS_SV_RemoveDownload(const char *filename);
extern void FS_RecordDownload(const char *relativePath);

extern char *Info_ValueForKey(const char *s, const char *key);
extern int I_stricmp(const char *s1, const char *s2);
extern void Info_NextPair(const char **head, char *key, char *value);
extern void FS_PureServerSetLoadedIwds(const char *iwdSums, const char *iwdNames);
extern void FS_PureServerSetReferencedIwds(const char *iwdSums, const char *iwdNames);
extern void Dvar_SetFromStringByName(const char *dvarName, const char *string);
extern Bool Dvar_GetBool(const char *dvarName);
extern void Dvar_SetCheatState(void);
extern void Dvar_SetInt(const dvar_t *dvar, int value);
extern void Con_Close(void);
extern void CL_ClearState(void);
extern void CL_SystemInfoChanged(void);
extern qboolean FS_ConditionalRestart(int checksumFeed);
extern qboolean Sys_IsLANAddress(netadr_t adr);
extern void CL_RequestAuthorization(void);
extern void CL_InitDownloads(void);
extern void CL_AddReliableCommand(const char *cmd);
extern void CL_WritePacket(void);
extern void CL_NextDownload(void);
extern void Com_Error(int level, const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern void Com_DPrintf(const char *fmt, ...);
extern int MSG_ReadLong(msg_t *msg);
extern int MSG_ReadByte(msg_t *msg);
extern int MSG_ReadShort(msg_t *msg);
extern int MSG_ReadBits(msg_t *msg, int bits);
extern int MSG_ReadBit(msg_t *msg);
extern char *MSG_ReadString(msg_t *msg);
extern char *MSG_ReadBigString(msg_t *msg);
extern void MSG_ReadData(msg_t *msg, void *data, int len);
extern void MSG_ReadDeltaPlayerstate(msg_t *msg, playerState_t *from, playerState_t *to);
extern qboolean MSG_ReadDeltaEntity(msg_t *msg, entityState_t *from, entityState_t *to, int number);
extern qboolean MSG_ReadDeltaClient(msg_t *msg, clientState_t *from, clientState_t *to, int number);
extern void MSG_Init(msg_t *buf, byte *data, int length);
extern int MSG_ReadBitsCompress(byte *from, byte *to, int size);
extern char *va(const char *format, ...);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern fileHandle_t FS_SV_FOpenFileWrite(const char *filename);
extern int FS_SV_Rename(const char *from, const char *to);
extern int FS_SameFiles(const char *first, const char *second);
extern void FS_IwdArrived(void);
extern int FS_DownloadMatchesServer(const char *osPath, const char *remoteName);
extern LegacyHacks *legacyHacks;
extern int FS_Write(const void *buffer, int len, fileHandle_t h);
extern void FS_FCloseFile(fileHandle_t h);

static int CL_ShowNetValue(void)
{
    return cl_shownet ? cl_shownet->current.integer : 0;
}

static qboolean CL_ShowPacketsEnabled(void)
{
    return cl_shownuments && cl_shownuments->current.enabled;
}

void CL_SystemInfoChanged(void)
{
    LargeLocal key_large_local;
    LargeLocal value_large_local;
    char *key;
    char *value;
    clientActive_t *cla;
    clientConnection_t *clc;
    char *systemInfo;
    const char *s;

    LargeLocal_LargeLocal(&key_large_local, 0x2000);
    key = (char *)LargeLocal_GetBuf(&key_large_local);

    LargeLocal_LargeLocal(&value_large_local, 0x2000);
    value = (char *)LargeLocal_GetBuf(&value_large_local);

    cla = (clientActive_t *)cl;
    clc = (clientConnection_t *)*clc_ptr;

    systemInfo = cla->gameState.stringData + cla->gameState.stringOffsets[1];
#if defined(COD2_CODX) && COD2_CODX
    /* Clear previous server policy before applying a new systeminfo, including demos. */
#if COD2_RECONCILED
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (!clc->demoplaying && Cod2x_GameVersion() < 7 && atoi(Info_ValueForKey(systemInfo, "g_cod2x")) >= 7) {
        const unsigned char *p = (const unsigned char *)Dvar_GetString("name");
        for (; p && *p; ++p) {
            if (*p == '%' || *p >= 128) {
                *(int *)imp_dvar_modifiedFlags |= 2;
                break;
            }
        }
    }
    /* Demos have no handshake. Read their first gamestate before the demo
       early return, including when a newer recorder wrote the file. */
    if (clc->demoplaying) {
        const char *revision = Info_ValueForKey(systemInfo, "g_cod2x");
        Cod2x_SetClientDvar("g_cod2x", atoi(revision) > COD2X_REVISION ? "7" : revision);
    } else
#endif
    Cod2x_SetClientDvar("g_cod2x", Info_ValueForKey(systemInfo, "g_cod2x"));
    Cod2x_SetClientDvar("g_competitive", Info_ValueForKey(systemInfo, "g_competitive"));
#else
    Dvar_SetFromStringByName("g_cod2x", Info_ValueForKey(systemInfo, "g_cod2x"));
    Dvar_SetFromStringByName("g_competitive", Info_ValueForKey(systemInfo, "g_competitive"));
#endif
#if COD2_RECONCILED
    Cod2x_IwdSystemInfo(Info_ValueForKey(systemInfo, "sv_iwdNames"));
#endif
#endif

    {
        const char *sid_str = Info_ValueForKey(systemInfo, "sv_serverid");
        int sid_val = atoi(sid_str);
        cla->serverId = sid_val;
    }

    if (((clientConnection_t *)*clc_ptr)->demoplaying != 0) {
        ZN10LargeLocalD1Ev(&value_large_local);
        ZN10LargeLocalD1Ev(&key_large_local);
        return;
    }

    s = Info_ValueForKey(systemInfo, "sv_cheats");
    if (atoi(s) == 0) {

        Dvar_SetCheatState();
    }

    s = Info_ValueForKey(systemInfo, "sv_iwds");

    FS_PureServerSetLoadedIwds(s, Info_ValueForKey(systemInfo, "sv_iwdNames"));

    s = Info_ValueForKey(systemInfo, "sv_referencedIwds");

    FS_PureServerSetReferencedIwds(s, Info_ValueForKey(systemInfo, "sv_referencedIwdNames"));

#if COD2_RECONCILED
    /* Mac 1.3 (0x1d5472) tests whether a server runs here, so a host does
     * not apply its own server's values a second time. */
    extern const dvar_t *com_sv_running;
    if (!com_sv_running->current.enabled)
#else
    if (!com_dedicated->current.integer)
#endif
    {

        s = systemInfo;
        while (s) {
            Info_NextPair(&s, key, value);
            if (key[0] == '\0')
                break;
            /* The server controls sv_allowDownload. The player owns the client preference. */
            if (I_stricmp(key, "cl_allowDownload") == 0)
                continue;
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
            if (Cod2x_SetClientDvar(key, value))
                continue;
#endif
            Dvar_SetFromStringByName(key, value);
        }
    }

    cl_connectedToPureServer = (int)Dvar_GetBool("sv_pure");

    ZN10LargeLocalD1Ev(&value_large_local);
    ZN10LargeLocalD1Ev(&key_large_local);
}

void CL_ParseGamestate(msg_t *msg)
{
    clientConnection_t *clc;
    clientActive_t *cla;
    int newnum;
    int i;
    char *s;
    int len;
    entityState_t nullstate;

#if COD2_RECONCILED
    MatchSummary_Finish("map");
    LastMinute_MapLoad();
#endif
#if ((COD2_APPLE_SDK && COD2_X64) || COD2_WINDOWS_NATIVE) && !defined(DEDICATED)
    if (((clientActive_t *)cl)->snap.valid && ((clientActive_t *)cl)->snap.ps.pm_type != 5)
        MacAudio_LogStats("map_end", Com_Printf);
#endif
    Con_Close();

    clc = (clientConnection_t *)*clc_ptr;
    if (!clc->demoplaying)
        Com_Printf("Game state received (message %d, client state %d)\n", clc->serverMessageSequence, clc->state);
    clc->connectPacketCount = 0;

    CL_ClearState();

    clc->serverCommandSequence = MSG_ReadLong(msg);

    cla = (clientActive_t *)cl;
    cla->gameState.dataCount = 1;

    for (;;) {

        int cmd = MSG_ReadByte(msg);

        if (cmd == 7)
            break;

        if (cmd == 2) {

            i = MSG_ReadShort(msg);
#if COD2_RECONCILED
            if ((unsigned int)i > 0x7ff) {
#else
            if (i > 0x7ff) {
#endif
                Com_Error(1, "\x15"
                             "configstring > MAX_CONFIGSTRINGS");
            }

            s = MSG_ReadBigString(msg);

            len = strlen(s);

            cla = (clientActive_t *)cl;
            if (len + 1 + cla->gameState.dataCount > MAX_GAMESTATE_CHARS) {
                Com_Error(1, "\x15MAX_GAMESTATE_CHARS exceeded");
            }

            cla->gameState.stringOffsets[i] = cla->gameState.dataCount;

            memcpy(cla->gameState.stringData + cla->gameState.dataCount, s, len + 1);

            cla->gameState.dataCount = cla->gameState.dataCount + len + 1;
        } else if (cmd == 3) {

            newnum = MSG_ReadBits(msg, 10);
#if COD2_RECONCILED
            if ((unsigned int)newnum > 0x3ff) {
#else
            if (newnum > 0x3ff) {
#endif
                Com_Error(1, "\x15"
                             "Baseline number out of range: %i",
                          newnum);
            }

            memset(&nullstate, 0, sizeof(entityState_t));

            MSG_ReadDeltaEntity(msg, &nullstate,
                                &cla->entityBaselines[newnum],
                                newnum);
        } else {

#if COD2_RECONCILED
            Com_Error(1, "\x15"
                         "CL_ParseGamestate: bad command byte (GameState may exceed MAX_GAMESTATE_CHARS, or packet may exceed MAX_MSGLEN)");
#else
            Com_Error(1, "\x15"
                         "CL_ParseGamestate: bad command byte");
#endif
        }
    }

    clc = (clientConnection_t *)*clc_ptr;
    clc->clientNum = MSG_ReadLong(msg);

    clc->checksumFeed = MSG_ReadLong(msg);

    CL_SystemInfoChanged();

    if (!clc->demoplaying)
        Com_Printf("Game state system info applied (pure %s)\n", cl_connectedToPureServer ? "on" : "off");
    FS_ConditionalRestart(clc->checksumFeed);

    if (net_lanauthorize->current.enabled == 0) {
        if (Sys_IsLANAddress(clc->serverAddress)) {

            CL_InitDownloads();
            Dvar_SetInt(cl_paused, 0);
            return;
        }
    }

    CL_RequestAuthorization();

    CL_InitDownloads();

    Dvar_SetInt(cl_paused, 0);
}

#if COD2_HOSTED && COD2_IS_PATCH_13
extern FILE *FS_FileForHandle(fileHandle_t f);

/* A direct transfer has no HTTP fallback. Only acknowledge the last block
 * after the buffered bytes have reached storage and the archive is in place. */
static int CL_SaveDownloadBlock(clientConnection_t *conn, const byte *data, int size)
{
    char stage[COD2_OSPATH], destination[COD2_OSPATH];
    const char *home;
    FILE *file = FS_FileForHandle(conn->download);
    int ok = size ? FS_Write(data, size, conn->download) == size : fflush(file) == 0;
    ok = ok && !ferror(file);
    if (ok && size) return 1;

    FS_FCloseFile(conn->download);
    conn->download = 0;
    home = Dvar_GetString("fs_homepath");
    FS_BuildOSPath(home, conn->downloadTempName, "", stage, sizeof(stage));
    if (!stage[0]) return 0;
    stage[strlen(stage) - 1] = 0;
    if (ok && conn->downloadCount == conn->downloadSize) {
        FS_BuildOSPath(home, conn->downloadName, "", destination, sizeof(destination));
        if (destination[0]) {
            destination[strlen(destination) - 1] = 0;
            if (DL_InstallArchive(stage, destination)) return 1;
        }
    }
    remove(stage);
    return 0;
}
#endif

/* The server numbers the 2,048-byte blocks of a transfer in 16 bits and the
   client counts them without bound. The block the 16 bits stand for is the one
   nearest the block expected. The original compared the signed 16 bits with
   the count, so a transfer stopped for good after 64 MB (block 32,768). */
static int CL_DownloadBlockNumber(int wire, int expected)
{
    int delta = (int)(((unsigned int)wire - (unsigned int)expected) & 0xffffu);

    if (delta >= 0x8000)
        delta -= 0x10000;
    return expected + delta;
}

/* The server sends a transfer in blocks of at most this many bytes. */
#define CL_DOWNLOAD_BLOCK_BYTES 2048

#if defined(COD2_X64) && COD2_IS_PATCH_13
/* Whether the disk with the game folder has no room for this many more bytes.
   The folder of a mod may not be there yet, so the question is about its parent. */
static int CL_DiskLacks(long long bytes)
{
    long long available = Sys_DiskFreeBytes(va("%s/", Dvar_GetString("fs_homepath")));

    return available >= 0 && available < bytes;
}

/* This computer cannot keep the file, whoever sends it: another transfer would
   end in the same place. The join ends here, and the player reads what to do. */
static void CL_CannotKeepFile(const char *file, int full)
{
    char name[sizeof(cls.originalDownloadName)];

    I_strncpyz(name, file, sizeof(name));
    cls.downloadList[0] = 0;
    CL_ClearStaticDownload();
    Com_Error(1, full ? "\x15" "Not enough room for %s. Free some space on this computer, then join again."
                      : "\x15" "Could not save %s. Check that the game can write to its folder, then join again.",
              name);
}
#endif

/* A transfer over the game connection that cannot be right ends here, before
   anything is installed: the partial file goes, the server is told to stop, and
   the player is told why. */
static void CL_RefuseDownload(clientConnection_t *clc, LargeLocal *data, const char *reason)
{
    char name[sizeof(clc->downloadName)];

    I_strncpyz(name, clc->downloadName, sizeof(name));
    Com_Printf("Download of '%s' refused: %s\n", name, reason);
    if (clc->download) {
        FS_FCloseFile(clc->download);
        clc->download = 0;
    }
    if (clc->downloadTempName[0])
        FS_SV_RemoveDownload(clc->downloadTempName);
    CL_AddReliableCommand("stopdl");
    clc->downloadName[0] = 0;
    clc->downloadTempName[0] = 0;
#if COD2_RECONCILED && COD2_IS_PATCH_13
    cls.downloadName[0] = 0;
    cls.downloadTempName[0] = 0;
#endif
    ZN10LargeLocalD1Ev(data);
#if defined(COD2_X64) && COD2_IS_PATCH_13
    int noRoom = !strcmp(reason, "not enough disk space");
    if (noRoom || !strcmp(reason, "the file could not be written")) {
        CL_CannotKeepFile(name, noRoom);
        return;
    }
#endif
    Com_Error(1, "Download failure while getting '%s': %s\n", name, reason);
}

#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_FEATURE_WWW_DOWNLOAD && !defined(DEDICATED)
extern int CL_ZpamAlternative147(clientConnection_t *conn, int redirect, int refused);
extern int CL_ZpamRedirect147(void);
extern int CL_SkippingDownload147(const clientConnection_t *conn);
#endif
void CL_ParseDownload(msg_t *msg)
{
    LargeLocal data_large_local;
    byte *data;
    int block;
    int size;
    clientConnection_t *clc;
    const char *problem;

    LargeLocal_LargeLocal(&data_large_local, MAX_MSGLEN);
    data = (byte *)LargeLocal_GetBuf(&data_large_local);

    block = MSG_ReadShort(msg);
#if COD2_HOSTED && COD2_IS_PATCH_13
    clc = (clientConnection_t *)*clc_ptr;
    extern void Host_FileAnswered(const clientConnection_t *conn);
    Host_FileAnswered(clc);
    if (clc->download && !msg->overflowed)
        block = DL_DownloadBlock(block, clc->downloadBlock);
#else
    clc = (clientConnection_t *)*clc_ptr;
    if (clc->download && !msg->overflowed)
        block = CL_DownloadBlockNumber(block, clc->downloadBlock);
#endif

#if COD2_IS_PATCH_13

    if (block == -1) {
        if (!cls.wwwDlInProgress) {
            CL_ParseWWWDownload(msg);
        } else {

            MSG_ReadString(msg);
            MSG_ReadLong(msg);
            MSG_ReadLong(msg);
        }
        ZN10LargeLocalD1Ev(&data_large_local);
        return;
    }
#endif

    if (block == 0) {

        clc = (clientConnection_t *)*clc_ptr;
        clc->downloadSize = MSG_ReadLong(msg);

        *(int *)((*download_ui_ptr) + 0x10) = clc->downloadSize;

        size = clc->downloadSize;
        if (size < 0) {

#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_FEATURE_WWW_DOWNLOAD && !defined(DEDICATED)
            if (CL_SkippingDownload147(clc) || (!msg->overflowed && CL_ZpamAlternative147(clc,0,1))) {
                MSG_ReadString(msg);
                ZN10LargeLocalD1Ev(&data_large_local);
                return;
            }
#endif
            Com_Error(1, "%s", va("%s", MSG_ReadString(msg)));
            ZN10LargeLocalD1Ev(&data_large_local);
            return;
        }
    }

    size = MSG_ReadShort(msg);

    /* A block is never negative or larger than the server's block size. */
    clc = (clientConnection_t *)*clc_ptr;
    if (size < 0 || size > CL_DOWNLOAD_BLOCK_BYTES) {
        if (clc->downloadBlock == block && (clc->download || clc->downloadTempName[0])) {
            CL_RefuseDownload(clc, &data_large_local, "the server sent a damaged block");
            return;
        }
        ZN10LargeLocalD1Ev(&data_large_local);
        return;
    }

    if (size > 0) {

        MSG_ReadData(msg, data, size);
    }

    clc = (clientConnection_t *)*clc_ptr;
#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_FEATURE_WWW_DOWNLOAD && !defined(DEDICATED)
    if (CL_SkippingDownload147(clc) || (!block && !msg->overflowed && CL_ZpamAlternative147(clc,0,0))) {
        ZN10LargeLocalD1Ev(&data_large_local);
        return;
    }
#endif
    if (clc->downloadBlock != block) {

        Com_DPrintf("CL_ParseDownload: Expected block %d, got %d\n",
                    clc->downloadBlock, block);

        if (block > clc->downloadBlock) {

            Com_DPrintf("CL_ParseDownload: Sending retransmit request to get the missed block\n");

            CL_AddReliableCommand(va("retransdl %d", clc->downloadBlock));
        }
        ZN10LargeLocalD1Ev(&data_large_local);
        return;
    }

    /* The server chose these names (from its sv_referencedIwdNames). A "../"
       part or a drive would make the client write outside its game folder. */
    if (clc->downloadTempName[0] &&
        !NetHardening_ValidDownloadName(clc->downloadTempName, 0)) {
        Com_Printf("WARNING: refusing malicious download temp path '%s'\n",
                   clc->downloadTempName);
        CL_AddReliableCommand("stopdl");
        clc->downloadName[0] = 0;
        clc->downloadTempName[0] = 0;
#if COD2_RECONCILED && COD2_IS_PATCH_13
        cls.downloadName[0] = 0;
        cls.downloadTempName[0] = 0;
#endif
        ZN10LargeLocalD1Ev(&data_large_local);
        return;
    }
    if (clc->downloadName[0] &&
        !NetHardening_ValidDownloadName(clc->downloadName, 1)) {
        Com_Printf("WARNING: refusing malicious download name '%s'\n",
                   clc->downloadName);
        CL_AddReliableCommand("stopdl");
        clc->downloadName[0] = 0;
        clc->downloadTempName[0] = 0;
#if COD2_RECONCILED && COD2_IS_PATCH_13
        cls.downloadName[0] = 0;
        cls.downloadTempName[0] = 0;
#endif
        ZN10LargeLocalD1Ev(&data_large_local);
        return;
    }

    if (clc->download == 0) {

        if (clc->downloadTempName[0] == '\0') {

            Com_Printf("Server sending download, but no download was requested\n");
            CL_AddReliableCommand("stopdl");
            ZN10LargeLocalD1Ev(&data_large_local);
            return;
        }

#if defined(COD2_X64) && COD2_IS_PATCH_13
        /* Known before the first byte is kept: the server sends the size first. */
        if (clc->downloadSize > 0 && CL_DiskLacks(clc->downloadSize)) {
            CL_RefuseDownload(clc, &data_large_local, "not enough disk space");
            return;
        }
#endif

        /* Made new, never an older file or a link of that name. */
        clc->download = FS_SV_FOpenDownloadWrite(clc->downloadTempName);
#if !COD2_HOSTED || !COD2_IS_PATCH_13
        if (clc->download == 0) {

            Com_Printf("Could not create %s\n", clc->downloadTempName);
            CL_AddReliableCommand("stopdl");
            CL_NextDownload();
            ZN10LargeLocalD1Ev(&data_large_local);
            return;
        }
#endif
    }

    /* Nothing past the size the server announced, and a block that was not
       written is not acknowledged. */
    clc = (clientConnection_t *)*clc_ptr;
    if (clc->downloadSize > 0 && (long long)clc->downloadCount + size > (long long)clc->downloadSize) {
        CL_RefuseDownload(clc, &data_large_local, "the file is not the size the server announced");
        return;
    }
#if COD2_HOSTED && COD2_IS_PATCH_13
    if (!clc->download || !CL_SaveDownloadBlock(clc, data, size)) {
        ZN10LargeLocalD1Ev(&data_large_local);
        Com_Error(1, "\x15" "Could not save %s. Check free browser storage and rejoin the server.",
                  clc->downloadName);
        return;
    }
#else
    if (size != 0 && FS_Write(data, size, clc->download) != size) {
#if defined(COD2_X64) && COD2_IS_PATCH_13
        long long rest = clc->downloadSize > clc->downloadCount ? clc->downloadSize - clc->downloadCount : size;
        CL_RefuseDownload(clc, &data_large_local, CL_DiskLacks(rest) ? "not enough disk space" : "the file could not be written");
#else
        CL_RefuseDownload(clc, &data_large_local, "the file could not be written");
#endif
        return;
    }
#endif

#if COD2_RECONCILED
    /* Mac 1.3 0x1d5b27 updates UI progress before queuing nextdl. */
    ((LegacyHacks *)*download_ui_ptr)->cl_downloadCount += size;
#endif
    clc = (clientConnection_t *)*clc_ptr;
    CL_AddReliableCommand(va("nextdl %d", clc->downloadBlock));

    clc->downloadBlock += 1;

    clc->downloadCount += size;

#if COD2_RECONCILED
    /* The connection retains the native UDP download counter. */
#else
    *(int *)((*download_ui_ptr) + 0x14) = clc->downloadCount;
#endif

    if (size != 0) {
        ZN10LargeLocalD1Ev(&data_large_local);
        return;
    }

    if (clc->download != 0) {

        FS_FCloseFile(clc->download);

        clc->download = 0;

        /* Installed only whole: the announced size, and a game archive. */
        problem = FS_SV_DownloadProblem(clc->downloadTempName, clc->downloadSize);
        if (problem) {
            CL_RefuseDownload(clc, &data_large_local, problem);
            return;
        }
        if (!FS_SV_Rename(clc->downloadTempName, clc->downloadName)) {
            CL_RefuseDownload(clc, &data_large_local, "the file could not be saved in the game folder");
            return;
        }
        FS_RecordDownload(clc->downloadName);
        FS_IwdArrived();
    }

    clc->downloadName[0] = 0;
    clc->downloadTempName[0] = 0;
#if COD2_RECONCILED && COD2_IS_PATCH_13
    cls.downloadName[0] = 0;
    cls.downloadTempName[0] = 0;
#endif

    *(byte *)((*download_ui_ptr) + 0x1c) = 0;

    CL_WritePacket();

    CL_WritePacket();

    CL_NextDownload();

    ZN10LargeLocalD1Ev(&data_large_local);
}

#if COD2_IS_PATCH_13

#if COD2_HOSTED && COD2_FEATURE_WWW_DOWNLOAD
#include "cl_parse_mp/01.inc"
#elif defined(COD2_X64)
/* The name the game server uses for the file being fetched from its web
   address. CL_BeginDownload keeps it in cl_downloadName, which the web
   download then overwrites with the address. */
static char wwwRemoteName[64];

/* A web download that fails while the server has the player disconnected
   cannot be reported to the server. The client reconnects once; when the same
   server redirects the same file again within a minute, it answers that the web
   download failed, and the server sends the file over the game connection. The
   original showed an error and the player had to turn web downloads off. */
static struct {
    char server[sizeof(cls.servername)];
    char file[sizeof(cls.originalDownloadName)];
    int started;
    int pending;
} wwwRetry;

static int CL_SameWWWRetry(void)
{
    return wwwRetry.server[0] && cls.realtime - wwwRetry.started < 60000 &&
           !strcmp(wwwRetry.server, cls.servername) && !strcmp(wwwRetry.file, cls.originalDownloadName);
}

static int CL_RetryWWWFromServer(void)
{
    if (!cls.servername[0] || !cls.originalDownloadName[0] || CL_SameWWWRetry())
        return 0;
    I_strncpyz(wwwRetry.server, cls.servername, sizeof(wwwRetry.server));
    I_strncpyz(wwwRetry.file, cls.originalDownloadName, sizeof(wwwRetry.file));
    wwwRetry.started = cls.realtime;
    wwwRetry.pending = 1;
    Com_Printf("Reconnecting to get '%s' from the game server\n", cls.originalDownloadName);
    cls.downloadList[0] = '\0';
    cls.wwwDlInProgress = 0;
    CL_ClearStaticDownload();
    Cbuf_ExecuteText(2, "reconnect\n");
    return 1;
}

static int CL_ReportWWWRetry(void)
{
    if (!wwwRetry.pending)
        return 0;
    wwwRetry.pending = 0;
    if (!CL_SameWWWRetry())
        return 0;
    /* The server has the "ack": it now sends the file itself. */
    CL_AddReliableCommand("wwwdl fail");
    cls.wwwDlInProgress = 0;
    return 1;
}
#endif

void CL_ParseWWWDownload(msg_t *msg)
{
    char toOSPath[sizeof(cls.downloadTempName)];
    char *fs_homepath = Dvar_GetString("fs_homepath");
    const char *address;
    int fits;

    /* A name or an address cut short would fetch or install the wrong file. */
    fits = strlen(cls.downloadName) < sizeof(cls.originalDownloadName);
    I_strncpyz(cls.originalDownloadName, cls.downloadName, sizeof(cls.originalDownloadName));
    address = MSG_ReadString(msg);
    fits = fits && strlen(address) < sizeof(cls.downloadName);
    I_strncpyz(cls.downloadName, address, sizeof(cls.downloadName));
    cls.downloadSize = MSG_ReadLong(msg);
    cls.downloadFlags = MSG_ReadLong(msg);

    /* The server asks the player to fetch the file from a web page outside
       the game. The original opened any address it sent and quit the game.
       The connection still ends, but the game keeps running and asks the
       player first (cl_web_question.c). ";" ends it without an error box. */
    if (cls.downloadFlags & 0x2) {
        char file[sizeof(cls.originalDownloadName)];
        webAddress_t page;
        int valid = fits && CL_CheckWebAddress(cls.downloadName, &page);
        CL_PlainFileName(file, sizeof(file), cls.originalDownloadName);
        Com_Printf("The server asks you to get '%s' from a web page%s%s\n", file,
                   valid ? ": " : " at an address that is not a web address", valid ? page.text : "");
        CL_AddReliableCommand("wwwdl bbl8r");
        DL_CancelDownload();
        cls.wwwDlInProgress = 0;
        if (valid) {
            CL_WebQuestionAsk(&page, file);
            Com_Error(1, ";");
        } else {
            Com_Error(1, "The server asks you to get '%s' from a web page, at an address that is not a web address.\n",
                      file);
        }
        return;
    }

    /* A redirect is fetched with libcurl, so only web addresses are taken,
       and the file is saved under a name that stays in the game folder. */
    if (!fits) {
        Com_Printf("WARNING: refusing wwwdl redirect whose name or address is too long\n");
        CL_AddReliableCommand("wwwdl ack");
        CL_AddReliableCommand("wwwdl fail");
        DL_CancelDownload();
        cls.wwwDlInProgress = 0;
        return;
    }
    if (!NetHardening_ValidUrl(cls.downloadName)) {
        Com_Printf("WARNING: refusing wwwdl redirect to non-http(s) URL '%s'\n",
                   cls.downloadName);
#if COD2_HOSTED && COD2_FEATURE_WWW_DOWNLOAD
        /* The server expects receipt of the redirect before it will accept
           failure and offer the requested archive over the game connection. */
        if (NetHardening_ValidDownloadName(cls.originalDownloadName, 1))
            CL_AddReliableCommand("wwwdl ack");
#else
        /* The server reads "fail" only after "ack", as when a download
           cannot start; "fail" alone makes it drop the player. */
        CL_AddReliableCommand("wwwdl ack");
#endif
#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_FEATURE_WWW_DOWNLOAD && !defined(DEDICATED)
        if (NetHardening_ValidDownloadName(cls.originalDownloadName,1) &&
            CL_ZpamAlternative147((clientConnection_t *)*clc_ptr,1,0))
            return;
#endif
        CL_AddReliableCommand("wwwdl fail");
        DL_CancelDownload();
        cls.wwwDlInProgress = 0;
        return;
    }
    if (cls.originalDownloadName[0] &&
        !NetHardening_ValidDownloadName(cls.originalDownloadName, 1)) {
        Com_Printf("WARNING: refusing malicious wwwdl local name '%s'\n",
                   cls.originalDownloadName);
        /* The server reads "fail" only after "ack", as when a download
           cannot start; "fail" alone makes it drop the player. */
        CL_AddReliableCommand("wwwdl ack");
        CL_AddReliableCommand("wwwdl fail");
        DL_CancelDownload();
        cls.wwwDlInProgress = 0;
        return;
    }

#if COD2_RECONCILED
    /* External redirects return before the UI update at Mac 0x1d58a1. */
#else
    *(int *)((*download_ui_ptr) + 0x10) = cls.downloadSize;
#endif

#if COD2_RECONCILED
    ((LegacyHacks *)*download_ui_ptr)->cl_downloadSize = cls.downloadSize;
#endif
    Com_DPrintf("Server redirected download: %s\n", cls.downloadName);
    cls.wwwDlInProgress = 1;
    CL_AddReliableCommand("wwwdl ack");
#if COD2_HOSTED && COD2_FEATURE_WWW_DOWNLOAD
    if (Host_ReportRedirectFailure()) return;
#elif defined(COD2_X64)
    if (CL_ReportWWWRetry())
        return;
#endif

    FS_BuildOSPath(fs_homepath, cls.downloadTempName, "", toOSPath, sizeof(toOSPath));
    I_strncpyz(cls.downloadTempName, toOSPath, sizeof(cls.downloadTempName));

    if (cls.downloadTempName[0])
        cls.downloadTempName[strlen(cls.downloadTempName) - 1] = '\0';

#if defined(COD2_X64)
    I_strncpyz(wwwRemoteName, legacyHacks->cl_downloadName, sizeof(wwwRemoteName));
#endif
    if (DL_BeginDownload(cls.downloadTempName, cls.downloadName, com_developer->current.integer)) {
        if (cls.downloadFlags & 0x1) {
            CL_AddReliableCommand("wwwdl bbl8r");
            cls.wwwDlDisconnected = 1;
        }
        return;
    }

#if COD2_HOSTED && COD2_FEATURE_WWW_DOWNLOAD
    Host_EndDownloadWithoutRoom();
#endif
#if defined(COD2_X64)
    if (DL_FailureIsLocal()) {
        Com_Printf("Failed to initialize download for '%s': %s\n", cls.downloadName, DL_FailureReason());
        CL_CannotKeepFile(cls.originalDownloadName, DL_FailureIsLocal() == DL_NO_ROOM);
        return;
    }
#endif
#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_FEATURE_WWW_DOWNLOAD && !defined(DEDICATED)
    if (CL_ZpamAlternative147((clientConnection_t *)*clc_ptr,1,0))
        return;
#endif
    CL_AddReliableCommand("wwwdl fail");
#if defined(COD2_X64)
    /* Say why when the reason is known (no room on the disk). */
    if (DL_FailureReason()[0])
        Com_Printf("Failed to initialize download for '%s': %s\n", cls.downloadName, DL_FailureReason());
    else
        Com_Printf("Failed to initialize download for '%s'\n", cls.downloadName);
    DL_CancelDownload();
    cls.wwwDlInProgress = 0;
#else
    DL_CancelDownload();
    cls.wwwDlInProgress = 0;
    Com_Printf("Failed to initialize download for '%s'\n", cls.downloadName);
#endif
    if (cls.downloadFlags & 0x1) {
        CL_AddReliableCommand("wwwdl bbl8r");
        cls.wwwDlDisconnected = 1;
    }
}

void CL_WWWDownload(void)
{
    char *fs_homepath = Dvar_GetString("fs_homepath");
    dlStatus_t st;

    DL_DownloadLoop();
    st = DL_GetStatus();

    if (st == DL_STATUS_IN_PROGRESS || st == DL_STATUS_IDLE)
        return;

    if (DL_DLIsMotd()) {
        if (st == DL_STATUS_DONE) {
            void *buf;
            if (FS_ReadFile("motd.txt", &buf) >= 0) {
                Dvar_SetStringByName("motd", (const char *)buf);
                FS_FreeFile(buf);
            }
        }
        cls.wwwDlInProgress = 0;
        return;
    }

#if defined(COD2_X64)
    /* A web host can hold an older copy of a file than the game server's.
       Installed, it is still not the server's file, and the next join
       downloads it again, without end. It counts as a failed web download,
       and the game server is asked for the file. */
    const char *versionReason = NULL;
    if (st == DL_STATUS_DONE
#if defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
        /* zPAM's files from their own site keep their own checks. */
        && !Cod2x_ZpamDirectActive()
#endif
        && FS_DownloadMatchesServer(cls.downloadTempName, wwwRemoteName) == 0) {
        remove(cls.downloadTempName);
        versionReason = "not the version the server uses";
        st = DL_STATUS_FAILED;
    }

    /* A file that is not at its name after the move is still missing: the next
       join fetches it again, without end. Asking the game server for it would
       end the same way, so the download stops here with the reason. */
    int notSaved = 0;
    if (st == DL_STATUS_DONE) {
        char toOSPath[COD2_OSPATH];

        /* downloadName now holds the URL; Mac 1.3 (0x1625cc) installs the
           file under the local name saved by CL_ParseWWWDownload. */
        FS_BuildOSPath(fs_homepath, cls.originalDownloadName, "", toOSPath, sizeof(toOSPath));
        if (toOSPath[0])
            toOSPath[strlen(toOSPath) - 1] = '\0';
        if (rename(cls.downloadTempName, toOSPath) != 0) {
            FS_CopyFile(cls.downloadTempName, toOSPath);
            notSaved = !FS_SameFiles(cls.downloadTempName, toOSPath);
            remove(cls.downloadTempName);
        }
        if (notSaved)
            st = DL_STATUS_FAILED;
    }
#elif COD2_HOSTED
    const int notSaved = 0;
#endif

    if (st == DL_STATUS_DONE) {
        cls.download = 0;
#if COD2_HOSTED
        char toOSPath[COD2_OSPATH];
        FS_BuildOSPath(fs_homepath, cls.originalDownloadName, "", toOSPath, sizeof(toOSPath));
        if (toOSPath[0])
            toOSPath[strlen(toOSPath) - 1] = '\0';

        if (!DL_InstallArchive(cls.downloadTempName, toOSPath)) st = DL_STATUS_FAILED;
    }

    if (st == DL_STATUS_DONE) {
#else
#if !defined(COD2_X64)
        char toOSPath[COD2_OSPATH];
        FS_BuildOSPath(fs_homepath, cls.downloadName, "", toOSPath, sizeof(toOSPath));
        if (toOSPath[0])
            toOSPath[strlen(toOSPath) - 1] = '\0';

        if (rename(cls.downloadTempName, toOSPath) != 0) {
            FS_CopyFile(cls.downloadTempName, toOSPath);
            remove(cls.downloadTempName);
        }
#else
        FS_RecordDownload(cls.originalDownloadName);
#endif
        FS_IwdArrived();
#endif

        cls.downloadTempName[0] = '\0';
        cls.downloadName[0] = '\0';
#if COD2_RECONCILED
        ((clientConnection_t *)*clc_ptr)->downloadName[0] = '\0';
        ((clientConnection_t *)*clc_ptr)->downloadTempName[0] = '\0';
#endif
        *(char *)((*download_ui_ptr) + 0x1c) = 0;

        if (cls.wwwDlDisconnected) {
#if COD2_RECONCILED
            /* The reconnect brings a new list of files. Starting the next one
               now only had the reconnect cancel it; with the list empty this
               batch ends here (the file system is restarted for the new file). */
            cls.downloadList[0] = '\0';
#endif
            Cbuf_ExecuteText(2, "reconnect\n");
        }
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
        /* CoD2x: the server did not redirect a zPAM download from CoD2x's site, so it gets
           no "wwwdl done"; the client's next "donedl" is enough. */
#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_FEATURE_WWW_DOWNLOAD && !defined(DEDICATED)
        else if (!Cod2x_ZpamDirectActive() || CL_ZpamRedirect147())
#else
        else if (!Cod2x_ZpamDirectActive())
#endif
            CL_AddReliableCommand("wwwdl done");
        Cod2x_ZpamDirectEnd(0);
#else
        else
            CL_AddReliableCommand("wwwdl done");
#endif

        cls.wwwDlInProgress = 0;
        CL_NextDownload();
    } else {
#if COD2_HOSTED && COD2_FEATURE_WWW_DOWNLOAD
        Host_EndDownloadWithoutRoom();
#endif
#if defined(COD2_X64)
        if (!notSaved && !versionReason && DL_FailureIsLocal()) {
            Com_Printf("Download failure while getting '%s': %s\n", cls.downloadName, DL_FailureReason());
            remove(cls.downloadTempName);
            CL_CannotKeepFile(cls.originalDownloadName, DL_FailureIsLocal() == DL_NO_ROOM);
            return;
        }
#endif
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_FEATURE_WWW_DOWNLOAD && !defined(DEDICATED)
        if (!notSaved && !Cod2x_ZpamDirectActive() &&
            CL_ZpamAlternative147((clientConnection_t *)*clc_ptr,1,0))
            return;
        if (!notSaved && Cod2x_ZpamDirectActive() && CL_ZpamRedirect147()) {
            /* The server is still waiting for a reply to its redirect. */
            Cod2x_ZpamDirectEnd(0);
            remove(cls.downloadTempName);
            if (!cls.wwwDlDisconnected) {
                CL_AddReliableCommand("wwwdl fail");
                cls.wwwDlInProgress = 0;
                return;
            }
        }
#endif
        if (!notSaved && Cod2x_ZpamDirectActive()) {
            /* CoD2x: the download from CoD2x's site failed, so the game server is asked. */
            char localName[64], remoteName[64];
            I_strncpyz(localName, cls.originalDownloadName, sizeof(localName));
            I_strncpyz(remoteName, Cod2x_ZpamDirectRemote(), sizeof(remoteName));
            extern void CL_BeginDownload(const char *localName, const char *remoteName);
            Cod2x_ZpamDirectEnd(0);
            remove(cls.downloadTempName);
            cls.wwwDlInProgress = 0;
            CL_BeginDownload(localName, remoteName);
            return;
        }
#endif
#if defined(COD2_X64)
        /* The same line with the plain cause when it is known: not found, no
           answer, no data for 30 seconds, not a game file, no disk space. */
        const char *reason = notSaved ? "the file could not be saved in the game folder"
                                      : versionReason ? versionReason : DL_FailureReason();
        char *err = reason[0] ? va("Download failure while getting '%s': %s\n", cls.downloadName, reason)
                              : va("Download failure while getting '%s'\n", cls.downloadName);
        if (cls.wwwDlDisconnected || notSaved) {
            Com_Printf("%s", err);
            if (!notSaved && CL_RetryWWWFromServer())
                return;
            cls.wwwDlDisconnected = 0;
            CL_ClearStaticDownload();
            Com_Error(1, "%s", err);
            return;
        }
        Com_Printf("%s", err);
#else
        if (cls.wwwDlDisconnected) {
#if COD2_HOSTED && COD2_FEATURE_WWW_DOWNLOAD
            if (Host_RetryDetachedDownload()) return;
#endif
            char *err = va("Download failure while getting '%s'\n", cls.downloadName);
            cls.wwwDlDisconnected = 0;
            CL_ClearStaticDownload();
            Com_Error(1, "%s", err);
            return;
        }
        Com_Printf("Download failure while getting '%s'\n", cls.downloadName);
#endif
        CL_AddReliableCommand("wwwdl fail");
        cls.wwwDlInProgress = 0;
    }
}
#endif

static byte *CL_EntitySlot(byte *base, int num)
{
    int idx = num & 0x7ff;
#if COD2_RECONCILED
    return (byte *)&((clientActive_t *)base)->parseEntities[idx];
#else
    return base + 0xd30e0 + idx * 240;
#endif
}

static byte *CL_ClientSlot(byte *base, int num)
{
    int idx = num & 0x7ff;
#if COD2_RECONCILED
    return (byte *)&((clientActive_t *)base)->parseClients[idx];
#else
    return base + 0x14b0e0 + idx * 92;
#endif
}

static byte *CL_SnapSlot(byte *base, int messageNum)
{
    int idx = messageNum & 0x1f;
#if COD2_RECONCILED
    return (byte *)&((clientActive_t *)base)->snapshots[idx];
#else
    return base + 0x495e0 + idx * 0x26d8;
#endif
}

void CL_ParseSnapshot(msg_t *msg)
{
    LargeLocal newSnap_large_local;
    clSnapshot_t *newSnap;
    clientActive_t *cla;
    clientConnection_t *clc;
    clSnapshot_t *old;
    int oldMessageNum;
    int deltaNum;
    int newnum;
    int oldindex;
    entityState_t nullstate_ent;
    clientState_t dummy;
    byte *oldEntitySlot;
    int oldEntityNum;
    byte *oldClientSlot;
    int oldClientNum;
#if COD2_RECONCILED
    int pingMeasured = 0;
#endif

    LargeLocal_LargeLocal(&newSnap_large_local, sizeof(clSnapshot_t));
    newSnap = (clSnapshot_t *)LargeLocal_GetBuf(&newSnap_large_local);

    memset(newSnap, 0, sizeof(clSnapshot_t));

    clc = (clientConnection_t *)*clc_ptr;
    newSnap->serverCommandNum = clc->serverCommandSequence;

    newSnap->serverTime = MSG_ReadLong(msg);

    newSnap->messageNum = clc->serverMessageSequence;

    deltaNum = MSG_ReadByte(msg);

    if (deltaNum == 0) {

        newSnap->deltaNum = -1;
    } else {

        newSnap->deltaNum = newSnap->messageNum - deltaNum;
    }

    newSnap->snapFlags = MSG_ReadByte(msg);

    oldMessageNum = newSnap->deltaNum;
    if (oldMessageNum <= 0) {

        newSnap->valid = 1;

        ((clientConnection_t *)*clc_ptr)->demowaiting = 0;
        old = NULL;
    } else {

        cla = (clientActive_t *)cl;
        old = &cla->snapshots[oldMessageNum & 0x1f];

        if (old->valid == 0) {

            Com_Printf("Delta from invalid frame (not supposed to happen!).\n");
        } else if (old->messageNum != oldMessageNum) {

            Com_DPrintf("Delta frame too old.\n");
        } else {

            if (cla->parseEntitiesNum - old->parseEntitiesNum > 0x780) {

                Com_DPrintf("Delta parseEntitiesNum too old.\n");
            } else if (cla->parseClientsNum - old->parseClientsNum > 0x780) {

                Com_DPrintf("Delta parseClientsNum too old.\n");
            } else {

                newSnap->valid = 1;
            }
        }
    }

    if (CL_ShowNetValue() > 1) {
        Com_Printf("%3i:%s\n", msg->readcount - 1, "playerstate");
    }

    if (old) {
        MSG_ReadDeltaPlayerstate(msg, &old->ps, &newSnap->ps);
    } else {

        MSG_ReadDeltaPlayerstate(msg, NULL, &newSnap->ps);
    }

    if (COD2_DEBUG_ENV("COD2_SNAPDIAG")) {
        static int c;
        if ((c++ & 0x1f) == 0)
            Com_Printf("[snapdiag] serverTime=%d valid=%d deltaNum=%d hasOld=%d newSnap.ps.commandTime=%d ps.origin=(%.0f %.0f %.0f)\n",
                       newSnap->serverTime, newSnap->valid, newSnap->deltaNum, old ? 1 : 0,
                       newSnap->ps.commandTime, newSnap->ps.origin[0], newSnap->ps.origin[1], newSnap->ps.origin[2]);
    }

    if (CL_ShowNetValue() > 1) {
#if COD2_RECONCILED
        Com_Printf("%3i:%s\n", msg->readcount - 1, "packet entities");
#else
        Com_Printf("%3i:%s\n", msg->readcount - 1, "packet clients");
#endif
    }

    cla = (clientActive_t *)cl;
    newSnap->parseEntitiesNum = cla->parseEntitiesNum;
    newSnap->numEntities = 0;

    if (old && old->numEntities > 0) {

        oldEntitySlot = (byte *)&cla->parseEntities[old->parseEntitiesNum & 0x7ff];
        oldEntityNum = *(int *)oldEntitySlot;
    } else {
        oldEntitySlot = NULL;
        oldEntityNum = 0x1869f;
    }

    oldindex = 0;

    for (;;) {

        if (msg->overflowed)
            break;

        newnum = MSG_ReadBits(msg, 10);

        if (newnum == 0x3ff)
            break;

        if (msg->readcount > msg->cursize) {
            Com_Error(1, "\x15"
                         "CL_ParsePacketEntities: end of message");
        }

        while (oldEntityNum < newnum) {
            if (msg->overflowed)
                break;

            if (CL_ShowNetValue() == 3) {
                Com_Printf("%3i:  unchanged: %i\n", msg->readcount, oldEntityNum);
            }

            cla = (clientActive_t *)cl;
            memcpy(&cla->parseEntities[cla->parseEntitiesNum & 0x7ff], oldEntitySlot, sizeof(entityState_t));
            cla->parseEntitiesNum += 1;
            newSnap->numEntities += 1;

            oldindex += 1;
            if (oldindex >= old->numEntities) {
                oldEntityNum = 0x1869f;
            } else {
                oldEntitySlot = (byte *)&cla->parseEntities[(oldindex + old->parseEntitiesNum) & 0x7ff];
                oldEntityNum = *(int *)oldEntitySlot;
            }
        }

        if (oldEntityNum == newnum) {

            if (CL_ShowNetValue() == 3) {
                Com_Printf("%3i:  delta: %i\n", msg->readcount, oldEntityNum);
            }

            cla = (clientActive_t *)cl;
            if (!MSG_ReadDeltaEntity(msg, (entityState_t *)oldEntitySlot,
                                     &cla->parseEntities[cla->parseEntitiesNum & 0x7ff],
                                     oldEntityNum)) {
                cla->parseEntitiesNum += 1;
                newSnap->numEntities += 1;
            }

            oldindex += 1;
            if (oldindex >= old->numEntities) {
                oldEntityNum = 0x1869f;
            } else {
                oldEntitySlot = (byte *)&cla->parseEntities[(oldindex + old->parseEntitiesNum) & 0x7ff];
                oldEntityNum = *(int *)oldEntitySlot;
            }
        } else {

            if (CL_ShowNetValue() == 3) {
                Com_Printf("%3i:  baseline: %i\n", msg->readcount, newnum);
            }

            cla = (clientActive_t *)cl;
            if (!MSG_ReadDeltaEntity(msg,
                                     &cla->entityBaselines[newnum],
                                     &cla->parseEntities[cla->parseEntitiesNum & 0x7ff],
                                     newnum)) {
                cla->parseEntitiesNum += 1;
                newSnap->numEntities += 1;
            }
        }
    }

    while (oldEntityNum != 0x1869f) {
        if (msg->overflowed)
            break;

        if (CL_ShowNetValue() == 3) {
            Com_Printf("%3i:  unchanged: %i\n", msg->readcount, oldEntityNum);
        }

        cla = (clientActive_t *)cl;
        memcpy(&cla->parseEntities[cla->parseEntitiesNum & 0x7ff], oldEntitySlot, sizeof(entityState_t));
        cla->parseEntitiesNum += 1;
        newSnap->numEntities += 1;

        oldindex += 1;
        if (oldindex >= old->numEntities)
            break;

        oldEntitySlot = (byte *)&cla->parseEntities[(oldindex + old->parseEntitiesNum) & 0x7ff];
        oldEntityNum = *(int *)oldEntitySlot;
    }

    if (CL_ShowPacketsEnabled()) {
        Com_Printf("Entities in packet: %i\n", newSnap->numEntities);
    }

    if (CL_ShowNetValue() > 1) {
        Com_Printf("%3i:%s\n", msg->readcount - 1, "packet clients");
    }

    cla = (clientActive_t *)cl;
    newSnap->parseClientsNum = cla->parseClientsNum;
    newSnap->numClients = 0;

    if (old && old->numClients > 0) {

        oldClientSlot = (byte *)&cla->parseClients[old->parseClientsNum & 0x7ff];
        oldClientNum = *(int *)oldClientSlot;
    } else {
        oldClientSlot = NULL;
        oldClientNum = 0x1869f;
    }

    oldindex = 0;

    for (;;) {

        if (msg->overflowed)
            break;

        if (!MSG_ReadBit(msg))
            break;

        newnum = MSG_ReadBits(msg, 6);

        if (msg->readcount > msg->cursize) {
            Com_Error(1, "\x15"
                         "CL_ParsePacketClients: end of message");
        }

        while (oldClientNum < newnum) {

            if (CL_ShowNetValue() == 3) {
                Com_Printf("%3i:  unchanged: %i\n", msg->readcount, oldClientNum);
            }

            cla = (clientActive_t *)cl;
            memcpy(&cla->parseClients[cla->parseClientsNum & 0x7ff], oldClientSlot, sizeof(clientState_t));
            cla->parseClientsNum += 1;
            newSnap->numClients += 1;

            oldindex += 1;
            if (oldindex >= old->numClients) {
                oldClientNum = 0x1869f;
                break;
            }
            oldClientSlot = (byte *)&cla->parseClients[(oldindex + old->parseClientsNum) & 0x7ff];
            oldClientNum = *(int *)oldClientSlot;
        }

        if (oldClientNum == newnum) {

            if (CL_ShowNetValue() == 3) {
                Com_Printf("%3i:  delta: %i\n", msg->readcount, oldClientNum);
            }

            cla = (clientActive_t *)cl;
            if (!MSG_ReadDeltaClient(msg, (clientState_t *)oldClientSlot,
                                     &cla->parseClients[cla->parseClientsNum & 0x7ff],
                                     oldClientNum)) {
                cla->parseClientsNum += 1;
                newSnap->numClients += 1;
            }

            oldindex += 1;
            if (oldindex >= old->numClients) {
                oldClientNum = 0x1869f;
            } else {
                oldClientSlot = (byte *)&cla->parseClients[(oldindex + old->parseClientsNum) & 0x7ff];
                oldClientNum = *(int *)oldClientSlot;
            }
        } else {

            if (CL_ShowNetValue() == 3) {
                Com_Printf("%3i:  baseline: %i\n", msg->readcount, newnum);
            }

            memset(&dummy, 0, sizeof(clientState_t));

            cla = (clientActive_t *)cl;
            if (!MSG_ReadDeltaClient(msg, (clientState_t *)&dummy,
                                     &cla->parseClients[cla->parseClientsNum & 0x7ff],
                                     newnum)) {
                cla->parseClientsNum += 1;
                newSnap->numClients += 1;
            }
        }
    }

    while (oldClientNum != 0x1869f) {
        if (msg->overflowed)
            break;

        if (CL_ShowNetValue() == 3) {
            Com_Printf("%3i:  unchanged: %i\n", msg->readcount, oldClientNum);
        }

        cla = (clientActive_t *)cl;
        memcpy(&cla->parseClients[cla->parseClientsNum & 0x7ff], oldClientSlot, sizeof(clientState_t));
        cla->parseClientsNum += 1;
        newSnap->numClients += 1;

        oldindex += 1;
        if (oldindex >= old->numClients)
            break;

        oldClientSlot = (byte *)&cla->parseClients[(oldindex + old->parseClientsNum) & 0x7ff];
        oldClientNum = *(int *)oldClientSlot;
    }

    if (CL_ShowPacketsEnabled()) {
        Com_Printf("Clients in packet: %i\n", newSnap->numClients);
    }

    if (msg->overflowed) {

        newSnap->valid = 0;
        ZN10LargeLocalD1Ev(&newSnap_large_local);
        return;
    }

    if (newSnap->valid == 0) {
        ZN10LargeLocalD1Ev(&newSnap_large_local);
        return;
    }

    cla = (clientActive_t *)cl;
    {
        int oldMsg = cla->snap.messageNum + 1;
        int serverMessageSequence = newSnap->messageNum;

        if (serverMessageSequence - oldMsg >= 0x20) {
            oldMsg = serverMessageSequence - 0x1f;
        }

        while (oldMsg < serverMessageSequence) {
            cla->snapshots[oldMsg & 0x1f].valid = 0;
            oldMsg++;
        }
    }

    cla = (clientActive_t *)cl;
    cla->oldSnapServerTime = cla->snap.serverTime;

#if ((COD2_APPLE_SDK && COD2_X64) || COD2_WINDOWS_NATIVE) && !defined(DEDICATED)
    /* A first intermission snapshot or a fast server restart can end the map
       without sending a new gamestate. The server-count bit is 4. */
    if (!cl_demoControl.seeking && ((!cla->snap.valid && newSnap->ps.pm_type == 5) ||
        (cla->snap.valid && cla->snap.ps.pm_type != 5 &&
         (newSnap->ps.pm_type == 5 || ((newSnap->snapFlags ^ cla->snap.snapFlags) & 4)))))
        MacAudio_LogStats("map_end", Com_Printf);
#endif
    memcpy(&cla->snap, newSnap, sizeof(clSnapshot_t));

    cla->snap.ping = 999;

    {
        int parseEntNum = ((clientConnection_t *)*clc_ptr)->netchan.outgoingSequence;
        int snapTime = cla->snap.ps.commandTime;
        int i;

        for (i = 1; i < 0x21; i++) {
            int idx = (parseEntNum - i) & 0x1f;
            outPacket_t *slot = &cla->outPackets[idx];
#if COD2_RECONCILED
            /* The snapshot only acknowledges commands through snapTime. */
            if (slot->p_serverTime <= snapTime) {
#else
            if (slot->p_serverTime >= snapTime) {
#endif
                cla->snap.ping = *(int *)(*(byte **)cls_ptr + 0x118) - slot->p_realtime;
#if COD2_RECONCILED
                pingMeasured = 1;
#endif
                break;
            }
        }
    }

    cla = (clientActive_t *)cl;
    memcpy(&cla->snapshots[cla->snap.messageNum & 0x1f], &cla->snap, sizeof(clSnapshot_t));

    if (CL_ShowNetValue() == 3) {
        Com_Printf("   snapshot:%i  delta:%i  ping:%i\n",
                   cla->snap.messageNum, cla->snap.deltaNum, cla->snap.ping);
    }

#if defined(COD2_CODX_147) && COD2_CODX_147
    clientConnection_t *connection147 = (clientConnection_t *)*clc_ptr;
    if (connection147->state == CA_ACTIVE && !connection147->demoplaying) {
        extern void CG_Cod2xLagPacket(const clSnapshot_t *, int);
        CG_Cod2xLagPacket(&cla->snap, cla->snap.ps.clientNum == connection147->clientNum);
    }
#endif
    cla->newSnapshots = 1;

#if COD2_RECONCILED
    LastMinute_Snapshot(cla->snap.ping, pingMeasured);
    MatchSummary_Snapshot(cla->snap.ping, pingMeasured, cla->snap.ps.pm_type == 5);
#endif
    ZN10LargeLocalD1Ev(&newSnap_large_local);
}

/* The system info in a command that changes configstring 1, or NULL. A long one
   comes in parts (x, y and z), kept until the last. */
static const char *CL_SystemInfoFromCommand(const char *command)
{
    static char parts[0x2000];
    int length;

    if (!command[0] || strncmp(command + 1, " 1 ", 3))
        return NULL;
    if (command[0] == 'd')
        return command + 4;
    if (command[0] == 'x')
        parts[0] = '\0';
    else if ((command[0] != 'y' && command[0] != 'z') || !parts[0])
        return NULL;

    length = strlen(parts);
    if (length + strlen(command + 4) >= sizeof(parts)) {
        parts[0] = '\0';
        return NULL;
    }
    strcpy(parts + length, command + 4);
    return command[0] == 'z' ? parts : NULL;
}

/* A server that restarts the round gives itself a new id and tells its clients in
   a server command. While the client downloads there is no game module to run
   that command, so the original went on sending the old id: the server ignored
   its "donedl" and the join never ended. Take the id from the command itself. */
static void CL_ServerIdWhileConnected(const char *command)
{
    clientConnection_t *clc = (clientConnection_t *)*clc_ptr;
    const char *systemInfo, *id;

    if (clc->state != CA_CONNECTED || clc->demoplaying)
        return;
    systemInfo = CL_SystemInfoFromCommand(command);
    if (!systemInfo)
        return;
    id = Info_ValueForKey(systemInfo, "sv_serverid");
    if (id[0] && atoi(id) != ((clientActive_t *)cl)->serverId) {
        ((clientActive_t *)cl)->serverId = atoi(id);
        Com_Printf("The server restarted while the game was connecting\n");
    }
}

void CL_ParseServerMessage(msg_t *msg)
{
    LargeLocal msgCompressed_buf_large_local;
    byte *msgCompressed_buf;
    msg_t msgCompressed;
    int cmd;
#if defined(COD2_X64) || defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
    static int x64TraceCount;
#endif

    LargeLocal_LargeLocal(&msgCompressed_buf_large_local, MAX_MSG_DECOMPRESS_BYTES);
    msgCompressed_buf = (byte *)LargeLocal_GetBuf(&msgCompressed_buf_large_local);

    if (CL_ShowNetValue() == 1) {

        Com_Printf("%i ", msg->cursize);
    } else if (CL_ShowNetValue() > 1) {

        Com_Printf("------------------\n");
    }

    MSG_Init(&msgCompressed, msgCompressed_buf, MAX_MSG_DECOMPRESS_BYTES);

    msgCompressed.cursize = MSG_ReadBitsCompress(msg->data + msg->readcount,
                                                 msgCompressed_buf,
                                                 msg->cursize - msg->readcount);

#if defined(COD2_X64) || defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
#if defined(COD2_X64)
    if (COD2_NATIVE_TRACE_ENABLED() && x64TraceCount < 16) {
#else
    if (x64TraceCount < 16) {
#endif
        FILE *f = fopen("x64_msg_trace.txt", x64TraceCount ? "a" : "w");
        if (f) {
            int i;
            fprintf(f, "msg[%d] srcSize=%d srcRead=%d decSize=%d first:",
                    x64TraceCount, msg->cursize, msg->readcount, msgCompressed.cursize);
            for (i = 0; i < msgCompressed.cursize && i < 32; i++) {
                fprintf(f, " %02x", msgCompressed_buf[i]);
            }
            fprintf(f, "\n");
            fclose(f);
        }
        x64TraceCount++;
    }
#endif

    while (!msgCompressed.overflowed) {

        cmd = MSG_ReadByte(&msgCompressed);

        if (cmd == 7) {

            if (CL_ShowNetValue() > 1) {
                Com_Printf("%3i:%s\n", msgCompressed.readcount - 1, "END OF MESSAGE");
            }
            break;
        }

        if (CL_ShowNetValue() > 1) {
#if COD2_RECONCILED
            /* MSG_ReadByte returns -1 on truncation. Mac's preceding table
               word is null; do not depend on native linker placement. */
            if (cmd < 0 || svc_strings[cmd] == NULL) {
#else
            if (svc_strings[cmd] == NULL) {
#endif
                Com_Printf("%3i:BAD CMD %i\n", msgCompressed.readcount - 1, cmd);
            } else {
                Com_Printf("%3i:%s\n", msgCompressed.readcount - 1, svc_strings[cmd]);
            }
        }

        switch (cmd) {
        case 0:

            break;
        case 1: {

            CL_ParseGamestate(&msgCompressed);
            break;
        }
        case 4: {

            int seq = MSG_ReadLong(&msgCompressed);
            char *str = MSG_ReadString(&msgCompressed);
            clientConnection_t *clc = (clientConnection_t *)*clc_ptr;
#if defined(COD2_CODX_147) && COD2_CODX_147
            /* Sequence zero carries the channel baseline only in demos. */
            if (str[0] == 'S' && str[1] == ' ' && Cod2x_GameVersion() >= 7 &&
                ((seq == 0 && clc->demoplaying) || seq > clc->serverCommandSequence))
                CL_Cod2xDataReceive(str);
#endif
            if (seq <= clc->serverCommandSequence)
                break;

            clc->serverCommandSequence = seq;

            I_strncpyz(clc->serverCommands[seq & 0x7f], str, 1024);
            CL_ServerIdWhileConnected(clc->serverCommands[seq & 0x7f]);
            break;
        }
        case 5:

            CL_ParseDownload(&msgCompressed);
            break;
        case 6:

            CL_ParseSnapshot(&msgCompressed);
            break;
        default:

            Com_Error(1, "\x15"
                         "CL_ParseServerMessage: Illegible server message %d\n",
                      cmd);
            break;
        }
    }

    ZN10LargeLocalD1Ev(&msgCompressed_buf_large_local);
}
