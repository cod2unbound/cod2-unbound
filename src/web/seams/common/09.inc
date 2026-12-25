/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    /* The profile and hardware defaults have run. Feed only the launcher's
       validated player controls into the ordinary command and dvar handlers
       before CL_Init sets up graphics and sound. Keep explicit launch choices. */
    {
        static char imported[32768];
        if (Com_HasPlayerProfile() && MAIN_THREAD_EM_ASM_INT({
            var config = Module['importedConfig'];
            if (!config || config.read || config.script.length >= $1) return 0;
            for (var i = 0; i < config.script.length; ++i)
                HEAPU8[$0 + i] = config.script.charCodeAt(i);
            HEAPU8[$0 + config.script.length] = 0;
            config.read = true;
            return 1;
        }, imported, sizeof(imported))) {
            Com_BuildPlayerProfilePath(importedProfile, sizeof(importedProfile), "config_mp.cfg");
#if !(defined(COD2_CODX) && COD2_CODX)
            extern void FS_ImportProfileLimits(const char *settings);
            FS_ImportProfileLimits(imported);
#endif
            Cbuf_AddText(imported);
            Cbuf_Execute();
            Com_StartupVariable(NULL);
            dvar_modifiedFlags |= 1;
        }
    }

    Netchan_Init(EM_ASM_INT({ return crypto.getRandomValues(new Uint16Array(1))[0]; }));
