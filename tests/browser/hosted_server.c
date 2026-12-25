/* A saved server in the browser: which archives it loads, and which file a player gets.
 * Build with -Isrc -Isrc/headers and run it in an empty folder. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The few types the file needs, instead of the engine's headers. */
#define COMMON_TYPES_H
typedef int fileHandle_t;
typedef struct { union { const char *string; int enabled; } current; } dvar_t;
typedef struct { struct { union { FILE *o; } file; } handleFiles; int handleSync; void *zipFile; char name[256]; } fileHandleData_t;
enum { CA_DISCONNECTED, CA_CINEMATIC, CA_CONNECTING = 3, CA_CHALLENGING, CA_CONNECTED, CA_ACTIVE = 8 };
typedef struct { int state; } clientConnection_t;
clientConnection_t *clc;
#include "web/hosted_server.c"

fileHandleData_t fsh[74];
static dvar_t running, base, home;
const dvar_t *com_sv_running, *fs_basepath, *fs_homepath = &home;
static int fallback;

FILE *FS_FileOpen(const char *filename, const char *mode)
{
    /* /server and /opfs/home are folders of this test's own. */
    return fopen(filename + 1, mode);
}
int FS_filelength(fileHandle_t f)
{
    struct stat st;
    return fstat(fileno(fsh[f].handleFiles.file.o), &st) ? -1 : (int)st.st_size;
}
fileHandle_t FS_HandleForFile(int flags) { (void)flags; return 7; }
int FS_SV_FOpenFileRead(const char *filename, fileHandle_t *fp) { (void)filename; ++fallback; *fp = 3; return 33; }
static const char *names, *sums;
const char *FS_ReferencedIwdNames(void) { return names; }
const char *FS_ReferencedIwdChecksums(void) { return sums; }
int FS_iwIwd(char *iwd, char *folder)
{
    assert(!strcmp(folder, "main"));
    return !strncmp(iwd, "main/iw_", 8) || !strncmp(iwd, "main/localized_", 15);
}
static int allowed = 1, disconnected;
unsigned char Dvar_GetBool(const char *name)
{
    assert(!strcmp(name, "sv_allowDownload") || !strcmp(name, "sv_wwwDlDisconnected"));
    return !strcmp(name, "sv_allowDownload") ? allowed : disconnected;
}
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }

static int loads(const char *path)
{
    int loaded = 0;
    for (int once = 1; once; once = 0) {
#define return continue
#include "web/seams/com_files/02.inc"
#undef return
        loaded = 1;
    }
    return loaded;
}

static void put(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    assert(file && fputs(text, file) >= 0 && !fclose(file));
}

int main(void)
{
    fileHandle_t handle = -1;
    home.current.string = "/home";
    /* The engine opens its folders before it has its settings. */
    assert(loads("/home"));
    com_sv_running = &running;
    fs_basepath = &base;
    base.current.string = "/server";

    /* Its settings, its game type and its first map are looked for before it runs, some of them before the client has
       a connection at all. A download that brings a file of the same name must not be there yet. */
    clientConnection_t connection = {CA_DISCONNECTED};
    assert(!loads("/home") && loads("/server") && loads("/install"));
    clc = &connection;
    assert(!loads("/home"));
    connection.state = CA_CINEMATIC;
    assert(!loads("/home") && Web_OpenServerDownload("main/map.iwd", &handle) == 33 && handle == 3);
    /* It never ran, and the player joins another server, which can need them. */
    connection.state = CA_CONNECTING;
    assert(loads("/home"));
    /* While it runs, and after it has ended: the player's own archives are back for the next server. */
    for (int round = 0; round < 2; ++round) {
        connection.state = CA_ACTIVE;
        running.current.enabled = 1;
        assert(!loads("/home") && loads("/server") && loads("/install"));
        connection.state = CA_DISCONNECTED;
        running.current.enabled = 0;
        assert(loads("/home") && loads("/server") && loads("/install"));
        assert(Web_OpenServerDownload("main/map.iwd", &handle) == 33 && handle == 3);
    }
    /* A server from the game's own menu is the player's, with everything in their folder. */
    running.current.enabled = 1;
    base.current.string = "/install";
    assert(loads("/home") && Web_OpenServerDownload("main/map.iwd", &handle) == 33);
    base.current.string = "/server";

    assert(!mkdir("server", 0700) && !mkdir("server/main", 0700) && !mkdir("home", 0700) && !mkdir("home/main", 0700));
    put("server/main/map.iwd", "the server's");
    put("home/main/map.iwd", "another file of that name");
    put("home/main/mine.iwd", "the player's");
    fallback = 0;
    fsh[7].zipFile = &running;
    assert(Web_OpenServerDownload("main/map.iwd", &handle) == 12 && handle == 7);
    assert(!fsh[7].zipFile && !strcmp(fsh[7].name, "main/map.iwd") && !fclose(fsh[7].handleFiles.file.o));
    assert(!Web_OpenServerDownload("main/mine.iwd", &handle) && !handle);
    char longest[400];
    memset(longest, 'a', sizeof(longest));
    longest[sizeof(longest) - 1] = 0;
    assert(!Web_OpenServerDownload(longest, &handle) && !handle && !fallback);

    assert(!unlink("server/main/map.iwd") && !unlink("home/main/map.iwd") && !unlink("home/main/mine.iwd"));
    assert(!rmdir("server/main") && !rmdir("server") && !rmdir("home/main") && !rmdir("home"));

    /* The game's own archives stay out of what players are told, and each name keeps its checksum. */
    names = "proofmod/proofmod main/map main/iw_15 main/iw_00 main/localized_english_iw10 main/last";
    sums = "16 -13 18 -14 -58 7 ";
    assert(!strcmp(Web_GuestIwdNames(), "proofmod/proofmod main/map main/last"));
    assert(!strcmp(Web_GuestIwdChecksums(), "16 -13 7"));
    names = "main/iw_15 main/iw_00";
    sums = "18 -14 ";
    assert(!*Web_GuestIwdNames() && !*Web_GuestIwdChecksums());
    names = sums = "";
    assert(!*Web_GuestIwdNames() && !*Web_GuestIwdChecksums());

    /* What the relay passes on for this match, and nothing that it did not take. */
    const char *site = "https://play.example.org/match/files/abc";
    assert(!Web_MatchFilesAddress("main/map.iwd", 0));
    cod2_web_match_files(site, "main/map.iwd\nproofmod/zz_Last.iwd");
    assert(!strcmp(Web_MatchFilesAddress("main/map.iwd", 0), site));
    assert(!strcmp(Web_MatchFilesAddress("proofmod/zz_last.iwd", 0), site));
    assert(!Web_MatchFilesAddress("main/map", 0) && !Web_MatchFilesAddress("main/map.iwd2", 0));
    assert(!Web_MatchFilesAddress("", 0) && !Web_MatchFilesAddress("main/iw_01.iwd", 0));
    /* The host's own settings come first: another site, no downloads, and players who are sent away for them. */
    assert(!Web_MatchFilesAddress("main/map.iwd", 1));
    allowed = 0;
    assert(!Web_MatchFilesAddress("main/map.iwd", 0));
    allowed = disconnected = 1;
    assert(!Web_MatchFilesAddress("main/map.iwd", 0));
    disconnected = 0;
    static char names[9000];
    memset(names, 'a', sizeof(names) - 1);
    cod2_web_match_files(site, names);
    assert(!Web_MatchFilesAddress("main/map.iwd", 0));
    cod2_web_match_files("", "");
    assert(!Web_MatchFilesAddress("main/map.iwd", 0));

    puts("PASS a saved server loads and sends its own files only, and the player's come back after it");
}
