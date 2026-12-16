/* Included by src/PC/client_mp/cl_main_mp.c in the browser build (COD2_HOSTED). */
#if defined(COD2_CODX) && COD2_CODX
#include "PC/qcommon/cod2x_features.h"
#endif
#include "web/dvar_register.h"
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
static int downloadDoneSequence;
static int waitingForNextDownload;
static int waitingForDownloadState;
static unsigned downloadStateStart;

/* Acknowledging donedl is not the same as delivering a usable game state.
 * Keep the existing fast retry on a sequence gap, then allow one reconnect
 * if neither copy arrives. CL_InitDownloads clears this on a new state. */
static int Host_DownloadStateExpired(const clientConnection_t *conn, unsigned now)
{
    if (!waitingForDownloadState)
        return 0;
    if (conn->state != CA_CONNECTED) {
        waitingForDownloadState = 0;
        return 0;
    }
    if (now - downloadStateStart < 15000u)
        return 0;
    waitingForDownloadState = 0;
    return 1;
}

/* A server can keep the connection alive without answering the next file
 * request. Watch the next request after installing a file or changing
 * maps during a connected transfer. A redirect replaces the local name
 * with a URL, even on HTTP failure.
 * Leave that fallback and any in-band transfer to their own handlers. */
static int Host_DownloadRequestExpired(const clientConnection_t *conn, const clientStatic_t *state,
                                       const LegacyHacks *ui)
{
    if (!waitingForNextDownload)
        return 0;
    if (conn->state != CA_CONNECTED || !state->downloadRestart || state->wwwDlDisconnected ||
        state->wwwDlInProgress || conn->download || conn->downloadBlock ||
        !conn->downloadName[0] || strcmp(conn->downloadName, state->downloadName)) {
        waitingForNextDownload = 0;
        return 0;
    }
    if ((unsigned)state->realtime - (unsigned)ui->cl_downloadTime < 15000u)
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
