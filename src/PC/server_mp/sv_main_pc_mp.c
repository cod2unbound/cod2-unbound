#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/net_hardening.h"
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#include "cod2x_udp_operations.h"
#include "cod2x_server.h"
#endif
#include <stddef.h>
#include <string.h>
/* dvar globals */
extern const dvar_t *com_dedicated;
extern const dvar_t *rcon_password;
extern serverStatic_t svs;

extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t adr, const char *data);
extern const char *NET_AdrToString(netadr_t a);
extern qboolean NET_StringToAdr(const char *s, netadr_t *a);
extern int Com_Milliseconds(void);
extern char *SV_Cmd_Argv(int arg);
extern int SV_Cmd_Argc(void);
extern void SV_Cmd_ExecuteString(const char *text);
extern void Com_BeginRedirect(char *buffer, int buffersize, void (*flush)(char *));
extern void Com_EndRedirect(void);
extern int Com_AddToString(const char *add, char *msg, int len, int maxlen, qboolean mayAddQuotes);
extern const char *va(const char *fmt, ...);
extern void SVC_Status(netadr_t from);
extern void SVC_GameCompleteStatus(netadr_t from);
#if defined(COD2_X64)
extern void LargeLocal_LargeLocal(const LargeLocal *self, int size);
extern void *LargeLocal_GetBuf(const LargeLocal *self);
extern void ZN10LargeLocalD1Ev(LargeLocal *self);
#endif

extern byte svs_ptr[];
extern const dvar_t *sv_dedicated_dvar;
extern const dvar_t *rcon_password_dvar;

#define SVS_TIME_OFF ((int)offsetof(serverStatic_t, time))
#define SVS_NEXTHEARTBEATTIME_OFF ((int)offsetof(serverStatic_t, nextHeartbeatTime))
#define SVS_NEXTSTATUSRESPTIME_OFF ((int)offsetof(serverStatic_t, nextStatusResponseTime))
#define SVS_REDIRECTADDR_OFF ((int)offsetof(serverStatic_t, redirectAddress))

static int lasttime;
static netadr_t adr;

void SV_FlushRedirect(char *outputbuf);
void SVC_RemoteCommand(struct netadr_t from, msg_t *msg);
void SV_MatchEnd(void);
const netadr_t *SV_MasterAddress(void);
void SV_MasterGameCompleteStatus(void);
void SV_MasterHeartbeat(const char *hbname);
void SV_MasterShutdown(void);

void SV_FlushRedirect(char *outputbuf)
{
    char buf[0x514];
    int len;
    char *ptr;
    char c;
    netadr_t addr;

    len = strlen(outputbuf);

    if (len > 0x50e) {
        ptr = outputbuf;
        while (len > 0x50e) {
            c = ptr[0x50e];
            ptr[0x50e] = '\0';

            Com_sprintf(buf, 0x514, "print\n%s", ptr);
            addr = *(netadr_t *)((byte *)&svs + SVS_REDIRECTADDR_OFF);
            NET_OutOfBandPrint(NS_SERVER, addr, buf);

            len -= 0x50e;
            ptr[0x50e] = c;
            ptr += 0x50e;
        }
        outputbuf = ptr;
    }

    Com_sprintf(buf, 0x514, "print\n%s", outputbuf);
    addr = *(netadr_t *)((byte *)&svs + SVS_REDIRECTADDR_OFF);
    NET_OutOfBandPrint(NS_SERVER, addr, buf);
}

void SVC_RemoteCommand(struct netadr_t from, msg_t *msg)
{
#if defined(COD2_X64)
    LargeLocal output_large_local;
    char *sv_outputbuf;
#else
    char sv_outputbuf[0x3ff0];
#endif
    char remaining[0x400];
    char *password;
    char *cmd;
    int valid;
    int time;
    int i;
    int len;
    netadr_t addr;
    const dvar_t *rcon_dvar;

#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    if (!SV_Cod2xUdpAllow(from, COD2X_UDP_RCON, "SVC_RemoteCommand"))
        return;
#endif
#if defined(COD2_X64)
    LargeLocal_LargeLocal(&output_large_local, 0x1fff0);
    sv_outputbuf = (char *)LargeLocal_GetBuf(&output_large_local);
#endif
    time = Com_Milliseconds();

    if (lasttime != 0 && (time - lasttime) <= 499) {
#if defined(COD2_X64)
        ZN10LargeLocalD1Ev(&output_large_local);
#endif
        return;
    }

    lasttime = time;

    password = SV_Cmd_Argv(1);

    rcon_dvar = rcon_password;
    /* strcmp stops at the first differing byte, so its timing tells an
       attacker how much of a guess was right. */
    if (NetHardening_PasswordMatches(password, rcon_dvar->current.string)) {

        cmd = SV_Cmd_Argv(2);
        Com_Printf("Rcon from %s:\n%s\n", NET_AdrToString(from), cmd);
        valid = 1;
    } else {

        cmd = SV_Cmd_Argv(2);
        Com_Printf("Bad rcon from %s:\n%s\n", NET_AdrToString(from), cmd);
        valid = 0;
    }

    *(netadr_t *)((byte *)&svs + SVS_REDIRECTADDR_OFF) = from;

#if defined(COD2_X64)
    Com_BeginRedirect(sv_outputbuf, 0x1fff0, SV_FlushRedirect);
#else
    Com_BeginRedirect(sv_outputbuf, 0x3ff0, SV_FlushRedirect);
#endif

    rcon_dvar = rcon_password;
    if (rcon_dvar->current.string[0] == '\0') {

        Com_Printf("The server must set 'rcon_password' for clients to use 'rcon'.\n");
        Com_EndRedirect();
#if defined(COD2_X64)
        ZN10LargeLocalD1Ev(&output_large_local);
#endif
        return;
    }

    if (valid == 0) {
        if (password[0] != '\0') {
            Com_Printf("Invalid password.\n");
        } else {
            Com_Printf("You must log in with 'rcon login <password>' before using 'rcon'.\n");
        }
        Com_EndRedirect();
#if defined(COD2_X64)
        ZN10LargeLocalD1Ev(&output_large_local);
#endif
        return;
    }

    len = 0;
    for (i = 2; i < SV_Cmd_Argc(); i++) {
        len = Com_AddToString(SV_Cmd_Argv(i), remaining, len, 0x400, 1);
        len = Com_AddToString(" ", remaining, len, 0x400, 0);
    }

    if (len > 0x3ff) {
        Com_EndRedirect();
#if defined(COD2_X64)
        ZN10LargeLocalD1Ev(&output_large_local);
#endif
        return;
    }

    remaining[len] = '\0';
    SV_Cmd_ExecuteString(remaining);

    Com_EndRedirect();
#if defined(COD2_X64)
    ZN10LargeLocalD1Ev(&output_large_local);
#endif
}

void SV_MatchEnd(void)
{

}

const netadr_t *SV_MasterAddress(void)
{
#if defined(COD2_X64) && COD2_X64
    static const netadr_t unlisted = { .type = NA_BAD };
    /* Query and challenge handlers also call this, outside the heartbeat. */
    if (com_dedicated && com_dedicated->current.integer == 1)
        return &unlisted;
#endif
    if (adr.type == NA_BOT) {
        Com_Printf("Resolving %s\n", "cod2master.activision.com");

        if (!NET_StringToAdr("cod2master.activision.com", &adr)) {
            Com_Printf("Couldn't resolve address: cod2master.activision.com\n");
            return &adr;
        }

        adr.port = (unsigned short)((20710 >> 8) | (20710 << 8));

        Com_Printf("cod2master.activision.com resolved to %i.%i.%i.%i:%i\n",
                   adr.ip[0], adr.ip[1], adr.ip[2], adr.ip[3], 20710);
    }

    return &adr;
}

void SV_MasterGameCompleteStatus(void)
{
    /* A CoD2x server sends this to Activision only, so it takes the stock path. */
#if COD2_APPLE_SDK && defined(DEDICATED) && !(defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX)
    extern void MacServer_MasterGameCompleteStatus(void);
    MacServer_MasterGameCompleteStatus();
#else
    const dvar_t *dedicated;
    const netadr_t *master;
    netadr_t addr;

    dedicated = com_dedicated;
    if (!dedicated || dedicated->current.integer != 2) {
        return;
    }

    master = SV_MasterAddress();
    if (master->type == NA_BAD) {
        return;
    }

#if defined(COD2_X64)
    Com_Printf("Sending gameCompleteStatus to cod2master.activision.com\n");
#else
    Com_Printf("Sending gameCompleteStatus to master server\n");
#endif

    addr = *master;
    SVC_GameCompleteStatus(addr);
#endif
}

void SV_MasterHeartbeat(const char *hbname)
{
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    SV_Cod2xMasterHeartbeat(hbname);
#elif COD2_APPLE_SDK && defined(DEDICATED)
    extern void MacServer_MasterHeartbeat(const char *);
    MacServer_MasterHeartbeat(hbname);
#else
    const dvar_t *dedicated;
    byte *svs;
    const netadr_t *master;
    netadr_t addr;
    int time;

    svs = (byte *)imp_svs;

#if defined(COD2_X64)
    dedicated = com_dedicated;
#else
    dedicated = sv_dedicated_dvar;
#endif
    if (!dedicated || dedicated->current.integer != 2) {
        return;
    }

    time = *(int *)(svs + SVS_TIME_OFF);

#if defined(COD2_X64)
    if (time >= *(int *)(svs + SVS_NEXTHEARTBEATTIME_OFF)) {
#else
    if (time < *(int *)(svs + SVS_NEXTHEARTBEATTIME_OFF)) {
#endif

        *(int *)(svs + SVS_NEXTHEARTBEATTIME_OFF) = time + 180000;

        master = SV_MasterAddress();
        if (master->type == NA_BAD) {

            time = *(int *)(svs + SVS_TIME_OFF);
        } else {
#if defined(COD2_X64)
            Com_Printf("Sending heartbeat to cod2master.activision.com\n");
#else
            Com_Printf("Sending heartbeat to master server\n");
#endif
            addr = *master;
            NET_OutOfBandPrint(NS_SERVER, addr, va("heartbeat %s\n", hbname));
            time = *(int *)(svs + SVS_TIME_OFF);
        }
    }

    if (time < *(int *)(svs + SVS_NEXTSTATUSRESPTIME_OFF)) {
        return;
    }

    *(int *)(svs + SVS_NEXTSTATUSRESPTIME_OFF) = time + 600000;

    master = SV_MasterAddress();
    if (master->type == NA_BAD) {
        return;
    }

    addr = *master;
    SVC_Status(addr);
#endif
}

void SV_MasterShutdown(void)
{

    *(int *)((byte *)&svs + SVS_NEXTHEARTBEATTIME_OFF) = (int)0x80000000;

    SV_MasterHeartbeat("flatline");
}
