/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    /* Older browser releases saved player settings without running detection. */
    if (!com_recommendedSet->current.enabled && Com_HasPlayerProfile()) {
        char profilePath[64];
        if (Com_BuildPlayerProfilePath(profilePath, sizeof(profilePath), "config_mp.cfg") < sizeof(profilePath)
            && FS_ReadFile(profilePath, NULL) > 0) {
            extern void Sys_ArchiveInfo(int checksum);
            Sys_ArchiveInfo(0);
            Dvar_SetBool(com_recommendedSet, 1);
        }
    }
    /* Updating the startup heap estimate is not a hardware change. Leave
     * the archived GPU, clock and configuration checksum for retail checks. */
    if (com_recommendedSet->current.enabled) {
        extern int Host_IsPreviousHeapEstimate(int savedMB);
        extern int Dvar_GetInt(const char *name);
        extern void Dvar_SetIntByName(const char *name, int value);
        if (Host_IsPreviousHeapEstimate(Dvar_GetInt("sys_sysMB"))) {
            extern void Sys_GetInfo(void *info);
            SysInfo info;
            Sys_GetInfo(&info);
            Dvar_SetIntByName("sys_sysMB", info.sysMB);
        }
    }
