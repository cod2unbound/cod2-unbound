/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
#if defined(COD2_CODX) && COD2_CODX
    /* The menu never reads from the player's own server once that is over (src/web/hosted_server.c). */
    extern int Web_LeftServerFiles(const char *reason);
    if (Web_LeftServerFiles(finalmsg)) {
        extern const dvar_t *fs_gameDirVar;
        extern void Dvar_SetString(const dvar_t *dvar, const char *value);
        extern void FS_Restart(int checksumFeed);
        Dvar_SetString(fs_gameDirVar, "");
        FS_Restart(0);
    }
#endif
