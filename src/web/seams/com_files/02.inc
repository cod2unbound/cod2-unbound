/* Included by src/PC/universal/com_files.c in the browser build (COD2_HOSTED). */
    /* The folder itself stays: the player's settings, recordings and screenshots are in it. */
    extern int Web_KeepsDownloadsOut(int state);
    extern clientConnection_t *clc;
    if (fs_homepath && !strcmp(path, fs_homepath->current.string) && Web_KeepsDownloadsOut(clc ? clc->state : CA_DISCONNECTED))
        return;
