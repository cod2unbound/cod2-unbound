/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    Cbuf_Execute();
    {
        extern int FS_ReadFile(const char *, void **);
        extern void FS_FreeFile(void *);
        char *profile = NULL;
        if (configFile)
            FS_ReadFile(configFile, (void **)&profile);
#if !COD2_CODX
        extern void Dvar_DeferProfile(char *);
        Dvar_DeferProfile(profile);
#endif
        /* The generated file can exceed the 64 KiB command buffer. Feed
         * complete lines and let the normal handlers parse them. */
        if (profile) {
            Com_Printf("execing %s\n", configFile);
            char *part = profile;
            while (*part) {
                char *end = part;
                do {
                    end += strcspn(end, "\r\n");
                    end += strspn(end, "\r\n");
                } while (*end && end - part < 32768);
                if (end - part >= 65536)
                    Com_Error(0, "A line in the profile is too long");
                char saved = *end;
                *end = 0;
                Cbuf_AddText(part);
                *end = saved;
                Cbuf_Execute();
                part = end;
            }
            FS_FreeFile(profile);
        } else if (configFile) {
            Com_Printf("couldn't exec %s\n", configFile);
        }
#if !COD2_CODX
        if (com_fullyInitialized) {
            extern void Dvar_ReportDeferred(void);
            Dvar_ReportDeferred();
        }
#endif
    }
