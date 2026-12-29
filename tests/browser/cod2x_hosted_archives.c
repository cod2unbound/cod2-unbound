/* Which archives a CoD2x game in the browser loads while it runs a saved server, before it, after it and as a guest.
 * The engine's own file code reads real archives from the folders the page makes: /install for the game, /server for
 * the saved server and /home for the player. */
#undef NDEBUG
#include "PC/universal/com_files.c"
#include "PC/qcommon/cod2x_policy.c"
#include "web/hosted_server.c"
#include <assert.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

/* ---- The engine around it ------------------------------------------------------------------------------- */

char fs_gamedir[256], lastValidBase[COD2_OSPATH], lastValidGame[256];
searchpath_t *fs_searchpaths;
int fs_loadStack, fs_fakeChkSum, fs_checksumFeed, com_fileAccessed, cl_connectedToPureServer;
fileHandleData_t fsh[74];
int fs_serverIwds[1024], fs_numServerReferencedIwds, fs_serverReferencedIwds[1024];
char *fs_serverIwdNames[1024], *fs_serverReferencedIwdNames[1024];
static dvar_t base, home, cd, game, basegame, off, running;
const dvar_t *fs_basepath = &base, *fs_homepath = &home, *fs_cdpath = &cd, *fs_gameDirVar = &game,
             *fs_basegame = &basegame, *fs_debug = &off, *fs_copyfiles = &off, *fs_restrict = &off,
             *fs_useOldAssets = &off, *fs_ignoreLocalized = &off, *com_sv_running = &running;
void *imp_com_sv_running = &com_sv_running;
static clientConnection_t connection;
clientConnection_t *clc;
const dvar_t *com_playerProfile;
static char logged[1 << 16];

void Com_Printf(const char *format, ...) { (void)format; }
void Com_DPrintf(const char *format, ...) { (void)format; }
void Com_Error(int level, const char *format, ...) { (void)level, puts(format), assert(!"error"); }
int Com_sprintf(char *to, int size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int length = vsnprintf(to, size, format, args);
    va_end(args);
    return length;
}
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int I_strnicmp(const char *a, const char *b, int n) { return strncasecmp(a, b, n); }
int I_strncmp(const char *a, const char *b, int n) { return strncmp(a, b, n); }
void I_strncpyz(char *to, const char *from, int size) { snprintf(to, size, "%s", from); }
char *I_strlwr(char *text)
{
    for (char *p = text; *p; ++p)
        *p = (char)tolower((unsigned char)*p);
    return text;
}
Bool I_islower(int letter) { return !!islower(letter); }
int ___tolower(int letter) { return tolower(letter); }
FILE *FS_FileOpen(const char *name, const char *mode) { return fopen(name, mode); }
int FS_FileClose(FILE *file) { return fclose(file); }
size_t FS_FileRead(void *to, size_t size, size_t count, FILE *file) { return fread(to, size, count, file); }
int FS_FileSeek(FILE *file, long offset, int whence) { return fseek(file, offset, whence); }
int Sys_DirectoryHasContents(const char *path) { (void)path; return 1; }
qboolean SEH_GetLanguageIndexForName(const char *name, int *index) { (void)name, (void)index; return 0; }
const char *SEH_GetLanguageName(const int language) { (void)language; return "english"; }
void *Z_MallocInternal(int size) { return calloc(1, size); }
void Z_FreeInternal(void *memory) { free(memory); }
unsigned int Com_BlockChecksum(const void *data, int length) { return length ? *(const unsigned *)data : 0; }
unsigned int Com_BlockChecksumKey(void *data, int length, int key) { return Com_BlockChecksum(data, length) ^ key; }
int Dvar_GetInt(const char *name) { (void)name; return 0; }
const char *Dvar_GetString(const char *name) { (void)name; return ""; }
const char *CL_GetConfigString(int index) { (void)index; return ""; }
int Cod2x_GameVersion(void) { return 6; }
void Cod2x_IwdLogDirectory(const char *directory, const char *path, const char *mod, int version, const char *names)
{
    (void)directory, (void)path, (void)mod, (void)version, (void)names;
}
void Cod2x_IwdLogFile(const char *directory, const char *file, int reason)
{
    size_t used = strlen(logged);
    const char *how = !reason ? "skip" : reason == COD2X_IWD_ALLOWED ? "own" : "load";
    snprintf(logged + used, sizeof(logged) - used, "%s %s/%s\n", how, directory, file);
}
int FS_SV_FOpenFileRead(const char *name, fileHandle_t *file) { (void)name, (void)file; return 0; }
int FS_iwIwd(char *iwd, char *folder)
{
    return Cod2x_IwdStock(iwd, folder, 6);
}

/* The names a player is told, as src/PC/qcommon/files.c puts them together. */
const char *FS_ReferencedIwdNames(void)
{
    static char list[4096];
    *list = 0;
    for (searchpath_t *at = fs_searchpaths; at; at = (searchpath_t *)at->next)
        if (at->pack && (at->pack->referenced || strncasecmp(at->pack->iwdGamename, "main", 4)))
            snprintf(list + strlen(list), sizeof(list) - strlen(list), "%s%s/%s", *list ? " " : "",
                     at->pack->iwdGamename, at->pack->iwdBasename);
    return list;
}
const char *FS_ReferencedIwdChecksums(void)
{
    static char list[4096];
    *list = 0;
    for (searchpath_t *at = fs_searchpaths; at; at = (searchpath_t *)at->next)
        if (at->pack && (at->pack->referenced || strncasecmp(at->pack->iwdGamename, "main", 4)))
            strcat(list, "7 ");
    return list;
}

char **Sys_ListFiles(const char *folder, const char *extension, const char *filter, int *count, qboolean subfolders)
{
    (void)filter, (void)subfolders;
    char **list = calloc(65, sizeof(*list));
    DIR *open = opendir(folder);
    *count = 0;
    for (struct dirent *entry; open && (entry = readdir(open));) {
        const char *dot = strrchr(entry->d_name, '.');
        if (dot && !strcasecmp(dot + 1, extension) && *count < 64)
            list[(*count)++] = strdup(entry->d_name);
    }
    if (open)
        closedir(open);
    return list;
}
void Sys_FreeFileList(char **list)
{
    for (int i = 0; list[i]; ++i)
        free(list[i]);
    free(list);
}

/* ---- The test ------------------------------------------------------------------------------------------- */

static void number(FILE *file, unsigned value, int bytes)
{
    for (; bytes--; value >>= 8)
        fputc(value & 255, file);
}

/* An archive with one stored file of four bytes. */
static void archive(const char *path, const char *inside)
{
    FILE *file = fopen(path, "wb");
    unsigned length = (unsigned)strlen(inside), crc = 0xd87f7e0cu;
    assert(file);
    for (int central = 0; central < 2; ++central) {
        fputs(central ? "PK\1\2" : "PK\3\4", file);
        if (central)
            number(file, 20, 2);
        number(file, 20, 2), number(file, 0, 4), number(file, 0, 4), number(file, crc, 4);
        number(file, 4, 4), number(file, 4, 4), number(file, length, 2), number(file, 0, 2);
        if (central)
            number(file, 0, 10), number(file, 0, 4);
        fputs(inside, file);
        if (!central)
            fputs("test", file);
    }
    fputs("PK\5\6", file);
    number(file, 0, 4), number(file, 1, 2), number(file, 1, 2);
    number(file, 46 + length, 4), number(file, 34 + length, 4), number(file, 0, 2);
    assert(!fclose(file));
}

/* What the game does whenever it reads its folders, in its own order. */
static void read_folders(void)
{
    while (fs_searchpaths) {
        searchpath_t *next = (searchpath_t *)fs_searchpaths->next;
        if (fs_searchpaths->pack)
            unzClose(fs_searchpaths->pack->handle);
        fs_searchpaths = next;
    }
    *logged = 0;
    const char *paths[] = {cd.current.string, base.current.string, home.current.string};
    for (int mod = 0; mod < 2; ++mod)
        for (int i = 0; i < 3; ++i)
            if (*paths[i] && (!mod || *game.current.string))
                FS_AddGameDirectory(paths[i], mod ? game.current.string : "main", 0, 0);
}

static pack_t *loaded(const char *path)
{
    for (searchpath_t *at = fs_searchpaths; at; at = (searchpath_t *)at->next)
        if (at->pack && !strcmp(at->pack->iwdFilename, path))
            return at->pack;
    return NULL;
}

static void state(int server_runs, int player)
{
    running.current.enabled = server_runs;
    connection.state = player;
    read_folders();
}

static const char *const own[] = {
    "/server/main/zz_rigonce.iwd", "/server/main/zpam410.iwd", "/server/main/zpam_maps_v5.iwd",
    "/server/main/zpam410_extra.iwd"};
static void server_folder(int there)
{
    for (int i = 0; i < 4; ++i) {
        if (!loaded(own[i]) != !there)
            printf("%s: %s\n%s", own[i], there ? "left out" : "loaded", logged);
        assert(!loaded(own[i]) == !there);
    }
}

int main(void)
{
    const char *folders[] = {"/install", "/install/main", "/server", "/server/main", "/server/proofmod", "/home", "/home/main", "/home/proofmod"};
    for (int i = 0; i < 8; ++i)
        mkdir(folders[i], 0700);
    archive("/install/main/iw_00.iwd", "maps/mp/mp_toujane.d3dbsp");
    archive("/install/main/somebodys.iwd", "maps/mp/mp_other.d3dbsp");
    archive("/home/main/downloaded.iwd", "maps/mp/mp_downloaded.d3dbsp");
    archive("/home/main/zz_wanted.0000002a.iwd", "maps/mp/mp_wanted.d3dbsp");
    /* Another server's mod of the same name, which the player downloaded. */
    archive("/home/proofmod/z_mod.iwd", "maps/mp/mp_another.d3dbsp");
    archive("/server/main/zz_rigonce.iwd", "maps/mp/mp_rigonce.d3dbsp");
    archive("/server/main/zpam410.iwd", "new");
    archive("/server/main/zpam409.iwd", "old");
    archive("/server/main/zpam_maps_v5.iwd", "new_maps");
    archive("/server/main/zpam_maps_v4.iwd", "old_maps");
    archive("/server/main/zpam410_extra.iwd", "beside");
    archive("/server/proofmod/z_mod.iwd", "maps/mp/mp_inmod.d3dbsp");
    basegame.current.string = cd.current.string = "";
    home.current.string = "/home";

    /* A page that hosts nothing: the client's rule for every folder, and nobody asks for /server. */
    base.current.string = "/install";
    game.current.string = "";
    state(0, CA_DISCONNECTED);
    assert(loaded("/install/main/iw_00.iwd") && !loaded("/install/main/somebodys.iwd") && !loaded("/home/main/downloaded.iwd"));
    state(1, CA_ACTIVE);
    assert(loaded("/install/main/iw_00.iwd") && !loaded("/install/main/somebodys.iwd") && !loaded("/home/main/downloaded.iwd"));

    /* A saved server: before the client has a connection at all, before the first map, and while it runs. */
    base.current.string = "/server";
    cd.current.string = "/install";
    running.current.enabled = 0;
    clc = NULL;
    game.current.string = "proofmod";
    read_folders();
    assert(loaded("/server/proofmod/z_mod.iwd") && !loaded("/home/proofmod/z_mod.iwd"));
    game.current.string = "";
    read_folders();
    server_folder(1);
    clc = &connection;
    const int steps[][2] = {{0, CA_DISCONNECTED}, {0, CA_CINEMATIC}, {1, CA_CHALLENGING}, {1, CA_ACTIVE}, {1, CA_CONNECTED}};
    for (int i = 0; i < 5; ++i) {
        state(steps[i][0], steps[i][1]);
        server_folder(1);
        assert(strstr(logged, "own /server/main/zz_rigonce.iwd") && strstr(logged, "load /install/main/iw_00.iwd"));
        /* One zPAM and one of its map packs. The player's folder and the game's keep the client's rule. */
        assert(!loaded("/server/main/zpam409.iwd") && !loaded("/server/main/zpam_maps_v4.iwd"));
        assert(loaded("/install/main/iw_00.iwd") && !loaded("/install/main/somebodys.iwd") && !loaded("/home/main/downloaded.iwd"));
    }

    /* The map can be read, and whoever joins hears its name. */
    pack_t *map = loaded("/server/main/zz_rigonce.iwd");
    fileInPack_t *inside = map->hashTable[FS_HashFileName("maps/mp/mp_rigonce.d3dbsp", map->hashSize)];
    assert(inside && !strcmp(inside->name, "maps/mp/mp_rigonce.d3dbsp"));
    map->referenced = 1;
    loaded("/install/main/iw_00.iwd")->referenced = 1;
    assert(!strcmp(Web_GuestIwdNames(), "main/zz_rigonce") && !strcmp(Web_GuestIwdChecksums(), "7"));

    /* A map in the server's mod loads beside the ones in main. */
    game.current.string = "proofmod";
    state(1, CA_ACTIVE);
    server_folder(1);
    assert(!loaded("/home/proofmod/z_mod.iwd"));
    assert(loaded("/server/proofmod/z_mod.iwd") && strstr(Web_GuestIwdNames(), "proofmod/z_mod"));

    /* An error or "killserver" ends it without that: the engine is told to read its folders again, once. Not when it
       restarts the match by itself, which goes on with the same map. */
    assert(!Web_LeftServerFiles("EXE_SERVERKILLED"));
    running.current.enabled = 0;
    connection.state = CA_DISCONNECTED;
    assert(!Web_LeftServerFiles("EXE_SERVERRESTARTTIMEWRAP") && Web_LeftServerFiles("EXE_SERVERKILLED"));
    game.current.string = "";
    read_folders();
    server_folder(0);
    assert(!loaded("/server/proofmod/z_mod.iwd") && !Web_LeftServerFiles("EXE_SERVERKILLED"));
    state(1, CA_ACTIVE);
    server_folder(1);

    /* The player leaves: the game reads its folders while the server still stands. Then in the menu, on the way to
       another server, and on it. The archive that server names comes from the player's folder. */
    game.current.string = "";
    const int after[][2] = {{1, CA_DISCONNECTED}, {0, CA_DISCONNECTED}, {0, CA_CONNECTING}};
    for (int i = 0; i < 3; ++i) {
        state(after[i][0], after[i][1]);
        server_folder(0);
        assert(loaded("/install/main/iw_00.iwd"));
    }
    Cod2x_IwdSystemInfo("iw_00 zz_wanted");
    state(0, CA_CONNECTED);
    server_folder(0);
    assert(loaded("/home/main/zz_wanted.0000002a.iwd") && !loaded("/home/main/downloaded.iwd"));
    /* A guest of this server takes the archive under its name. */
    Cod2x_IwdSystemInfo("iw_00 zz_rigonce");
    archive("/home/main/zz_rigonce.iwd", "maps/mp/mp_rigonce.d3dbsp");
    base.current.string = "/install";
    cd.current.string = "";
    state(0, CA_CONNECTED);
    assert(loaded("/home/main/zz_rigonce.iwd") && !loaded("/home/main/zz_wanted.0000002a.iwd"));

    /* zPAM's site has zPAM's own packs and nothing else of the server's. */
    assert(Web_ZpamHasFile("main/zpam336.iwd") && Web_ZpamHasFile("main/ZPAM_maps_v5.iwd"));
    assert(!Web_ZpamHasFile("main/zpam.iwd") && !Web_ZpamHasFile("main/zpam336_x.iwd") && !Web_ZpamHasFile("mod/zpam336.iwd"));

    puts("PASS a saved CoD2x server loads its own archives while it is the server, and nothing else changes");
}
