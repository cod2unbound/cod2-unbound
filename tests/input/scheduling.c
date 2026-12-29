#include "common_types.h"
#include "imports.h"
#include "PC/client_mp/cl_demo_control.h"
#include "www_download.h"
#include "cod2_feature_config.h"
#include "PC/client_mp/cl_web_question.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static clientConnection_t clientConnections[1];
static clientConnection_t *clc = clientConnections;
static clientActive_t client;
static clientActive_t *cl = &client;
static clientStatic_t cls;
static LegacyHacks hacks;
static LegacyHacks *legacyHacks = &hacks;
void *imp_clc = &clc, *imp_cl = &cl, *imp_legacyHacks = &legacyHacks;
static byte **clc_ptr = (byte **)&clc;
static byte *uiBytes = (byte *)&hacks;
static byte **download_ui_ptr = &uiBytes;
static int pure, checksum;
static void *bgs;
void *imp_cl_connectedToPureServer = &pure, *imp_fs_checksumFeed = &checksum, *imp_bgs = &bgs;
static dvar_t maxpackets, zero, one;
static const dvar_t *cl_maxpackets = &maxpackets, *cl_showSend = &zero;
static const dvar_t *cl_packetdup = &zero, *cl_nodelta = &zero;
static const dvar_t *com_developer = &zero, *com_sv_running = &one;
static const dvar_t *cl_paused = &zero, *sv_disableClientConsole = &zero;
static const dvar_t *cl_allowDownload = &one;
static refexport_t re;
static int sent, created, canceled, restarted, failed, groups;
static int shortValues[2], shortIndex, longIndex, httpFlags, openFailure, nextRequests;
static int invalidName;
static netadr_t lastLanAddress;
static dlStatus_t downloadStatus;
static char renamed[256];
static const char *missingDownloads;
static int reconnects, starts, startFailure, wwwDone;
static int demoInitExpected, cgameInitializations;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #x); ++failed; } } while (0)

void CL_NextDownload(void);
void CL_ParseWWWDownload(msg_t *msg);
void CL_AddReliableCommand(const char *s)
{ if (!strncmp(s, "nextdl", 6)) ++nextRequests; if (!strcmp(s, "wwwdl done")) ++wwwDone; }
void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void Com_Error(int code, const char *fmt, ...) { (void)code; (void)fmt; abort(); }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }
void I_strncat(char *dest, int size, const char *src) { strncat(dest, src, size - strlen(dest) - 1); }
int Com_sprintf(char *dest, int size, const char *fmt, ...)
{ va_list ap; va_start(ap, fmt); int n = vsnprintf(dest, size, fmt, ap); va_end(ap); return n; }
char *va(const char *fmt, ...)
{ static char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap); return b; }
void MSG_WriteReliableCommandToBuffer(const char *text, char *out, int size) { I_strncpyz(out, text, size); }
void MSG_SetDefaultUserCmd(playerState_t *ps, usercmd_t *cmd) { (void)ps; memset(cmd, 0, sizeof(*cmd)); }
void MSG_Init(msg_t *msg, byte *data, int length)
{ memset(msg, 0, sizeof(*msg)); msg->data = data; msg->maxsize = length; memset(data, 0, length); }
void MSG_WriteByte(msg_t *msg, int value) { msg->data[msg->cursize++] = value; }
void MSG_WriteLong(msg_t *msg, int value) { memcpy(msg->data + msg->cursize, &value, 4); msg->cursize += 4; }
void MSG_WriteBits(msg_t *msg, int value, int bits) { (void)bits; MSG_WriteByte(msg, value); }
void MSG_WriteString(msg_t *msg, const char *s) { int n = (int)strlen(s) + 1; memcpy(msg->data + msg->cursize, s, n); msg->cursize += n; }
int MSG_WriteBitsCompress(byte *from, byte *to, int size) { memcpy(to, from, size); return size; }
int Com_HashKey(char *s, int n) { (void)s; (void)n; return 0; }
void MSG_WriteDeltaUsercmdKey(msg_t *msg, int key, usercmd_t *a, usercmd_t *b)
{ (void)key; (void)a; MSG_WriteLong(msg, b->serverTime); }
void CL_Netchan_Transmit(netchan_t *chan, byte *data, int length)
{ (void)data; (void)length; ++sent; ++chan->outgoingSequence; }
void CL_Netchan_TransmitNextFragment(netchan_t *chan) { (void)chan; abort(); }
usercmd_t CL_CreateCmd(void) { ++created; return (usercmd_t){.serverTime = cls.realtime}; }
qboolean Sys_IsLANAddress(netadr_t address)
{ lastLanAddress = address; return address.type == NA_IP && address.ip[0] == 192; }
void LargeLocal_LargeLocal(LargeLocal *ll, int size) { (void)ll; CHECK(size == MAX_MSGLEN); }
void *LargeLocal_GetBuf(LargeLocal *ll) { static byte buffer[MAX_MSGLEN]; (void)ll; return buffer; }
void ZN10LargeLocalD1Ev(LargeLocal *ll) { (void)ll; }
int MSG_ReadShort(msg_t *msg) { (void)msg; assert(shortIndex < 2); return shortValues[shortIndex++]; }
int MSG_ReadLong(msg_t *msg) { (void)msg; return longIndex++ ? httpFlags : 4; }
char *MSG_ReadString(msg_t *msg) { (void)msg; return "https://example.test/main/map.iwd"; }
void MSG_ReadData(msg_t *msg, void *out, int count) { (void)msg; memset(out, 0x42, count); }
int FS_SV_FOpenFileWrite(const char *path) { CHECK(strstr(path, ".tmp") != NULL); return openFailure ? 0 : 9; }
int FS_Write(const void *data, int length, int file) { (void)data; CHECK(file == 9); return length; }
void FS_FCloseFile(int file) { CHECK(file == 9); }
int FS_SV_Rename(const char *from, const char *to) { CHECK(strstr(from, ".tmp") != NULL); snprintf(renamed, sizeof(renamed), "%s", to); return 1; }
int FS_SameFiles(const char *first, const char *second) { (void)first; (void)second; abort(); }
qboolean NetHardening_ValidDownloadName(const char *name, qboolean allow)
{ (void)name; (void)allow; return !invalidName; }
qboolean NetHardening_ValidUrl(const char *url) { return !strncmp(url, "https://", 8); }
char *FS_ShiftStr(const char *name, int shift) { (void)shift; return (char *)name; }
int FS_CompareIwds(char *out, int size, int download)
{ CHECK(download == 1); I_strncpyz(out, missingDownloads, size); return out[0] != 0; }
void FS_Restart(int feed) { (void)feed; ++restarted; }
#if COD2_FEATURE_WWW_DOWNLOAD
void DL_CancelDownload(void) { ++canceled; }
#endif
char *Dvar_GetString(const char *name) { (void)name; return "/private"; }
void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *out, size_t capacity)
{ snprintf(out, capacity, "%s/%s/%s", base, game, qpath); }
#if COD2_FEATURE_WWW_DOWNLOAD
int DL_BeginDownload(const char *to, const char *url, int debug)
{ (void)debug; CHECK(strstr(to, ".tmp") != NULL); CHECK(strstr(url, "https://") == url); ++starts; downloadStatus = startFailure ? DL_STATUS_IDLE : DL_STATUS_IN_PROGRESS; return !startFailure; }
void DL_DownloadLoop(void) { }
dlStatus_t DL_GetStatus(void) { return downloadStatus; }
int DL_DLIsMotd(void) { return 0; }
#endif
void Sys_OpenURL(const char *url, int active) { (void)url; (void)active; abort(); }
int CL_CheckWebAddress(const char *text, webAddress_t *address) { (void)text; (void)address; abort(); }
void CL_PlainFileName(char *out, int size, const char *name) { (void)out; (void)size; (void)name; abort(); }
void CL_WebQuestionAsk(const webAddress_t *address, const char *file) { (void)address; (void)file; abort(); }
void Cbuf_ExecuteText(int when, const char *text) { CHECK(when == 2 && !strcmp(text, "reconnect\n")); ++reconnects; }
int FS_ReadFile(const char *path, void **buf) { (void)path; (void)buf; return -1; }
void FS_FreeFile(void *buf) { (void)buf; }
void Dvar_SetStringByName(const char *name, const char *value) { (void)name; (void)value; }
int rename(const char *from, const char *to) { (void)from; snprintf(renamed, sizeof(renamed), "%s", to); return 0; }
int remove(const char *path) { (void)path; abort(); }
void FS_CopyFile(char *from, char *to) { (void)from; (void)to; abort(); }
const char *CL_GetConfigString(int index) { CHECK(demoInitExpected && index == 0); return "synthetic"; }
const char *Info_ValueForKey(const char *s, const char *key) { (void)s; CHECK(demoInitExpected); return !strcmp(key, "mapname") ? "mp_toujane" : "dm"; }
void UI_SetMap(const char *map, const char *game) { CHECK(demoInitExpected && !strcmp(map, "mp_toujane") && !strcmp(game, "dm")); }
void SCR_UpdateScreenInternal(void) { CHECK(demoInitExpected); }
void CL_ShutdownCGame(void) { abort(); }
void CL_ShutdownUI(void) { abort(); }
void Com_Restart(void) { CHECK(demoInitExpected); }
void CL_StartHunkUsers(void) { CHECK(demoInitExpected); }
void Dvar_SetInt(const dvar_t *d, int value) { (void)d; (void)value; }
void Dvar_SetBool(const dvar_t *d, unsigned char value) { (void)d; (void)value; }
void CL_InitCGame(void) { CHECK(demoInitExpected); ++cgameInitializations; }
const char *FS_ReferencedIwdPureChecksums(void) { CHECK(demoInitExpected); return ""; }
void Cod2x_Disconnect(void) { }
void Cod2x_DemoClientDisconnect(void) { }
/* The bar and the jumps have tests of their own. */
void CL_DemoBarReset(void) { }
void CL_DemoSeekReset(void) { }
void MatchSummary_Finish(const char *reason) { (void)reason; }
void CL_StopRecord_f(void) { clc->demorecording = 0; }
void SCR_StopCinematic(void) { }
void CL_ClearState(void) { }
void CL_ClearMutedList(void) { }
void SND_DisconnectListener(void) { }
Bool CL_AllLocalClientsDisconnected(void) { return 1; }
/* File state of the selected functions. */
static qboolean recursive;
static char wwwRemoteName[64];
static struct {
    char server[sizeof(cls.servername)];
    char file[sizeof(cls.originalDownloadName)];
    int started;
    int pending;
} wwwRetry;
int FS_DownloadMatchesServer(const char *path, const char *name) { (void)path; (void)name; return 1; }
int FS_ConnectionIwdMounted(void) { return 0; }
int FS_SV_FOpenDownloadWrite(const char *path) { return FS_SV_FOpenFileWrite(path); }
const char *FS_SV_DownloadProblem(const char *path, int size) { (void)path; (void)size; return NULL; }
void FS_SV_RemoveDownload(const char *path) { (void)path; }
void FS_RecordDownload(const char *path) { (void)path; }
void FS_IwdArrived(void) { }
const char *DL_FailureReason(void) { return ""; }
int DL_FailureIsLocal(void) { return 0; }
long long Sys_DiskFreeBytes(const char *path) { (void)path; return -1; }
#if COD2_CODX
const char *Cod2x_ZpamDirectRemote(void) { return ""; }
int Cod2x_ZpamDirectActive(void) { return 0; }
void Cod2x_ZpamDirectEnd(int cancelled) { (void)cancelled; }
int CL_Cod2xDirectDownload(const char *local, const char *remote) { (void)local; (void)remote; return 0; }
#endif
void MacAudio_LogStats(const char *reason, void (*print)(const char *, ...)) { (void)reason; (void)print; }
#if COD2_CODX
static int cl_releaseConnectionIwd;
#endif
#include "scheduling_source.h"

static void reset(connstate_t state)
{
    memset(clc, 0, sizeof(*clc)); memset(cl, 0, sizeof(*cl)); memset(&cls, 0, sizeof(cls));
    memset(&hacks, 0, sizeof(hacks)); memset(&lastLanAddress, 0, sizeof(lastLanAddress));
    clc->state = state; clc->connectTime = -99999; clc->lastPacketSentTime = 1000;
    clc->netchan.outgoingSequence = 1;
    clc->netchan.remoteAddress.type = clc->serverAddress.type = NA_IP;
    clc->netchan.remoteAddress.ip[0] = clc->serverAddress.ip[0] = 8;
    maxpackets.current.integer = 100; one.current.enabled = 1; client.cgameInitialized = 1;
    hacks.cl_running = 1; cls.realtime = 1000;
    sent = created = canceled = restarted = shortIndex = longIndex = openFailure = nextRequests = invalidName = httpFlags = 0;
    renamed[0] = 0; downloadStatus = DL_STATUS_IDLE;
    reconnects = starts = startFailure = wwwDone = 0;
    demoInitExpected = cgameInitializations = 0;
    missingDownloads = "@main/map.iwd@main/map.iwd";
}
static void begin(void)
{
    strcpy(clc->downloadList, missingDownloads);
    strcpy(cls.downloadList, missingDownloads);
    CL_NextDownload();
    CHECK(!strcmp(cls.downloadTempName, "main/map.iwd.tmp"));
}
static void udp(int block, int size)
{
    shortValues[0] = block; shortValues[1] = size; shortIndex = longIndex = 0;
    msg_t msg = {0}; CL_ParseDownload(&msg);
}
static void download_timing(void)
{
    reset(CA_CONNECTED); begin();
    cls.realtime = 1049; CL_SendCmdInternal(); CHECK(sent == 0);
    cls.realtime = 1050; CL_SendCmdInternal(); CHECK(sent == 1 && clc->lastPacketSentTime == 1050);
    cls.realtime = 1099; CL_SendCmdInternal(); CHECK(sent == 1);
    cls.realtime = 1100; CL_SendCmdInternal(); CHECK(sent == 2);
    reset(CA_CONNECTED); strcpy(cls.downloadName, "main/map.iwd");
    cls.realtime = 1050; CL_SendCmdInternal(); CHECK(!sent);
    reset(CA_CONNECTED); strcpy(cls.downloadTempName, "main/map.iwd.tmp");
    cls.realtime = 1050; CL_SendCmdInternal(); CHECK(sent == 1);
}
static void connection_timing(void)
{
    for (int state = CA_CONNECTED; state <= CA_LOADING; ++state) {
        reset(state); cls.realtime = 1999; CL_SendCmdInternal(); CHECK(sent == 0);
        cls.realtime = 2000; CL_SendCmdInternal(); CHECK(sent == 1);
        cls.realtime = 2999; CL_SendCmdInternal(); CHECK(sent == 1);
        cls.realtime = 3000; CL_SendCmdInternal(); CHECK(sent == 2);
    }
}
static void local_gate_order(void)
{
    for (int kind = 0; kind <= 1; ++kind) {
        reset(CA_CONNECTED);
        if (!kind) clc->netchan.remoteAddress.type = clc->serverAddress.type = NA_LOOPBACK;
        else clc->netchan.remoteAddress.ip[0] = clc->serverAddress.ip[0] = 192;
        cls.realtime = 1999; CL_SendCmdInternal(); CHECK(!sent);
        cls.realtime = 2000; CL_SendCmdInternal(); CHECK(sent == 1);
        begin(); cls.realtime = 2049; CL_SendCmdInternal(); CHECK(sent == 1);
        cls.realtime = 2050; CL_SendCmdInternal(); CHECK(sent == 2);
    }
}
static void active_controls(void)
{
    reset(CA_ACTIVE); clc->connectTime = 1000; clc->demowaiting = 1;
    client.outPackets[0].p_realtime = 1000;
    cls.realtime = 1009; CL_SendCmdInternal(); CHECK(!sent && created == 1 && client.cmdNumber == 1);
    cls.realtime = 1010; CL_SendCmdInternal(); CHECK(sent == 1 && created == 2);
    CHECK(client.outPackets[1].p_realtime == 1010 && client.outPackets[1].p_cmdNumber == 2);
    CHECK(clc->lastPacketSentTime == 1010);
}
static void ordinary_controls(void)
{
    reset(CA_ACTIVE); client.outPackets[0].p_realtime = 1000;
    cls.realtime = 1009; CL_SendCmdInternal(); CHECK(!sent && created == 1);
    cls.realtime = 1010; CL_SendCmdInternal(); CHECK(sent == 1 && created == 2);
    reset(CA_ACTIVE); clc->demoplaying = 1; cls.realtime = 5000; CL_SendCmdInternal(); CHECK(!sent && created == 1);
    reset(CA_CINEMATIC); cls.realtime = 5000; CL_SendCmdInternal(); CHECK(!sent && !created);
    reset(CA_LOGO); cls.realtime = 5000; CL_SendCmdInternal(); CHECK(!sent && !created);
}
static void channel_address(void)
{
    reset(CA_ACTIVE); client.outPackets[0].p_realtime = 1000;
    clc->netchan.remoteAddress.ip[0] = 192; cls.realtime = 1001;
    CL_SendCmdInternal(); CHECK(sent == 1 && lastLanAddress.ip[0] == 192);
    reset(CA_ACTIVE); client.outPackets[0].p_realtime = 1000;
    clc->netchan.remoteAddress.type = NA_LOOPBACK; cls.realtime = 1001;
    CL_SendCmdInternal(); CHECK(sent == 1);
}
static void udp_completion(void)
{
    reset(CA_CONNECTED); begin(); udp(0, 4);
    CHECK(nextRequests == 1 && clc->downloadBlock == 1 && cls.downloadTempName[0]);
    udp(1, 0);
    CHECK(!cls.downloadName[0] && !cls.downloadTempName[0]);
    CHECK(!clc->downloadName[0] && !clc->downloadTempName[0]);
    CHECK(!strcmp(renamed, "main/map.iwd") && restarted == 1 && canceled == !!COD2_FEATURE_WWW_DOWNLOAD);
    int before = sent; cls.realtime += 50; CL_SendCmdInternal(); CHECK(sent == before);
}
static void udp_failure_cleanup(void)
{
    reset(CA_CONNECTED); begin(); openFailure = 1; udp(0, 4);
    CHECK(!cls.downloadTempName[0] && canceled == !!COD2_FEATURE_WWW_DOWNLOAD);
#if COD2_FEATURE_NET_HARDENING
    reset(CA_CONNECTED); begin(); invalidName = 1; udp(0, 4);
    CHECK(!cls.downloadName[0] && !cls.downloadTempName[0]);
#endif
}
static void www_completion_and_disconnect(void)
{
#if COD2_FEATURE_WWW_DOWNLOAD
    reset(CA_CONNECTED); begin(); msg_t msg = {0};
    CL_ParseWWWDownload(&msg); CHECK(cls.wwwDlInProgress && cls.downloadTempName[0]);
    downloadStatus = DL_STATUS_DONE; CL_WWWDownload();
    CHECK(!cls.downloadTempName[0] && !cls.wwwDlInProgress && restarted == 1 && canceled == !!COD2_FEATURE_WWW_DOWNLOAD);
    CHECK(!strcmp(renamed, "/private/main/map.iwd"));
    CHECK(!clc->downloadName[0] && !clc->downloadTempName[0]);
#endif
    reset(CA_CONNECTED); begin(); CL_Disconnect();
    CHECK(!cls.downloadTempName[0] && !cls.downloadName[0] && canceled == !!COD2_FEATURE_WWW_DOWNLOAD);
    reset(CA_CONNECTED); begin(); cls.wwwDlDisconnected = 1; cls.wwwDlInProgress = 1;
    CL_Disconnect(); CHECK(cls.downloadTempName[0] && cls.wwwDlDisconnected && !canceled);
    reset(CA_CONNECTED); begin(); cls.wwwDlDisconnected = 1;
    int sequence = clc->reliableSequence;
    CL_DownloadsComplete();
    CHECK(clc->reliableSequence == sequence && restarted == 1 && canceled == !!COD2_FEATURE_WWW_DOWNLOAD);
    CHECK(!cls.wwwDlDisconnected && !cls.downloadTempName[0]);
}
static void init_downloads(void)
{
    com_sv_running = &zero;
    CL_InitDownloads();
    com_sv_running = &one;
}
static void download_initialization(void)
{
    reset(CA_CONNECTED);
    cls.wwwDlDisconnected = cls.wwwDlInProgress = cls.downloadRestart = 1;
    strcpy(cls.downloadName, "stale"); strcpy(cls.originalDownloadName, "stale");
    init_downloads();
    CHECK(canceled == !!COD2_FEATURE_WWW_DOWNLOAD);
    CHECK(!cls.wwwDlDisconnected && !cls.wwwDlInProgress && !cls.originalDownloadName[0]);
    CHECK(!strcmp(cls.downloadName, "main/map.iwd") && cls.downloadRestart);
    CHECK(!cls.downloadList[0]);
    udp(0, 4); udp(1, 0);
    CHECK(restarted == 1 && !cls.downloadRestart);
}
static void detached_download_chain(void)
{
#if COD2_FEATURE_WWW_DOWNLOAD
    for (int remaining = 0; remaining <= 1; ++remaining) {
        reset(CA_CONNECTED);
        if (remaining)
            missingDownloads = "@main/map.iwd@main/map.iwd@main/second.iwd@main/second.iwd";
        init_downloads();
        int cancelBefore = canceled;
        httpFlags = 1; msg_t msg = {0}; CL_ParseWWWDownload(&msg);
        CHECK(starts == 1 && cls.wwwDlInProgress && cls.wwwDlDisconnected);
        CHECK(!strcmp(cls.originalDownloadName, "main/map.iwd"));
        CL_Disconnect();
        CHECK(cls.wwwDlInProgress && cls.wwwDlDisconnected && canceled == cancelBefore);
        CHECK(!strcmp(hacks.cl_downloadName, "main/map.iwd"));
        CHECK(clc->state == CA_DISCONNECTED && !clc->downloadRestart && !clc->downloadList[0]);
        downloadStatus = DL_STATUS_DONE; CL_WWWDownload();
        CHECK(!strcmp(renamed, "/private/main/map.iwd") && reconnects == 1 && !wwwDone);
        CHECK(clc->state == CA_DISCONNECTED);
        /* The reconnect brings a new list, so a second file is not started here. */
        CHECK(starts == 1 && !cls.downloadList[0]);
        CHECK(restarted == 1 && canceled == cancelBefore + 1);
        CHECK(!cls.downloadRestart && !cls.downloadName[0] && !cls.downloadTempName[0]);
        CHECK(!clc->downloadName[0] && !clc->downloadTempName[0]);
        CHECK(!cls.wwwDlInProgress && !cls.wwwDlDisconnected && !hacks.cl_downloadName[0]);
        CHECK(!clc->reliableSequence || strcmp(clc->reliableCommands[clc->reliableSequence & 127], "donedl"));
    }
#endif
}
static void detached_start_failure_control(void)
{
#if COD2_FEATURE_WWW_DOWNLOAD
    reset(CA_CONNECTED); init_downloads();
    int cancelBefore = canceled;
    httpFlags = startFailure = 1; msg_t msg = {0}; CL_ParseWWWDownload(&msg);
    CHECK(starts == 1 && cls.wwwDlDisconnected && !cls.wwwDlInProgress);
    CHECK(!reconnects && canceled == cancelBefore + 1);
#endif
}
static void demo_after_detached_download(void)
{
#if COD2_CODX && COD2_FEATURE_WWW_DOWNLOAD
    for (int failedStart = 0; failedStart <= 1; ++failedStart) {
        reset(CA_CONNECTED); init_downloads();
        httpFlags = 1; startFailure = failedStart;
        msg_t msg = {0}; CL_ParseWWWDownload(&msg);
        CHECK(cls.wwwDlDisconnected && cls.downloadRestart);
        CHECK(cls.wwwDlInProgress == !failedStart);
        CL_Disconnect();
        CHECK(cls.wwwDlDisconnected && cls.downloadRestart);
        /* CL_PlayDemo_f establishes these after its real disconnect. */
        clc->state = CA_CONNECTED; clc->demoplaying = 1;
        demoInitExpected = 1; client.cgameInitialized = 0;
        int cancelBefore = canceled;
        init_downloads();
        CHECK(!restarted && canceled == cancelBefore + 1);
        CHECK(clc->state == CA_LOADING && cgameInitializations == 1);
        CHECK(!cls.downloadRestart && !cls.wwwDlDisconnected && !cls.wwwDlInProgress);
        CHECK(!cls.downloadName[0] && !cls.downloadTempName[0]);
    }
#endif
}
int main(void)
{
#define RUN(f) do { int before = failed; f(); ++groups; printf("%s: %s\n", #f, failed == before ? "PASS" : "FAIL"); } while (0)
    RUN(download_timing); RUN(connection_timing); RUN(local_gate_order); RUN(active_controls);
    RUN(ordinary_controls); RUN(channel_address); RUN(udp_completion); RUN(udp_failure_cleanup); RUN(www_completion_and_disconnect);
    RUN(download_initialization); RUN(detached_download_chain); RUN(detached_start_failure_control); RUN(demo_after_detached_download);
    printf("%d groups, %d failed assertions\n", groups, failed); return failed != 0;
}
