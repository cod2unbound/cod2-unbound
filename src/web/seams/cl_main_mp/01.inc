/* Included by src/PC/client_mp/cl_main_mp.c in the browser build (COD2_HOSTED). */
#include "cod2_host.h"
#if defined(COD2_CODX) && COD2_CODX
#include "PC/qcommon/cod2x_features.h"
#endif
#include "web/dvar_register.h"
#include "web/goodbye.h"
#include <string.h>
extern const dvar_t *Dvar_FindVar(const char *name);

/* The relay accepts 32 queries per second. Leave room for status and
 * connection requests and a little variation in main-thread dispatch.
 * Keep the window across refreshes and source changes on the same socket. */
static int Host_TakeServerPing(unsigned int now)
{
    enum { capacity = 28, interval = 1050 };
    static unsigned int starts[capacity];
    static int next, used;

    if (used == capacity && now - starts[next] < interval)
        return 0;
    starts[next] = now;
    next = (next + 1) % capacity;
    if (used < capacity)
        ++used;
    return 1;
}

#if COD2_IS_PATCH_13
extern void Host_EndDownloadWithoutRoom(void); /* cl_parse_mp/01.inc */
static int downloadDoneSequence;
static int waitingForNextDownload;
static int waitingForDownloadState;
static unsigned downloadStateStart;
static unsigned downloadCheckedCommand;
static int downloadRoundRestarted;
static int downloadChecksumFeed;

/* A server disguises each message with the last command it has from this
 * player, and the relay fetches a web address only when it can read it under
 * "download <file>". So nothing else leaves between that command and the
 * server's answer: not the changed settings of a player who joins a CoD2x
 * match in competitive mode for the first time, not a console command. The
 * rest follows in its order with the first packet after the answer. */
static int fileRequest; /* The command that asked, 0 without an open one. */

int Host_WaitsForFile(const clientConnection_t *conn)
{
    return fileRequest && conn->state == CA_CONNECTED;
}

int Host_LastCommandToSend(const clientConnection_t *conn)
{
    /* The goodbye has to end with its own command. Half of the 128 places stay
     * free, for a script that never stops talking. */
    if (!Host_WaitsForFile(conn) || Web_MakingGoodbye() || conn->reliableSequence - fileRequest > 64)
        return conn->reliableSequence;
    return fileRequest;
}

/* A repeated block of the file before this one is no answer yet. */
void Host_FileAnswered(const clientConnection_t *conn)
{
    if (conn->reliableAcknowledge >= fileRequest)
        fileRequest = 0;
}

/* A long transfer can outlast the 128 saved commands. Check only new
 * commands after each accepted packet and retain a restart for this batch.
 * CG_MapRestart handles these two commands. */
static void Host_TrackDownloadCommands(const clientConnection_t *conn)
{
    if (downloadRoundRestarted)
        return;
    unsigned last = conn->serverCommandSequence;
    unsigned count = last - downloadCheckedCommand;
    downloadCheckedCommand = last;
    for (unsigned i = 0; i < count && i < 128; ++i) {
        const char *cmd = conn->serverCommands[(last - i) & 127];
        if ((cmd[0] == 'B' || cmd[0] == 'n') && !cmd[1]) {
            downloadRoundRestarted = 1;
            return;
        }
    }
}

/* SV_DoneDownload_f sends the game state before the server records
 * donedl, so its reply acknowledges the preceding command. A new map
 * gets a fresh checksum feed and can arrive before donedl reaches the
 * server. In that case wait for the acknowledgement to avoid loading twice. */
static int Host_WaitForDownloadAck(const clientConnection_t *conn)
{
    if (!waitingForDownloadState || conn->state != CA_CONNECTED ||
        !downloadDoneSequence || conn->reliableAcknowledge >= downloadDoneSequence)
        return 0;
    return conn->checksumFeed != downloadChecksumFeed ||
           conn->reliableAcknowledge + 1 != downloadDoneSequence;
}

/* A round restart can leave requests for the old server id unanswered
 * while fresh snapshots arrive for the new round. Allow three normal
 * sends before retrying. Keep the full wait for ordinary slow replies. */
static int Host_DownloadWaitExpired(const clientConnection_t *conn, const clientActive_t *active,
                                    unsigned now, unsigned start, int pending)
{
    unsigned elapsed = now - start;
    if (elapsed >= 15000u)
        return 1;
    return elapsed >= 3000u && pending && active && active->snap.valid &&
           active->snap.messageNum == conn->serverMessageSequence &&
           now - (unsigned)conn->lastPacketTime < 1000u && downloadRoundRestarted;
}

/* Acknowledging donedl is not the same as delivering a usable game state.
 * Keep the existing fast retry on a sequence gap, then allow one reconnect
 * if neither copy arrives. CL_InitDownloads clears this on a new state. */
static int Host_DownloadStateExpired(const clientConnection_t *conn, const clientActive_t *active, unsigned now)
{
    if (!waitingForDownloadState)
        return 0;
    if (conn->state != CA_CONNECTED) {
        waitingForDownloadState = 0;
        return 0;
    }
    if (!Host_DownloadWaitExpired(conn, active, now, downloadStateStart, downloadDoneSequence))
        return 0;
    waitingForDownloadState = 0;
    return 1;
}

/* A server may stay connected without answering even the first request.
 * Carry one retry across the disconnect performed by reconnect. A normal
 * disconnect or advancing to another file gives a fresh attempt. */
static enum { DOWNLOAD_READY, DOWNLOAD_RECONNECT, DOWNLOAD_RETRIED } downloadRetry;
static int nextDownloadSequence;

static void Host_DownloadDisconnect(void)
{
    fileRequest = 0;
    downloadRetry = downloadRetry == DOWNLOAD_RECONNECT ? DOWNLOAD_RETRIED : DOWNLOAD_READY;
}

static void Host_WatchDownloadRequest(const clientStatic_t *state, const clientConnection_t *conn)
{
    if (state->downloadRestart)
        downloadRetry = DOWNLOAD_READY;
    else {
        downloadCheckedCommand = conn->serverCommandSequence;
        downloadRoundRestarted = 0;
    }
    downloadChecksumFeed = conn->checksumFeed;
    /* CL_Frame polls HTTP instead of this timer while the mirror is active.
     * On failure CL_BeginDownload resets cl_downloadTime and asks the server
     * for the same file without passing through CL_NextDownload again. */
    waitingForNextDownload = 1;
    nextDownloadSequence = state->downloadRestart && !state->wwwDlInProgress ? conn->reliableSequence : 0;
}

static int Host_RetryDownloadRequest(void)
{
    if (downloadRetry != DOWNLOAD_READY)
        return 0;
    downloadRetry = DOWNLOAD_RECONNECT;
    return 1;
}

/* A redirect replaces the local name with a URL even on HTTP failure.
 * Leave that fallback and any in-band transfer to their own handlers. */
static int Host_DownloadRequestExpired(const clientConnection_t *conn, const clientStatic_t *state,
                                       const LegacyHacks *ui, const clientActive_t *active)
{
    if (!waitingForNextDownload)
        return 0;
    if (conn->state != CA_CONNECTED || !state->downloadRestart || state->wwwDlDisconnected ||
        state->wwwDlInProgress || conn->download || conn->downloadBlock ||
        !conn->downloadName[0] || strcmp(conn->downloadName, state->downloadName)) {
        waitingForNextDownload = 0;
        return 0;
    }
    int pending = nextDownloadSequence && conn->reliableAcknowledge < nextDownloadSequence;
    if (!Host_DownloadWaitExpired(conn, active, state->realtime, ui->cl_downloadTime, pending))
        return 0;
    waitingForNextDownload = 0;
    return 1;
}

/* The server can acknowledge donedl after a fragment of its gamestate
 * was lost. Once a later message is accepted the missing sequence cannot
 * be assembled. A received gamestate already cleared the marker through
 * CL_InitDownloads. Consume it on the first acknowledgement so a lost
 * replacement cannot trigger a retry loop. */
static int Host_RetryDownloadGameState(const clientConnection_t *conn)
{
    if (!downloadDoneSequence || conn->reliableAcknowledge < downloadDoneSequence)
        return 0;
    downloadDoneSequence = 0;
    return conn->state == CA_CONNECTED && conn->netchan.dropped > 0;
}
#endif
