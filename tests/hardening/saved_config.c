/* The file the game saves its settings in (FS_IsSavedConfig and the readers and
 * writers around it, src/PC/universal/com_files.c): a player's
 * players/<profile>/config_mp.cfg, or a dedicated server's config_mp_server.cfg.
 *
 * With a mod in use the search order is the mod's archive, the mod's folder, an
 * archive in main/ and main/ itself. Each of the first three here holds a file
 * with the settings file's name. The game must read and write the one in main/,
 * and report no file at all when only the others exist. A mod's own
 * default_mp.cfg must still win, as in the original. A change of game folder
 * (FS_Restart) must queue no config: the original queued config_mp.cfg by its
 * bare name, which any of the three could supply.
 *
 * Built twice, as the client and with DEDICATED. */
#include "common_types.h"
#include "imports.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#ifdef DEDICATED
#define SAVED "config_mp_server.cfg"
#else
#define SAVED "players/lantern/config_mp.cfg"
#endif

static int failures;
#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

fileHandleData_t fsh[74];
searchpath_t *fs_searchpaths;
char fs_gamedir[256] = "lampmod";
int fs_numServerIwds, fs_serverIwds[1024], fs_fakeChkSum, com_fileAccessed, fs_checksumFeed;
char lastValidBase[COD2_OSPATH], lastValidGame[256];
const char *fs_defaultConfigName = "default_mp.cfg";
static dvar_t home, zero, profile, game;
const dvar_t *fs_homepath = &home, *fs_basepath = &home, *fs_cdpath = &zero, *fs_debug = &zero, *fs_restrict = &zero;
const dvar_t *fs_copyfiles = &zero, *fs_gameDirVar = &game, *com_playerProfile = &profile, *fs_ignoreLocalized = &zero;
static char queued[256];

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_Error(int code, const char *fmt, ...) { (void)code; fprintf(stderr, "Com_Error: %s\n", fmt); exit(1); }
const char *va(const char *fmt, ...)
{
    static char text[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    return text;
}
void Cbuf_AddText(const char *text) { strncat(queued, text, sizeof(queued) - strlen(queued) - 1); }
qboolean Com_SafeMode(void) { return 0; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int I_strnicmp(const char *a, const char *b, int n) { return strncasecmp(a, b, (size_t)n); }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, (size_t)size, "%s", src); }
int Com_CrtRand(void) { return 1; }
const char *Dvar_GetString(const char *name) { (void)name; return profile.current.string; }
const char *Com_GetExtensionSubString(const char *name) { const char *dot = strrchr(name, '.'); return dot ? dot : ""; }
FILE *FS_FileOpen(const char *path, const char *mode) { return fopen(path, mode); }
int FS_FileClose(FILE *f) { return fclose(f); }
qboolean FS_UseSearchPath(const searchpath_t *s) { (void)s; return 1; }
qboolean FS_FilenameCompare(const char *a, const char *b) { return strcasecmp(a, b) != 0; }
qboolean FS_PureIgnoresExtension(const char *e) { return !strcasecmp(e, ".cfg"); }
long int FS_HashFileName(const char *name, int size) { (void)name; (void)size; return 0; }
fileHandle_t FS_HandleForFile(qboolean stream) { (void)stream; return 1; }
int FS_filelength(fileHandle_t f) { (void)f; return 1; }
qboolean FS_CreatePath(char *path)
{
    for (char *p = path + strlen(home.current.string) + 1; *p; ++p)
        if (*p == '/') {
            *p = 0;
            mkdir(path, 0755);
            *p = '/';
        }
    return 0;
}
/* FS_Restart's surroundings; the search paths stay as the test made them. */
void FS_Shutdown(qboolean close) { (void)close; }
void FS_Startup(const char *name) { (void)name; }
void SEH_Init_StringEd(void) { }
void SEH_UpdateLanguageInfo(void) { }
void FS_SetRestrictions(void) { }
int FS_ReadFile(const char *name, void **buffer) { (void)name; (void)buffer; return 1; }
int unzSetCurrentFileInfoPosition(unzFile z, unsigned long p) { (void)z; (void)p; return 0; }
int unzOpenCurrentFile(unzFile z) { (void)z; return 0; }

extern const char *Cod2x_ConfigGame(const char *game, const char *qpath);
#include "saved_config_source.h"

static pack_t modPack, mainPack;
static directory_t modDir, mainDir;
static searchpath_t paths[4];

static void archive(pack_t *pack, const char *name)
{
    static fileInPack_t entries[2][2];
    static fileInPack_t *tables[2][1];
    int which = pack == &mainPack;
    static char names[2][2][64];
    snprintf(names[which][0], 64, "%s", name);
    snprintf(names[which][1], 64, "default_mp.cfg");
    entries[which][0].name = names[which][0];
    entries[which][1].name = names[which][1];
    entries[which][0].next = (intptr_t)&entries[which][1];
    tables[which][0] = &entries[which][0];
    pack->hashTable = tables[which];
    pack->hashSize = 1;
}

static void place(const char *relative, const char *text)
{
    char path[1100];
    FILE *f;
    snprintf(path, sizeof(path), "%s/%s", home.current.string, relative);
    FS_CreatePath(path);
    f = fopen(path, "wb");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

/* "archive", the text of the loose file the game opened, or "none". */
static const char *opened(const char *name)
{
    static char text[64];
    fileHandle_t f;
    memset(fsh, 0, sizeof(fsh));
    FS_FOpenFileRead_Internal(name, &f, 0, 0, 0);
    if (!f)
        return "none";
    if (fsh[f].zipFile)
        return "archive";
    memset(text, 0, sizeof(text));
    fread(text, 1, sizeof(text) - 1, fsh[f].handleFiles.file.o);
    fclose(fsh[f].handleFiles.file.o);
    return text;
}

int main(int argc, char **argv)
{
    char path[1100];
    fileHandle_t f;
    if (argc != 2)
        return 2;
    home.current.string = argv[1];
    zero.current.string = "";
    profile.current.string = "lantern";
    game.current.string = "lampmod";
    zero.current.integer = 0;
    archive(&modPack, SAVED);
    archive(&mainPack, SAVED);
    snprintf(modDir.path, sizeof(modDir.path), "%s", argv[1]);
    snprintf(modDir.gamedir, sizeof(modDir.gamedir), "lampmod");
    snprintf(mainDir.path, sizeof(mainDir.path), "%s", argv[1]);
    snprintf(mainDir.gamedir, sizeof(mainDir.gamedir), "main");
    paths[0].pack = &modPack;
    paths[1].dir = &modDir;
    paths[2].pack = &mainPack;
    paths[3].dir = &mainDir;
    for (int i = 0; i < 3; ++i)
        paths[i].next = (intptr_t)&paths[i + 1];
    fs_searchpaths = paths;

    /* No file of the player's yet: the others are not taken for it. */
    place("lampmod/" SAVED, "mod");
    CHECK(!strcmp(opened(SAVED), "none"));
    CHECK(FS_FOpenFileRead_Internal(SAVED, NULL, 0, 0, 0) == -1);

    place("main/" SAVED, "own");
    CHECK(!strcmp(opened(SAVED), "own"));
    CHECK(FS_FOpenFileRead_Internal(SAVED, NULL, 0, 0, 0) == 1);
    paths[0].pack = NULL; /* only the mod's loose file is before the player's */
    CHECK(!strcmp(opened(SAVED), "own"));
    paths[0].pack = &modPack;

    /* Saved in main/, not in the mod's folder. */
    memset(fsh, 0, sizeof(fsh));
    f = FS_FOpenFileWrite(SAVED);
    CHECK(f);
    if (f) {
        fputs("saved", fsh[f].handleFiles.file.o);
        fclose(fsh[f].handleFiles.file.o);
    }
    snprintf(path, sizeof(path), "%s/main/%s", argv[1], SAVED);
    {
        char text[16] = "";
        FILE *own = fopen(path, "rb");
        if (own) {
            fread(text, 1, sizeof(text) - 1, own);
            fclose(own);
        }
        CHECK(!strcmp(text, "saved"));
    }

    /* A mod's defaults still come from the mod. */
    CHECK(!strcmp(opened("default_mp.cfg"), "archive"));
    CHECK(fsh[1].zipFile == &modPack);

    /* Joining a mod, and leaving it. */
    FS_Restart(1);
    game.current.string = "";
    FS_Restart(2);
    CHECK(!queued[0]);
    if (queued[0])
        fprintf(stderr, "queued: %s", queued);

    if (failures)
        fprintf(stderr, "saved_config: %d failed\n", failures);
    else
        puts("saved_config: all checks passed");
    return failures != 0;
}
