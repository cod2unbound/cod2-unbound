/* Feeder 50. File IDs belong to one scan. Neither a server field nor a
   command argument supplies a path for a file operation. */
#include <sys/stat.h>
#if !COD2_WINDOWS_NATIVE
#include <unistd.h>
#endif
extern void I_strncat(char *, int, const char *);
#include "PC/qcommon/demo_facts.h"
extern char **Sys_ListFiles(const char *, const char *, const char *, int *, qboolean);
extern void Sys_FreeFileList(char **);
extern const dvar_t *fs_basepath;
extern int CL_RecordingBusy147(void);
extern void CL_PlayRecording147(const char *path, const char *relative);
extern void Menu_SetFeederSelection(displayContextDef_t *, menuDef_t *, int, int, const char *);
enum { RECORDING_LIMIT = 20000, RECORDING_DIRS = 5000 };
typedef struct {
    char path[COD2_OSPATH], relative[256], game[256], title[256], map[64], player[64], server[256];
    char date[32], duration[24], mode[32], version[32];
    size_t rootLen; /* start of the first component below the trusted root */
    int installed;
    unsigned long long inode, device;
    time_t modified;
    long long size, length;
    int done, damaged;
} MenuRecording;

static struct {
    MenuRecording *files;
    int rows[RECORDING_LIMIT], count, capacity, shown, selected, next, folders, sort, ascending;
    char query[256], notice[1024], info[2048];
    FILE *stream;
    demoFacts_t *facts;
    menuDef_t *dialog;
    int opened, pending;
} library147;

static void RecordingCloseReader(void)
{
    if (library147.facts)
        DemoFacts_Close(library147.facts);
    if (library147.stream)
        fclose(library147.stream);
    library147.stream = NULL;
    library147.facts = NULL;
}

static void RecordingClose(void)
{
    RecordingCloseReader();
    free(library147.files);
    memset(&library147, 0, sizeof(library147));
    library147.selected = library147.pending = -1;
}

void UI_Cod2xRecordingsInit(void)
{
    RecordingClose();
    Dvar_RegisterString("ui_demoBrowserFilterText", "", 0x1000);
    Dvar_RegisterString("ui_demoBrowserName", "", 0x1000);
    Dvar_RegisterString("ui_demoBrowserStatus", "", 0x1000);
    Dvar_RegisterInt("ui_demoBrowserSort", 4, 0, 5, 0x1000);
}

static int RecordingComponent(const char *s)
{
    if (!s || !s[0] || s[0] == '.' || strpbrk(s, "/\\:"))
        return 0;
    for (; *s; ++s)
        if ((unsigned char)*s < 32)
            return 0;
    return 1;
}

static int RecordingStat(const char *path, struct stat *info, int folder)
{
#if COD2_WINDOWS_NATIVE
    if (stat(path, info))
#else
    if (lstat(path, info))
#endif
        return 0;
    return (info->st_mode & S_IFMT) == (folder ? S_IFDIR : S_IFREG);
}

static void RecordingScan(const char *game, const char *dir, const char *prefix, int depth,
                          size_t rootLen, int installed)
{
    if (depth > 4 || library147.count >= RECORDING_LIMIT || library147.folders >= RECORDING_DIRS)
        return;
    struct stat status;
    if (!RecordingStat(dir, &status, 1))
        return;
    ++library147.folders;
    for (int sub = 0; sub <= 1; ++sub) {
        int count = 0;
        char **names = Sys_ListFiles(dir, sub ? "/" : "dm_1", NULL, &count, sub);
        for (int i = 0; i < count && library147.count < RECORDING_LIMIT; ++i) {
            char path[COD2_OSPATH], rel[256];
            if (!RecordingComponent(names[i]) ||
                snprintf(path, sizeof(path), "%s/%s", dir, names[i]) >= (int)sizeof(path) ||
                snprintf(rel, sizeof(rel), "%s%s%s", prefix, names[i], sub ? "/" : "") >= 249)
                continue;
            if (sub) {
                RecordingScan(game, path, rel, depth+1, rootLen, installed);
                continue;
            }
            int len = (int)strlen(rel);
            if (len <= 5 || I_stricmp(rel+len-5, ".dm_1") || !RecordingStat(path, &status, 0))
                continue;
            if (library147.capacity == library147.count) {
                int next = library147.capacity ? 2*library147.capacity : 64;
                if (next > RECORDING_LIMIT)
                    next = RECORDING_LIMIT;
                MenuRecording *more = realloc(library147.files, next * sizeof(*more));
                if (!more) {
                    library147.folders = RECORDING_DIRS;
                    break;
                }
                library147.files = more;
                library147.capacity = next;
            }
            MenuRecording *entry = library147.files+library147.count++;
            memset(entry, 0, sizeof(*entry));
            I_strncpyz(entry->path, path, sizeof(entry->path));
            I_strncpyz(entry->game, game, sizeof(entry->game));
            I_strncpyz(entry->relative, rel, sizeof(entry->relative));
            I_strncpyz(entry->title, rel, len-4);
            entry->rootLen = rootLen;
            entry->installed = installed;
            entry->device = status.st_dev;
            entry->inode = status.st_ino;
            entry->modified = status.st_mtime;
            entry->size = status.st_size;
            struct tm *stamp = localtime(&entry->modified);
            if (stamp)
                strftime(entry->date, sizeof(entry->date), "%Y-%m-%d %H:%M", stamp);
        }
        if (names)
            Sys_FreeFileList(names);
    }
}

static const char *RecordingColumn(const MenuRecording *e, int column)
{
    switch (column) {
    case 0: return e->title;
    case 1: return e->damaged ? UI_SafeTranslateString("COD2X_DEMOS_DAMAGED") : e->map;
    case 2: return e->player;
    case 3: return e->server;
    case 4: return e->date;
    case 5: return e->duration;
    default: return "";
    }
}

static int RecordingOrder(const void *left, const void *right)
{
    MenuRecording *a = library147.files+*(const int *)left, *b = library147.files+*(const int *)right;
    int col = library147.sort, cmp;
    if (col == 4)
        cmp = (a->modified>b->modified) - (a->modified<b->modified);
    else if (col == 5)
        cmp = (a->length>b->length) - (a->length<b->length);
    else
        cmp = I_stricmp(RecordingColumn(a, col), RecordingColumn(b, col));
    return cmp ? (library147.ascending ? cmp : -cmp) : strcmp(a->path, b->path);
}

static int RecordingMatch(const MenuRecording *entry)
{
    size_t n = strlen(library147.query);
    if (!n)
        return 1;
    for (int i = 0; i < 6; ++i)
        for (const char *p = RecordingColumn(entry, i); *p; ++p)
            if (!I_strnicmp(p, library147.query, n))
                return 1;
    return 0;
}

static void RecordingRows(displayContextDef_t *dc)
{
    library147.shown = 0;
    for (int i = 0; i < library147.count; ++i)
        if (RecordingMatch(library147.files+i))
            library147.rows[library147.shown++] = i;
    qsort(library147.rows, library147.shown, sizeof(int), RecordingOrder);
    int row = 0;
    for (int i = 0; i < library147.shown; ++i)
        if (library147.rows[i] == library147.selected)
            row = i;
    library147.selected = library147.shown ? library147.rows[row] : -1;
    if (library147.shown)
        Menu_SetFeederSelection(dc, NULL, 50, row, NULL);
    Dvar_SetFromStringByName("ui_demoBrowserStatus", library147.shown ? "" :
        UI_SafeTranslateString(library147.count ? "COD2X_DEMOS_NOT_FOUND" : "COD2X_DEMOS_NONE"));
}

static void RecordingMods(const char *dir, size_t rootLen, int installed, int depth)
{
    if (library147.folders >= RECORDING_DIRS || library147.count >= RECORDING_LIMIT)
        return;
    ++library147.folders;
    int count = 0;
    char **names = Sys_ListFiles(dir, "/", NULL, &count, 1);
    for (int i = 0; i < count && library147.folders < RECORDING_DIRS; ++i) {
        char path[COD2_OSPATH];
        struct stat st;
        if (!RecordingComponent(names[i]) ||
            snprintf(path, sizeof(path), "%s/%s", dir, names[i]) >= (int)sizeof(path) ||
            !RecordingStat(path, &st, 1))
            continue;
        if (!I_stricmp(names[i], "demos")) {
            if (depth && I_stricmp(dir+rootLen, "movie"))
                RecordingScan(dir+rootLen, path, "", 0, rootLen, installed);
        } else if (depth < 3 && strlen(path+rootLen) < sizeof(library147.files->game)) {
            if (!installed && fs_basepath && fs_basepath->current.string &&
                !I_stricmp(path, fs_basepath->current.string))
                continue;
            RecordingMods(path, rootLen, installed, depth+1);
        }
    }
    if (names)
        Sys_FreeFileList(names);
}

static void RecordingRefresh(displayContextDef_t *dc)
{
    RecordingClose();
    library147.opened = 1;
    library147.sort = 4;
    Dvar_SetFromStringByName("ui_demoBrowserSort", "4");
    const char *roots[2] = {fs_homepath ? fs_homepath->current.string : NULL, fs_basepath ? fs_basepath->current.string : NULL};
    for (int root = 0; root < 2; ++root) {
        if (!roots[root] || !roots[root][0] || (root && roots[0] && !strcmp(roots[0], roots[1])))
            continue;
        RecordingMods(roots[root], strlen(roots[root])+1, root, 0);
    }
    I_strncpyz(library147.query, Dvar_GetVariantString("ui_demoBrowserFilterText"), sizeof(library147.query));
    RecordingRows(dc);
}

static int RecordingRead(void *file, void *out, int bytes)
{
    return (int)fread(out, 1, bytes, file);
}

static int RecordingCurrent(const MenuRecording *entry)
{
    struct stat now;
    char path[COD2_OSPATH];
    I_strncpyz(path, entry->path, sizeof(path));
    for (char *p = path+entry->rootLen; *p; ++p) {
        if (*p != '/')
            continue;
        *p = 0;
        if (!RecordingStat(path, &now, 1))
            return 0;
        *p = '/';
    }
    return RecordingStat(path, &now, 0) && entry->size == now.st_size && entry->modified == now.st_mtime &&
        entry->device == now.st_dev && entry->inode == now.st_ino;
}

void UI_Cod2xRecordingsFrame(displayContextDef_t *dc)
{
    if (!InMenu(Menu_GetFocused(dc), "cod2x_demos"))
        return;
    if (!library147.opened)
        RecordingRefresh(dc);
    const char *query = Dvar_GetVariantString("ui_demoBrowserFilterText");
    if (strcmp(query, library147.query)) {
        I_strncpyz(library147.query, query, sizeof(library147.query));
        RecordingRows(dc);
    }
    if (library147.next >= library147.count)
        return;
    MenuRecording *e = library147.files + library147.next;
    if (!library147.facts && RecordingCurrent(e)) {
        library147.stream = FS_FileOpen(e->path, "rb");
        if (library147.stream)
            library147.facts = DemoFacts_Open(RecordingRead, library147.stream);
    }
    demoFacts_t *f = library147.facts;
    if (f && DemoFacts_Read(f, 64))
        return;
    if (f)
        DemoFacts_Finish(f);
    e->done = 1;
    e->damaged = !f || !f->partCount || f->stop == DEMO_STOP_DAMAGED || f->stop == DEMO_STOP_VERSION;
    if (f && f->partCount) {
        demoPart_t *part = f->parts;
        I_strncpyz(e->map, part->map, sizeof(e->map));
        I_strncpyz(e->mode, part->mode, sizeof(e->mode));
        I_strncpyz(e->server, part->server, sizeof(e->server));
        I_strncpyz(e->version, f->version, sizeof(e->version));
        if ((unsigned)part->recorder < (unsigned)f->playerCount)
            I_strncpyz(e->player, f->players[part->recorder].name, sizeof(e->player));
        e->length = f->length/1000;
        snprintf(e->duration, sizeof(e->duration), "%lld:%02lld", e->length/60, e->length%60);
    }
    RecordingCloseReader();
    ++library147.next;
    if (library147.query[0] || (library147.sort != 0 && library147.sort != 4))
        RecordingRows(dc);
}


int UI_Cod2xRecordingCount(void)
{
    return library147.shown;
}

const char *UI_Cod2xRecordingCell(int row, int column)
{
    if ((unsigned)row >= (unsigned)library147.shown)
        return "";
    return RecordingColumn(library147.files+library147.rows[row], column);
}

void UI_Cod2xRecordingSelect(int row)
{
    if ((unsigned)row < (unsigned)library147.shown)
        library147.selected = library147.rows[row];
}

static const char *RecordingDetails(int popup)
{
    if (popup)
        return library147.notice;
    if (library147.selected < 0 || !library147.files)
        return "";
    MenuRecording *e = library147.files+library147.selected;
    char *text = library147.info;
    size_t cap = sizeof(library147.info);
    snprintf(text, cap, "%s  %s\n", UI_SafeTranslateString("COD2X_DEMOS_FILE"), e->relative);
    const char *keys[] = {"COD2X_DEMOS_MAP", "COD2X_DEMOS_GAME_TYPE", "COD2X_DEMOS_PLAYER",
        "COD2X_DEMOS_SERVER", "COD2X_DEMOS_MOD", "COD2X_DEMOS_LENGTH", "COD2X_DEMOS_SIZE"};
    char size[32];
    snprintf(size, sizeof(size), "%.2f MiB", e->size/1048576.);
    const char *values[] = {e->map, e->mode, e->player, e->server, e->game, e->duration, size};
    for (unsigned i = 0; i < sizeof(keys)/sizeof(*keys); ++i) {
        size_t used = strlen(text);
        if (values[i][0])
            snprintf(text+used, cap-used, "%s  %s\n", UI_SafeTranslateString(keys[i]), values[i]);
    }
    if (!e->done || e->damaged)
        I_strncat(text, (int)cap, UI_SafeTranslateString(e->done ? "COD2X_DEMOS_DAMAGED" : "COD2X_DEMOS_READING"));
    else if (e->version[0])
        I_strncat(text, (int)cap, e->version);
    return text;
}

static int RecordingNewName(const char *s)
{
    if (!RecordingComponent(s) || strpbrk(s, "<>\"|?*") || strstr(s, "..") || strlen(s) > 180)
        return 0;
    size_t n = strcspn(s, ".");
    if (!n || s[strlen(s)-1] == '.' || s[strlen(s)-1] == ' ')
        return 0;
    if (n == 3 && (!I_strnicmp(s, "con", 3) || !I_strnicmp(s, "nul", 3) ||
                   !I_strnicmp(s, "prn", 3) || !I_strnicmp(s, "aux", 3)))
        return 0;
    return !(n == 4 && (!I_strnicmp(s, "com", 3) || !I_strnicmp(s, "lpt", 3)) &&
        s[3] >= '0' && s[3] <= '9');
}

extern int Sys_TrashRecording(const char *path);

static int RecordingRename(const char *from, const char *to)
{
#if COD2_WINDOWS_NATIVE
    return Win_Move(from, to, 0);
#elif COD2_HOSTED
#include "ui_cod2x_demos147/01.inc"
#else
    extern int Sys_RenameRecording(const char *, const char *);
    return Sys_RenameRecording(from, to);
#endif
}

/* Only change the selected home recording. If there is no system bin on
   this disk, keep a separate recoverable copy under an unlisted suffix. */
static const char *RecordingMove(const MenuRecording *e, int deleting, char *notice, size_t capacity)
{
    if (e->installed)
        return "Recordings in the game folder are read-only.";
    char dest[COD2_OSPATH];
    const char *name = Dvar_GetVariantString("ui_demoBrowserName");
    int dir = (int)(strrchr(e->path, '/')+1-e->path);
    if (!deleting && (!RecordingNewName(name) ||
        strlen(e->relative)-strlen(e->path+dir)+strlen(name)+5 >= 249))
        return "COD2X_DEMOS_ERROR_INVALID";
    if (CL_RecordingBusy147())
        return "COD2X_DEMOS_ERROR_IN_USE";
    if (!RecordingCurrent(e))
        return "COD2X_DEMOS_ERROR_MISSING";
    if (deleting && Sys_TrashRecording(e->path))
        return NULL;
    for (int n = 0; n < 1000; ++n) {
        int count;
        if (!deleting)
            count = snprintf(dest, sizeof(dest), "%.*s%s.dm_1", dir, e->path, name);
        else if (!n)
            count = snprintf(dest, sizeof(dest), "%s.deleted", e->path);
        else
            count = snprintf(dest, sizeof(dest), "%s.%d.deleted", e->path, n);
        if (count < 0 || count >= (int)sizeof(dest))
            return "COD2X_DEMOS_ERROR_INVALID";
        if (!strcmp(e->path, dest))
            return NULL;
        struct stat status;
        if (!RecordingStat(dest, &status, 0)) {
            if (!RecordingRename(e->path, dest))
                return deleting ? "COD2X_DEMOS_ERROR_DELETE" : "COD2X_DEMOS_ERROR_RENAME";
            if (deleting)
                snprintf(notice, capacity, "No trash on this drive. Kept as %s.", dest+dir);
            return NULL;
        }
        if (!deleting)
            return "COD2X_DEMOS_ERROR_EXISTS";
    }
    return "COD2X_DEMOS_ERROR_DELETE";
}

static void RecordingError(displayContextDef_t *dc, const char *key)
{
    const char *message = !strncmp(key, "COD2X_", 6) ? UI_SafeTranslateString(key) : key;
    I_strncpyz(library147.notice, message, sizeof(library147.notice));
    Menus_OpenByName(dc, "cod2x_demos_message");
}

void UI_Cod2xRecordingCommand(displayContextDef_t *dc, const char *action, const char *arg)
{
    menuDef_t *menu = Menu_GetFocused(dc);
    if (!menu || !library147.opened)
        return;
    if (menu == library147.dialog) {
        int deleting = InMenu(menu, "cod2x_demos_confirm") && !strcmp(action, "yes");
        if (!deleting && !(InMenu(menu, "cod2x_demos_rename") && !strcmp(action, "rename_ok")))
            return;
        int id = library147.pending;
        if ((unsigned)id >= (unsigned)library147.count)
            return;
        RecordingCloseReader();
        char notice[512] = "";
        const char *error = RecordingMove(library147.files+id, deleting, notice, sizeof(notice));
        Menus_Close(dc, menu);
        if (error)
            RecordingError(dc, error);
        else {
            RecordingRefresh(dc);
            if (*notice)
                Dvar_SetFromStringByName("ui_demoBrowserStatus", notice);
        }
        return;
    }
    if (!InMenu(menu, "cod2x_demos"))
        return;
    if (!strcmp(action, "refresh")) {
        RecordingRefresh(dc);
        return;
    }
    if (!strcmp(action, "sort") && arg[0] >= '0' && arg[0] <= '5' && !arg[1]) {
        int column = arg[0]-'0';
        library147.ascending = column == library147.sort ? !library147.ascending : column < 4;
        library147.sort = column;
        Dvar_SetFromStringByName("ui_demoBrowserSort", arg);
        RecordingRows(dc);
        return;
    }
    if (library147.selected < 0)
        return;
    MenuRecording *e = library147.files+library147.selected;
    if (!RecordingCurrent(e)) {
        RecordingError(dc, "COD2X_DEMOS_ERROR_MISSING");
        return;
    }
    if (!strcmp(action, "folder")) {
        Sys_RevealLocalFile(e->path, 1);
        return;
    }
    if (!strcmp(action, "play")) {
        if (e->damaged)
            RecordingError(dc, "COD2X_DEMOS_ERROR_DAMAGED");
        else
            CL_PlayRecording147(e->path, e->relative);
        return;
    }
    int deleting = !strcmp(action, "delete");
    if (!deleting && strcmp(action, "rename"))
        return;
    const char *leaf = strrchr(e->title, '/');
    Dvar_SetFromStringByName("ui_demoBrowserName", leaf ? leaf+1 : e->title);
    snprintf(library147.notice, sizeof(library147.notice), "%s\n%s",
             UI_SafeTranslateString("COD2X_DEMOS_CONFIRM_DELETE"), e->relative);
    if (Menus_OpenByName(dc, deleting ? "cod2x_demos_confirm" : "cod2x_demos_rename")) {
        library147.dialog = Menu_GetFocused(dc);
        library147.pending = library147.selected;
    }
}
