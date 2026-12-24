/* Included by src/PC/universal/com_files.c in the browser build (COD2_HOSTED). */
#if defined(COD2_CODX) && COD2_CODX
            /* The player's own game runs a saved server here, so the client's rule would leave out the server's
               custom maps. Its folder loads as a dedicated server's does (src/web/hosted_server.c). */
            if (Web_LoadsForServer(path, clc ? clc->state : CA_DISCONNECTED))
                reason = !Web_ServerIwd(pszGameFolder, iwdfiles[i], (const char *const *)iwdfiles, numfiles)
                             ? COD2X_IWD_FILTERED : reason ? reason : COD2X_IWD_ALLOWED;
#endif
