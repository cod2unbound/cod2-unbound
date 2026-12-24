/* A disconnected client cannot report a failed redirect. Reconnect once
 * and use the ordinary server fallback if the same redirect comes back.
 * Never change the player's web download setting. */
#include <string.h>

static struct {
    char server[sizeof(cls.servername)];
    char file[sizeof(cls.originalDownloadName)];
    unsigned started;
    int pending;
} redirectRetry;

static int Host_SameRedirect(void)
{
    return redirectRetry.server[0] && (unsigned)cls.realtime - redirectRetry.started < 60000u &&
           !strcmp(redirectRetry.server, cls.servername) &&
           !strcmp(redirectRetry.file, cls.originalDownloadName);
}

static int Host_RetryDetachedDownload(void)
{
    if (!DL_CanRetryFromServer() || !cls.servername[0] || !cls.originalDownloadName[0] ||
        Host_SameRedirect()) return 0;

    I_strncpyz(redirectRetry.server, cls.servername, sizeof(redirectRetry.server));
    I_strncpyz(redirectRetry.file, cls.originalDownloadName, sizeof(redirectRetry.file));
    redirectRetry.started = cls.realtime;
    redirectRetry.pending = 1;
    Com_Printf("Reconnecting to request the missing file from the game server.\n");
    cls.downloadList[0] = 0;
    CL_ClearStaticDownload();
    Cbuf_ExecuteText(2, "reconnect\n");
    return 1;
}

/* Where this browser cannot store the file, the game server's transfer would run
 * into the same end, slowly. Leave the server and say what to do instead. */
extern int DL_CannotStore(void);

void Host_EndDownloadWithoutRoom(void)
{
    char file[sizeof(cls.originalDownloadName)];

    int why = DL_CannotStore();
    if (!why) return;
    I_strncpyz(file, cls.originalDownloadName, sizeof(file));
    cls.downloadList[0] = 0;
    CL_ClearStaticDownload();
    Com_Error(1, why == -2 ? "\x15" "Not enough room for %s. Free some space on this computer, then join again."
                           : "\x15" "Could not save %s. Free some space on this computer or restart the browser, then join again.",
              file);
}

static int Host_ReportRedirectFailure(void)
{
    if (!redirectRetry.pending) return 0;
    redirectRetry.pending = 0;
    if (!Host_SameRedirect()) return 0;

    /* The server has received our ack. Ask for the file over the game
     * connection before starting another web transfer or disconnecting. */
    CL_AddReliableCommand("wwwdl fail");
    cls.wwwDlInProgress = 0;
    return 1;
}
