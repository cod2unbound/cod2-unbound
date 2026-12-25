/* The files of a server that the player saved in the launcher and started here.
 * The page gives such a server its own folder, /server (CoD2HostedServer in
 * game_host.js), and the game's own files stand behind it. */
#include "common_types.h"
#include <emscripten.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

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
extern unsigned char Dvar_GetBool(const char *name);
extern void I_strncpyz(char *dest, const char *src, int destsize);

static int serverRan;

static int Web_OpenedForSavedServer(void)
{
    return fs_basepath && !strcmp(fs_basepath->current.string, "/server");
}

int Web_HostsSavedServer(void)
{
    int runs = com_sv_running && com_sv_running->current.enabled && Web_OpenedForSavedServer();
    serverRan |= runs;
    return runs;
}

/* The archives the player downloaded elsewhere stay out of its match: they
 * would change it, and everybody who joins would have to fetch them. That
 * counts from the start, because its settings, its game type and its first map
 * are looked for before it runs. Once it has run and ended, or the player
 * joins another server instead, they are back. */
int Web_KeepsDownloadsOut(int state)
{
    return Web_HostsSavedServer() || (!serverRan && state < CA_CONNECTING && Web_OpenedForSavedServer());
}

#if defined(COD2_CODX) && COD2_CODX
#include <stdlib.h>
#include <strings.h>

static int serverLoaded;

/* Whether the archives in this folder are read for the saved server. The first map is looked for before the server
 * runs, so its folder counts from the start. Once it has run and ended, or the player leaves it or joins another
 * one, its archives are chosen like any others. */
int Web_LoadsForServer(const char *path, int state)
{
    if (strcmp(path, "/server"))
        return 0;
    int runs = Web_HostsSavedServer();
    serverLoaded = serverRan ? runs && state != CA_DISCONNECTED : state < CA_CONNECTING;
    return serverLoaded;
}

/* Whether the saved server is over and its archives are still loaded. "disconnect" reads the folders again by itself;
 * an error or "killserver" doesn't. The engine's own restart of a long match goes on with the same map. */
int Web_LeftServerFiles(const char *reason)
{
    return serverRan && serverLoaded && !com_sv_running->current.enabled &&
           strncmp(reason, "EXE_SERVERRESTART", 17);
}

/* The number in a name like zpam410.iwd, or -1. */
static long Web_ZpamVersion(const char *file, const char *kind)
{
    size_t length = strlen(kind), digits;
    if (strncasecmp(file, kind, length))
        return -1;
    digits = strspn(file + length, "0123456789");
    return digits && !strcasecmp(file + length + digits, ".iwd") ? strtol(file + length, NULL, 10) : -1;
}

/* Whether zPAM's own site has this file of a server. */
int Web_ZpamHasFile(const char *filename)
{
    return !strncasecmp(filename, "main/", 5) &&
           (Web_ZpamVersion(filename + 5, "zpam") >= 0 || Web_ZpamVersion(filename + 5, "zpam_maps_v") >= 0);
}

/* A server loads all its archives, but only the newest zPAM and the newest of its map packs. */
int Web_ServerIwd(const char *folder, const char *file, const char *const *files, int count)
{
    static const char *const kinds[] = {"zpam", "zpam_maps_v"};
    if (strcasecmp(folder, "main"))
        return 1;
    for (int kind = 0; kind < 2; ++kind) {
        long version = Web_ZpamVersion(file, kinds[kind]);
        for (int i = 0; version >= 0 && i < count; ++i)
            if (Web_ZpamVersion(files[i], kinds[kind]) > version)
                return 0;
    }
    return 1;
}
#endif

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

/* Where the players of this tab's match find its maps and mods, and which. The page writes it, the game reads it. */
static pthread_mutex_t filesLock = PTHREAD_MUTEX_INITIALIZER;
static char filesAddress[256], filesOffered[8192];

EMSCRIPTEN_KEEPALIVE void cod2_web_match_files(const char *address, const char *names)
{
    int fits = strlen(address) < sizeof(filesAddress) && strlen(names) < sizeof(filesOffered);
    pthread_mutex_lock(&filesLock);
    I_strncpyz(filesAddress, fits ? address : "", sizeof(filesAddress));
    I_strncpyz(filesOffered, fits ? names : "", sizeof(filesOffered));
    pthread_mutex_unlock(&filesLock);
}

/* The web address for one file that a player lacks, or NULL. An address that the host's own settings name comes first.
 * A game that can't read this one says so at once and gets the file from the match, as after any failed download. */
const char *Web_MatchFilesAddress(const char *filename, int hostNamesOne)
{
    static char address[sizeof(filesAddress)];
    size_t length = strlen(filename);
    if (hostNamesOne || !length || !Dvar_GetBool("sv_allowDownload") || Dvar_GetBool("sv_wwwDlDisconnected"))
        return NULL;
    *address = 0;
    pthread_mutex_lock(&filesLock);
    for (const char *name = filesOffered; *name; name += strcspn(name, "\n"), name += *name == '\n')
        if (strcspn(name, "\n") == length && !strncasecmp(name, filename, length))
            I_strncpyz(address, filesAddress, sizeof(address));
    pthread_mutex_unlock(&filesLock);
    return *address ? address : NULL;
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
