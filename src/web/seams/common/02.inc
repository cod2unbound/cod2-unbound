/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
}

static void Com_WriteConfigToFile(const char *filename)
{
    extern qboolean FS_WriteConfigAtomically(const char *, void (*)(int));
    if (!FS_WriteConfigAtomically(filename, Com_WriteConfigContents))
        Com_Printf("Couldn't write %s.\n", filename);
