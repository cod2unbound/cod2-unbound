/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
}

static char importedProfile[64];

static void Com_WriteConfigToFile(const char *filename)
{
    extern qboolean FS_WriteConfigAtomically(const char *, void (*)(int));
    if (!FS_WriteConfigAtomically(filename, Com_WriteConfigContents)) {
        Com_Printf("Couldn't write %s.\n", filename);
    } else if (importedProfile[0] && !strcmp(importedProfile, filename)) {
        importedProfile[0] = 0;
        MAIN_THREAD_EM_ASM({ Module['configSaved']?.(); });
    }
