/* Run the game's direct download parser against the dedicated server's
 * 2 KiB block sequence. Only temporary files, no sockets or game archives. */
#include <assert.h>
#define COD2_OSPATH 1024
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/PC/client_mp/cl_web_address.h"
#define COD2_IS_PATCH_13 1
#define COD2_HOSTED 1
#define COD2_FEATURE_WWW_DOWNLOAD 1
#define COD2_RECONCILED 1
typedef unsigned char byte;
enum { CA_DISCONNECTED = 0, CA_CONNECTED = 5, CA_ACTIVE = 8 };
static int fileRequest, downloadDoneSequence, waitingForNextDownload, waitingForDownloadState;
static unsigned downloadStateStart, downloadCheckedCommand;
static int downloadRoundRestarted;
static int downloadChecksumFeed;
typedef struct {
    int downloadSize, downloadFlags;
    int realtime, downloadRestart, wwwDlDisconnected, wwwDlInProgress;
    char downloadName[64], downloadTempName[64], servername[256], originalDownloadName[64], downloadList[128];
} clientStatic_t;
typedef struct { int overflowed, readcount, cursize, maxsize; byte *data; } msg_t;
typedef struct {
    int state, checksumFeed, reliableSequence, reliableAcknowledge, serverCommandSequence, serverMessageSequence, lastPacketTime;
    char serverCommands[128][16];
    struct { int dropped; } netchan;
    int download, downloadBlock, downloadCount, downloadSize, wwwDlInProgress, demoplaying;
    char downloadTempName[32], downloadName[32];
} clientConnection_t;
typedef struct { struct { int valid, messageNum; } snap; } clientActive_t;
typedef struct { int pad[4], cl_downloadSize, cl_downloadCount, cl_downloadTime, tail; } LegacyHacks;
typedef byte LargeLocal;
static clientConnection_t conn, *client = &conn;
static clientStatic_t cls;
enum { DL_STATUS_CANCELLED, DL_STATUS_FAILED };
static int archive_error, download_status;
static clientConnection_t **clc_ptr = &client;
static LegacyHacks ui;
static byte *uiBase = (byte *)&ui, **download_ui_ptr = &uiBase;
static int redirects, completed, written;
static char command[64], previous[64], formatted[64];
static byte payload[2048];
#define LargeLocal_LargeLocal(p,n) ((void)(p))
#define LargeLocal_GetBuf(p) payload
#define ZN10LargeLocalD1Ev(p) ((void)(p))
#define MSG_ReadString(msg) (++redirects, "http:/main/test.iwd")
#define Dvar_GetString(name) ""
#define DL_CancelDownload() ((void)0)
#define Sys_OpenURL(url, mode) abort()
#define FS_BuildOSPath(home, name, extra, path, capacity) abort()
#define DL_BeginDownload(path, url, debug) (abort(), 0)
#define MSG_ReadData(msg,data,n) (assert((n) <= 2048), (msg)->readcount += (n))
#define Com_Printf(...) ((void)0)
#define Com_DPrintf(...) ((void)0)
#define Com_Error(...) abort()
#define CL_AddReliableCommand(s) (strcpy(previous,command), strcpy(command,s))
#define va(...) (snprintf(formatted,sizeof formatted,__VA_ARGS__),formatted)
#define FS_SV_FOpenDownloadWrite(s) 1
#define FS_SV_RemoveDownload(s) abort()
#define FS_SV_DownloadProblem(s,n) (abort(), "unexpected native download")
#define FS_RecordDownload(s) abort()
#define FS_IwdArrived() abort()
#define FS_FCloseFile(n) abort()
#define FS_SV_Rename(a,b) (abort(), 0)
/* No case here asks the player to open a web page. */
#define CL_CheckWebAddress(text, page) (abort(), 0)
#define CL_PlainFileName(out, size, name) abort()
#define CL_WebQuestionAsk(page, file) abort()
#define CL_WritePacket() ((void)0)
#define I_strncpyz(to, from, size) snprintf(to, size, "%s", from)
#define CL_ClearStaticDownload() (cls.wwwDlDisconnected = cls.wwwDlInProgress = 0)
#define Cbuf_ExecuteText(mode, text) (assert((mode) == 2), strcpy(command, text))
#define CL_NextDownload() (++completed)
static int answers;
void Host_FileAnswered(const clientConnection_t *c) { assert(c == &conn); ++answers; }
static int CL_SaveDownloadBlock(clientConnection_t *c, const byte *data, int n)
{
    assert(n >= 0 && n <= 2048 && data == payload);
    written += n;
    if (!n) c->download = 0;
    return 1;
}
#include "download_blocks_source.h"

static void deliver(int block, int count, int total)
{
    /* Only the first block carries the total, even after the wire number wraps. */
    _Alignas(4) byte bytes[2060] = {0};
    msg_t msg = {.maxsize = sizeof bytes - 2, .data = bytes + 2};
    MSG_WriteShort(&msg, block);
    if (!block) {
        memcpy(msg.data + 2, &total, 4);
        msg.cursize += 4;
    }
    MSG_WriteShort(&msg, count);
    msg.cursize += count;
    command[0] = 0;
    answers = 0;
    CL_ParseDownload(&msg);
    assert(answers == 1); /* What the player said meanwhile may leave now. */
    assert(!msg.overflowed && msg.readcount == msg.cursize);
}

static void transfer(int total)
{
    memset(&conn, 0, sizeof conn);
    memset(&ui, 0, sizeof ui);
    strcpy(conn.downloadTempName, "main/test.iwd.tmp");
    strcpy(conn.downloadName, "main/test.iwd");
    completed = written = 0;
    for (int i = 0, left = total; ; ++i) {
        char expected[64];
        int n = left < 2048 ? left : 2048;
        if (i && (i % 32768 == 0 || i % 32768 == 32767) && left > 2048) {
            deliver(i - 1, 2048, total);
            assert(!command[0] && written == total - left);
            deliver(i + 1, 2048, total);
            snprintf(expected, sizeof expected, "retransdl %d", i);
            assert(!strcmp(command, expected) && written == total - left);
        }
        deliver(i, n, total);
        snprintf(expected, sizeof expected, "nextdl %d", i);
        if (strcmp(command, expected)) {
            fprintf(stderr, "block %d expected %s, got '%s' after %d bytes\n", i, expected, command, written);
            exit(1);
        }
        left -= n;
        assert(conn.downloadSize == total && written == total - left && conn.downloadCount == written);
        assert(ui.cl_downloadCount == written && redirects == 1);
        if (!n) break;
    }
    assert(completed == 1 && written == total && !conn.download);
    printf("PASS %d bytes, %d acknowledgements\n", total, conn.downloadBlock);
}

static void check_game_state_retry(void)
{
    clientConnection_t client = {.state = CA_CONNECTED, .netchan = {.dropped = 1}};
    assert(!Host_RetryDownloadGameState(&client));
    downloadDoneSequence = 12;
    client.reliableAcknowledge = 11;
    assert(!Host_RetryDownloadGameState(&client)); /* still waiting for the server */
    client.reliableAcknowledge = 12;
    assert(Host_RetryDownloadGameState(&client));
    assert(!Host_RetryDownloadGameState(&client)); /* never request a third copy */

    downloadDoneSequence = 13;
    client.reliableAcknowledge = 13;
    client.netchan.dropped = 0;
    assert(!Host_RetryDownloadGameState(&client));
    client.netchan.dropped = 1;
    assert(!Host_RetryDownloadGameState(&client)); /* unrelated later gap */

    downloadDoneSequence = 14;
    client.reliableAcknowledge = 14;
    client.state = CA_ACTIVE;
    assert(!Host_RetryDownloadGameState(&client));
    puts("PASS post-download gamestate retry");
}

static void check_map_change_at_completion(void)
{
    clientStatic_t state = {0};
    clientConnection_t c = {.state = CA_CONNECTED, .checksumFeed = 42, .reliableAcknowledge = 10};
    Host_WatchDownloadRequest(&state, &c);
    downloadDoneSequence = 11;
    assert(!Host_WaitForDownloadAck(&c));
    waitingForDownloadState = 1;
    downloadStateStart = 100;
    /* SV_DoneDownload_f sends the reply before recording command 11. */
    assert(!Host_WaitForDownloadAck(&c));
    c.reliableAcknowledge = 9;
    assert(Host_WaitForDownloadAck(&c));
    c.reliableAcknowledge = 10;
    c.checksumFeed = 43; /* New map before donedl reached the server. */
    assert(Host_WaitForDownloadAck(&c));
    assert(!Host_RetryDownloadGameState(&c));
    assert(Host_WaitForDownloadAck(&c));
    c.state = CA_ACTIVE;
    assert(!Host_WaitForDownloadAck(&c));
    c.state = CA_CONNECTED;
    c.reliableAcknowledge = 11;
    assert(!Host_WaitForDownloadAck(&c));
    c.reliableAcknowledge = 12;
    assert(!Host_WaitForDownloadAck(&c));
    c.reliableAcknowledge = 10;
    assert(Host_DownloadStateExpired(&c, NULL, 15100));
    assert(!Host_WaitForDownloadAck(&c));
    downloadDoneSequence = 0;
    puts("PASS map change before download acknowledgement");
}

static void check_state_timeout(void)
{
    clientConnection_t c = {.state = CA_CONNECTED};
    assert(!Host_DownloadStateExpired(&c, NULL, 20000));
    downloadStateStart = 0u - 5000u;
    waitingForDownloadState = 1;
    assert(!Host_DownloadStateExpired(&c, NULL, 9999));
    assert(Host_DownloadStateExpired(&c, NULL, 10000));
    assert(!Host_DownloadStateExpired(&c, NULL, 30000));

    waitingForDownloadState = 1;
    c.state = CA_ACTIVE;
    assert(!Host_DownloadStateExpired(&c, NULL, 10000));
    c.state = CA_CONNECTED;
    assert(!Host_DownloadStateExpired(&c, NULL, 30000));
    puts("PASS missing game state after download");
}

static void check_round_restart(void)
{
    clientStatic_t s = {0};
    clientConnection_t c = {.state = CA_CONNECTED, .serverCommandSequence = 127};
    clientActive_t active = {.snap = {.valid = 1, .messageNum = 32}};
    c.serverMessageSequence = 32;
    c.lastPacketTime = 3070;
    strcpy(c.serverCommands[127], "B");
    Host_WatchDownloadRequest(&s, &c);
    s.downloadRestart = 1;
    c.serverCommandSequence++;
    strcpy(c.serverCommands[0], "notice");
    Host_TrackDownloadCommands(&c);
    Host_WatchDownloadRequest(&s, &c);
    downloadStateStart = 100;
    downloadDoneSequence = 12;
    waitingForDownloadState = 1;
    assert(!Host_DownloadStateExpired(&c, &active, 3100)); /* old restart, unrelated command */
    strcpy(c.serverCommands[++c.serverCommandSequence & 127], "n");
    Host_TrackDownloadCommands(&c);
    assert(!Host_DownloadStateExpired(&c, NULL, 3100)); /* no live snapshot */
    active.snap.messageNum = 31;
    assert(!Host_DownloadStateExpired(&c, &active, 3100));
    active.snap.messageNum = 32;
    assert(!Host_DownloadStateExpired(&c, &active, 4070)); /* stale */
    assert(!Host_DownloadStateExpired(&c, &active, 3099));
    assert(Host_DownloadStateExpired(&c, &active, 3100));
    assert(!Host_DownloadStateExpired(&c, &active, 3101)); /* only once */
    waitingForDownloadState = 1;
    downloadDoneSequence = 0;
    assert(!Host_DownloadStateExpired(&c, &active, 3100)); /* acknowledged */
    downloadDoneSequence = 13;
    assert(Host_DownloadStateExpired(&c, &active, 3100));
    downloadDoneSequence = 0;
    puts("PASS round restart while downloading");
}

static void check_long_download_restart(void)
{
    clientStatic_t s = {0};
    clientConnection_t c = {.state = CA_CONNECTED, .lastPacketTime = 3050, .serverMessageSequence = 42};
    clientActive_t active = {.snap = {.valid = 1, .messageNum = 42}};
    Host_WatchDownloadRequest(&s, &c);
    s.downloadRestart = 1;
    strcpy(c.serverCommands[++c.serverCommandSequence], "B");
    Host_TrackDownloadCommands(&c);
    assert(downloadRoundRestarted);
    for (int i = 0; i < 140; ++i) {
        strcpy(c.serverCommands[++c.serverCommandSequence & 127], "notice");
        Host_TrackDownloadCommands(&c);
    }
    Host_WatchDownloadRequest(&s, &c); /* same batch, another file */
    downloadStateStart = 100;
    downloadDoneSequence = 12;
    waitingForDownloadState = 1;
    assert(Host_DownloadStateExpired(&c, &active, 3100));

    s.downloadRestart = 0;
    Host_WatchDownloadRequest(&s, &c); /* a new batch must wait normally */
    waitingForDownloadState = 1;
    assert(!Host_DownloadStateExpired(&c, &active, 3100));
    assert(Host_DownloadStateExpired(&c, &active, 15100));
    downloadDoneSequence = 0;
    puts("PASS round restart survives command history rollover for one download batch");
}

static void check_next_after_restart(void)
{
    clientConnection_t c = {.state = CA_CONNECTED, .downloadName = "next.iwd",
                            .reliableSequence = 10, .serverMessageSequence = 42, .lastPacketTime = 3050};
    clientStatic_t s = {.downloadName = "next.iwd", .realtime = 3100};
    clientActive_t active = {.snap = {.valid = 1, .messageNum = 42}};
    LegacyHacks u = {.cl_downloadTime = 100};

    Host_WatchDownloadRequest(&s, &c);
    s.downloadRestart = 1;
    strcpy(c.serverCommands[++c.serverCommandSequence], "B");
    Host_TrackDownloadCommands(&c);
    assert(!Host_DownloadRequestExpired(&c, &s, &u, &active)); /* first file */
    ++c.reliableSequence;
    Host_WatchDownloadRequest(&s, &c);
    c.reliableAcknowledge = 10;
    --s.realtime;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, &active));
    ++s.realtime;
    active.snap.valid = 0;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, &active));
    active.snap.valid = 1;
    assert(Host_DownloadRequestExpired(&c, &s, &u, &active)); /* unacknowledged second file */
    assert(!Host_DownloadRequestExpired(&c, &s, &u, &active));
    Host_WatchDownloadRequest(&s, &c);
    c.reliableAcknowledge = 11;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, &active));
    s.realtime = 15100;
    assert(Host_DownloadRequestExpired(&c, &s, &u, &active));
    puts("PASS interrupted next request after round restart");
}

static void check_next_file(void)
{
    clientConnection_t c = {.state = CA_CONNECTED, .downloadName = "next.iwd"};
    clientStatic_t s = {.downloadRestart = 1, .downloadName = "next.iwd", .realtime = 15000};
    LegacyHacks u = {.cl_downloadTime = 1};
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
    s.downloadRestart = 0;
    Host_WatchDownloadRequest(&s, &c); /* first file */
    s.downloadRestart = 1;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
    ++s.realtime;
    assert(Host_DownloadRequestExpired(&c, &s, &u, NULL));
    assert(Host_RetryDownloadRequest());
    Host_DownloadDisconnect();
    s.downloadRestart = 0;
    Host_WatchDownloadRequest(&s, &c);
    s.downloadRestart = 1;
    assert(Host_DownloadRequestExpired(&c, &s, &u, NULL));
    assert(!Host_RetryDownloadRequest()); /* stop after one reconnect */
    Host_DownloadDisconnect();
    assert(Host_RetryDownloadRequest()); /* fresh join */
    Host_DownloadDisconnect();
    Host_WatchDownloadRequest(&s, &c); /* previous file installed */
    assert(Host_RetryDownloadRequest());
    Host_DownloadDisconnect();
    Host_DownloadDisconnect();
    assert(Host_DownloadRequestExpired(&c, &s, &u, NULL));
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
    waitingForNextDownload = 1;
    s.wwwDlInProgress = 1;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
    s.wwwDlInProgress = 0;
    waitingForNextDownload = 1;
    strcpy(s.downloadName, "https://example.invalid/next.iwd");
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL)); /* waiting on fallback */
    strcpy(s.downloadName, c.downloadName);
    waitingForNextDownload = 1;
    c.downloadBlock = 1;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
    c.downloadBlock = 0;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
    waitingForNextDownload = 1;
    c.state = CA_ACTIVE;
    assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
    puts("PASS unanswered first and next downloads");
}

static void check_unanswered_mirror_fallback(void)
{
    clientConnection_t c = {.state = CA_CONNECTED, .downloadName = "main/zpam.iwd"};
    clientStatic_t s = {0};
    LegacyHacks u = {0};

    for (int attempt = 0; attempt < 2; ++attempt) {
        s.downloadRestart = 0;
        s.wwwDlInProgress = 1;
        strcpy(s.downloadName, "https://example.invalid/zpam.iwd");
        Host_WatchDownloadRequest(&s, &c);
        s.downloadRestart = 1;
        /* CL_WWWDownload retries via CL_BeginDownload, without CL_NextDownload. */
        s.wwwDlInProgress = 0;
        strcpy(s.downloadName, c.downloadName);
        u.cl_downloadTime = 24000;
        s.realtime = 38999;
        assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
        ++s.realtime;
        assert(Host_DownloadRequestExpired(&c, &s, &u, NULL));
        assert(!Host_DownloadRequestExpired(&c, &s, &u, NULL));
        assert(Host_RetryDownloadRequest() == (attempt == 0));
        Host_DownloadDisconnect();
    }
    puts("PASS unanswered request after CoD2x mirror failure");
}

static void check_mirror_response(void)
{
    download_status = DL_STATUS_FAILED;
    archive_error = Web_ArchiveHeader(NULL);
    /* What cannot be read back is not kept, and is no sign of a full computer. */
    assert(archive_error == -3 && !DL_CanRetryFromServer() && !DL_CannotStore());
    const char *bodies[] = {"", "P", "<html>Map moved</html>", "PK"};
    for (int i = 0; i < 4; ++i) {
        FILE *file = tmpfile();
        assert(file && fputs(bodies[i], file) >= 0);
        rewind(file);
        archive_error = Web_ArchiveHeader(file);
        assert(fclose(file) == 0);
        assert(archive_error == (i == 3 ? 1 : -6));
        assert(DL_CanRetryFromServer() == (i != 3));
    }
    puts("PASS completed mirror response and local read failure");
}

static void check_detached_retry(void)
{
    strcpy(cls.servername, "example.invalid:28960");
    strcpy(cls.originalDownloadName, "main/test.iwd");
    strcpy(cls.downloadList, "@other.iwd@other.iwd");
    archive_error = -404;
    download_status = DL_STATUS_CANCELLED;
    assert(!Host_RetryDetachedDownload());
    download_status = DL_STATUS_FAILED;
    for (int i = 0; i < 4; ++i) {
        archive_error = (int[]){-2, -3, -403, -429}[i];
        assert(!Host_RetryDetachedDownload());
    }
    archive_error = -1;
    assert(!Host_RetryDetachedDownload());
    archive_error = -7;
    cls.realtime = -200;
    assert(Host_RetryDetachedDownload());
    assert(!strcmp(command, "reconnect\n") && !cls.downloadList[0]);
    cls.realtime = 100;
    cls.wwwDlInProgress = 1;
    assert(Host_ReportRedirectFailure());
    assert(!strcmp(command, "wwwdl fail") && !cls.wwwDlInProgress);
    assert(!Host_ReportRedirectFailure() && !Host_RetryDetachedDownload());

    archive_error = -404;
    cls.realtime += 60000;
    assert(Host_RetryDetachedDownload());
    cls.realtime += 60000;
    assert(!Host_ReportRedirectFailure());
    assert(Host_RetryDetachedDownload());
    strcpy(cls.servername, "other.invalid:28960");
    assert(!Host_ReportRedirectFailure());
    assert(Host_RetryDetachedDownload());
    strcpy(cls.originalDownloadName, "main/other.iwd");
    assert(!Host_ReportRedirectFailure());
    puts("PASS disconnected download retry, cancellation, expiry, server and file scope");
}

/* The engine's own watch takes over where the browser's stops: after a web address failed. */
typedef int Bool;
static int watch_errors, watch_restarts, transferring;
static struct { Bool waiting; } cl_mapChange;
#define clientConnections client
#define legacyHacks (&ui)
#define DL_InProgress() transferring
#define FS_Restart(feed) (++watch_restarts)
#define Cbuf_AddText(text) strcpy(command, text)
#undef Com_Error
#define Com_Error(...) (++watch_errors)
#undef I_strncpyz
#define I_strncpyz(to, from, size) snprintf(to, size, "%s", from)
#include "download_watch_source.h"

/* Seconds of server traffic, a frame every 100 msec. */
static void watch(clientConnection_t *c, int seconds)
{
    for (int i = 0; i < seconds * 10; ++i) {
        cls.realtime += 100;
        c->lastPacketTime = cls.realtime;
        CL_WatchFileRequest(c);
    }
}

static void check_unanswered_after_redirect(void)
{
    clientConnection_t c = {.state = CA_CONNECTED, .downloadName = "main/next.iwd"};
    memset(&cls, 0, sizeof(cls));
    strcpy(cls.servername, "example.invalid:28960");
    command[0] = 0;

    waitingForNextDownload = 1; /* the browser's own watch */
    watch(&c, 60);
    assert(!command[0]);
    waitingForNextDownload = 0;
    transferring = 1; /* the web address */
    watch(&c, 60);
    assert(!command[0]);
    transferring = 0;
    watch(&c, 15);
    assert(!command[0]);
    strcpy(cls.downloadList, "@other.iwd@other.iwd");
    watch(&c, 1);
    assert(!strcmp(command, "reconnect\n") && watch_restarts == 1 && !cls.downloadList[0]);
    command[0] = 0;
    watch(&c, 14);
    assert(!command[0] && !watch_errors);
    watch(&c, 2);
    assert(!command[0] && watch_errors == 1); /* once, then the join ends */

    c.state = CA_DISCONNECTED;
    watch(&c, 1);
    c.state = CA_CONNECTED;
    c.downloadBlock = 3; /* the file is on its way */
    watch(&c, 60);
    c.downloadBlock = 0;
    int last = c.lastPacketTime = cls.realtime;
    for (int i = 0; i < 600; ++i) { /* a silent server has its own timeout */
        cls.realtime += 100;
        CL_WatchFileRequest(&c);
    }
    assert(c.lastPacketTime == last && !command[0] && watch_errors == 1);
    watch(&c, 16);
    assert(!strcmp(command, "reconnect\n") && watch_errors == 1); /* a new join starts afresh */
    puts("PASS unanswered file request after a failed web address");
}

int main(void)
{
    check_mirror_response();
    check_detached_retry();
    check_next_file();
    check_unanswered_mirror_fallback();
    check_next_after_restart();
    check_map_change_at_completion();
    check_state_timeout();
    check_round_restart();
    check_long_download_restart();
    check_game_state_retry();
    check_unanswered_after_redirect();
    memset(&cls, 0, sizeof(cls));
    /* The URL string is supplied by MSG_ReadString above. Only the marker,
       size and flags are read from the buffer. */
    _Alignas(4) byte data[12] = {0};
    msg_t redirect = {.data = data + 2, .maxsize = 10};
    MSG_WriteShort(&redirect, -1);
    redirect.cursize += 8;
    strcpy(cls.downloadName, "main/test.iwd");
    previous[0] = command[0] = 0;
    CL_ParseDownload(&redirect);
    assert(redirects == 1 && !redirect.overflowed && redirect.readcount == redirect.cursize);
    assert(!strcmp(previous, "wwwdl ack") && !strcmp(command, "wwwdl fail"));
    assert(!cls.wwwDlInProgress && !cls.wwwDlDisconnected);
    puts("PASS rejected redirect requests game transfer without opening URL");
    transfer(211490);
    transfer(32768 * 2048);
    transfer(65535 * 2048);
    transfer(65536 * 2048);
    transfer(178090148);
    transfer(2 * 65536 * 2048 + 1);
}
