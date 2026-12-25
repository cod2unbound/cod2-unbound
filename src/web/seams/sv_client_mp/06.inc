/* Included by src/PC/server_mp/sv_client_mp.c in the browser build (COD2_HOSTED). */
        /* The relay passes on what this match offers. zPAM's own packs come from zPAM's site, and so do all files of a
           server that names a site of its own. After a failure the game's own way is next. */
        webFilesAddress = cl->wwwOk ? Web_MatchFilesAddress(cl->downloadName, sv_wwwDownload->current.enabled &&
                                                            WebHostNamesSite(cl->downloadName)) : NULL;
        if (webFilesAddress) {
            int sent = !cl->wwwFallback && SV_WWWRedirectClient(cl, msg);
            webFilesAddress = NULL;
            cl->wwwFallback = 0;
            if (sent)
                return;
        } else
