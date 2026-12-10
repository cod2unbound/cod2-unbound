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
