/* The files of a server that the player saved in the launcher and started here.
 * The page gives such a server its own folder, /server (CoD2HostedServer in
 * game_host.js), and the game's own files stand behind it. */
#include "common_types.h"
#include <emscripten.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern fileHandleData_t fsh[74];
extern const dvar_t *com_sv_running;
extern const dvar_t *fs_basepath;
extern FILE *FS_FileOpen(const char *filename, const char *mode);
extern int FS_filelength(fileHandle_t f);
extern fileHandle_t FS_HandleForFile(int flags);
extern int FS_SV_FOpenFileRead(const char *filename, fileHandle_t *fp);
extern int FS_iwIwd(char *iwd, char *base);
extern const char *FS_ReferencedIwdChecksums(void);
extern const char *FS_ReferencedIwdNames(void);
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

/* The archives a match needs, as its players are told: one list of names, one
 * of checksums. The host of a match in a browser plays it too, so nearly all
 * of the game's own archives are in them, and the original game leaves out a
 * whole list when its text gets too long. Then nobody can join. Every player
 * has the game's own archives and passes over them here, so they stay out. The
 * lists that a player's files are checked against (sv_iwds) keep them. */
static const char *Web_GuestIwds(int names)
{
    static char lists[2][8192];
    char *list = lists[names];
    size_t used = 0;
    const char *sum = FS_ReferencedIwdChecksums(), *name = FS_ReferencedIwdNames();
    *list = 0;
    for (;;) {
        name += strspn(name, " ");
        sum += strspn(sum, " ");
        size_t length = strcspn(name, " "), digits = strcspn(sum, " ");
        if (!length || !digits)
            return list;
        char iwd[512];
        snprintf(iwd, sizeof(iwd), "%.*s", (int)length, name);
        if (!FS_iwIwd(iwd, "main")) {
            int written = snprintf(list + used, sizeof(lists[0]) - used, "%s%.*s", used ? " " : "",
                                   (int)(names ? length : digits), names ? name : sum);
            if (written < 0 || (size_t)written >= sizeof(lists[0]) - used) {
                list[used] = 0;
                return list;
            }
            used += (size_t)written;
        }
        name += length;
        sum += digits;
    }
}
const char *Web_GuestIwdChecksums(void) { return Web_GuestIwds(0); }
const char *Web_GuestIwdNames(void) { return Web_GuestIwds(1); }

/* The relay's address, which this tab's match has too. Zero before the first match. */
static _Atomic uint32_t webMatchAddress;

EMSCRIPTEN_KEEPALIVE void cod2_web_match_address(int a, int b, int c, int d)
{
    const uint8_t ip[4] = {(uint8_t)a, (uint8_t)b, (uint8_t)c, (uint8_t)d};
    uint32_t value;
    memcpy(&value, ip, sizeof(value));
    atomic_store(&webMatchAddress, value);
}

/* Players in other browsers all come from that one address, so a limit per
 * address would take them for one. The relay limits each of them instead. */
int Web_FromMatchAddress(netadr_t from)
{
    uint32_t value;
    memcpy(&value, from.ip, sizeof(value));
    return from.type == NA_IP && value && value == atomic_load(&webMatchAddress);
}
