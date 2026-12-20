#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

clientConnection_t clientConnections[1];
clientActive_t clients[1];
clientStatic_t cls;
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
int DL_InProgress(void) { return 0; }
void CL_WWWDownload(void) {}
void CL_CheckForResend(void) {}
void CL_SetCGameTime(void) {}
void CL_SendCmd(void) {}
void Dvar_SetBool(const dvar_t *d, unsigned char value) { ((dvar_t *)d)->current.enabled = value; }
void Dvar_SetInt(const dvar_t *d, int value) { ((dvar_t *)d)->current.integer = value; }
void Com_Printf(const char *format, ...) { (void)format; }
static int reconnects;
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
    assert(code == 1 && !strcmp(format, "EXE_ERR_SERVER_TIMEOUT"));
    ++drops;
}
#include "timeout_source.h"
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
    return 0;
}
