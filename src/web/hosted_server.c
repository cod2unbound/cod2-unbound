/* The files of a server that the player saved in the launcher and started here.
 * The page gives such a server its own folder, /server (CoD2HostedServer in
 * game_host.js), and the game's own files stand behind it. */
#include "common_types.h"
#include <stdio.h>
#include <string.h>

extern fileHandleData_t fsh[74];
extern const dvar_t *com_sv_running;
extern const dvar_t *fs_basepath;
extern FILE *FS_FileOpen(const char *filename, const char *mode);
extern int FS_filelength(fileHandle_t f);
extern fileHandle_t FS_HandleForFile(int flags);
extern int FS_SV_FOpenFileRead(const char *filename, fileHandle_t *fp);
extern void I_strncpyz(char *dest, const char *src, int destsize);

/* While it runs, the archives the player downloaded elsewhere stay out: they
 * would change its match, and everybody who joins would have to fetch them. */
int Web_HostsSavedServer(void)
{
    return com_sv_running && com_sv_running->current.enabled && fs_basepath &&
           !strcmp(fs_basepath->current.string, "/server");
}

/* A download for a player. The original looks in the player's own folder first,
 * where a file of the same name can be another one. */
int Web_OpenServerDownload(const char *filename, fileHandle_t *fp)
{
    char path[256];
    if (!Web_HostsSavedServer())
        return FS_SV_FOpenFileRead(filename, fp);

    *fp = 0;
    if ((size_t)snprintf(path, sizeof(path), "%s/%s", fs_basepath->current.string, filename) >= sizeof(path))
        return 0;
    FILE *file = FS_FileOpen(path, "rb");
    if (!file)
        return 0;
    fileHandle_t handle = FS_HandleForFile(0);
    fsh[handle].zipFile = NULL;
    fsh[handle].handleFiles.file.o = file;
    fsh[handle].handleSync = 0;
    I_strncpyz(fsh[handle].name, filename, sizeof(fsh[handle].name));
    *fp = handle;
    return FS_filelength(handle);
}
