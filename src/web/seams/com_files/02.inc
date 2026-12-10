/* Included by src/PC/universal/com_files.c in the browser build (COD2_HOSTED). */
    /* Keep profiles mounted while starting a stock server after a modded join. */
    if (!strcmp(szGameFolder, "main") && fs_homepath && fs_basepath &&
        !strcmp(path, fs_homepath->current.string) && strcmp(path, fs_basepath->current.string) &&
        EM_ASM_INT({ return Module['stockHostAssets'] ? 1 : 0; })) {
        return;
    }
