#include "com_random.h"
#include "PC/qcommon/port_debug.h"
#include "common_types.h"
#include "imports.h"
#include "cod2_feature_config.h"
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "../qcommon/cod2x.h"
#endif
#include "pb_public.h"
#include "PC/qcommon/net_hardening.h"
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "cod2x_host_protocol.h"
#include "cod2x_server.h"
#endif
#include <stddef.h>
#include <string.h>
#if defined(COD2_X64)
#include <stdlib.h>
#endif
#if COD2_RECONCILED
#include <stdio.h>
#endif
extern const dvar_t *sv_maxclients;

#if defined(COD2_X64) && COD2_IS_PATCH_13
extern ucmd_t ucmds[13];
#else
extern ucmd_t ucmds[12];
#endif

extern char *ClientConnect(int clientNum, int scriptPersId);
extern Bool Dvar_GetBool(const char *dvarName);
extern int Dvar_GetInt(const char *dvarName);
extern int I_strncmp(const char *s0, const char *s1, int n);
extern const char *NET_AdrToString(netadr_t a);
extern qboolean NET_IsLocalAddress(netadr_t adr);
extern void Netchan_Setup(netsrc_t sock, netchan_t *chan, struct netadr_t adr, int qport);
extern void SV_SendClientSnapshot(client_t *client);

extern server_t sv;
extern serverStatic_t svs;

COD2_ASSERT_FIELD(client_t, downloadName, 0x20c68);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "cod2x_client_identity.h"
#endif

static int botport;
extern void *imp_svs;
extern void SV_Cmd_TokenizeString(const char *text_in);
extern Bool SV_Loaded(void);
extern void ClientCommand(int clientNum);
extern void ClientThink(int clientNum);
extern void G_SetLastServerTime(int clientNum, int serverTime);
extern void FS_FCloseFile(fileHandle_t f);
extern void Z_FreeInternal(void *ptr);
extern char *Info_ValueForKey(const char *s, const char *key);
extern qboolean Sys_IsLANAddress(netadr_t adr);
extern void *imp_com_dedicated;
extern int strnicmp(const char *s1, const char *s2, size_t n);
extern qboolean FS_WriteFile(const char *qpath, const void *buffer, int size);
extern const char *FS_LoadedIwdPureChecksums(void);
#if COD2_RECONCILED
extern const char *SEH_StringEd_GetString(const char *key);
#endif

extern float FX_GetServerVisibility(const vec_t *start, const vec_t *end);
extern void Com_DPrintf(const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern char *SV_Cmd_Argv(int arg);
extern int SV_Cmd_Argc(void);
extern int atoi(const char *s);
#if COD2_HOSTED
#include "sv_client_mp/01.inc"
#else
extern const dvar_t *Dvar_RegisterString(const char *dvarName, const char *defaultValue, int flags);
#endif
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern void ClientUserinfoChanged(int clientNum);
extern int FS_ReadFile(const char *qpath, void **buffer);
extern void FS_FreeFile(void *buffer);
extern const char *Com_Parse(const char **data_p);
extern void Com_SkipRestOfLine(const char **data_p);
extern void SV_FreeClientScriptId(client_t *cl);
extern unsigned int Scr_AllocArray(void);
extern void Z_VirtualFreeInternal(void *ptr);

extern void ClientDisconnect(int clientNum);
extern void SV_SetUserinfo(int index, const char *val);
extern int FS_FOpenFileByMode(const char *qpath, fileHandle_t *f, fsMode_t mode);
extern void FS_Printf(fileHandle_t h, const char *fmt, ...);
extern char *I_CleanStr(char *string);
extern void SV_SendServerCommand(client_t *cl, svscmd_type type, const char *fmt, ...);
extern qboolean NET_CompareAdr(netadr_t a, netadr_t b);
extern qboolean NET_StringToAdr(const char *s, netadr_t *a);
extern Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t adr, const char *data);
extern const netadr_t *SV_MasterAddress(void);
#if !defined(COD2_X64)
extern int rand(void);
#endif
extern const char *va(const char *fmt, ...);
extern void SV_Heartbeat_f(void);
extern int I_stricmp(const char *s1, const char *s2);
extern qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b);
extern gentity_t *SV_GentityNum(int num);
extern playerState_t *SV_GameClientNum(int num);
extern void ClientBegin(int clientNum);
#if !defined(__APPLE__) || !defined(COD2_X64)
extern int sprintf(char *str, const char *format, ...);
#endif
extern void LargeLocal_LargeLocal(const LargeLocal *_this, int size);
extern void * LargeLocal_GetBuf(const LargeLocal *_this);
extern void ZN10LargeLocalD1Ev(LargeLocal *ll);
extern void MSG_Init(msg_t *buf, byte *data, int length);
extern void MSG_WriteByte(msg_t *msg, int c);
extern void MSG_WriteShort(msg_t *msg, int c);
extern void MSG_WriteLong(msg_t *msg, int c);
extern void MSG_WriteString(msg_t *msg, const char *s);
extern void MSG_WriteData(msg_t *buf, const void *data, int length);
extern int MSG_ReadBitsCompress(byte *from, byte *to, int size);
extern int MSG_ReadBits(msg_t *msg, int bits);
extern int MSG_ReadLong(msg_t *msg);
extern char *MSG_ReadString(msg_t *msg);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern qboolean FS_iwIwd(char *iwd, char *base);
extern const char *Dvar_GetString(const char *dvarName);
extern int FS_SV_FOpenFileRead(const char *filename, fileHandle_t *fp);
extern int FS_Read(void *buffer, int len, fileHandle_t f);
extern void *Z_MallocInternal(int size);
extern void Dvar_SetInt(const dvar_t *dvar, int value);
#if COD2_RECONCILED
extern void MSG_WriteBigString(msg_t *sb, const char *s);
#else
extern void MSG_WriteBigString(msg_t *sb, const char *s, msg_t *msg, int key, int oldV, int bits);
#endif
extern void MSG_WriteDeltaEntity(msg_t *msg, entityState_t *from, entityState_t *to, qboolean force);
extern void SV_UpdateServerCommandsToClient(client_t *client, msg_t *msg);
extern void SV_SendMessageToClient(msg_t *msg, client_t *client);
extern Bool SV_Netchan_TransmitNextFragment(netchan_t *chan);
extern int MSG_ReadByte(msg_t *msg);
extern int Com_HashKey(char *string, int maxlen);
extern void MSG_SetDefaultUserCmd(playerState_t *ps, usercmd_t *cmd);
extern void MSG_ReadDeltaUsercmdKey(msg_t *msg, int key, usercmd_t *from, usercmd_t *to);
extern Bool BG_IsWeaponValid(const playerState_t *ps, int weaponIndex);

static void SV_SetMuteListByte(client_t *cl, unsigned int clientNum, Bool muted)
{
    *((Bool *)((char *)cl + offsetof(client_t, muteList) + clientNum)) = muted;
}

static inline __attribute__((always_inline)) int SV_ClientNumForClient(client_t *cl)
{
    serverStatic_t *svs = (serverStatic_t *)imp_svs;
    return (int)(cl - svs->clients);
}

static inline __attribute__((always_inline)) void SV_CloseDownload(client_t *cl)
{
    int i;

    if (cl->download)
        FS_FCloseFile(cl->download);

    cl->download = 0;
    cl->downloadName[0] = '\0';

    for (i = 0; i < 8; ++i) {
        if (cl->downloadBlocks[i]) {
            Z_FreeInternal(cl->downloadBlocks[i]);
            cl->downloadBlocks[i] = NULL;
        }
    }
}

/* Empty debug labels are referenced only by the original x86 assembly. */
#if !defined(__EMSCRIPTEN__) && !defined(_MSC_VER) && !(defined(__APPLE__) && defined(COD2_X64))
__asm__(".Lsvexec_fmt: .asciz \"\"\n");
#endif
#if !defined(__EMSCRIPTEN__) && !defined(_MSC_VER) && !(defined(__APPLE__) && defined(COD2_X64))
__asm__(".Lsvexec_msgtype_fmt: .asciz \"\"\n");
#endif
#if !defined(__EMSCRIPTEN__) && !defined(_MSC_VER) && !(defined(__APPLE__) && defined(COD2_X64))
__asm__(".Lsvexec_clicmd_fmt: .asciz \"\"\n");
#endif
#if !defined(__EMSCRIPTEN__) && !defined(_MSC_VER) && !(defined(__APPLE__) && defined(COD2_X64))
__asm__(".Lsvexec_drop_fmt: .asciz \"\"\n");
#endif
void SV_ExecDbg(const char *fmt, int clSid, int svSid, int clState)
{
    (void)fmt;
    (void)clSid;
    (void)svSid;
    (void)clState;
}

#if COD2_IS_PATCH_13
void SV_AuthorizeRequest(struct netadr_t from, int challenge, const char *clientPBGuid);
#else
void SV_AuthorizeRequest(struct netadr_t from, int challenge);
#endif
static qboolean __attribute_regparm__(1) SV_IsBannedGuid(int guid);
void SV_BanGuidBriefly(int guid);
void SV_UnbanClient(const char *name);
void SV_AuthorizeIpPacket(netadr_t from);
void SV_UserinfoChanged(client_t *cl);
void SV_FreeClientScriptPers(void);
void SV_DelayDropClient(client_t *drop, const char *reason);
void SV_SendClientGameState(client_t *client);
void SV_ClientEnterWorld(client_t *client, const dvar_t *(*cmd)[4]);
void SV_DoneDownload_f(client_t *cl);
void SV_RetransmitDownload_f(client_t *cl);
void SV_WriteDownloadToClient(client_t *cl, msg_t *msg);
#if COD2_IS_PATCH_13

extern const dvar_t *sv_wwwDownload;
extern const dvar_t *sv_wwwBaseURL;
extern const dvar_t *sv_wwwDlDisconnected;
qboolean SV_WWWRedirectClient(client_t *cl, msg_t *msg);
void SV_WWWDownload_f(client_t *cl);
#endif
void SV_VerifyIwds_f(client_t *cl);
void SV_ResetPureClient_f(client_t *cl);
void SV_UpdateUserinfo_f(client_t *cl);
void SV_MutePlayer_f(client_t *cl);
void SV_UnmutePlayer_f(client_t *cl);
float SV_FX_GetVisibility(const vec_t *start, const vec_t *end);
void SV_ExecuteClientCommand(client_t *cl, const char *s, qboolean clientOK);
void SV_ClientThink(client_t *cl, usercmd_t *cmd);
void SV_GetChallenge(netadr_t from);
void SV_FreeClient(client_t *cl);
void SV_DropClient(client_t *drop, const char *reason);
void SV_Disconnect_f(client_t *cl);
void SV_BanClient(client_t *cl);
void SV_DirectConnect(netadr_t from);
void SV_FreeClients(void);
void SV_StopDownload_f(client_t *cl);
void SV_NextDownload_f(client_t *cl);
void SV_BeginDownload_f(client_t *cl);
void SV_UserMove(client_t *cl, msg_t *msg, qboolean delta);
void SV_ExecuteClientMessage(client_t *cl, msg_t *msg);
gentity_t *SV_AddTestClient(void);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#if defined(COD2_CODX_147) && COD2_CODX_147
enum { COD2X_SCRIPT_CLIENTS = 64 };
static char scriptKickReasons[COD2X_SCRIPT_CLIENTS][512];
#include "sv_cod2x_colors147.inc"

const char *SV_Cod2xClientLanguage(int clientNum)
{
    const char *language;
    size_t length;
    if ((unsigned int)clientNum >= COD2X_SCRIPT_CLIENTS || !svs.clients || !sv_maxclients ||
        clientNum >= sv_maxclients->current.integer ||
        svs.clients[clientNum].state < 2 || svs.clients[clientNum].netchan.remoteAddress.type == NA_BOT)
        return "";
    language = Info_ValueForKey(svs.clients[clientNum].userinfo, "cl_language");
    length = strspn(language, "abcdefghijklmnopqrstuvwxyz");
    return length > 0 && length < 16 && language[length] == '\0' ? language : "";
}

int SV_Cod2xQueueScriptKick(int clientNum, const char *reason)
{
    client_t *client;
    char *pending;
    if ((unsigned int)clientNum >= COD2X_SCRIPT_CLIENTS || !svs.clients || !sv_maxclients ||
        clientNum >= sv_maxclients->current.integer)
        return 0;
    client = &svs.clients[clientNum];
    if (client->state < 2 || client->netchan.remoteAddress.type == NA_LOOPBACK)
        return 1;
    pending = scriptKickReasons[clientNum];
    I_strncpyz(pending, reason, sizeof(scriptKickReasons[0]));
    for (char *quote = strchr(pending, '"'); quote; quote = strchr(quote + 1, '"'))
        *quote = '\'';
    return 1;
}

void SV_Cod2xRunScriptKicks(void)
{
    for (int i = 0; i < sv_maxclients->current.integer && i < COD2X_SCRIPT_CLIENTS; ++i) {
        char reason[sizeof(scriptKickReasons[0])];
        if (!scriptKickReasons[i][0])
            continue;
        I_strncpyz(reason, scriptKickReasons[i], sizeof(reason));
        scriptKickReasons[i][0] = '\0';
        if (svs.clients[i].state >= 2)
            SV_DropClient(&svs.clients[i], reason);
    }
}
#endif

/* Native metadata belongs to the real challenge, without changing shared layouts. */
typedef struct Cod2x_ChallengeIdentity
{
    netadr_t address;
    int challenge;
    char suppliedDigest[33];
    char authorization[33];
} Cod2x_ChallengeIdentity;
static Cod2x_ChallengeIdentity cod2xChallengeIdentities[1024];

typedef struct Cod2x_ClientIdentity
{
    int occupied;
    netadr_t address;
    int challenge;
    int qport;
    char digest[33];
    char authorization[33];
} Cod2x_ClientIdentity;
static Cod2x_ClientIdentity cod2xClientIdentities[64];

static const Cod2x_ClientIdentity *SV_Cod2xClientIdentity(int clientNum)
{
    const Cod2x_ClientIdentity *identity;
    const client_t *client;
    if ((unsigned int)clientNum >= 64 || !svs.clients || !sv_maxclients ||
        clientNum >= sv_maxclients->current.integer)
        return NULL;
    identity = &cod2xClientIdentities[clientNum];
    client = &svs.clients[clientNum];
    /* IP source ports can change after admission; qport identifies the channel. */
    if (!identity->occupied || identity->challenge != client->challenge ||
        identity->qport != client->netchan.qport ||
        !(identity->address.type == NA_IP ?
          NET_CompareBaseAdr(identity->address, client->netchan.remoteAddress) :
          NET_CompareAdr(identity->address, client->netchan.remoteAddress)))
        return NULL;
    return identity;
}

#if COD2_HOSTED
#include "sv_client_mp/04.inc"
#else
/* The player's current cl_hwid2, as CoD2x reads it. */
const char *SV_Cod2xClientHwid(int clientNum)
{
    if ((unsigned int)clientNum >= 64 || !svs.clients || !sv_maxclients ||
        clientNum >= sv_maxclients->current.integer)
        return "";
    return Info_ValueForKey(svs.clients[clientNum].userinfo, "cl_hwid2");
}
#endif

const char *SV_Cod2xClientDigest(int clientNum)
{
    const Cod2x_ClientIdentity *identity = SV_Cod2xClientIdentity(clientNum);
    return identity ? identity->digest : "";
}

const char *SV_Cod2xClientAuthorization(int clientNum)
{
    const Cod2x_ClientIdentity *identity = SV_Cod2xClientIdentity(clientNum);
    return identity ? identity->authorization : "";
}

void SV_Cod2xClientIp(int clientNum, unsigned char ip[4])
{
    memset(ip, 0, sizeof(((netadr_t *)0)->ip));
    if ((unsigned int)clientNum < 64 && svs.clients && sv_maxclients &&
        clientNum < sv_maxclients->current.integer)
        memcpy(ip, svs.clients[clientNum].netchan.remoteAddress.ip, sizeof(((netadr_t *)0)->ip));
}

static void SV_Cod2xClearClientIdentity(client_t *client)
{
    int clientNum = SV_ClientNumForClient(client);
    if ((unsigned int)clientNum < 64) {
        memset(&cod2xClientIdentities[clientNum], 0, sizeof(cod2xClientIdentities[clientNum]));
#if defined(COD2_CODX_147) && COD2_CODX_147
        scriptKickReasons[clientNum][0] = '\0';
#endif
    }
}

void SV_Cod2xClearIdentities(void)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    memset(scriptKickReasons, 0, sizeof(scriptKickReasons));
#endif
    memset(cod2xClientIdentities, 0, sizeof(cod2xClientIdentities));
    memset(cod2xChallengeIdentities, 0, sizeof(cod2xChallengeIdentities));
}

static Cod2x_ChallengeIdentity *SV_Cod2xChallengeIdentity(netadr_t from, int challenge)
{
    for (int i = 0; i < 1024; ++i) {
        const challenge_t *entry = &svs.challenges[i];
        Cod2x_ChallengeIdentity *identity = &cod2xChallengeIdentities[i];
        if (entry->challenge == challenge && NET_CompareAdr(entry->adr, from) &&
            identity->challenge == challenge && NET_CompareAdr(identity->address, from))
            return identity;
    }
    return NULL;
}

static void SV_Cod2xStoreChallengeDigest(int slot, const challenge_t *entry, const char *digest)
{
    Cod2x_ChallengeIdentity *identity = &cod2xChallengeIdentities[slot];
    const char *supplied = digest ? digest : "";
    /* Retain a reply only across retries of the same challenge and supplied token. */
    if (identity->challenge != entry->challenge || !NET_CompareAdr(identity->address, entry->adr) ||
        strcmp(identity->suppliedDigest, supplied))
        identity->authorization[0] = '\0';
    identity->address = entry->adr;
    identity->challenge = entry->challenge;
    /* Kept for getCDKeyHash(); the token isn't trusted. */
    I_strncpyz(identity->suppliedDigest, supplied, sizeof(identity->suppliedDigest));
}

static void SV_Cod2xStoreAuthorization(int slot, const challenge_t *entry, const char *reason)
{
    Cod2x_ChallengeIdentity *identity = &cod2xChallengeIdentities[slot];
    if (identity->challenge != entry->challenge || !NET_CompareAdr(identity->address, entry->adr)) {
        memset(identity, 0, sizeof(*identity));
        identity->address = entry->adr;
        identity->challenge = entry->challenge;
    }
    /* A player already admitted (after the timeout) keeps the status it connected with. */
    I_strncpyz(identity->authorization, reason ? reason : "", sizeof(identity->authorization));
}

static void SV_Cod2xStoreClientIdentity(client_t *client)
{
    int clientNum = SV_ClientNumForClient(client);
    Cod2x_ClientIdentity *identity;
    const Cod2x_ChallengeIdentity *challengeIdentity;
    if ((unsigned int)clientNum >= 64)
        return;
    identity = &cod2xClientIdentities[clientNum];
    memset(identity, 0, sizeof(*identity));
    /* Keep the admission address for replies; slot/channel survives relocation. */
    identity->occupied = 1;
    identity->address = client->netchan.remoteAddress;
    identity->challenge = client->challenge;
    identity->qport = client->netchan.qport;
    challengeIdentity = SV_Cod2xChallengeIdentity(identity->address, identity->challenge);
    if (challengeIdentity) {
        memcpy(identity->digest, challengeIdentity->suppliedDigest, sizeof(identity->digest));
        memcpy(identity->authorization, challengeIdentity->authorization, sizeof(identity->authorization));
    }
#if COD2_HOSTED
#include "sv_client_mp/05.inc"
#endif
}
#endif

#if (defined(COD2_X64) || COD2_HOSTED) && COD2_IS_PATCH_13
void SV_UpdateLastTimeMasterServerCommunicated(netadr_t from)
{
    if (NET_CompareBaseAdr(from, *SV_MasterAddress()))
        svs.sv_lastTimeMasterServerCommunicated = svs.time;
}
#endif
#if COD2_IS_PATCH_13
void SV_AuthorizeRequest(struct netadr_t from, int challenge, const char *clientPBGuid)
#else
void SV_AuthorizeRequest(struct netadr_t from, int challenge)
#endif
{
    char game[0x400];
    char s[0x1000];

    if (svs.authorizeAddress.type == 1) {
        return;
    }

    game[0] = '\0';

    const dvar_t *fs_game = Dvar_RegisterString("fs_game", "", 0x101c);

    if (fs_game) {
        const char *val = fs_game->current.string;
        if (val[0] != '\0') {

            I_strncpyz(game, val, sizeof(game));
        }
    }

    Com_DPrintf((const char *)"sending getIpAuthorize for %s\n", NET_AdrToString(from));

    Bool allowAnon = Dvar_GetBool((const char *)"sv_allowAnonymous");

#if COD2_IS_PATCH_13

    if (clientPBGuid == NULL)
        Com_sprintf(s, sizeof(s), "getIpAuthorize %i %i.%i.%i.%i \"%s\" %i", challenge,
                    (unsigned int)from.ip[0], (unsigned int)from.ip[1],
                    (unsigned int)from.ip[2], (unsigned int)from.ip[3],
                    game, (int)(unsigned char)allowAnon);
    else
        Com_sprintf(s, sizeof(s), "getIpAuthorize %i %i.%i.%i.%i \"%s\" %i PB \"%s\"", challenge,
                    (unsigned int)from.ip[0], (unsigned int)from.ip[1],
                    (unsigned int)from.ip[2], (unsigned int)from.ip[3],
                    game, (int)(unsigned char)allowAnon, clientPBGuid);
#else
    Com_sprintf(s, sizeof(s), "getIpAuthorize %i %i.%i.%i.%i %s %i", challenge,
                (unsigned int)from.ip[0], (unsigned int)from.ip[1],
                (unsigned int)from.ip[2], (unsigned int)from.ip[3],
                game, (int)(unsigned char)allowAnon);
#endif

    NET_OutOfBandPrint( (netsrc_t)(1), svs.authorizeAddress, s);
}

#if COD2_RECONCILED
extern int fs_loadStack;
extern const dvar_t *fs_homepath;
extern char fs_gamedir[256];
extern void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity);
extern FILE *FS_FileOpen(const char *path, const char *mode);
extern int FS_FileClose(FILE *stream);
extern void *Hunk_AllocateTempMemoryInternal(int size);

/* The ban list, as FS_ReadFile returns it: its length or -1, with a buffer for FS_FreeFile.
 * On a pure server the game that hosts and plays has the server's archive list too, and
 * then opens no loose .txt file. The list was written and never found again. So when the
 * search finds nothing, read it where SV_BanClient writes it. */
static int SV_ReadBanList(void **buffer)
{
    int size = FS_ReadFile("ban.txt", buffer);
    char path[COD2_OSPATH];
    FILE *file;

    if (size >= 0)
        return size;

    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, "ban.txt", path, sizeof(path));
    file = FS_FileOpen(path, "rb");
    if (!file)
        return -1;

    if (fseek(file, 0, SEEK_END) || (size = (int)ftell(file)) < 0 || fseek(file, 0, SEEK_SET)) {
        FS_FileClose(file);
        return -1;
    }

    ++fs_loadStack;
    *buffer = Hunk_AllocateTempMemoryInternal(size + 1);
    size = (int)fread(*buffer, 1, size, file);
    ((char *)*buffer)[size] = '\0';
    FS_FileClose(file);
    return size;
}
#else
#define SV_ReadBanList(buffer) FS_ReadFile("ban.txt", buffer)
#endif

static qboolean __attribute_regparm__(1) SV_IsBannedGuid(int guid)
{
    void *file;
    const char *text;
    qboolean banned;

    if (!guid) {
        return 0;
    }

    if (SV_ReadBanList(&file) < 0) {
        return 0;
    }

    text = (const char *)file;
    banned = 0;
    while (1) {
        const char *token = Com_Parse(&text);
        if (!token[0]) {
            break;
        }

        if (atoi(token) == guid) {
            banned = 1;
            break;
        }

        Com_SkipRestOfLine(&text);
    }

    FS_FreeFile(file);
    return banned;
}

void SV_BanGuidBriefly(int guid)
{
    serverStatic_t *svs = (serverStatic_t *)imp_svs;
    int slot = 0;

    if (svs->tempBans[0].guid) {
        int i;
        for (i = 0; i < 16; i++) {
            if (svs->tempBans[i].banTime < svs->tempBans[slot].banTime) {
                slot = i;
            }

            if (i + 1 == 16) {
                break;
            }

            if (!svs->tempBans[i + 1].guid) {
                slot = i + 1;
                break;
            }
        }
    }

    svs->tempBans[slot].guid = guid;
    svs->tempBans[slot].banTime = svs->time;
}

void SV_UnbanClient(const char *name)
{
    void *file;
    char *text;
    int fileSize;
    char cleanName[64];
    int nameLen;
    int found;

    fileSize = SV_ReadBanList(&file);
    if (fileSize < 0) {
        return;
    }

    I_strncpyz(cleanName, name, sizeof(cleanName));
    I_CleanStr(cleanName);
    nameLen = strlen(cleanName);

    text = (char *)file;
    found = 0;
    while (1) {
        char *line = text;
        const char *token = Com_Parse((const char **)&text);
        qboolean removeLine;

        if (!token[0]) {
            break;
        }

        while (*text && *text <= ' ') {
            ++text;
        }

        removeLine = (strnicmp(text, cleanName, nameLen) == 0 &&
                      (text[nameLen] == '\r' || text[nameLen] == '\n'));

        Com_SkipRestOfLine((const char **)&text);
        if (removeLine) {
            int removed = text - line;
            int tail = fileSize - (text - (char *)file) + 1;

            ++found;
            memmove(line, text, tail);
            fileSize -= removed;
            text = line;
        }
    }

    FS_WriteFile("ban.txt", file, fileSize);
    FS_FreeFile(file);

    if (found) {
        Com_Printf("unbanned %i user(s) named %s\n", found, cleanName);
    } else {
        Com_Printf("no banned user has name %s\n", cleanName);
    }
}

void SV_AuthorizeIpPacket(netadr_t from)
{
    int challenge;
    int i;
    const char *status;
    const char *reason;
    challenge_t *challengeInfo;

    if (!NET_CompareBaseAdr(from, svs.authorizeAddress)) {
        Com_Printf("SV_AuthorizeIpPacket: not from authorize server\n");
        return;
    }

    challenge = atoi(SV_Cmd_Argv(1));

    for (i = 0; i < 1024; ++i) {
        if (svs.challenges[i].challenge == challenge) {
            break;
        }
    }

    if (i == 1024) {
        Com_Printf("SV_AuthorizeIpPacket: challenge not found\n");
        return;
    }

    challengeInfo = &svs.challenges[i];
    challengeInfo->pingTime = svs.time;

    status = SV_Cmd_Argv(2);
    reason = SV_Cmd_Argv(3);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xStoreAuthorization(i, challengeInfo, reason);
    /* sv_cracked admits every key; the real reply is still kept for scripts. */
    if (SV_Cod2xCracked()) {
        status = "accept";
        reason = "KEY_IS_GOOD";
    }
#endif

    if (!I_stricmp(status, "demo")) {
        /* A CoD2x server refuses demo keys even with fs_restrict. */
#if !(COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX)
        if (Dvar_GetBool("fs_restrict")) {
            NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr,
                               va("challengeResponse %i", challengeInfo->challenge));
            return;
        }
#endif

        NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr, "error\nEXE_ERR_NOT_A_DEMO_SERVER");
        memset(challengeInfo, 0, sizeof(*challengeInfo));
        return;
    }

    if (!I_stricmp(status, "accept")) {
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        if (!SV_Cod2xHostAdmission()) {
#endif
        int guid = atoi(SV_Cmd_Argv(4));
        challengeInfo->guid = guid;

        if (SV_IsBannedGuid(guid)) {
            Com_Printf("rejected connection from permanently banned GUID %i\n", challengeInfo->guid);
            NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr, "error\n\x15You are permanently banned from this server");
            memset(challengeInfo, 0, sizeof(*challengeInfo));
            return;
        }

        if (challengeInfo->guid) {
            tempBanSlot_t *ban;
            tempBanSlot_t *banEnd;
            int now = svs.time;
            float kickBanTime = (*(const dvar_t **)imp_sv_kickBanTime)->current.value * 1000.0f;

            for (ban = svs.tempBans, banEnd = svs.tempBans + 16; ban != banEnd; ++ban) {
                if (ban->guid == challengeInfo->guid && (float)(now - ban->banTime) <= kickBanTime) {
                    Com_Printf("rejected connection from temporarily banned GUID %i\n", challengeInfo->guid);
                    NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr, "error\n\x15You are temporarily banned from this server");
                    memset(challengeInfo, 0, sizeof(*challengeInfo));
                    return;
                }
            }
        }
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        }
#endif

        if (challengeInfo->connected) {
            return;
        }

        NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr,
                           va("challengeResponse %i", challengeInfo->challenge));
        return;
    }

    if (!I_stricmp(status, "deny")) {
        const char *message;

        if (!reason || !*reason) {
            message = "error\nEXE_ERR_CDKEY_IN_USE";
        } else if (!I_stricmp(reason, "CLIENT_UNKNOWN_TO_AUTH")) {
            message = "needcdkey";
        } else if (!I_stricmp(reason, "BAD_CDKEY")) {
            message = "needcdkey";
        } else if (!I_stricmp(reason, "INVALID_CDKEY")) {
            message = "error\nEXE_ERR_CDKEY_IN_USE";
        } else if (!I_stricmp(reason, "BANNED_CDKEY")) {
            message = "error\nEXE_ERR_BAD_CDKEY";
        } else {
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
            /* CoD2x answers nothing to a denial it doesn't know. */
            message = NULL;
#else
            message = "error\nEXE_ERR_BAD_CDKEY";
#endif
        }

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        if (message)
#endif
        NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr, message);
        memset(challengeInfo, 0, sizeof(*challengeInfo));
        return;
    }

    if (reason && *reason) {
        char ret[1024];

        /* The original has sprintf here. The reason comes from a line of at most 1023
           characters, so it fits; the bound costs nothing and holds if that ever changes. */
        Com_sprintf(ret, sizeof(ret), "error\n%s", reason);
        NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr, ret);
    } else {
        NET_OutOfBandPrint(NS_SERVER, challengeInfo->adr, "error\nEXE_ERR_BAD_CDKEY");
    }

    memset(challengeInfo, 0, sizeof(*challengeInfo));
}

void SV_UserinfoChanged(client_t *cl)
{
    const char *value;
    int snaps;

    I_strncpyz(cl->name, Info_ValueForKey(cl->userinfo, "name"), sizeof(cl->name));

    if (Sys_IsLANAddress(cl->netchan.remoteAddress) &&
        (*(const dvar_t **)imp_com_dedicated)->current.integer != 2) {
        cl->rate = 99999;
    } else {
        value = Info_ValueForKey(cl->userinfo, "rate");
        if (*value) {
            cl->rate = atoi(value);
            if (cl->rate < 1000) {
                cl->rate = 1000;
            } else if (cl->rate > 90000) {
                cl->rate = 90000;
            }
        } else {
            cl->rate = 5000;
        }
    }

    value = Info_ValueForKey(cl->userinfo, "snaps");
    if (*value) {
        snaps = atoi(value);
        if (snaps <= 0) {
            cl->snapshotMsec = 1000;
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        } else if (snaps > 40) {
            cl->snapshotMsec = 25;
#else
        } else if (snaps > 30) {
            cl->snapshotMsec = 33;
#endif
        } else {
            cl->snapshotMsec = 1000 / snaps;
        }
    } else {
        cl->snapshotMsec = 50;
    }

    cl->sendVoice = atoi(Info_ValueForKey(cl->userinfo, "cl_voice")) > 0;
    if (cl->rate <= 4999) {
        cl->sendVoice = 0;
    }

#if COD2_IS_PATCH_13

    value = Info_ValueForKey(cl->userinfo, "cl_wwwDownload");
#if defined(COD2_CODX) && COD2_CODX
    cl->wwwOk = atoi(value) > 0;
#else
    cl->wwwOk = (*value && atoi(value) != 0);
#endif
#endif
}

void SV_FreeClientScriptPers(void)
{
    client_t *cl = svs.clients;
    int maxClients = (sv_maxclients)->current.integer;
    int i;

    for (i = 0; i < maxClients; i++, cl++) {
        if (cl->state > 1) {
            SV_FreeClientScriptId(cl);
            cl->scriptId = (unsigned short)Scr_AllocArray();
        }
    }
}

void SV_DelayDropClient(client_t *drop, const char *reason)
{
    if (drop->state == 1)
        return;
    if (drop->dropReason)
        return;
    drop->dropReason = reason;
}

/* A client that asked for a file since its last gamestate has no game running:
   it ends the download with "donedl" and waits for a new gamestate. */
typedef struct
{
    int waiting; /* 1 until the gamestate is sent, 2 until the client uses its id */
    int serverId; /* the outdated id it sends meanwhile */
} downloadWait_t;

static downloadWait_t *SV_DownloadWait(client_t *cl)
{
    static downloadWait_t waits[64];
    int slot = (int)(cl - svs.clients);
    return slot >= 0 && slot < 64 ? &waits[slot] : NULL;
}

void SV_SendClientGameState(client_t *client)
{
    LargeLocal msgBuffer_large_local;
    byte *msgBuffer;
    msg_t msg;
    entityState_t nullstate;
    serverStatic_t *svs;
    int i;
    int clientNum;

    LargeLocal_LargeLocal(&msgBuffer_large_local, MAX_MSG_DECOMPRESS_BYTES);
    msgBuffer = (byte *)LargeLocal_GetBuf(&msgBuffer_large_local);

    {
        netchan_t *nc = &client->netchan;
        while (client->state && client->netchan.unsentFragments)
            SV_Netchan_TransmitNextFragment(nc);
    }

    Com_DPrintf("SV_SendClientGameState() for %s\n", client->name);
    Com_DPrintf("Going from CS_CONNECTED to CS_PRIMED for %s\n", client->name);

    client->state = 3;
    client->pureAuthentic = 0;
    client->gamestateMessageNum = client->netchan.outgoingSequence;
    {
        downloadWait_t *wait = SV_DownloadWait(client);
        if (wait && wait->waiting) {
            wait->waiting = client->serverId != *(int *)imp_sv_serverId_value ? 2 : 0;
            wait->serverId = client->serverId;
        }
    }

    MSG_Init(&msg, msgBuffer, MAX_MSG_DECOMPRESS_BYTES);
    MSG_WriteLong(&msg, client->lastClientCommand);
    SV_UpdateServerCommandsToClient(client, &msg);
    MSG_WriteByte(&msg, 1);
    MSG_WriteLong(&msg, client->reliableSequence);

    {
        for (i = 0; i < 2048; ++i) {
            if (sv.configstrings[i][0]) {
                MSG_WriteByte(&msg, 2);
                MSG_WriteShort(&msg, i);
#if COD2_RECONCILED
                MSG_WriteBigString(&msg, sv.configstrings[i]);
#else
                MSG_WriteBigString(&msg, sv.configstrings[i], NULL, 0, 0, 0);
#endif
            }
        }
    }

    memset(&nullstate, 0, sizeof(nullstate));

    for (i = 0; i < 1024; ++i) {
        entityState_t *baseline = (entityState_t *)&sv.svEntities[i].baseline;

        if (baseline->number) {
            MSG_WriteByte(&msg, 3);
            MSG_WriteDeltaEntity(&msg, &nullstate, baseline, 1);
        }
    }

    MSG_WriteByte(&msg, 7);

    svs = (serverStatic_t *)imp_svs;
    clientNum = client - svs->clients;
#if defined(COD2_CODX_147) && COD2_CODX_147
    SV_Cod2xNewGamestate(clientNum);
#endif
    MSG_WriteLong(&msg, clientNum);
    MSG_WriteLong(&msg, sv.checksumFeed);
    MSG_WriteByte(&msg, 7);

    Com_DPrintf("Sending %i bytes in gamestate to client: %i\n", msg.cursize, clientNum);
    SV_SendMessageToClient(&msg, client);

    ZN10LargeLocalD1Ev(&msgBuffer_large_local);
}
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX

static void SV_Cod2xClientBegin(client_t *client, int clientNum)
{
    ClientBegin(clientNum);
    /* The reliable update also covers a soft restart without a new gamestate. */
    SV_SendServerCommand(client, SV_CMD_RELIABLE, "v g_cod2x \"%d\"", Cod2x_ServerGameVersion());
}
#endif

void SV_ClientEnterWorld(client_t *client, const dvar_t *(*cmd)[4])
{
    int clientNum;
    gentity_t *ent;

    Com_DPrintf("Going from CS_PRIMED to CS_ACTIVE for %s\n", client->name);
    client->state = 4;

    clientNum = client - svs.clients;
    ent = SV_GentityNum(clientNum);
    ent->s.number = clientNum;
    client->gentity = (unsigned char *(*)[16])ent;
    client->deltaMessage = -1;
    client->nextSnapshotTime = svs.time;
    client->lastUsercmd = *(usercmd_t *)cmd;
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xClientBegin(client, clientNum);
#else
    ClientBegin(client - svs.clients);
#endif
}

void SV_DoneDownload_f(client_t *cl)
{
    Com_DPrintf("clientDownload: %s Done\n", cl->name);
    SV_SendClientGameState(cl);
}

void SV_RetransmitDownload_f(client_t *cl)
{
    int block = atoi(SV_Cmd_Argv(1));
    if (block == cl->downloadClientBlock)
        cl->downloadXmitBlock = block;
}

/* Whether a client's download request had a name that did not fit the 64-byte
   field (set 1 stores value). The original cut it short and then looked for the
   cut name. */
static int SV_DownloadNameTooLong(client_t *cl, int set, int value)
{
    static unsigned char tooLong[1024];
    int slot = (int)(cl - svs.clients);
    if (slot < 0 || slot >= (int)sizeof(tooLong))
        return 0;
    if (set)
        tooLong[slot] = (unsigned char)value;
    return tooLong[slot];
}

void SV_WriteDownloadToClient(client_t *cl, msg_t *msg)
{
    char errorMessage[1024];
    char iwdStem[256];
    int rate;
    int maxRate;
    int blocksThisFrame;
    int sent;
    int block;
    int clientNum;

#if COD2_IS_PATCH_13
    if (!cl->downloadName[0] || cl->clientDownloadingWWW)
        return;
#else
    if (!cl->downloadName[0])
        return;
#endif

    if (!cl->download) {
        if (SV_DownloadNameTooLong(cl, 0, 0)) {
            SV_DownloadNameTooLong(cl, 1, 0);
            Com_Printf("clientDownload: %d : \"%s...\" cannot be sent: its name is longer than %d characters\n",
                       SV_ClientNumForClient(cl), cl->downloadName, (int)sizeof(cl->downloadName) - 1);
            Com_sprintf(errorMessage, sizeof(errorMessage),
                        "The server cannot send '%s...': its name is too long to download", cl->downloadName);
            goto send_error;
        }
        /* The original opened any name the client sent, below fs_homepath or
           fs_basepath: "../" paths and files such as the server's own
           config, with its passwords. A client is sent only an IWD that the
           server lists in sv_referencedIwdNames, which is all a 1.3 client
           ever asks for. The redirect below also reads the file, so this
           comes first. */
        if (!NetHardening_ValidDownloadName(cl->downloadName, 1) ||
            !NetHardening_ReferencedIwd(cl->downloadName, Dvar_GetString("sv_referencedIwdNames"))) {
            Com_Printf("clientDownload: %d : \"%s\" is not a file this server offers\n",
                       SV_ClientNumForClient(cl), cl->downloadName);
            Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_AUTODL_FILENOTONSERVER\x15%s", cl->downloadName);
            goto send_error;
        }
#if COD2_IS_PATCH_13

        if (sv_wwwDownload->current.enabled && cl->wwwOk
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
            /* With the server's own downloads switched off, only zPAM's own
               packs go to the web address (zPAM's site); the host's custom
               files follow the switch. The original redirects every file there. */
            && ((*(const dvar_t **)imp_sv_allowDownload)->current.enabled
#if defined(COD2_X64)
                || SV_Cod2xZpamManagedDownload(cl->downloadName)
#endif
                )
#endif
        ) {
            if (!cl->wwwFallback) {
                if (SV_WWWRedirectClient(cl, msg))
                    return;
            } else {
                cl->wwwFallback = 0;
            }
        }
        cl->downloadingWWW = 0;
#endif
        clientNum = SV_ClientNumForClient(cl);
#if COD2_RECONCILED
        if (!(*(const dvar_t **)imp_sv_allowDownload)->current.enabled) {
            Com_Printf("clientDownload: %d : \"%s\" download disabled", clientNum, cl->downloadName);
            if ((*(const dvar_t **)imp_sv_pure)->current.enabled)
                Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_AUTODL_SERVERDISABLED_PURE\x15%s", cl->downloadName);
            else
                Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_AUTODL_SERVERDISABLED\x15%s", cl->downloadName);
            goto send_error;
        }
#else
        Com_Printf("clientDownload: %d : begining \"%s\"\n", clientNum, cl->downloadName);
#endif

        /* FS_iwIwd compares names without ".iwd", so the original never
           matched a stock iw_NN.iwd here; the name ends in ".iwd" (checked
           above). */
        I_strncpyz(iwdStem, cl->downloadName, sizeof(iwdStem));
        iwdStem[strlen(iwdStem) - 4] = '\0';
        if (FS_iwIwd(iwdStem, (char *)"main")) {
#if COD2_RECONCILED
            Com_Printf("clientDownload: %d : \"%s\" cannot download IW iwd files\n", clientNum, cl->downloadName);
            Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_CANTAUTODLGAMEPAK\x15%s", cl->downloadName);
#else
            Com_Printf("clientDownload: %d : \"%s\" cannot download iwd files\n", clientNum, cl->downloadName);
            Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_CANTAUTODLGAMEIWD\x15%s", cl->downloadName);
#endif
            goto send_error;
        }

#if COD2_RECONCILED
        Com_Printf("clientDownload: %d : beginning \"%s\"\n", clientNum, cl->downloadName);
#else
        if (!(*(const dvar_t **)imp_sv_allowDownload)->current.enabled) {
            Com_Printf("clientDownload: %d : \"%s\" download disabled", clientNum, cl->downloadName);
            if ((*(const dvar_t **)imp_sv_pure)->current.enabled)
                Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_AUTODL_SERVERDISABLED_PURE\x15%s", cl->downloadName);
            else
                Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_AUTODL_SERVERDISABLED\x15%s", cl->downloadName);
            goto send_error;
        }
#endif

        cl->downloadSize = FS_SV_FOpenFileRead(cl->downloadName, &cl->download);
        if (cl->downloadSize <= 0) {
            Com_Printf("clientDownload: %d : \"%s\" file not found on server\n", clientNum, cl->downloadName);
            Com_sprintf(errorMessage, sizeof(errorMessage), "EXE_AUTODL_FILENOTONSERVER\x15%s", cl->downloadName);
            goto send_error;
        }

        cl->downloadXmitBlock = 0;
        cl->downloadClientBlock = 0;
        cl->downloadCurrentBlock = 0;
        cl->downloadCount = 0;
        cl->downloadEOF = 0;
    }

    while (cl->downloadCurrentBlock - cl->downloadClientBlock <= 7) {
        if (cl->downloadCount == cl->downloadSize) {
            if (cl->downloadEOF)
                break;

            if (cl->downloadCurrentBlock - cl->downloadClientBlock > 7)
                break;

            block = cl->downloadCurrentBlock % 8;
            cl->downloadBlockSize[block] = 0;
            cl->downloadCurrentBlock++;
            cl->downloadEOF = 1;
            break;
        }

        block = cl->downloadCurrentBlock % 8;
        if (!cl->downloadBlocks[block])
            cl->downloadBlocks[block] = (unsigned char *)Z_MallocInternal(2048);

        cl->downloadBlockSize[block] = FS_Read(cl->downloadBlocks[block], 2048, cl->download);
        if (cl->downloadBlockSize[block] < 0) {
            cl->downloadCount = cl->downloadSize;
            break;
        }

        cl->downloadCount += cl->downloadBlockSize[block];
        cl->downloadCurrentBlock++;
    }

#if COD2_RECONCILED
    if (cl->downloadCount == cl->downloadSize && !cl->downloadEOF &&
        cl->downloadCurrentBlock - cl->downloadClientBlock <= 7) {
        cl->downloadBlockSize[cl->downloadCurrentBlock % 8] = 0;
        ++cl->downloadCurrentBlock;
        cl->downloadEOF = 1;
    }
#endif
    if (cl->downloadClientBlock == cl->downloadCurrentBlock)
        return;

    rate = cl->rate;
    maxRate = (*(const dvar_t **)imp_sv_maxRate)->current.integer;
    if (maxRate) {
        if (maxRate <= 999) {
            Dvar_SetInt(*(const dvar_t **)imp_sv_maxRate, 1000);
            maxRate = (*(const dvar_t **)imp_sv_maxRate)->current.integer;
        }
        if (rate > maxRate)
            rate = maxRate;
    }

    if (rate) {
        blocksThisFrame = (((rate * cl->snapshotMsec) / 1000) + 2048) / 2048;
        if (blocksThisFrame <= 0)
            return;
    } else {
        blocksThisFrame = 1;
    }

    sent = 0;
    while (cl->downloadClientBlock != cl->downloadCurrentBlock) {
        if (cl->downloadCurrentBlock == cl->downloadXmitBlock) {
            if (svs.time - cl->downloadSendTime <= 1000)
                return;
            cl->downloadXmitBlock = cl->downloadClientBlock;
        }

        block = cl->downloadXmitBlock % 8;

        MSG_WriteByte(msg, 5);
        MSG_WriteShort(msg, cl->downloadXmitBlock);
        if (!cl->downloadXmitBlock)
            MSG_WriteLong(msg, cl->downloadSize);
        MSG_WriteShort(msg, cl->downloadBlockSize[block]);
        if (cl->downloadBlockSize[block])
            MSG_WriteData(msg, cl->downloadBlocks[block], cl->downloadBlockSize[block]);

        Com_DPrintf("clientDownload: %d : writing block %d\n", SV_ClientNumForClient(cl), cl->downloadXmitBlock);
        cl->downloadXmitBlock++;
        cl->downloadSendTime = svs.time;

        ++sent;
        if (sent >= blocksThisFrame)
            return;
    }

    return;

send_error:
    MSG_WriteByte(msg, 5);
    MSG_WriteShort(msg, 0);
    MSG_WriteLong(msg, -1);
    MSG_WriteString(msg, errorMessage);
    cl->downloadName[0] = '\0';
}

#if COD2_IS_PATCH_13

qboolean SV_WWWRedirectClient(client_t *cl, msg_t *msg)
{
    fileHandle_t handle;
    int size;
    const char *base = sv_wwwBaseURL->current.string;
    size_t baseLength = strlen(base);

    /* With no web address the player would be sent a link with no host, which
       always fails: the server sends the file itself instead. */
    if (!baseLength) {
        Com_Printf("clientDownload: %d : sv_wwwBaseURL is empty, sending \"%s\" from the server\n",
                   SV_ClientNumForClient(cl), cl->downloadName);
        return 0;
    }

    /* An address cut short would send the player to another file: the server
       sends this one itself. */
    if (baseLength + 1 + strlen(cl->downloadName) >= sizeof(cl->downloadURL)) {
        Com_Printf("clientDownload: %d : sv_wwwBaseURL with \"%s\" is longer than %d characters, "
                   "sending the file from the server\n",
                   SV_ClientNumForClient(cl), cl->downloadName, (int)sizeof(cl->downloadURL) - 1);
        return 0;
    }

    size = FS_SV_FOpenFileRead(cl->downloadName, &handle);
    if (size != 0) {
        FS_FCloseFile(handle);
        /* An address that already ends in "/" gets no second one. */
        I_strncpyz(cl->downloadURL,
                   va(base[baseLength - 1] == '/' ? "%s%s" : "%s/%s", base, cl->downloadName),
                   sizeof(cl->downloadURL));
        Com_Printf("Redirecting client '%s' to %s\n", cl->name, cl->downloadURL);
        cl->downloadingWWW = 1;
        MSG_WriteByte(msg, 5);
        MSG_WriteShort(msg, -1);
        MSG_WriteString(msg, cl->downloadURL);
        MSG_WriteLong(msg, size);
        MSG_WriteLong(msg, sv_wwwDlDisconnected->current.enabled != 0);
        cl->downloadName[0] = '\0';
        return 1;
    }

    Com_Printf("ERROR: Client '%s': couldn't extract file size for %s\n",
               cl->name, cl->downloadName);
    return 0;
}

void SV_WWWDownload_f(client_t *cl)
{
    const char *subcmd = SV_Cmd_Argv(1);

    if (!cl->downloadingWWW) {
        Com_Printf("SV_WWWDownload: unexpected wwwdl '%s' for client '%s'\n", subcmd, cl->name);
        SV_DropClient(cl, "PC_PATCH_1_1_UNEXPECTEDDOWLOADMESSAGE");
        return;
    }

    if (!I_stricmp(subcmd, "ack")) {
        if (cl->clientDownloadingWWW)
            Com_Printf("WARNING: dupe wwwdl ack from client '%s'\n", cl->name);
        cl->clientDownloadingWWW = 1;
        return;
    }

    if (!I_stricmp(subcmd, "bbl8r")) {
        SV_DropClient(cl, "PC_PATCH_1_1_DOWNLOADDISCONNECTED");
        return;
    }

    if (!cl->clientDownloadingWWW) {
        Com_Printf("SV_WWWDownload: unexpected wwwdl '%s' for client '%s'\n", subcmd, cl->name);
        SV_DropClient(cl, "PC_PATCH_1_1_UNEXPECTEDDOWLOADMESSAGE");
        return;
    }

    if (!I_stricmp(subcmd, "done")) {
        cl->download = 0;
        cl->downloadName[0] = '\0';
        cl->clientDownloadingWWW = 0;
        return;
    }

    if (I_stricmp(subcmd, "fail")) {
        if (I_stricmp(subcmd, "chkfail")) {
            Com_Printf("SV_WWWDownload: unknown wwwdl subcommand '%s' for client '%s'\n", subcmd, cl->name);
            SV_DropClient(cl, "PC_PATCH_1_1_UNEXPECTEDDOWLOADMESSAGE");
            return;
        }
        Com_Printf("WARNING: client '%s' reports that the redirect download for '%s' had wrong checksum.\n",
                   cl->name, cl->downloadName);
        Com_Printf("         you should check your download redirect configuration.\n");
        cl->download = 0;
        cl->downloadName[0] = '\0';
        cl->clientDownloadingWWW = 0;
        cl->wwwFallback = 1;
    } else {
        /* The redirect already cleared the file name: name the address that failed. */
        Com_Printf("Client '%s' reported that the http download of '%s' failed, falling back to a server download\n",
                   cl->name, cl->downloadURL);
        cl->download = 0;
        cl->downloadName[0] = '\0';
        cl->clientDownloadingWWW = 0;
        cl->wwwFallback = 1;
    }

    SV_SendClientGameState(cl);
}
#endif

void SV_VerifyIwds_f(client_t *cl)
{
    int clientChkSum[1024];
    int serverChkSum[1024];
    int nClientIwds = -1;
    int nServerIwds;
    int i;
    int j;
    int checksum;

    nServerIwds = SV_Cmd_Argc();
    if (nServerIwds <= 1 || SV_Cmd_Argv(1)[0] != '@') {
        cl->pureAuthentic = 2;
        return;
    }

    if (nServerIwds > 2) {
        for (i = 2; i < nServerIwds; ++i)
            clientChkSum[i - 2] = atoi(SV_Cmd_Argv(i));

        nClientIwds = nServerIwds - 3;

        for (i = 0; i < nClientIwds; ++i) {
            for (j = 0; j < nClientIwds; ++j) {
                if (i != j && clientChkSum[i] == clientChkSum[j]) {
                    cl->pureAuthentic = 2;
                    return;
                }
            }
        }
    }

    SV_Cmd_TokenizeString(FS_LoadedIwdPureChecksums());
    nServerIwds = SV_Cmd_Argc();
    if (nServerIwds > 1024)
        nServerIwds = 1024;

    for (i = 0; i < nServerIwds; ++i)
        serverChkSum[i] = atoi(SV_Cmd_Argv(i));

    if (nClientIwds > 0) {
        for (i = 0; i < nClientIwds; ++i) {
            int found = 0;
            for (j = 0; j < nServerIwds; ++j) {
                if (clientChkSum[i] == serverChkSum[j]) {
                    found = 1;
                    break;
                }
            }

            if (!found) {
                cl->pureAuthentic = 2;
                return;
            }
        }
    }

    if (nClientIwds < 0) {
        cl->pureAuthentic = 2;
        return;
    }

    checksum = sv.checksumFeed;
    for (i = 0; i < nClientIwds; ++i)
        checksum ^= clientChkSum[i];

    checksum ^= nClientIwds;
    if (checksum != clientChkSum[nClientIwds]) {
        cl->pureAuthentic = 2;
        return;
    }

    cl->pureAuthentic = 1;
}

void SV_ResetPureClient_f(client_t *cl)
{
    cl->pureAuthentic = 0;
}

void SV_UpdateUserinfo_f(client_t *cl)
{
    I_strncpyz(cl->userinfo, SV_Cmd_Argv(1), sizeof(cl->userinfo));
    SV_UserinfoChanged(cl);
    ClientUserinfoChanged((int)(cl - svs.clients));
}

void SV_MutePlayer_f(client_t *cl)
{
    int clientNum = atoi(SV_Cmd_Argv(1));

    if ((unsigned int)clientNum > 0x40) {
        Com_Printf("Invalid mute client %i\n", clientNum);
        return;
    }

    cl->muteList[clientNum] = 1;
}

void SV_UnmutePlayer_f(client_t *cl)
{
    int clientNum = atoi(SV_Cmd_Argv(1));

    if ((unsigned int)clientNum > 0x40) {
        Com_Printf("Invalid unmute client %i\n", clientNum);
        return;
    }

    cl->muteList[clientNum] = 0;
}

float SV_FX_GetVisibility(const vec_t *start, const vec_t *end)
{
    return FX_GetServerVisibility(start, end);
}

void SV_ExecuteClientCommand(client_t *cl, const char *s, qboolean clientOK)
{
    ucmd_t *cmd;

    SV_Cmd_TokenizeString(s);

#if COD2_IS_PATCH_13 && !defined(COD2_X64)

    if (!strcmp(SV_Cmd_Argv(0), "wwwdl")) {
        SV_WWWDownload_f(cl);
        return;
    }
#endif

    for (cmd = ucmds; cmd->name; ++cmd) {
        if (!strcmp(SV_Cmd_Argv(0), cmd->name)) {
            ((void (*)(client_t *))cmd->func)(cl);
            break;
        }
    }

    if (clientOK && !cmd->name && SV_Loaded())
        ClientCommand(SV_ClientNumForClient(cl));
}

void SV_ClientThink(client_t *cl, usercmd_t *cmd)
{
#if defined(COD2_X64)
    {
        extern int Sys_DiffClientThink(int clientNum, const usercmd_t *cmd);
        if (!Sys_DiffClientThink(SV_ClientNumForClient(cl), cmd))
            return;
    }
#endif
    cl->lastUsercmd = *cmd;

    if (cl->state == 4) {
        int clientNum = SV_ClientNumForClient(cl);
        G_SetLastServerTime(clientNum, cmd->serverTime);
        ClientThink(clientNum);
    }
}

void SV_GetChallenge(netadr_t from)
{
    serverStatic_t *svsLocal = (serverStatic_t *)imp_svs;
    challenge_t *challenge;
    int oldest;
    int oldestTime;
    int i;

    oldest = 0;
    oldestTime = 0x7fffffff;

    for (i = 0; i < 1024; ++i) {
        challenge = &svsLocal->challenges[i];

        if (!challenge->connected && NET_CompareAdr(from, challenge->adr))
            goto challenge_found;

        if (challenge->time < oldestTime) {
            oldest = i;
            oldestTime = challenge->time;
        }
    }

    challenge = &svsLocal->challenges[oldest];
#if COD2_RECONCILED
    {
#if defined(COD2_CODX) && COD2_CODX
        uint32_t high = (uint32_t)Cod2x_CrtRand();
        uint32_t low = (uint32_t)Cod2x_CrtRand();
#else
        uint32_t high = (uint32_t)Com_CrtRand();
        uint32_t low = (uint32_t)Com_CrtRand();
#endif
        uint32_t bits = (high << 16) ^ low ^ (uint32_t)svsLocal->time;
        /* Retain the original 32-bit result without signed-shift overflow. */
        memcpy(&challenge->challenge, &bits, sizeof(bits));
    }
#else
    challenge->challenge = ((rand() << 16) ^ rand()) ^ svsLocal->time;
#endif
    challenge->adr = from;
    challenge->firstTime = svsLocal->time;
    challenge->firstPing = 0;
    challenge->time = svsLocal->time;
    challenge->connected = 0;
    i = oldest;

challenge_found:
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    /* The CD-key hash a client supplies is kept until it sends another. */
    if (SV_Cmd_Argc() == 3)
        SV_Cod2xStoreChallengeDigest(i, challenge, SV_Cmd_Argv(2));
#endif
#if COD2_RECONCILED
    if (Dvar_GetInt("dedicated") == 1 ||
        (!(*(const dvar_t **)imp_net_lanauthorize)->current.enabled && Sys_IsLANAddress(from))) {
#else
    if (!(*(const dvar_t **)imp_net_lanauthorize)->current.enabled && Sys_IsLANAddress(from)) {
#endif
        challenge->pingTime = svsLocal->time;
        NET_OutOfBandPrint(NS_SERVER, from, va("challengeResponse %i", challenge->challenge));
        return;
    }

    if (svsLocal->authorizeAddress.ip[0] == 0 && svsLocal->authorizeAddress.type != NA_BAD) {
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        Com_Printf("Resolving authorization server %s\n", "cod2master.activision.com");
#else
        Com_Printf("Resolving %s\n", "cod2master.activision.com");
#endif
        if (!NET_StringToAdr("cod2master.activision.com", &svsLocal->authorizeAddress)) {
            Com_Printf("Couldn't resolve address\n");
            return;
        }

#if COD2_RECONCILED
        svsLocal->authorizeAddress.port = (unsigned short)((20700 >> 8) | (20700 << 8));
        Com_Printf("%s resolved to %i.%i.%i.%i:%i\n", "cod2master.activision.com",
                   svsLocal->authorizeAddress.ip[0], svsLocal->authorizeAddress.ip[1],
                   svsLocal->authorizeAddress.ip[2], svsLocal->authorizeAddress.ip[3], 20700);
#else
        svsLocal->authorizeAddress.port = (unsigned short)((20966 >> 8) | (20966 << 8));
        Com_Printf("%s resolved to %i.%i.%i.%i:%i\n", "cod2master.activision.com",
                   svsLocal->authorizeAddress.ip[0], svsLocal->authorizeAddress.ip[1],
                   svsLocal->authorizeAddress.ip[2], svsLocal->authorizeAddress.ip[3], 20966);
#endif
    }

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    /* CoD2x admits a player 5 s after the first request when the authorization
       server is silent, unless the request comes from a master server. The
       supplied hash is forwarded as sent. */
    if (svsLocal->time - challenge->firstTime <= 5000 || SV_Cod2xIsMasterAddress(from)) {
        SV_AuthorizeRequest(from, challenge->challenge, SV_Cmd_Argc() == 3 ? SV_Cmd_Argv(2) : NULL);
        return;
    }
#elif COD2_HOSTED
#include "sv_client_mp/02.inc"
#else
#if defined(COD2_X64) && COD2_IS_PATCH_13
    if (svsLocal->time - svsLocal->sv_lastTimeMasterServerCommunicated <= 1200000 ||
        svsLocal->time - challenge->firstTime <= 7000 || NET_CompareAdr(from, *SV_MasterAddress())) {
#else
    if (svsLocal->time - challenge->firstTime <= 5000 || NET_CompareAdr(from, *SV_MasterAddress())) {
#endif
#if COD2_IS_PATCH_13
        /* Mac 1.3 (0x17dc80) passes on the hash of the player's key as it came. The
           key server knows a player by address and hash, so two players behind one
           address each get their own number, and a ban meets the right one. */
        SV_AuthorizeRequest(from, challenge->challenge, SV_Cmd_Argc() == 3 ? SV_Cmd_Argv(2) : NULL);
#else
        SV_AuthorizeRequest(from, challenge->challenge);
#endif
        return;
    }
#endif

    Com_DPrintf("authorize server timed out\n");
    challenge->pingTime = svsLocal->time;
    NET_OutOfBandPrint(NS_SERVER, challenge->adr, va("challengeResponse %i", challenge->challenge));
}

void SV_FreeClient(client_t *cl)
{
    SV_CloseDownload(cl);

    if (SV_Loaded()) {
        ClientDisconnect(SV_ClientNumForClient(cl));
    }

    SV_SetUserinfo(SV_ClientNumForClient(cl), "");
    SV_FreeClientScriptId(cl);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xClearClientIdentity(cl);
#endif
}

void SV_DropClient(client_t *drop, const char *reason)
{
#if COD2_RECONCILED
    serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
    int clientNum;
    int i;
    int maxClients;
    char playerName[sizeof(drop->name)];
    qboolean localized;

    if (drop->state == 1)
        return;

    drop->dropReason = NULL;
    strcpy(playerName, drop->name);
    SV_FreeClient(drop);

    Com_DPrintf("Going to CS_ZOMBIE for %s\n", playerName);
    drop->state = 1;

    if (!drop->gentity) {
        for (i = 0; i < 1024; ++i) {
            if (NET_CompareAdr(svsPtr->challenges[i].adr, drop->netchan.remoteAddress)) {
                svsPtr->challenges[i].connected = 0;
                break;
            }
        }
    }

    clientNum = SV_ClientNumForClient(drop);

    localized = SEH_StringEd_GetString(reason) != NULL;
    if (I_stricmp(reason, "EXE_DISCONNECTED") != 0) {
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        /* Without colour codes in the name, as CoD2x sends it to everyone. */
        char cleanName[64];
        SV_Cod2xStripTextCodes(playerName, cleanName, sizeof(cleanName));
        SV_SendServerCommand(NULL, SV_CMD_CAN_IGNORE, "%c \"\x15%s^7 %s%s\"", 0x65, cleanName, localized ? "\x14" : "", reason);
#else
        SV_SendServerCommand(NULL, SV_CMD_CAN_IGNORE, "%c \"\x15%s^7 %s%s\"", 0x65, playerName, localized ? "\x14" : "", reason);
#endif
    }

    Com_Printf("%i:%s %s\n", clientNum, playerName, reason);
    SV_SendServerCommand(NULL, SV_CMD_RELIABLE, "%c %d", 0x4a, clientNum);
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (reason[0] == 0x17)
        localized = 1;
#endif
    if (localized)
        SV_SendServerCommand(drop, SV_CMD_RELIABLE, "%c \"%s\"", 0x77, reason);
    else
        SV_SendServerCommand(drop, SV_CMD_RELIABLE, "%c \"%s^7 %s\" PB", 0x77, playerName, reason);

    maxClients = (sv_maxclients)->current.integer;
    if (maxClients > 0) {
        for (i = 0; i < maxClients; ++i) {
            if (svsPtr->clients[i].state > 1)
                return;
        }
        SV_Heartbeat_f();
    } else if (maxClients == 0) {
        SV_Heartbeat_f();
    }
#else
    serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
    int clientNum;
    int i;
    int maxClients;

    if (drop->state == 1)
        return;

    drop->dropReason = NULL;
    SV_FreeClient(drop);

    Com_DPrintf("Going to CS_ZOMBIE for %s\n", drop->name);
    drop->state = 1;

    if (!drop->gentity) {
        for (i = 0; i < 1024; ++i) {
            if (NET_CompareAdr(svsPtr->challenges[i].adr, drop->netchan.remoteAddress)) {
                svsPtr->challenges[i].connected = 0;
                break;
            }
        }
    }

    clientNum = SV_ClientNumForClient(drop);

    if (I_stricmp(reason, "EXE_DISCONNECTED") != 0) {
        SV_SendServerCommand(NULL, SV_CMD_CAN_IGNORE, "%c \"\x15%s^7 \x14%s\"", 0x65, drop->name, reason);
    }

    Com_Printf("%i:%s %s\n", clientNum, drop->name, reason);
    SV_SendServerCommand(NULL, SV_CMD_RELIABLE, "%c %d", 0x4a, clientNum);
    SV_SendServerCommand(drop, SV_CMD_RELIABLE, "%c \"%s\"", 0x77, reason);

    maxClients = (sv_maxclients)->current.integer;
    if (maxClients > 0) {
        for (i = 0; i < maxClients; ++i) {
            if (svsPtr->clients[i].state > 1)
                return;
        }
        SV_Heartbeat_f();
    } else if (maxClients == 0) {
        SV_Heartbeat_f();
    }
#endif
}

void SV_Disconnect_f(client_t *cl)
{
    SV_DropClient(cl, "EXE_DISCONNECTED");
}

void SV_BanClient(client_t *cl)
{
    fileHandle_t file;
    char cleanName[64];

    if (cl->netchan.remoteAddress.type == NA_LOOPBACK) {
        SV_SendServerCommand(NULL, (svscmd_type)(0), "%c \"EXE_CANNOTKICKHOSTPLAYER\"", 0x65);
        return;
    }

    if (!cl->guid) {
        Com_Printf("Can't ban user, GUID is 0\n");
        return;
    }

    if (SV_IsBannedGuid(cl->guid)) {
        Com_Printf("This GUID (%i) is already banned\n", cl->guid);
        return;
    }

    if (FS_FOpenFileByMode("ban.txt", &file, (fsMode_t)(2)) < 0) {
        return;
    }

    I_strncpyz(cleanName, cl->name, sizeof(cleanName));
    I_CleanStr(cleanName);
    FS_Printf(file, "%i %s\r\n", cl->guid, cleanName);
    FS_FCloseFile(file);

    SV_DropClient(cl, "EXE_PLAYERKICKED");
    cl->lastPacketTime = svs.time;
}

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
static int SV_Cod2xTempBanned(int guid)
{
    float duration = (*(const dvar_t **)imp_sv_kickBanTime)->current.value * 1000.0f;
    for (int i = 0; i < 16; ++i) {
        if (svs.tempBans[i].guid == guid && (float)(svs.time - svs.tempBans[i].banTime) <= duration)
            return 1;
    }
    return 0;
}

/* The checks a CoD2x server makes before the stock connect, in its order:
   protocol, CoD2x revision, HWID2, the challenge, then the HWID bans. The
   GUID becomes the FNV-1a hash of HWID2. Returns 0 when the connection ends here. */
static int SV_Cod2xAdmitConnect(netadr_t from, const char *userinfo)
{
    int version = atoi(Info_ValueForKey(userinfo, "protocol"));
    int revision;
    int hwid;
    int slot = -1;

    if (version != 0x76) {
        const char *reason;
        switch (version) {
        case 115: reason = "Your version is 1.0\nYou need version 1.3 and CoD2x"; break;
        case 116: reason = "Your version is 1.1\nYou need version 1.3 and CoD2x"; break;
        case 117: reason = "Your version is 1.2\nYou need version 1.3 and CoD2x"; break;
        default: reason = "Your CoD2 version is unknown"; break;
        }
        NET_OutOfBandPrint(NS_SERVER, from,
                           va("error\nEXE_SERVER_IS_DIFFERENT_VER\x15%s\n\n%s\n", Cod2x_HostRelease(), reason));
        Com_DPrintf("    rejected connect from protocol version %i (should be %i)\n", version, 0x76);
        return 0;
    }

    revision = atoi(Info_ValueForKey(userinfo, "protocol_cod2x"));
    if (!revision) {
        NET_OutOfBandPrint(NS_SERVER, from, va("error\nEXE_SERVER_IS_DIFFERENT_VER\x15%s"
                           "\n\nDownload CoD2x at:\nhttp://cod2x.me/\n", Cod2x_HostRelease()));
        Com_DPrintf("    rejected connect from non-CoD2x version\n");
        return 0;
    }
    /* A client older than the server is refused; a newer one plays by the server's revision. */
    if (revision < Cod2x_ServerGameVersion()) {
        NET_OutOfBandPrint(NS_SERVER, from, va("error\nEXE_SERVER_IS_DIFFERENT_VER\x15%s"
                           "\n\nUpdate CoD2x to version %s or above\n", Cod2x_HostRelease(), Cod2x_HostRelease()));
        Com_DPrintf("    rejected connect from CoD2x version %i (should be %i)\n", revision, Cod2x_ServerGameVersion());
        return 0;
    }

    hwid = SV_Cod2xHwidGuid(Info_ValueForKey(userinfo, "cl_hwid2"));
#if COD2_HOSTED
    /* A page without a player key has no identity, and still plays on its own server. */
    if (!hwid && NET_IsLocalAddress(from))
        return 1;
#endif
    if (!hwid) {
        Com_Printf("rejected connection from client without HWID2\n");
        NET_OutOfBandPrint(NS_SERVER, from, "error\n\x15You have invalid HWID2");
        return 0;
    }

    if (!NET_IsLocalAddress(from)) {
        int challenge = atoi(Info_ValueForKey(userinfo, "challenge"));
        for (slot = 0; slot < 1024; ++slot) {
            if (NET_CompareAdr(from, svs.challenges[slot].adr) && challenge == svs.challenges[slot].challenge)
                break;
        }
        /* An unknown challenge gets no answer. */
        if (slot == 1024)
            return 0;
        svs.challenges[slot].guid = hwid;
    }

    if (SV_IsBannedGuid(hwid)) {
        Com_Printf("rejected connection from permanently banned HWID %i\n", hwid);
        NET_OutOfBandPrint(NS_SERVER, from, "error\n\x15You are permanently banned from this server");
        if (slot >= 0)
            memset(&svs.challenges[slot], 0, sizeof(svs.challenges[slot]));
        return 0;
    }
    if (SV_Cod2xTempBanned(hwid)) {
        Com_Printf("rejected connection from temporarily banned HWID %i\n", hwid);
        NET_OutOfBandPrint(NS_SERVER, from, "error\n\x15You are temporarily banned from this server");
        if (slot >= 0)
            memset(&svs.challenges[slot], 0, sizeof(svs.challenges[slot]));
        return 0;
    }
    return 1;
}
#endif

#if COD2_X64 && defined(DEDICATED) && !defined(COD2_ENGINE_ONLY)
#include "PC/qcommon/private_invite.h"

/* Admin commands are serialized with admission and disconnection. Invalidate
 * the invitation first, so even a retry already on its way cannot rejoin. */
void SV_Invitation_f(void)
{
    const char *id = SV_Cmd_Argv(1);
    if (!svs.clients || SV_Cmd_Argc() != 2 || !Invite_Valid(id))
        return;
    if (!I_stricmp(SV_Cmd_Argv(0), "inviteOpen")) {
        if (sv_invitation.id[0] && strcmp(id, sv_invitation.id))
            return;
        memcpy(sv_invitation.id, id, sizeof(sv_invitation.id));
        Com_Printf("Invitation open\n");
        return;
    }
    if (sv_invitation.id[0] && strcmp(id, sv_invitation.id))
        return;
    sv_invitation.id[0] = 0;
    Com_Printf("Invitation closed\n");
    for (int i = 0; i < 64; ++i) {
        if (!sv_invitation.guest[i])
            continue;
        sv_invitation.guest[i] = 0;
        if (i < sv_maxclients->current.integer && svs.clients[i].state >= 2)
            SV_DropClient(&svs.clients[i], "The host ended the invitation.");
    }
}
#endif

void SV_DirectConnect(netadr_t from)
{
    char userinfo[1024];
    int version;
    int challenge;
    int qport;
    int guid;
    int ping;
    int challengeIndex;
    int clientNum;
    int maxClients;
    int startIndex;
    int connectedClients;
    const char *denied;
    client_t *cl;
    serverStatic_t *svs = (serverStatic_t *)imp_svs;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    Com_DPrintf("SV_DirectConnect(%s)\n", NET_AdrToString(from));
#else
    Com_DPrintf("SV_DirectConnect()\n");
#endif

#if COD2_X64 && defined(DEDICATED) && !defined(COD2_ENGINE_ONLY)
    int invited = !I_stricmp(SV_Cmd_Argv(0), "invited");
    if (invited && (SV_Cmd_Argc() != 3 || !sv_invitation.id[0] || strcmp(SV_Cmd_Argv(2), sv_invitation.id))) {
        NET_OutOfBandPrint(NS_SERVER, from, "error\nThis invitation has ended. Ask the host for a new one.");
        return;
    }
#endif
    I_strncpyz(userinfo, SV_Cmd_Argv(1), sizeof(userinfo));

    version = atoi(Info_ValueForKey(userinfo, "protocol"));
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    /* Bots join through the stock checks, as on CoD2x servers. */
    if (SV_Cod2xHostAdmission() && from.type != NA_BOT) {
        if (!SV_Cod2xAdmitConnect(from, userinfo))
            return;
    } else
#endif
    if (version != 0x76) {
        NET_OutOfBandPrint((netsrc_t)1, from, va("error\nEXE_SERVER_IS_DIFFERENT_VER\x15%s\n", "1.3"));
        Com_DPrintf("    rejected connect from protocol version %i (should be %i)\n", version, 0x76);
        return;
    }

    challenge = atoi(Info_ValueForKey(userinfo, "challenge"));
    qport = atoi(Info_ValueForKey(userinfo, "qport"));

    maxClients = (sv_maxclients)->current.integer;
    for (clientNum = 0, cl = svs->clients; clientNum < maxClients; ++clientNum, ++cl) {
        if (NET_CompareBaseAdr(from, cl->netchan.remoteAddress) &&
            (qport == cl->netchan.qport || from.port == cl->netchan.remoteAddress.port)) {
            int reconnectMsec;

            reconnectMsec = (*(const dvar_t **)imp_sv_reconnectlimit)->current.integer;
            reconnectMsec = reconnectMsec * 1000;
            if (svs->time - cl->lastConnectTime < reconnectMsec) {
                Com_DPrintf("%s:reconnect rejected : too soon\n", NET_AdrToString(from));
                return;
            }
            break;
        }
    }

    /* One address holds at most one connection that has not finished
       connecting. Without this, one machine could fill every slot with
       connections that never finish. A connection that is downloading is
       making progress and does not count; bots, this computer and the local
       network are not limited. */
#if COD2_HOSTED
#include "sv_client_mp/03.inc"
#endif
    if (from.type != NA_BOT && !NET_IsLocalAddress(from) && !Sys_IsLANAddress(from)) {
        for (clientNum = 0, cl = svs->clients; clientNum < maxClients; ++clientNum, ++cl) {
            if (cl->state != 2 || !NET_CompareBaseAdr(from, cl->netchan.remoteAddress) ||
                qport == cl->netchan.qport || from.port == cl->netchan.remoteAddress.port)
                continue;
            if (cl->downloadName[0] || cl->download)
                continue;
#if COD2_IS_PATCH_13
            if (cl->downloadingWWW)
                continue;
#endif
            NET_OutOfBandPrint((netsrc_t)1, from,
                               "error\nAnother connection from your address is still connecting. Try again in a moment.");
            Com_DPrintf("%s:connect rejected : unfinished connection in slot %i\n", NET_AdrToString(from), clientNum);
            return;
        }
    }

    if (NET_IsLocalAddress(from)) {
        guid = 0;
        ping = 0;
        challengeIndex = -1;
    } else {
        challenge_t *challengeEntry;

        challengeEntry = NULL;
        for (challengeIndex = 0; challengeIndex < 1024; ++challengeIndex) {
            if (NET_CompareAdr(from, svs->challenges[challengeIndex].adr) &&
                challenge == svs->challenges[challengeIndex].challenge) {
                challengeEntry = &svs->challenges[challengeIndex];
                break;
            }
        }

        if (!challengeEntry) {
            NET_OutOfBandPrint((netsrc_t)1, from, "error\nEXE_BAD_CHALLENGE");
            return;
        }

        guid = challengeEntry->guid;
#if COD2_RECONCILED
        ping = challengeEntry->firstPing;
        if (!ping) {
            ping = svs->time - challengeEntry->pingTime;
            challengeEntry->firstPing = ping;
        }
#else
        ping = challengeEntry->pingTime;
        if (!ping) {
            ping = svs->time - challengeEntry->time;
            challengeEntry->pingTime = ping;
        }
#endif

        Com_Printf("Client %i connecting with %i challenge ping from %s\n", challengeIndex, ping, NET_AdrToString(from));
        challengeEntry->connected = 1;

        if (!Sys_IsLANAddress(from)) {
            int minPing;
            int maxPing;

            minPing = (*(const dvar_t **)imp_sv_minPing)->current.integer;
            if (minPing && ping < minPing) {
                NET_OutOfBandPrint((netsrc_t)1, from, "error\nEXE_ERR_HIGH_PING_ONLY");
                Com_DPrintf("Client %i rejected on a too low ping\n", challengeIndex);
                return;
            }

            maxPing = (*(const dvar_t **)imp_sv_maxPing)->current.integer;
            if (maxPing && ping > maxPing) {
                NET_OutOfBandPrint((netsrc_t)1, from, "error\nEXE_ERR_LOW_PING_ONLY");
                Com_DPrintf("Client %i rejected on a too high ping: %i\n", challengeIndex, ping);
                return;
            }
        }
    }

    for (clientNum = 0, cl = svs->clients; clientNum < maxClients; ++clientNum, ++cl) {
        if (!cl->state) {
            continue;
        }
        if (NET_CompareBaseAdr(from, cl->netchan.remoteAddress) &&
            (qport == cl->netchan.qport || from.port == cl->netchan.remoteAddress.port)) {
            Com_Printf("%s:reconnect\n", NET_AdrToString(from));
            if (cl->state > 1) {
                SV_FreeClient(cl);
            }
            goto setup_client;
        }
    }

    /* With no private password set, the empty "password" every client sends
       matched it, so anyone could take the reserved slots. */
    if (NetHardening_PasswordMatches(Info_ValueForKey(userinfo, "password"),
                                     (*(const dvar_t **)imp_sv_privatePassword)->current.string)) {
        startIndex = 0;
    } else {
        startIndex = (*(const dvar_t **)imp_sv_privateClients)->current.integer;
    }

    for (clientNum = startIndex; clientNum < maxClients; ++clientNum) {
        cl = &svs->clients[clientNum];
        if (!cl->state) {
            goto setup_client;
        }
    }

    NET_OutOfBandPrint((netsrc_t)1, from, "error\nEXE_SERVERISFULL");
    Com_DPrintf("Rejected a connection.\n");
    return;

setup_client:
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xClearClientIdentity(cl);
#endif
    memset(cl, 0, sizeof(*cl));
    clientNum = (int)(cl - svs->clients);
    cl->gentity = (unsigned char *(*)[16])SV_GentityNum(clientNum);
    cl->scriptId = (unsigned short)Scr_AllocArray();
    cl->challenge = challenge;
#if COD2_RECONCILED
    if (!guid)
        Com_Printf("Connecting player #%i has a zero GUID\n", clientNum);
#endif
    cl->guid = guid;

    Netchan_Setup((netsrc_t)1, &cl->netchan, from, qport);
    cl->voicePacketCount = 0;
    cl->sendVoice = 1;

    I_strncpyz(cl->userinfo, userinfo, sizeof(cl->userinfo));
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xStoreClientIdentity(cl);
#endif

    denied = ClientConnect(clientNum, cl->scriptId);
    if (denied) {
        NET_OutOfBandPrint((netsrc_t)1, from, va("error\n%s", denied));
        Com_DPrintf("Game rejected a connection: %s.\n", denied);
        SV_FreeClientScriptId(cl);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        SV_Cod2xClearClientIdentity(cl);
#endif
        return;
    }

    Com_Printf("Going from CS_FREE to CS_CONNECTED for %s (num %i guid %i)\n", cl->name, clientNum, cl->guid);

#if COD2_X64 && defined(DEDICATED) && !defined(COD2_ENGINE_ONLY)
    sv_invitation.guest[clientNum] = (unsigned char)invited;
#endif
    cl->state = 2;
    cl->lastPacketTime = svs->time;
    cl->lastConnectTime = svs->time;
    cl->nextSnapshotTime = svs->time;

    SV_UserinfoChanged(cl);

#if COD2_RECONCILED
    /* Mac 0x17f417 indexes this reset by the admitted client slot. */
    svs->challenges[clientNum].firstPing = 0;
#else
    if (challengeIndex >= 0) {
        svs->challenges[challengeIndex].connected = 0;
    }
#endif

    NET_OutOfBandPrint((netsrc_t)1, from, "connectResponse");
#if COD2_RECONCILED
    cl->gamestateMessageNum = -1;
#else
    cl->deltaMessage = -1;
#endif

    connectedClients = 0;
    for (clientNum = 0, cl = svs->clients; clientNum < maxClients; ++clientNum, ++cl) {
        if (cl->state >= 2) {
            ++connectedClients;
        }
    }

    if (connectedClients == 1 || connectedClients == maxClients) {
        SV_Heartbeat_f();
    }
}

void SV_FreeClients(void)
{
    client_t *cl = svs.clients;
    int i;

    for (i = 0; i < sv_maxclients->current.integer; i++, cl++) {
        if (cl->state > 1) {
            SV_FreeClient(cl);
        }
    }

    Z_VirtualFreeInternal(svs.clients);
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xClearIdentities();
#endif
}

void SV_StopDownload_f(client_t *cl)
{
    if (cl->downloadName[0]) {
        Com_DPrintf("clientDownload: %d : file \"%s\" aborted\n",
                    SV_ClientNumForClient(cl), cl->downloadName);
    }

    SV_CloseDownload(cl);
}

void SV_NextDownload_f(client_t *cl)
{
    int block = atoi(SV_Cmd_Argv(1));

    if (block != cl->downloadClientBlock) {
        SV_DropClient(cl, "broken download");
        return;
    }

    /* The block has not been read from the file yet, so the client cannot have it.
       Taking the answer ended the download or skipped a part of it. */
    if (block >= cl->downloadCurrentBlock)
        return;

    Com_DPrintf("clientDownload: %d : client acknowledge of block %d\n",
                SV_ClientNumForClient(cl), block);

    if (!cl->downloadBlockSize[cl->downloadClientBlock % 8]) {
        Com_Printf("clientDownload: %d : file \"%s\" completed\n",
                   SV_ClientNumForClient(cl), cl->downloadName);
        SV_CloseDownload(cl);
        return;
    }

    cl->downloadSendTime = svs.time;
    cl->downloadClientBlock++;
}

void SV_BeginDownload_f(client_t *cl)
{
    SV_CloseDownload(cl);
#if COD2_IS_PATCH_13
    /* A client asks for a file only when it is not fetching one from the web
       redirect: any earlier web download is over. The original kept the client
       marked as downloading from the web, and then never answered the request,
       after a map change in the middle of a web download. */
    cl->downloadingWWW = 0;
    cl->clientDownloadingWWW = 0;
#endif
    /* A name that does not fit is refused with a reason, never looked up cut
       short (SV_WriteDownloadToClient sends the reason). */
    SV_DownloadNameTooLong(cl, 1, strlen(SV_Cmd_Argv(1)) >= sizeof(cl->downloadName));
    I_strncpyz(cl->downloadName, SV_Cmd_Argv(1), sizeof(cl->downloadName));
    if (SV_DownloadWait(cl))
        SV_DownloadWait(cl)->waiting = 1;
}

void SV_UserMove(client_t *cl, msg_t *msg, qboolean delta)
{
    serverStatic_t *svs = (serverStatic_t *)imp_svs;
    int clientNum;
    int cmdCount;
    int key;
    int i;
    playerState_t *ps;
    usercmd_t nullcmd;
    usercmd_t cmds[32];
    usercmd_t *oldcmd;
    usercmd_t *cmd;
    int newestServerTime;

#if COD2_RECONCILED
    if (delta) {
#else
    if (delta && cl->messageAcknowledge > cl->gamestateMessageNum) {
#endif
        cl->deltaMessage = cl->messageAcknowledge;
    } else {
        cl->deltaMessage = -1;
    }

    if (cl->reliableSequence - cl->reliableAcknowledge > 127)
        return;

    cmdCount = MSG_ReadByte(msg);
    if (cmdCount < 1) {
        Com_Printf("cmdCount < 1\n");
        return;
    }

    if (cmdCount > 32) {
        Com_Printf("cmdCount > MAX_PACKET_USERCMDS\n");
        return;
    }

    key = cl->messageAcknowledge ^ sv.checksumFeed;
    key ^= Com_HashKey(cl->reliableCommandInfo[cl->reliableAcknowledge & 127].cmd, 32);

    clientNum = SV_ClientNumForClient(cl);
    ps = SV_GameClientNum(clientNum);
    MSG_SetDefaultUserCmd(ps, &nullcmd);

    oldcmd = &nullcmd;
    for (i = 0; i < cmdCount; ++i) {
        cmd = &cmds[i];
        MSG_ReadDeltaUsercmdKey(msg, key, oldcmd, cmd);

        if (!BG_IsWeaponValid(ps, cmd->weapon))
            cmd->weapon = (byte)ps->weapon;

        if (!BG_IsWeaponValid(ps, cmd->offHandIndex))
            cmd->offHandIndex = (byte)ps->offHandIndex;

        oldcmd = cmd;
    }

    cl->frames[cl->messageAcknowledge & 31].messageAcked = svs->time;

    if (cl->state == 3) {
        Com_DPrintf("Going from CS_PRIMED to CS_ACTIVE for %s\n", cl->name);
        cl->state = 4;
        cl->gentity = (unsigned char *(*)[16])SV_GentityNum(clientNum);
        *(int *)cl->gentity = clientNum;
        cl->deltaMessage = -1;
        cl->nextSnapshotTime = svs->time;
        cl->lastUsercmd = cmds[0];
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        SV_Cod2xClientBegin(cl, clientNum);
#else
        ClientBegin(clientNum);
#endif
    }

    if ((*(const dvar_t **)imp_sv_pure)->current.enabled && !cl->pureAuthentic) {
        SV_DropClient(cl, "EXE_CANNOTVALIDATEPURECLIENT");
        return;
    }

    if (cl->state != 4) {
        cl->deltaMessage = -1;
        return;
    }

    newestServerTime = cmds[cmdCount - 1].serverTime;
    int _dbgThinks = 0;
    for (i = 0; i < cmdCount; ++i) {
        cmd = &cmds[i];

        if (cmd->serverTime > newestServerTime)
            continue;

        if (cmd->serverTime <= cl->lastUsercmd.serverTime)
            continue;

        cl->lastUsercmd = *cmd;

        if (cl->state == 4) {
            G_SetLastServerTime(clientNum, cmd->serverTime);
            ClientThink(clientNum);
            _dbgThinks++;
        }
    }
    if (COD2_DEBUG_ENV("COD2_MOVEDIAG")) {
        static int c;
        if ((c++ & 0x3f) == 0)
            Com_Printf("[movediag] state=%d cmdCount=%d cmd0.st=%d newest.st=%d lastUsercmd.st=%d thinks=%d ps.cmdTime=%d\n",
                       cl->state, cmdCount, cmds[0].serverTime, newestServerTime,
                       cl->lastUsercmd.serverTime, _dbgThinks, ps->commandTime);
    }
}

void SV_ExecuteClientMessage(client_t *cl, msg_t *msg)
{
    msg_t msgCompressed;
    byte msgCompressed_buf[MAX_MSG_DECOMPRESS_BYTES];
    int serverId;
    int downloadWait = 0;
    int commands = 0;

    MSG_Init(&msgCompressed, msgCompressed_buf, sizeof(msgCompressed_buf));
    msgCompressed.cursize = MSG_ReadBitsCompress(msg->data + msg->readcount,
                                                 msgCompressed_buf,
                                                 msg->cursize - msg->readcount);

    serverId = *(int *)imp_sv_serverId_value;
    SV_ExecDbg("", cl->serverId, serverId, cl->state);

    /* The round restarted while this client downloaded. The original took its
       first message after the last block for that of a client done loading, put
       it into the world and never read its "donedl": the player was left on a
       black screen. Read its commands until then, and afterwards treat it as a
       connecting client until it uses the new id. */
    if (cl->state == 3 && cl->serverId != serverId && (cl->serverId & 0xf0) == (serverId & 0xf0)) {
        const downloadWait_t *wait = SV_DownloadWait(cl);
        if (wait && (wait->waiting == 1 || (wait->waiting == 2 && wait->serverId == cl->serverId)))
            downloadWait = wait->waiting;
    }

#if COD2_IS_PATCH_13
    /* A client fetching a file from the web redirect is downloading too: its
       commands ("wwwdl done", then "donedl") are read even after a map restart,
       as a server download's are. The original read them only for a server
       download, so a map restart during a web download left the client waiting
       for a reply that never came. */
    if (cl->serverId != serverId && !cl->downloadName[0] && !cl->clientDownloadingWWW && downloadWait != 1) {
#else
    if (cl->serverId != serverId && !cl->downloadName[0] && downloadWait != 1) {
#endif
        if (!downloadWait && (cl->serverId & 0xf0) == (serverId & 0xf0)) {
            if (cl->state != 3) {
                return;
            }

            Com_DPrintf("Going from CS_PRIMED to CS_ACTIVE for %s\n", cl->name);
            cl->state = 4;
            {
                int clientNum = SV_ClientNumForClient(cl);
                gentity_t *ent = SV_GentityNum(clientNum);
                ent->s.number = clientNum;
                cl->gentity = (unsigned char *(*)[16])ent;
                cl->deltaMessage = -1;
                cl->nextSnapshotTime = svs.time;
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
                SV_Cod2xClientBegin(cl, clientNum);
#else
                ClientBegin(clientNum);
#endif
            }
            return;
        }

        /* An active client has had this map's gamestate. Resending it for a
           wrong id put the player back through the primed state and into the
           world again without dying. A client is sent a new map's gamestate
           when the map changes, while it is still connecting. */
        if (cl->messageAcknowledge <= cl->gamestateMessageNum || cl->state == 4) {
            return;
        }
        /* Sending the first gamestate already sets CS_PRIMED. A primed
           client can still have missed a fragment during the map change. */
#if !COD2_RECONCILED
        if (cl->netchan.unsentFragments || cl->state == 3) {
            return;
        }
#endif

        Com_DPrintf("%s : dropped gamestate, resending\n", cl->name);
        SV_SendClientGameState(cl);

#if !COD2_RECONCILED
        if (!(*(const dvar_t **)imp_net_lanauthorize)->current.enabled &&
            Sys_IsLANAddress(cl->netchan.remoteAddress)) {
            return;
        }

#if COD2_IS_PATCH_13
        SV_AuthorizeRequest(cl->netchan.remoteAddress, cl->challenge, NULL);
#else
        SV_AuthorizeRequest(cl->netchan.remoteAddress, cl->challenge);
#endif
#endif
        return;
    }

    for (;;) {
        int c = MSG_ReadBits(&msgCompressed, 3);
        SV_ExecDbg("", c, cl->state, 0);

#if !COD2_RECONCILED
        if (c == 3) {
            return;
        }
#endif

        if (c == 2) {
            /* A client keeps at most 128 commands until they are acknowledged. */
            if (++commands > 128) {
                Com_DPrintf("Ignored the rest of a message with too many commands from %s\n", cl->name);
                return;
            }
            int seq = MSG_ReadLong(&msgCompressed);
            char *s = MSG_ReadString(&msgCompressed);

            if (seq > cl->lastClientCommand) {
                int clientOK;

                if ((*(const dvar_t **)imp_sv_showCommands)->current.enabled) {
                    Com_Printf("clientCommand: %i : %s\n", seq, s);
                }

                if (seq > cl->lastClientCommand + 1) {
                    Com_Printf("Client %s lost %i clientCommands\n", cl->name, seq - cl->lastClientCommand + 1);
                    SV_DropClient(cl, "EXE_LOSTRELIABLECOMMANDS");
                    return;
                }

                /* A settings update ("userinfo") always runs, flood window or
                   not, but in the original it also opened a new 800 ms window:
                   a chat line or game command sent just after a name or rate
                   change was dropped without a word. It no longer counts. */
                clientOK = I_strncmp(s, "team ", 5) &&
                           I_strncmp(s, "score ", 6) &&
                           I_strncmp(s, "mr ", 3) &&
                           I_strncmp(s, "userinfo ", 9);

#if COD2_RECONCILED
                /* The first test is legacyHacks.cl_running (Mac 1.3 0x1803c4 reads +4): no flood
                   protection on a server with its own player. It had been read through a
                   dvar_t, which is cl_downloadSize on 64-bit and cl_stance on 32-bit. The 32-bit
                   builds keep the upstream text, which is compared byte for byte. */
                {
                    int floodable = clientOK;
                    clientOK = 1;
                    if (!(*(LegacyHacks **)imp_legacyHacks)->cl_running &&
                        cl->state > 3 &&
                        (*(const dvar_t **)imp_sv_floodProtect)->current.enabled &&
                        svs.time < cl->nextReliableTime && floodable) {
                        Com_DPrintf("client text ignored for %s: %s\n", cl->name, SV_Cmd_Argv(0));
                        clientOK = 0;
                    }
                    if (floodable)
                        cl->nextReliableTime = svs.time + 800;
                }
#else
                if (!(*(const dvar_t **)imp_legacyHacks)->current.integer &&
                    cl->state > 3 &&
                    (*(const dvar_t **)imp_sv_floodProtect)->current.enabled &&
                    svs.time < cl->nextReliableTime) {
                    if (clientOK) {
                        Com_DPrintf("client text ignored for %s: %s\n", cl->name, SV_Cmd_Argv(0));
                        clientOK = 0;
                    } else {
                        clientOK = 1;
                    }
                    cl->nextReliableTime = svs.time + 800;
                } else if (!clientOK) {
                    clientOK = 1;
                }
#endif

                SV_ExecuteClientCommand(cl, s, clientOK);
                cl->lastClientCommand = seq;
                Com_sprintf(cl->lastClientCommandString, 0x400, "%s", s);
            }

            if (cl->state == 1) {
                return;
            }
            continue;
        }

        if ((*(const dvar_t **)imp_sv_pure)->current.enabled && cl->pureAuthentic == 2) {
            cl->nextSnapshotTime = -1;
            SV_DropClient(cl, "EXE_UNPURECLIENTDETECTED");
            cl->state = 4;
            SV_SendClientSnapshot(cl);
            cl->state = 1;
        }

        if (c == 0) {
            SV_UserMove(cl, &msgCompressed, 1);
            return;
        }

        if (c == 1) {
            SV_UserMove(cl, &msgCompressed, 0);
            return;
        }

#if COD2_RECONCILED
        if (c == 3)
            return;
#endif
        Com_Printf("WARNING: bad command byte %i for client %i\n", c, SV_ClientNumForClient(cl));
        return;
    }
}

gentity_t *SV_AddTestClient(void)
{
    serverStatic_t *svsPtr = (serverStatic_t *)imp_svs;
    int maxClients = (sv_maxclients)->current.integer;
    char userinfo[1024];
    usercmd_t nullcmd;
    netadr_t adr;
    client_t *cl;
    gentity_t *ent;
    int clientNum;

    if (maxClients <= 0) {
        if (maxClients == 0)
            return NULL;
    } else {
        for (clientNum = 0, cl = svsPtr->clients; clientNum < maxClients; ++clientNum, ++cl) {
            if (cl->state == 0)
                break;
        }
        if (clientNum == maxClients)
            return NULL;
    }

#if COD2_RECONCILED
    /* The Mac, Windows and Linux 1.3 binaries all send cl_punkbuster. */
    sprintf(userinfo, "connect \"\\cg_predictItems\\1\\cl_punkbuster\\0\\cl_anonymous\\0\\color\\4\\head\\default\\model\\multi\\snaps\\20\\rate\\5000\\name\\bot%d\\protocol\\%d\"", botport, 0x76);
#else
    sprintf(userinfo, "connect \"\\cg_predictItems\\1\\cl_anonymous\\0\\color\\4\\head\\default\\model\\multi\\snaps\\20\\rate\\5000\\name\\bot%d\\protocol\\%d\"", botport, 0x76);
#endif
    SV_Cmd_TokenizeString(userinfo);

    memset(&adr, 0, sizeof(adr));
    adr.port = (unsigned short)botport;
    ++botport;

    SV_DirectConnect(adr);

    maxClients = (sv_maxclients)->current.integer;
    for (clientNum = 0, cl = svsPtr->clients; clientNum < maxClients; ++clientNum, ++cl) {
        if (cl->state && NET_CompareBaseAdr(adr, cl->netchan.remoteAddress))
            break;
    }

    if (clientNum == maxClients)
        return NULL;

    cl->bIsTestClient = 1;
    SV_SendClientGameState(cl);

    memset(&nullcmd, 0, sizeof(nullcmd));

    Com_DPrintf("Going from CS_PRIMED to CS_ACTIVE for %s\n", cl->name);
    cl->state = 4;

    ent = SV_GentityNum(clientNum);
    ent->s.number = clientNum;
    cl->gentity = (unsigned char *(*)[16])ent;
    cl->deltaMessage = -1;
    cl->nextSnapshotTime = svsPtr->time;
    cl->lastUsercmd = nullcmd;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xClientBegin(cl, clientNum);
#else
    ClientBegin(clientNum);
#endif

    return SV_GentityNum(clientNum);
}

#if defined(COD2_X64) && COD2_IS_PATCH_13
ucmd_t ucmds[13] = {
#else
ucmd_t ucmds[12] = {
#endif
    { (char *)&str_002adea0, (void (*)())&SV_UpdateUserinfo_f },
    { (char *)&str_00228e90, (void (*)())&SV_Disconnect_f },
    { (char *)&str_002adeac, (void (*)())&SV_VerifyIwds_f },
    { (char *)&str_002a96d4, (void (*)())&SV_ResetPureClient_f },
    { (char *)&str_002adeb0, (void (*)())&SV_BeginDownload_f },
    { (char *)&str_002adebc, (void (*)())&SV_NextDownload_f },
    { (char *)&str_002adec4, (void (*)())&SV_StopDownload_f },
    { (char *)&str_002a98b0, (void (*)())&SV_DoneDownload_f },
    { (char *)&str_002adecc, (void (*)())&SV_RetransmitDownload_f },
#if defined(COD2_X64) && COD2_IS_PATCH_13
    { "wwwdl", (void (*)())&SV_WWWDownload_f },
#endif
    { (char *)&str_002aded8, (void (*)())&SV_MutePlayer_f },
    { (char *)&str_002adee4, (void (*)())&SV_UnmutePlayer_f },
    { 0, 0 }
};

const char str_00228e90[] = "disconnect";
const char str_002a96d4[] = "vdr";
const char str_002a98b0[] = "donedl";
const char str_002adea0[] = "userinfo";
const char str_002adeac[] = "cp";
const char str_002adeb0[] = "download";
const char str_002adebc[] = "nextdl";
const char str_002adec4[] = "stopdl";
const char str_002adecc[] = "retransdl";
const char str_002aded8[] = "muteplayer";
const char str_002adee4[] = "unmuteplayer";
