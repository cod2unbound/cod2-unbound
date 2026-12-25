/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    /* An error is about to end the server that runs here. The page tells its player why, and which map it was, if
       the server or the player's own game was loading one. A plain disconnect is no error. */
    if (errorcode <= 1 && com_sv_running && com_sv_running->current.enabled) {
        extern server_t sv;
        extern clientConnection_t *clc;
        extern const char *Dvar_GetString(const char *name);
        const char *map = sv.state != SS_GAME || (clc && clc->state < CA_ACTIVE) ? Dvar_GetString("mapname") : "";
        MAIN_THREAD_EM_ASM({ Module['serverError']?.(UTF8ToString($0), UTF8ToString($1)); }, szUnlocedMsg, map);
    }
    if (!com_fullyInitialized)
        MAIN_THREAD_EM_ASM({ Module['startupError']?.(UTF8ToString($0)); }, szUnlocedMsg);
