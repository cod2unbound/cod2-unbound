/* The first answer always comes from the game server. Keep both names
   through redirects. A local file may have a checksum suffix. */
static struct {
    char local[64], remote[64];
    int redirect, stop;
} zpamRequest;

static void CL_RememberDownload(const char *local, const char *remote)
{
    zpamRequest.redirect = 0;
    zpamRequest.local[0] = zpamRequest.remote[0] = 0;
    if (strlen(local) >= sizeof(zpamRequest.local) || strlen(remote) >= sizeof(zpamRequest.remote) ||
        !NetHardening_ValidDownloadName(local,1) || !NetHardening_ValidDownloadName(remote,1))
        return;
    strcpy(zpamRequest.local,local);
    strcpy(zpamRequest.remote,remote);
}

void CL_ForgetDownload147(void)
{
    memset(&zpamRequest,0,sizeof(zpamRequest));
}

int CL_SkippingDownload147(const clientConnection_t *conn)
{
    if (zpamRequest.stop && conn->reliableSequence >= zpamRequest.stop &&
        conn->reliableAcknowledge < zpamRequest.stop)
        return 1;
    zpamRequest.stop = 0;
    return 0;
}

int CL_ZpamRedirect147(void)
{
    return zpamRequest.redirect;
}

int CL_ZpamAlternative147(clientConnection_t *conn, int redirect, int refused)
{
    if (!zpamRequest.local[0] || conn->demoplaying || conn->download || Cod2x_ZpamDirectActive() ||
        (!redirect && (cls.wwwDlInProgress || !conn->downloadTempName[0] || conn->downloadBlock)))
        return 0;
    int detached = cls.wwwDlDisconnected, active = cls.wwwDlInProgress;
    int flags = cls.downloadFlags;
    char previous[sizeof(cls.downloadName)], temp[sizeof(cls.downloadTempName)];
    memcpy(previous,cls.downloadName,sizeof(previous));
    memcpy(temp,cls.downloadTempName,sizeof(temp));
    if (!CL_Cod2xDirectDownload(zpamRequest.local,zpamRequest.remote)) {
        memcpy(cls.downloadName,previous,sizeof(previous));
        memcpy(cls.downloadTempName,temp,sizeof(temp));
        cls.downloadFlags = flags;
        cls.wwwDlDisconnected = detached;
        cls.wwwDlInProgress = active;
        return 0;
    }
    zpamRequest.redirect = redirect;
    if (redirect) {
        cls.wwwDlDisconnected = detached;
    } else if (!refused) {
        CL_AddReliableCommand("stopdl");
        zpamRequest.stop = conn->reliableSequence;
    }
    return 1;
}
