#if defined(COD2_X64)
#include "PC/qcommon/port_debug.h"
#endif
#include "common_types.h"
#include "imports.h"
#include "cod2_feature_config.h"
#include "pb_public.h"
#include "PC/qcommon/net_hardening.h"
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#include "cod2x_host_protocol.h"
#include "cod2x_udp_operations_impl.h"
#include "cod2x_server.h"
#include "cod2x_stop_gametype.h"
#endif
#include <stdarg.h>
/* dvar globals */
extern int dvar_modifiedFlags;
extern qboolean gameInitialized;
extern const dvar_t *cl_paused;
extern const dvar_t *com_dedicated;
extern const dvar_t *com_sv_running;
extern const dvar_t *sv_paused;
extern void SV_DelayDropClient(client_t *drop, const char *reason);
extern void MSG_WriteReliableCommandToBuffer(const char *pszCommand, char *pszBuffer, int iBufferSize);
extern int I_strnicmp(const char *s0, const char *s1, size_t n);
extern Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t adr, const char *data);

extern void Scr_FreeValue(int value);
extern void SV_ResetSkeletonCache(void);
extern int G_RunFrame(int levelTime);
extern void LargeLocal_LargeLocal(const LargeLocal *_this, int size);
extern void * LargeLocal_GetBuf(const LargeLocal *_this);
extern void ZN10LargeLocalD1Ev(LargeLocal *ll);
extern playerState_t *SV_GameClientNum(int num);
extern int G_GetClientArchiveTime(int clientNum);
extern void SV_ClientThink(client_t *cl, usercmd_t *cmd);
extern float randomf(void);
extern float crandom(void);
extern const char *Dvar_InfoString(int bit);
extern Bool Dvar_GetBool(const char *dvarName);
extern int Dvar_GetInt(const char *dvarName);
extern const char *Dvar_GetString(const char *dvarName);
extern char *Info_ValueForKey(const char *s, const char *key);
extern void Info_SetValueForKey(char *s, const char *key, const char *value);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern void I_strncat(char *dest, int size, const char *src);
extern qboolean FS_iwIwd(char *iwd, char *base);
extern int G_GetClientScore(int clientNum);
extern void SV_Cmd_TokenizeString(const char *text_in);
extern int SV_Cmd_Argc(void);
extern char *SV_Cmd_Argv(int arg);
extern const char *va(const char *fmt, ...);
extern char *MSG_ReadStringLine(msg_t *msg);
extern void SV_Netchan_AddOOBProfilePacket(int iLength);
extern const char *NET_AdrToString(netadr_t a);
extern int I_stricmp(const char *s1, const char *s2);
extern void Com_Printf(const char *fmt, ...);
extern void SV_GetChallenge(netadr_t from);
extern void SV_DirectConnect(netadr_t from);
extern void SV_AuthorizeIpPacket(netadr_t from);
extern void SVC_RemoteCommand(netadr_t from, msg_t *msg);
extern void Dvar_SetInt(const dvar_t *dvar, int value);
extern void Com_Shutdown(char *finalmsg);
extern void Cbuf_AddText(const char *text);
extern void CL_FlushDebugData(int fromServer);
extern void Scr_SetLoading(int loading);
extern void SV_ArchiveSnapshot(void);
extern void SV_SendClientMessages(void);
extern void SV_MasterHeartbeat(const char *heartbeat);
extern void SV_SetConfig(int start, int max, int bit);
extern const char *Dvar_InfoString_Big(int bit);
extern void SV_SetConfigstring(const int index, const char *val);
extern void SV_DropClient(client_t *drop, const char *reason);
extern void Com_DPrintf(const char *fmt, ...);
#if defined(COD2_X64) && COD2_IS_PATCH_13
extern void SV_UpdateLastTimeMasterServerCommunicated(netadr_t from);
#endif

/* Empty debug labels are referenced only by the original x86 assembly. */
#if !defined(__EMSCRIPTEN__) && !defined(_MSC_VER) && !(defined(__APPLE__) && defined(COD2_X64))
__asm__(".Lsvpkt_fmt: .asciz \"\"\n");
#endif
void SV_PktEvtDbg(const char *fmt, int netchanResult, int clState, int serverId, int relAck)
{
    (void)fmt;
    (void)netchanResult;
    (void)clState;
    (void)serverId;
    (void)relAck;
}

extern struct serverStatic_t svs;
extern struct server_t sv;
extern const dvar_t *sv_fps;
extern const dvar_t *sv_timeout;
extern const dvar_t *sv_zombietime;
extern const dvar_t *rcon_password;
extern const dvar_t *sv_privatePassword;
extern const dvar_t *sv_allowDownload;
extern const dvar_t *sv_maxclients;
extern const dvar_t *sv_privateClients;
extern const dvar_t *sv_hostname;
extern const dvar_t *sv_reconnectlimit;
extern const dvar_t *sv_padPackets;
extern const dvar_t *sv_mapname;
extern const dvar_t *sv_cheats;
extern const dvar_t *sv_serverid;
extern const dvar_t *sv_maxRate;
extern const dvar_t *sv_minPing;
extern const dvar_t *sv_maxPing;
extern const dvar_t *sv_gametype;
extern const dvar_t *sv_debugRate;
extern const dvar_t *sv_debugReliableCmds;
extern const dvar_t *sv_pure;
extern const dvar_t *sv_floodProtect;
extern const dvar_t *sv_allowAnonymous;
extern const dvar_t *sv_showCommands;
extern const dvar_t *sv_packet_info;
extern const dvar_t *sv_voice;
#if defined(COD2_X64)
extern const dvar_t *sv_punkbuster;
#endif
extern const dvar_t *sv_voiceQuality;
extern const dvar_t *sv_showAverageBPS;
extern const dvar_t *sv_kickBanTime;
extern const dvar_t *sv_iwds;
extern const dvar_t *sv_iwdNames;
extern const dvar_t *sv_referencedIwds;
extern const dvar_t *sv_referencedIwdNames;
extern const dvar_t *sv_allowedClan1;
extern const dvar_t *sv_allowedClan2;
extern const dvar_t *sv_mapRotation;
extern const dvar_t *sv_mapRotationCurrent;
extern const dvar_t *sv_disableClientConsole;
static char string_00edae00[1024];

void SV_AddServerCommand(client_t *client, svscmd_type type, const char *cmd);
extern int MSG_ReadShort(msg_t *msg);
extern void MSG_BeginReading(msg_t *msg);
extern int MSG_ReadLong(msg_t *msg);
extern int MSG_ReadByte(msg_t *msg);
extern qboolean Netchan_Process(netchan_t *chan, msg_t *msg);
extern void SV_Netchan_Decode(client_t *cl, byte *data, int remaining);
extern void SV_ExecuteClientMessage(client_t *cl, msg_t *msg);
extern qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b);
extern void SV_PreGameUserVoice(client_t *cl, msg_t *msg);
extern void SV_UserVoice(client_t *cl, msg_t *msg);
void SV_VoicePacket(netadr_t from, msg_t *msg);
void SVC_Status(netadr_t from);
void SVC_GameCompleteStatus(netadr_t from);
void SVC_Info(netadr_t from);
void SV_ConnectionlessPacket(netadr_t from, msg_t *msg);
void SV_PacketEvent(netadr_t from, msg_t *msg);
void SV_FreeClientScriptId(client_t *cl);
void SV_RunFrame(void);
void SV_BotUserMove(client_t *cl);
void SV_SendServerCommand(client_t *cl, svscmd_type type, const char *fmt, ...);
void SV_Frame(int msec);

COD2_ASSERT_FIELD(struct LegacyHacks, sv_killserver, 0xdd);
COD2_ASSERT_FIELD(struct LegacyHacks, sv_killreason, 0xde);

void SV_AddServerCommand(client_t *client, svscmd_type type, const char *cmd)
{
#if defined(COD2_X64)
    int sequence;
    int replace = -1;
    int from;

    if (client->bIsTestClient)
        return;

    sequence = client->reliableSequence;
    if (sequence - client->reliableAcknowledge > 63 || client->state != 4) {
        int to = client->reliableSent + 1;
        for (from = to; from <= client->reliableSequence; ++from) {
            svscmd_info_t *entry = &client->reliableCommandInfo[from & 127];
            if (!entry->type)
                continue;
            if ((to & 127) != (from & 127))
                memcpy(&client->reliableCommandInfo[to & 127], entry, sizeof(*entry));
            ++to;
        }
        client->reliableSequence = sequence = to - 1;
        if (!type)
            return;
    }

    for (from = client->reliableSent + 1; from <= sequence; ++from) {
        const svscmd_info_t *entry = &client->reliableCommandInfo[from & 127];
        const char *a;
        const char *b;
        if (!entry->type || entry->cmd[0] != cmd[0] ||
            cmd[0] == 'x' || cmd[0] == 'y' || cmd[0] == 'z')
            continue;
        if (strcmp(cmd + 1, entry->cmd + 1) == 0) {
            replace = from;
            break;
        }
        switch (cmd[0]) {
        case 'C': case 'D': case 'a': case 'b': case 'o':
        case 'p': case 'q': case 'r': case 't':
            replace = from;
            break;
        case 'd': case 'v':
            a = cmd + 2;
            b = entry->cmd + 2;
            while (*a && *b && *a != ' ' && *b != ' ' && *a == *b) {
                ++a;
                ++b;
            }
            if ((!*a || *a == ' ') && (!*b || *b == ' '))
                replace = from;
            break;
        default:
            break;
        }
        if (replace >= 0)
            break;
    }

    if (replace >= 0) {
        for (from = replace + 1; from <= client->reliableSequence; ++from)
            memcpy(&client->reliableCommandInfo[(from - 1) & 127],
                   &client->reliableCommandInfo[from & 127], sizeof(svscmd_info_t));
        sequence = client->reliableSequence;
    } else {
        client->reliableSequence = ++sequence;
    }

    if (sequence - client->reliableAcknowledge == 129) {
        Com_Printf("===== pending server commands =====\n");
        for (from = client->reliableAcknowledge + 1; from <= client->reliableSequence; ++from)
            Com_Printf("cmd %5d: %8d: %s\n", from,
                       client->reliableCommandInfo[from & 127].time,
                       client->reliableCommandInfo[from & 127].cmd);
        Com_Printf("cmd %5d: %8d: %s\n", from, svs.time, cmd);
        NET_OutOfBandPrint(NS_SERVER, client->netchan.remoteAddress, "disconnect");
        SV_DelayDropClient(client, "EXE_SERVERCOMMANDOVERFLOW");
        cmd = va("%c \"EXE_SERVERCOMMANDOVERFLOW\"", 'w');
        type = SV_CMD_RELIABLE;
        sequence = client->reliableSequence;
    }

    MSG_WriteReliableCommandToBuffer(cmd, client->reliableCommandInfo[sequence & 127].cmd, 1024);
    client->reliableCommandInfo[sequence & 127].time = svs.time;
    client->reliableCommandInfo[sequence & 127].type = type;
#else
    int i;
    int reliableSequence;

    if (client->bIsTestClient != 0)
        return;

    reliableSequence = client->reliableSequence;
    i = reliableSequence;

    if (i - client->reliableAcknowledge > 0x3f) {

        int toIndex;
        int from = client->reliableSent + 1;

        toIndex = from;
        while (from <= reliableSequence) {
            int fromSlot = from & 0x7f;
            int fromOff = fromSlot * 0x408;
            int entryType = client->reliableCommandInfo[fromSlot].type;

            if (entryType == 0) {

                from++;
                continue;
            }

            {
                int toSlot = toIndex & 0x7f;

                if (toSlot != fromSlot) {

                    memcpy(&client->reliableCommandInfo[toSlot], &client->reliableCommandInfo[fromSlot], sizeof(svscmd_info_t));
                }
            }
            toIndex++;
            from++;
        }
        reliableSequence = toIndex - 1;
        client->reliableSequence = reliableSequence;
    }

    if (type != 0) {
        int from;
        int foundIdx = -1;

        from = client->reliableSent + 1;
        while (from <= i) {
            int slot = from & 0x7f;
            int entryType = client->reliableCommandInfo[slot].type;

            if (entryType == 0) {
                from++;
                continue;
            }

            {
                char firstChar = cmd[0];
                if (client->reliableCommandInfo[slot].cmd[0] != firstChar) {
                    from++;
                    continue;
                }

                if (firstChar == 'x' || firstChar == 'y' || firstChar == 'z') {
                    from++;
                    continue;
                }

                {
                    int eligible = 0;
                    int partialMatch = 0;

                    switch (firstChar) {
                    case 'C':
                    case 'D':
                    case 'q':
                    case 'r':
                    case 'v':
                    case 'w':
                        eligible = 1;
                        break;
                    default:
                        break;
                    }

                    if (!eligible) {
                        from++;
                        continue;
                    }

                    if (firstChar == 'v' || firstChar == 'w') {
                        partialMatch = 1;
                    }

                    if (partialMatch) {

                        const char *str1 = cmd + 2;
                        const char *str2 = client->reliableCommandInfo[slot].cmd + 2;
                        int matched = 1;

                        while (1) {
                            char c1 = *str1;
                            char c2 = *str2;

                            if (c1 == '\0') {

                                if (c2 == '\0' || c2 == ' ')
                                    break;
                                matched = 0;
                                break;
                            }
                            if (c2 == '\0') {
                                if (c1 == ' ')
                                    break;
                                matched = 0;
                                break;
                            }
                            if (c1 == ' ') {
                                if (c2 == '\0' || c2 == ' ')
                                    break;
                                matched = 0;
                                break;
                            }
                            if (c2 == ' ') {
                                if (c1 == '\0' || c1 == ' ')
                                    break;
                                matched = 0;
                                break;
                            }
                            if (c1 != c2) {
                                matched = 0;
                                break;
                            }
                            str1++;
                            str2++;
                        }

                        if (!matched) {
                            from++;
                            continue;
                        }
                    } else {

                        char *entryStr = client->reliableCommandInfo[slot].cmd + 1;
                        if (strcmp(cmd + 1, entryStr) != 0) {
                            from++;
                            continue;
                        }
                    }
                }
            }

            foundIdx = from;

            if (foundIdx >= 0) {
                int fromCmd = foundIdx + 1;
                int toCmd = foundIdx;

                if (fromCmd <= reliableSequence) {
                    while (fromCmd <= reliableSequence) {
                        int fromSlot2 = fromCmd & 0x7f;
                        int toSlot2 = toCmd & 0x7f;

                        memcpy(&client->reliableCommandInfo[toSlot2], &client->reliableCommandInfo[fromSlot2], sizeof(svscmd_info_t));
                        fromCmd++;
                        toCmd++;
                    }
                }

                reliableSequence--;
                client->reliableSequence = reliableSequence;
                i = reliableSequence;
            }
            break;
        }
    }

    if (i - client->reliableAcknowledge == 0x81) {

        int dumpFrom;

        Com_Printf("===== pending server commands =====\n");

        dumpFrom = client->reliableAcknowledge + 1;
        while (dumpFrom <= client->reliableSequence) {
            int dumpSlot = dumpFrom & 0x7f;
            Com_Printf("cmd %5d: %8d: %s\n", dumpFrom, client->reliableCommandInfo[dumpSlot].time,
                       client->reliableCommandInfo[dumpSlot].cmd);
            dumpFrom++;
        }

        Com_Printf("cmd %5d: %8d: %s\n", i, svs.time, cmd);

        {
            netadr_t addr = client->netchan.remoteAddress;
            NET_OutOfBandPrint( (netsrc_t)(1), addr, "disconnect");
        }

        SV_DelayDropClient(client, "EXE_SERVERCOMMANDOVERFLOW");

        cmd = va("%c \"EXE_SERVERCOMMANDOVERFLOW\"", 0x77);
        type = (svscmd_type)(1);
        i = client->reliableSequence;
    }

    {
        int newSeq = i + 1;
        client->reliableSequence = newSeq;
        i = newSeq;
    }

    {
        int slot = i & 0x7f;

        MSG_WriteReliableCommandToBuffer(cmd, client->reliableCommandInfo[slot].cmd, 0x400);

        client->reliableCommandInfo[slot].time = svs.time;
        client->reliableCommandInfo[slot].type = type;
    }
#endif
}

/* A query's challenge comes back in the reply. The game and server lists send
 * a few characters; a long text only makes the reply larger. */
enum { SV_MAX_CHALLENGE = 128 };

void SV_VoicePacket(netadr_t from, msg_t *msg)
{
    int qport;
    int i;
    client_t *cl;

    /* Match the unsigned channel number used by SV_PacketEvent. */
    qport = (unsigned short)MSG_ReadShort(msg);
    if (msg->overflowed)
        return;
    cl = svs.clients;

    for (i = 0; i < sv_maxclients->current.integer; i++, cl++) {
        if (!cl->state) {
            continue;
        }
        if (!NET_CompareBaseAdr(from, cl->netchan.remoteAddress)) {
            continue;
        }
        if (qport != cl->netchan.qport) {
            continue;
        }

        /* A voice packet carries nothing that shows it belongs to the connection,
           so it does not move the client to its port. The next game packet does. */
        if (cl->state == 1) {
            continue;
        }

        cl->lastPacketTime = svs.time;
        if (cl->state <= 3) {
            SV_PreGameUserVoice(cl, msg);
        } else {
            SV_UserVoice(cl, msg);
        }
    }
}

void SVC_Status(netadr_t from)
{
    LargeLocal status_large_local;
    char *status;
    char infostring[0x2000];
    char keywords[0x400];
    char player[0x400];
    char finalString[0x2000];
    int statusLength;
    int i;
    int mod;

    if (strlen(SV_Cmd_Argv(1)) > SV_MAX_CHALLENGE)
        return;

#if !(defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX)
    /* At most ten queries a second from one address and fifty in all, so the
       server cannot be used to flood a third party with large replies.
       (Left out of a build that brings its own limiter.) */
    if (NetHardening_SVC_RateLimitAddress(from, svs.time) ||
        NetHardening_SVC_RateLimit(svs.time))
        return;
#endif

    LargeLocal_LargeLocal(&status_large_local, MAX_MSGLEN);
    status = (char *)LargeLocal_GetBuf(&status_large_local);

    strcpy(infostring, Dvar_InfoString(0x404));
    Info_SetValueForKey(infostring, "challenge", SV_Cmd_Argv(1));
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    Info_SetValueForKey(infostring, "protocol", va("%i", SV_Cod2xDiscoveryProtocol()));
#endif

    if (Dvar_GetBool("fs_restrict")) {
        Com_sprintf(keywords, sizeof(keywords), "demo %s", Info_ValueForKey(infostring, "sv_keywords"));
        Info_SetValueForKey(infostring, "sv_keywords", keywords);
    }

    status[0] = '\0';
    statusLength = 0;

    for (i = 0; i < sv_maxclients->current.integer; ++i) {
        client_t *cl = &svs.clients[i];
#if defined(COD2_X64)
        int score = 0;
#endif
        int newStatusLength;

        if (cl->state <= 1)
            continue;

        SV_GameClientNum(i);

#if defined(COD2_X64)
        if (gameInitialized)
            score = G_GetClientScore((int)(cl - svs.clients));
        Com_sprintf(player, sizeof(player), "%i %i \"%s\"\n", score, cl->ping, cl->name);
#else
        if (gameInitialized)
            G_GetClientScore((int)(cl - svs.clients));

        Com_sprintf(player, sizeof(player), "%i %i \"%s\"\n", 0, cl->ping, cl->name);
#endif
        newStatusLength = statusLength + (int)strlen(player);
#if defined(COD2_X64)
        if ((unsigned int)newStatusLength > 0x1ffff)
#else
        if ((unsigned int)newStatusLength > 0x3fff)
#endif
            break;

        strcpy(status + statusLength, player);
        statusLength = newStatusLength;
    }

    {
        const char *g_password = Dvar_GetString("g_password");

        if (g_password && g_password[0]) {
            Info_SetValueForKey(infostring, "pswrd", "1");
        } else {
            Info_SetValueForKey(infostring, "pswrd", "0");
        }
    }

    mod = 1;
    {
        const char *fs_game = Dvar_GetString("fs_game");

#if defined(COD2_X64)
        if (sv_pure->current.enabled && (!fs_game || !fs_game[0])) {
#else
        if (sv_pure->current.enabled && fs_game && fs_game[0]) {
#endif
            const char *referencedIwds = Dvar_GetString("sv_referencedIwdNames");

            mod = 0;
            if (referencedIwds && referencedIwds[0]) {
                int count;

                SV_Cmd_TokenizeString(referencedIwds);
                count = SV_Cmd_Argc();

                for (i = 0; i < count; ++i) {
                    if (!FS_iwIwd(SV_Cmd_Argv(i), "main")) {
                        mod = 1;
                        break;
                    }
                }
            }
        }
    }

    Info_SetValueForKey(infostring, "mod", va("%i", mod));
    Com_sprintf(finalString, sizeof(finalString), "statusResponse\n%s\n%s", infostring, status);
    NET_OutOfBandPrint( (netsrc_t)(1), from, finalString);

    ZN10LargeLocalD1Ev(&status_large_local);
}

void SVC_GameCompleteStatus(netadr_t from)
{
    LargeLocal status_large_local;
    char *status;
    char infostring[0x400];
    char keywords[0x400];
    char player[0x400];
    char response[0x2000];
    int statusLength;
    int i;

    LargeLocal_LargeLocal(&status_large_local, MAX_MSGLEN);
    status = (char *)LargeLocal_GetBuf(&status_large_local);

    strcpy(infostring, Dvar_InfoString(0x404));
    Info_SetValueForKey(infostring, "challenge", SV_Cmd_Argv(1));
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    Info_SetValueForKey(infostring, "protocol", va("%i", SV_Cod2xDiscoveryProtocol()));
#endif

    if (Dvar_GetBool("fs_restrict")) {
        Com_sprintf(keywords, sizeof(keywords), "demo %s", Info_ValueForKey(infostring, "sv_keywords"));
        Info_SetValueForKey(infostring, "sv_keywords", keywords);
    }

    status[0] = '\0';
    statusLength = 0;

    for (i = 0; i < sv_maxclients->current.integer; ++i) {
        client_t *cl = &svs.clients[i];
        int score;
        int newStatusLength;

        if (cl->state <= 1)
            continue;

        SV_GameClientNum(i);
        score = G_GetClientScore(i);
        Com_sprintf(player, sizeof(player), "%i %i \"%s\"\n", score, cl->ping, cl->name);
        newStatusLength = statusLength + (int)strlen(player);
#if defined(COD2_X64)
        if ((unsigned int)newStatusLength > 0x1ffff)
#else
        if ((unsigned int)newStatusLength > 0x3fff)
#endif
            break;

        strcpy(status + statusLength, player);
        statusLength = newStatusLength;
    }

    Com_sprintf(response, sizeof(response), "gameCompleteStatus\n%s\n%s", infostring, status);
    NET_OutOfBandPrint((netsrc_t)1, from, response);

    ZN10LargeLocalD1Ev(&status_large_local);
}

void SVC_Info(netadr_t from)
{
    char response[1024];
    char infostring[1024];
    const char *gamedir;
    const char *password;
    const char *iwdList;
    int privateClients;
    int maxclients;
    int privateCount;
    int clientCount;
    int publicMaxClients;
    int i;
    int value;
    int hw;
    int mod;
    int argc;

    if (strlen(SV_Cmd_Argv(1)) > SV_MAX_CHALLENGE)
        return;

#if !(defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX)
    /* At most ten queries a second from one address and fifty in all, so the
       server cannot be used to flood a third party with large replies.
       (Left out of a build that brings its own limiter.) */
    if (NetHardening_SVC_RateLimitAddress(from, svs.time) ||
        NetHardening_SVC_RateLimit(svs.time))
        return;
#endif

    privateClients = sv_privateClients->current.integer;
    privateCount = 0;

    for (i = 0; i < privateClients; ++i) {
        if (svs.clients[i].state >= 2)
            ++privateCount;
    }

    maxclients = sv_maxclients->current.integer;
    clientCount = privateCount;

    for (i = privateClients; i < maxclients; ++i) {
        if (svs.clients[i].state >= 2)
            ++clientCount;
    }

    infostring[0] = '\0';
    Info_SetValueForKey(infostring, "challenge", SV_Cmd_Argv(1));
    /* The stock 118 stays here; only getstatus carries the protocol dvar. */
    Info_SetValueForKey(infostring, "protocol", va("%i", 0x76));
    Info_SetValueForKey(infostring, "hostname", sv_hostname->current.string);
    Info_SetValueForKey(infostring, "mapname", sv_mapname->current.string);

    if (clientCount)
        Info_SetValueForKey(infostring, "clients", va("%i", clientCount));

    publicMaxClients = sv_maxclients->current.integer - (sv_privateClients->current.integer - privateCount);
    if (publicMaxClients > 0)
        Info_SetValueForKey(infostring, "sv_maxclients", va("%i", publicMaxClients));

    Info_SetValueForKey(infostring, "gametype", sv_gametype->current.string);

    if (sv_pure->current.enabled || *(int *)imp_fs_numServerIwds)
        Info_SetValueForKey(infostring, "pure", "1");

    value = sv_minPing->current.integer;
    if (value)
        Info_SetValueForKey(infostring, "minPing", va("%i", value));

    value = sv_maxPing->current.integer;
    if (value)
        Info_SetValueForKey(infostring, "maxPing", va("%i", value));

    gamedir = Dvar_GetString("fs_game");
    if (*gamedir)
        Info_SetValueForKey(infostring, "game", gamedir);

    if (sv_allowAnonymous->current.enabled)
        Info_SetValueForKey(infostring, "sv_allowAnonymous", va("%i", sv_allowAnonymous->current.enabled));

    if (sv_disableClientConsole->current.enabled)
        Info_SetValueForKey(infostring, "con_disabled", va("%i", sv_disableClientConsole->current.enabled));

    password = Dvar_GetString("g_password");
    if (password && *password)
        Info_SetValueForKey(infostring, "pswrd", "1");

    value = Dvar_GetInt("scr_friendlyfire");
    if (value)
        Info_SetValueForKey(infostring, "ff", va("%i", value));

    value = Dvar_GetInt("scr_killcam");
    if (value)
        Info_SetValueForKey(infostring, "kc", va("%i", value));

    if (com_dedicated && (com_dedicated)->current.integer)
        hw = 2;
    else
        hw = 5;

    Info_SetValueForKey(infostring, "hw", va("%i", hw));

    if (sv_pure->current.enabled && !*gamedir) {
        mod = 0;
        iwdList = Dvar_GetString("sv_referencedIwdNames");
        if (*iwdList) {
            SV_Cmd_TokenizeString(iwdList);
            argc = SV_Cmd_Argc();
            for (i = 0; i < argc; ++i) {
                if (!FS_iwIwd(SV_Cmd_Argv(i), (char *)"main")) {
                    mod = 1;
                    break;
                }
            }
        }
    } else {
        mod = 1;
    }

    Info_SetValueForKey(infostring, "mod", va("%i", mod));
    Info_SetValueForKey(infostring, "voice", va("%i", sv_voice->current.enabled));
#if defined(COD2_X64)
    /* The original's last key (SVC_Info, Mac 1.3 0x15a937). It had been left out here, so this
       server was the only 1.3 server whose reply lacked it. There is no PunkBuster for this
       engine and the setting is held at 0, which is what a server without it has always said.
       The 32-bit builds keep the upstream text, which is compared byte for byte. */
    Info_SetValueForKey(infostring, "pb", va("%i", sv_punkbuster->current.enabled));
#endif

    /* Last, and only when the whole answer keeps room for it and for what the asking game
       adds: a server reached on two networks is then listed once on a player's local list. */
    if (strlen("infoResponse\n") + strlen(infostring) + strlen("\\run\\0123456789abcdef") + strlen("\\nettype\\1") <
        sizeof(response))
        Info_SetValueForKey(infostring, "run", NetHardening_RunValue());

    I_strncpyz(response, "infoResponse\n", sizeof(response));
    I_strncat(response, sizeof(response), infostring);
    NET_OutOfBandPrint( (netsrc_t)(1), from, response);
}

void SV_ConnectionlessPacket(netadr_t from, msg_t *msg)
{
    const char *c;
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    const char *line;
#endif

    MSG_BeginReading(msg);
    MSG_ReadLong(msg);
    SV_Netchan_AddOOBProfilePacket(msg->cursize);

    c = MSG_ReadStringLine(msg);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    line = c;
#endif
    SV_Cmd_TokenizeString(c);
    c = SV_Cmd_Argv(0);
#if defined(COD2_X64)
    COD2_NATIVE_TRACE_ONLY(
#endif
    Com_Printf("[cnx] SV_ConnectionlessPacket cmd='%s'\n", c);
#if defined(COD2_X64)
    )
#endif

#if COD2_IS_PATCH_13

    if (I_strnicmp(c, "pb_", 3) == 0) {
        PB_HandleServerOobPacket(&from, msg);
        return;
    }
#endif

    if (sv_packet_info->current.enabled)
        Com_Printf("SV packet %s : %s\n", NET_AdrToString(from), c);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    /* As CoD2x does, this shows the line as read, over the packet's length. */
    SV_Cod2xShowPacket(0, from, line, msg->cursize - 4 < 1024 ? msg->cursize - 4 : 1024, msg->cursize);
#endif

    if (I_stricmp(c, "v") == 0) {
        SV_VoicePacket(from, msg);
        return;
    }

    if (I_stricmp(c, "getstatus") == 0) {
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
        if (!SV_Cod2xUdpAllow(from, COD2X_UDP_QUERY, "SV_Status"))
            return;
#endif
#if defined(COD2_X64) && COD2_IS_PATCH_13
        SV_UpdateLastTimeMasterServerCommunicated(from);
#endif
        SVC_Status(from);
        return;
    }

    if (I_stricmp(c, "getinfo") == 0) {
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
        if (!SV_Cod2xUdpAllow(from, COD2X_UDP_QUERY, "SV_Info"))
            return;
#endif
#if defined(COD2_X64) && COD2_IS_PATCH_13
        SV_UpdateLastTimeMasterServerCommunicated(from);
#endif
        SVC_Info(from);
        return;
    }

    if (I_stricmp(c, "getchallenge") == 0) {
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
        if (!SV_Cod2xUdpAllow(from, COD2X_UDP_QUERY, "SV_GetChallenge"))
            return;
#endif
#if defined(COD2_X64) && COD2_IS_PATCH_13
        SV_UpdateLastTimeMasterServerCommunicated(from);
#endif
        SV_GetChallenge(from);
        return;
    }

    if (I_stricmp(c, "connect") == 0) {
        SV_DirectConnect(from);
        return;
    }

    if (I_stricmp(c, "ipAuthorize") == 0) {
#if defined(COD2_X64) && COD2_IS_PATCH_13
        SV_UpdateLastTimeMasterServerCommunicated(from);
#endif
        SV_AuthorizeIpPacket(from);
        return;
    }

    if (I_stricmp(c, "rcon") == 0) {
        SVC_RemoteCommand(from, msg);
        return;
    }

#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    if (I_stricmp(c, "updateResponse") == 0) {
        SV_Cod2xUpdateResponse(from);
        return;
    }
    if (I_stricmp(c, "getIpResponse") == 0) {
        SV_Cod2xIpResponse(from);
        return;
    }
#endif
    I_stricmp(c, "disconnect");
}

void SV_PacketEvent(netadr_t from, msg_t *msg)
{
    int qport;
    int i;
    int netchanResult;
    client_t *cl;

    if (msg->cursize > 3 && *(int *)msg->data == -1) {
        SV_ConnectionlessPacket(from, msg);
        return;
    }

    SV_ResetSkeletonCache();
    MSG_BeginReading(msg);
    MSG_ReadLong(msg);
    qport = (unsigned short)MSG_ReadShort(msg);

    cl = svs.clients;
    for (i = 0; i < sv_maxclients->current.integer; ++i, ++cl) {
        if (!cl->state)
            continue;

        if (!NET_CompareBaseAdr(from, cl->netchan.remoteAddress))
            continue;

        if (qport == cl->netchan.qport)
            break;
    }

    if (i >= sv_maxclients->current.integer) {
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
        if (!SV_Cod2xUdpAllow(from, COD2X_UDP_DISCONNECT, "SV_PacketEvent::disconnect"))
            return;
#endif
        NET_OutOfBandPrint( (netsrc_t)(1), from, "disconnect");
        return;
    }

    netchanResult = Netchan_Process(&cl->netchan, msg);
    if (!netchanResult)
        return;

    cl->serverId = MSG_ReadByte(msg);
    cl->messageAcknowledge = MSG_ReadLong(msg);
    SV_PktEvtDbg("", netchanResult, cl->state, cl->serverId, cl->messageAcknowledge);

#if defined(COD2_X64)
    if (cl->messageAcknowledge < 0) {
        Com_Printf("Invalid reliableAcknowledge message from %s - reliableAcknowledge is %i\n",
                   cl->name, cl->reliableAcknowledge);
        return;
    }
#else
    if (cl->messageAcknowledge < 0)
        return;
#endif

    /* A client in the game has read this server's messages, so it cannot name one
       that was never sent. One that is still connecting may repeat a number from
       its last connection until the gamestate reaches it. */
    if (cl->state == 4 && cl->messageAcknowledge >= cl->netchan.outgoingSequence) {
        Com_DPrintf("Ignored a packet from %s that acknowledges message %i before it was sent\n",
                    cl->name, cl->messageAcknowledge);
        return;
    }

    cl->reliableAcknowledge = MSG_ReadLong(msg);
    /* The original tested only the old end of the window; a number ahead of
       the server's own sequence was accepted. Both ends are checked now. */
    if (!NetHardening_ReliableAckInWindow(cl->reliableSequence, cl->reliableAcknowledge)) {
#if defined(COD2_X64)
        Com_Printf("Out of range reliableAcknowledge message from %s - cl->reliableSequence is %i, reliableAcknowledge is %i\n",
                   cl->name, cl->reliableSequence, cl->reliableAcknowledge);
#endif
        cl->reliableAcknowledge = cl->reliableSequence;
        return;
    }

    /* A router may give the client another port in the middle of a match. The
       original followed any packet with the right channel number, before looking
       at it; it has to be a new one of this connection. */
    if (from.port != cl->netchan.remoteAddress.port) {
        Com_Printf("SV_ReadPackets: fixing up a translated port\n");
        cl->netchan.remoteAddress.port = from.port;
    }

    SV_Netchan_Decode(cl, msg->data + msg->readcount, msg->cursize - msg->readcount);

    if (cl->state == 1)
        return;

    cl->lastPacketTime = svs.time;
    SV_ExecuteClientMessage(cl, msg);
    *(void **)imp_bgs = 0;
}

void SV_FreeClientScriptId(client_t *cl)
{
    Scr_FreeValue(cl->scriptId);
    cl->scriptId = 0;
}

void SV_RunFrame(void)
{
    SV_ResetSkeletonCache();
    G_RunFrame(*(int *)((char *)&svs + 4));
}

void SV_BotUserMove(client_t *cl)
{
#if defined(COD2_X64)
    {
        extern int Sys_DiffBotMove(void);
        if (Sys_DiffBotMove())
            return;
    }
#endif
    usercmd_t nullcmd;
    int clientNum;

    if (!cl->gentity)
        return;

    memset(&nullcmd, 0, sizeof(nullcmd));

    clientNum = (int)(cl - svs.clients);
    nullcmd.weapon = (byte)SV_GameClientNum(clientNum)->weapon;

    if (!G_GetClientArchiveTime(clientNum)) {
        if (randomf() < 0.5f)
            nullcmd.buttons |= 1;

        if (randomf() < 0.5f)
            nullcmd.buttons |= 0x28;

        if (randomf() < 0.33000001311302185f) {
            nullcmd.forwardmove = 127;
        } else if (randomf() < 0.5f) {
            nullcmd.forwardmove = -127;
        }

        if (randomf() < 0.33000001311302185f) {
            nullcmd.rightmove = 127;
        } else if (randomf() < 0.5f) {
            nullcmd.rightmove = -127;
        }

        if (randomf() < 0.33000001311302185f)
            nullcmd.angles[0] = (int)(crandom() * 360.0f);

        if (randomf() < 0.33000001311302185f)
            nullcmd.angles[1] = (int)(crandom() * 360.0f);

        if (randomf() < 0.33000001311302185f)
            nullcmd.angles[2] = (int)(crandom() * 360.0f);
    }

    cl->deltaMessage = cl->netchan.outgoingSequence - 1;
    SV_ClientThink(cl, &nullcmd);
}

void SV_SendServerCommand(client_t *cl, svscmd_type type, const char *fmt, ...)
{
    LargeLocal message_large_local;
    char *message;
    va_list argptr;

    LargeLocal_LargeLocal(&message_large_local, MAX_MSGLEN);
    message = (char *)LargeLocal_GetBuf(&message_large_local);

    va_start(argptr, fmt);
#if defined(COD2_X64)
    vsnprintf(message, MAX_MSGLEN, fmt, argptr);
#else
    vsnprintf(message, 0x4000, fmt, argptr);
#endif
    va_end(argptr);

    if (cl) {
        SV_AddServerCommand(cl, type, message);
        ZN10LargeLocalD1Ev(&message_large_local);
        return;
    }

    if ((com_dedicated)->current.integer && strncmp(message, "print", 5) == 0) {
        const char *src = message;
        int l = 0;

        while (*src && l <= 0x3fc) {
            unsigned char ch = (unsigned char)*src++;

            if (ch == '\n') {
                string_00edae00[l++] = '\\';
                string_00edae00[l++] = 'n';
            } else if (ch != 0x14 && ch != 0x15) {
                string_00edae00[l++] = (char)ch;
            }
        }
        string_00edae00[l] = '\0';
        Com_Printf("broadcast: %s\n", string_00edae00);
    }

    for (cl = svs.clients; cl < svs.clients + sv_maxclients->current.integer; ++cl) {
        if (cl->state > 2)
            SV_AddServerCommand(cl, type, message);
    }

    ZN10LargeLocalD1Ev(&message_large_local);
}

void SV_Frame(int msec)
{
    int frameMsec;
    int i;
    int connectedCount;
    int dvarModifiedFlags;
    int timeout;
    int zombieTimeout;
    client_t *cl;
    char mapname[64];
    struct LegacyHacks *legacyHacks;

    legacyHacks = *(struct LegacyHacks **)imp_legacyHacks;
    if (legacyHacks->sv_killserver) {
#if defined(COD2_X64)
        Com_Shutdown(legacyHacks->sv_killreason[0] ? legacyHacks->sv_killreason : "EXE_SERVERKILLED");
#else
        Com_Shutdown(legacyHacks->sv_killreason);
#endif
        legacyHacks->sv_killserver = 0;
        return;
    }

    if (!(com_sv_running)->current.enabled) {
        return;
    }

    if ((cl_paused)->current.integer) {
        connectedCount = 0;
        cl = svs.clients;

        for (i = 0; i < sv_maxclients->current.integer; ++i, ++cl) {
            if (cl->state >= 2) {
                ++connectedCount;
            }
        }

        if (connectedCount - 1 <= 0) {
            Dvar_SetInt(sv_paused, 1);
            return;
        }

        Dvar_SetInt(sv_paused, 0);
    }

    frameMsec = 1000 / sv_fps->current.integer;
    sv.timeResidual += msec;

    if (frameMsec > sv.timeResidual) {
        return;
    }

#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#if defined(COD2_CODX_147) && COD2_CODX_147
    SV_Cod2xRunScriptKicks();
#endif
#endif

    if (svs.time > 0x70000000) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTTIMEWRAP");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    if (svs.nextSnapshotEntities >= 0x7ffffffe - svs.numSnapshotEntities) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTMISC\x15numSnapshotEntities");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    if (svs.nextCachedSnapshotEntities > 0x7fffbffd) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTMISC\x15nextCachedSnapshotEntities");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    if (svs.nextCachedSnapshotClients > 0x7fffeffd) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTMISC\x15nextCachedSnapshotClients");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    if (svs.nextArchivedSnapshotFrames > 0x7ffffb4d) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTMISC\x15nextArchivedSnapshotFrames");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    if (svs.nextArchivedSnapshotBuffer > 0x7dfffffd) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTMISC\x15nextArchivedSnapshotBuffer");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    if (svs.nextCachedSnapshotFrames > 0x7ffffdfd) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTMISC\x15nextCachedSnapshotFrames");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    if (svs.nextSnapshotClients >= 0x7ffffffe - svs.numSnapshotClients) {
        I_strncpyz(mapname, sv_mapname->current.string, sizeof(mapname));
        Com_Shutdown("EXE_SERVERRESTARTMISC\x15numSnapshotClients");
        Cbuf_AddText(va("map %s\n", mapname));
        return;
    }

    dvarModifiedFlags = dvar_modifiedFlags;
    if (dvarModifiedFlags & 0x404) {
        SV_SetConfigstring(0, Dvar_InfoString(0x404));
        dvar_modifiedFlags &= ~0x404;
        dvarModifiedFlags = dvar_modifiedFlags;
    }

    if (dvarModifiedFlags & 8) {
        SV_SetConfigstring(1, Dvar_InfoString_Big(8));
        dvar_modifiedFlags &= ~8;
        dvarModifiedFlags = dvar_modifiedFlags;
    }

    if (dvarModifiedFlags & 0x100) {
        SV_SetConfig(0x8e, 0x60, 0x100);
        dvar_modifiedFlags &= ~0x100;
    }

    SV_ResetSkeletonCache();

    cl = svs.clients;
    for (i = 0; i < sv_maxclients->current.integer; ++i, ++cl) {
        if (cl->state && cl->netchan.remoteAddress.type == NA_BOT) {
            SV_BotUserMove(cl);
        }
    }

    cl = svs.clients;
    for (i = 0; i < sv_maxclients->current.integer; ++i, ++cl) {
        int pingCount;
        int pingTotal;
        int frameIndex;
        byte *frame;

#if defined(COD2_X64)
        if (cl->state != 4) {
            cl->ping = 999;
            continue;
        }
        if (!cl->gentity) {
            Com_DPrintf("Giving %s a 999 ping - not a gentity\n", cl->name);
#else
        if (cl->state != 4 || !cl->gentity) {
#endif
            cl->ping = 999;
            continue;
        }

        pingCount = 0;
        pingTotal = 0;
        frame = (byte *)cl;

        for (frameIndex = 0; frameIndex < 32; ++frameIndex, frame += 0x26c4) {
            int messageAck = ((client_t *)frame)->frames[0].messageAcked;

            if (messageAck > 0) {
                ++pingCount;
                pingTotal += messageAck - ((client_t *)frame)->frames[0].messageSent;
            }
        }

        if (pingCount) {
            int ping = pingTotal / pingCount;
#if defined(COD2_X64)
            cl->ping = ping;
            if (ping > 999) {
                Com_DPrintf("Giving %s a 999 ping - >999 calculated ping:\n", cl->name);
                cl->ping = 999;
            }
#else
            cl->ping = ping < 1000 ? ping : 999;
#endif
        } else {
#if defined(COD2_X64)
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
            /* CoD2x servers leave this line out. */
#else
            Com_DPrintf("Giving %s a 999 ping - !count:\n", cl->name);
#endif
#endif
            cl->ping = 999;
        }
    }

    do {
        sv.timeResidual -= frameMsec;
        svs.time += frameMsec;

#if !COD2_APPLE_SDK || !defined(DEDICATED)
        CL_FlushDebugData(1);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
        {
            /* The wallbang damage labels outlive the flush. */
            extern void G_Cod2xWallbangLabelsFrame(void);
            G_Cod2xWallbangLabelsFrame();
        }
#endif
#endif
        SV_ResetSkeletonCache();
#if defined(COD2_X64)
        {
            extern void Sys_DiffInputFrame(void);
            Sys_DiffInputFrame();
        }
#endif
        G_RunFrame(svs.time);
        Scr_SetLoading(0);
#if defined(COD2_X64) && COD2_X64
        /* Catch-up can run several simulation ticks in one Com_Frame. Record
           each completed tick; the existing outer hook suppresses duplicates. */
        {
            extern void Sys_StateHashFrame(void);
            Sys_StateHashFrame();
        }
#endif

        if (frameMsec <= sv.timeResidual) {
            SV_ArchiveSnapshot();
        }
    } while (frameMsec <= sv.timeResidual);

    timeout = svs.time - sv_timeout->current.integer * 1000;
    zombieTimeout = svs.time - sv_zombietime->current.integer * 1000;

    cl = svs.clients;
    for (i = 0; i < sv_maxclients->current.integer; ++i, ++cl) {
        if (cl->lastPacketTime > svs.time) {
            cl->lastPacketTime = svs.time;
        }

        /* A test client sends no packets, so it never times out. Once dropped it
           gives its slot back like any other client; the original skipped it here
           too, and the slot of a kicked bot was never free again. */
#if defined(COD2_X64)
        if (cl->bIsTestClient && cl->state != 1) {
#else
        if (*(int *)((byte *)cl + 0x765f4) && cl->state != 1) {
#endif
            continue;
        }

        if (cl->state == 1) {
            if (zombieTimeout > cl->lastPacketTime) {
                Com_DPrintf("Going from CS_ZOMBIE to CS_FREE for %s\n", cl->name);
                cl->state = 0;
                continue;
            }
        } else if (cl->state > 1 && timeout > cl->lastPacketTime) {
            ++cl->timeoutCount;
            if (cl->timeoutCount > 5) {
                SV_DropClient(cl, "EXE_TIMEDOUT");
                cl->state = 0;
            }
            continue;
        }

        cl->timeoutCount = 0;
    }

    SV_SendClientMessages();
    SV_ArchiveSnapshot();
    SV_MasterHeartbeat("COD-2");
    return;
}
