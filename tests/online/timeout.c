#include "common_types.h"
#include "PC/client_mp/cl_demo_control.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

clientConnection_t clientConnections[1];
clientActive_t clients[1];
clientStatic_t cls;
demoControl_t cl_demoControl;
static LegacyHacks hacks;
LegacyHacks *legacyHacks = &hacks;
void *imp_legacyHacks = &legacyHacks;
Bool g_waitingForServer;
static clientActive_t *active = clients;
void *imp_cl = &active;
static int modifiedFlags;
void *imp_dvar_modifiedFlags = &modifiedFlags;
static dvar_t paused, timeout, connectTimeout, ingame, running, hunkUsage;
const dvar_t *cl_paused = &paused, *sv_paused = &paused;
const dvar_t *cl_timeout = &timeout, *cl_connectTimeout = &connectTimeout, *cl_ingame = &ingame;
const dvar_t *com_sv_running = &running, *com_expectedHunkUsage = &hunkUsage;
static int drops;
#if (defined(COD2_X64) || defined(__EMSCRIPTEN__)) && COD2_IS_PATCH_13
const clientConnection_t *clc = clientConnections;
int lastUpdateKeyAuthTime;
static dvar_t lanAuthorize;
const dvar_t *net_lanauthorize = &lanAuthorize;
int Sys_IsLANAddress(netadr_t address) { (void)address; return 1; }
void CL_RequestAuthorization(void) { lastUpdateKeyAuthTime = cls.realtime; }
#endif
#if defined(COD2_CODX) && COD2_CODX
void Cod2x_Frame(int connected, int demo) { (void)connected; (void)demo; }
void Cod2x_DemoClientFrame(void) {}
#endif
void Voice_GetLocalVoiceData(ClientVoicePacket_t *p) { (void)p; }
void Voice_Playback(void) {}
void CL_UpdateColor(void) {}
static int webDownload;
int DL_InProgress(void) { return webDownload; }
void CL_WWWDownload(void) {}
void CL_CheckForResend(void) {}
void CL_SetCGameTime(void) {}
void CL_SendCmd(void) {}
void Dvar_SetBool(const dvar_t *d, unsigned char value) { ((dvar_t *)d)->current.enabled = value; }
void Dvar_SetInt(const dvar_t *d, int value) { ((dvar_t *)d)->current.integer = value; }
void Com_Printf(const char *format, ...) { (void)format; }
static int reconnects, failures;
void Cbuf_AddText(const char *text) { assert(!strcmp(text, "reconnect\n")); ++reconnects; }
void UI_SetMap(const char *map, const char *gametype) { (void)map; (void)gametype; }
void SCR_UpdateScreenInternal(void) {}
void I_strncpyz(char *dest, const char *source, int size) { snprintf(dest, size, "%s", source); }
char *Dvar_InfoString(int flags) { (void)flags; return ""; }
char *va(const char *format, ...) { (void)format; return ""; }
void MSG_WriteReliableCommandToBuffer(const char *text, char *buffer, int size)
{ (void)text; (void)buffer; (void)size; }
void Com_Error(int code, const char *format, ...)
{
    if (code == 1 && !strcmp(format, "Download failure while getting '%s'\n")) {
        ++failures;
        clientConnections[0].state = CA_DISCONNECTED;
        return;
    }
    assert(code == 1 && !strcmp(format, "EXE_ERR_SERVER_TIMEOUT"));
    ++drops;
}
#include "timeout_source.h"
/* Seconds in which the server sends (or, silent, does not), one frame each. */
static void seconds(int count, int sending)
{
    for (int i = 0; i < count; ++i) {
        cls.realtime += 1000;
        if (sending)
            clientConnections[0].lastPacketTime = cls.realtime;
        CL_Frame(8);
    }
}

/* What a join does up to its request for a file. */
static void join(const char *server, const char *file)
{
    memset(clientConnections, 0, sizeof(clientConnections));
    snprintf(cls.servername, sizeof(cls.servername), "%s", server);
    clientConnections[0].state = CA_CONNECTING;
    seconds(1, 1);
    clientConnections[0].state = CA_CONNECTED;
    snprintf(clientConnections[0].downloadName, sizeof(clientConnections[0].downloadName), "%s", file);
    hacks.cl_downloadTime = cls.realtime;
}

static void leave(void)
{
    clientConnections[0].state = CA_DISCONNECTED;
    clientConnections[0].downloadName[0] = 0;
    seconds(1, 0);
}

static void test_file_request(void)
{
    const int before = drops;
    reconnects = 0;

    /* Never answered: one reconnect after 15 s, then the error, and no more. */
    join("a", "main/x.iwd");
    seconds(15, 1);
    assert(!reconnects);
    seconds(2, 1);
    assert(reconnects == 1 && !failures);
    join("a", "main/x.iwd");
    seconds(15, 1);
    assert(reconnects == 1 && !failures);
    seconds(2, 1);
    assert(reconnects == 1 && failures == 1);
    seconds(40, 1);
    assert(reconnects == 1 && failures == 1);

    /* The player joins again by hand: a fresh retry. Leaving ends the wait. */
    join("a", "main/x.iwd");
    seconds(17, 1);
    assert(reconnects == 2 && failures == 1);
    leave();
    join("a", "main/x.iwd");
    seconds(10, 1);
    leave();
    seconds(40, 1);
    assert(reconnects == 2 && failures == 1);

    /* An answer after 14 s, then a transfer that takes long. */
    join("a", "main/x.iwd");
    seconds(14, 1);
    clientConnections[0].downloadBlock = 1;
    seconds(60, 1);
    assert(reconnects == 2 && failures == 1);

    /* A web transfer is not a request to the server; the request after it is. */
    join("a", "main/x.iwd");
    webDownload = 1;
    seconds(60, 1);
    webDownload = 0;
    hacks.cl_downloadTime = cls.realtime;
    seconds(15, 1);
    assert(reconnects == 2);
    seconds(2, 1);
    assert(reconnects == 3 && failures == 1);

    /* The next file of the same join has its own retry. */
    join("a", "main/y.iwd");
    seconds(17, 1);
    assert(reconnects == 4 && failures == 1);

    /* A silent server has the ordinary timeout only. */
    leave();
    join("a", "main/x.iwd");
    seconds(29, 0);
    assert(reconnects == 4 && failures == 1 && drops == before);

    /* A gap in what the server sends stops the count after three seconds and does
       not start it again: 7 of each 9 seconds here count. */
    leave();
    join("a", "main/x.iwd");
    for (int i = 0; i < 2; ++i) {
        seconds(4, 1);
        seconds(5, 0);
    }
    assert(reconnects == 4);
    seconds(4, 1);
    assert(reconnects == 5 && failures == 1 && drops == before);

    /* In the game: nothing to wait for. */
    clientConnections[0].state = CA_ACTIVE;
    seconds(40, 1);
    assert(reconnects == 5 && failures == 1 && drops == before);
    puts("online: an unanswered file request reconnects once, then ends with an error; "
         "slow answers, transfers, silence and leaving do not");
}

int main(void)
{
    hacks.cl_running = 1;
    timeout.current.value = 30;
    connectTimeout.current.value = 30;
    clientConnections[0].state = CA_ACTIVE;
    clientConnections[0].connectTime = 1000;
    clientConnections[0].lastPacketTime = 99000;
    cls.realtime = 100000;
    for (int i = 0; i < 10; ++i)
        CL_Frame(8);
    assert(drops == 0 && clients[0].timeoutcount == 0);
    clientConnections[0].lastPacketTime = 1000;
    for (int i = 0; i < 6; ++i)
        CL_Frame(8);
    assert(drops == 1);
    puts("online: active timeout follows received packets and still detects silence");

    /* A notice, then server packets without a game state: reconnect after 15 s
       of traffic, never through the 30 s drop. */
    clientConnections[0].state = CA_ACTIVE;
    CL_SetupForNewServerMap("mp_carentan", "sd");
    clientConnections[0].state = CA_CONNECTED;
    for (int i = 0; i < 14; ++i) {
        cls.realtime += 1000;
        clientConnections[0].lastPacketTime = cls.realtime;
        CL_Frame(8);
    }
    assert(reconnects == 0 && drops == 1);
    hacks.cl_downloadCount = 2048; /* a download moving on is progress */
    cls.realtime += 1000;
    clientConnections[0].lastPacketTime = cls.realtime;
    CL_Frame(8);
    for (int i = 0; i < 15; ++i) {
        cls.realtime += 1000;
        clientConnections[0].lastPacketTime = cls.realtime;
        CL_Frame(8);
    }
    assert(reconnects == 0);
    cls.realtime += 1000;
    clientConnections[0].lastPacketTime = cls.realtime;
    CL_Frame(8);
    assert(reconnects == 1 && drops == 1 && "packets without map progress must reconnect");
    for (int i = 0; i < 40; ++i) {
        cls.realtime += 1000;
        clientConnections[0].lastPacketTime = cls.realtime;
        CL_Frame(8);
    }
    assert(reconnects == 1 && drops == 1 && "one reconnect per notice");

    /* A server still loading the map is silent: no reconnect while silent. */
    clientConnections[0].state = CA_ACTIVE;
    CL_SetupForNewServerMap("mp_toujane", "sd");
    clientConnections[0].state = CA_CONNECTED;
    clientConnections[0].lastPacketTime = cls.realtime;
    for (int i = 0; i < 20; ++i) {
        cls.realtime += 1000;
        CL_Frame(8);
    }
    assert(reconnects == 1 && drops == 1);
    /* The game state arrives (new feed), the map loads, the client enters it. */
    clientConnections[0].checksumFeed = 7;
    clientConnections[0].state = CA_PRIMED;
    clientConnections[0].lastPacketTime = cls.realtime;
    CL_Frame(8);
    clientConnections[0].state = CA_ACTIVE;
    CL_Frame(8);
    for (int i = 0; i < 40; ++i) {
        cls.realtime += 1000;
        clientConnections[0].lastPacketTime = cls.realtime;
        CL_Frame(8);
    }
    assert(reconnects == 1 && drops == 1);
    puts("online: a stalled map change reconnects once; silence, downloads and a game state do not");

    clientConnections[0].state = CA_CONNECTING;
    clientConnections[0].lastPacketTime = cls.realtime - 1000;
    CL_Frame(8);
    assert(drops == 1);
    clientConnections[0].lastPacketTime = 1000;
    CL_Frame(8);
    assert(drops == 2);
    puts("online: active and connecting timeouts follow received packets and still detect silence");

    test_file_request();

    const int before = drops;
    clientConnections[0] = (clientConnection_t){ .state = CA_ACTIVE, .demoplaying = 1 };
    cl_demoControl.active = 1;
    cl_demoControl.paused = 1;
    seconds(40, 0);
    assert(drops == before && clients[0].timeoutcount == 0);
    clientConnections[0].demoplaying = 0;
    seconds(6, 0);
    assert(drops == before + 1);
    puts("online: a paused recording ignores packet silence; a live session still times out");
    return 0;
}
