/* Included by src/PC/universal/com_files.c in the browser build (COD2_HOSTED). */
#include "web/profile_limits.h"

static profileLimits_t savedLimits;
static char limitsPath[COD2_OSPATH];

void FS_LoadProfileLimits(const char *filename)
{
    memset(&savedLimits, 0, sizeof(savedLimits));
    limitsPath[0] = 0;
    if (!filename)
        return;

    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, filename, limitsPath, sizeof(limitsPath));
    FILE *file = FS_FileOpen(limitsPath, "rb");
    if (!file)
        return;
#if defined(COD2_CODX) && COD2_CODX
    extern void Dvar_SetCommand(const char *name, const char *value);
    Profile_ReadLimits(&savedLimits, file, 1);
    for (size_t i = 0; i < PROFILE_LIMIT_COUNT; i++)
        if (savedLimits.value[i][0])
            Dvar_SetCommand(profileLimits[i].name, savedLimits.value[i]);
#else
    Profile_ReadLimits(&savedLimits, file, 0);
#endif
    FS_FileClose(file);
}

#if !(defined(COD2_CODX) && COD2_CODX)
void FS_ImportProfileLimits(const char *settings)
{
    for (const char *line = settings; line && *line;) {
        Profile_ReadSetting(&savedLimits, line, 0);
        line = strchr(line, '\n');
        if (line) ++line;
    }
}
#endif

/* A reload may terminate the engine between any two config lines. Publish the
 * completed file with one same-directory rename, including on OPFS. */
qboolean FS_WriteConfigAtomically(const char *filename, void (*writeConfig)(fileHandle_t))
{
    char path[COD2_OSPATH], temporary[COD2_OSPATH + sizeof(".tmp.cod2-XXXXXX")];
    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, filename, path, sizeof(path));
    if (FS_CreatePath(path))
        return 0;
    /* Reserve a distinct suffix for crash recovery in cod2_fs.js. */
    snprintf(temporary, sizeof(temporary), "%s.tmp.cod2-XXXXXX", path);
    fileHandle_t handle = FS_HandleForFile(0);
    int fd = mkstemp(temporary);
    if (fd < 0)
        return 0;
    FILE *stream = fdopen(fd, "wb");
    if (!stream) {
        close(fd);
        remove(temporary);
        return 0;
    }
    fileHandleData_t *entry = &fsh[handle];
    entry->handleFiles.file.o = stream;
    I_strncpyz(entry->name, filename, sizeof(entry->name));
    writeConfig(handle);
#if !(defined(COD2_CODX) && COD2_CODX)
    if (!strcmp(path, limitsPath)) {
        extern void Dvar_WriteDeferred(FILE *);
        Profile_WriteLimits(&savedLimits, stream);
        Dvar_WriteDeferred(stream);
    }
#endif
    int failed = ferror(stream);
    if (FS_FileClose(stream))
        failed = 1;
    Com_Memset(entry, 0, sizeof(*entry));
    if (failed || rename(temporary, path)) {
        remove(temporary);
        return 0;
    }
    return 1;
}
