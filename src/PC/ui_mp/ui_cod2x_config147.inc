/* A profile is a document, not a command buffer. Keep the original bytes,
   including line endings, for every row the player has not changed. */
#include <time.h>
#include "PC/qcommon/com_fileaccess.h"
extern void Sys_RevealLocalFile(const char *path, int recording);
extern Bool Com_HasPlayerProfile(void);
extern int Com_BuildPlayerProfilePath(char *, int, const char *, ...);
extern const dvar_t *fs_homepath;
extern char fs_gamedir[256];
extern void FS_BuildOSPath(const char *, const char *, const char *, char *, size_t);
extern FILE *FS_FileOpen(const char *, const char *);
extern const char *Dvar_DisplayableLatchedValue(const dvar_t *);
extern void Dvar_SetCommand(const char *, const char *);
extern Bool Dvar_Cod2xCanSet(const char *, const char *);
extern void Dvar_AddFlags(const dvar_t *, int);
extern dvar_t *sortedDvars;
extern int I_strnicmp(const char *, const char *, size_t);
extern char *Key_KeynumToString(int, qboolean);

enum { CFG_OTHER, CFG_GAME, CFG_BIND, CFG_SCRIPT, CFG_MOD, CFG_UNKNOWN, CFG_MISSING };
enum { CFG_BYTES = 1024*1024, CFG_ROWS = 8192, CFG_BUCKETS = 4096 };
typedef struct {
    char *text;
    int offset, length, kind, remove, chosen, next;
    char name[96];
} ProfileLine;
typedef struct {
    ProfileLine *lines;
    char *original, *parsed;
    int size, count, saved, selected, visible, view, removed;
    int lookup[CFG_BUCKETS], rows[CFG_ROWS];
    unsigned checked;
    char path[COD2_OSPATH], filter[256], message[1024];
    menuDef_t *dialog;
} ProfileEditor;
static ProfileEditor profile;

static void ProfileClose(void)
{
    free(profile.lines);
    free(profile.original);
    free(profile.parsed);
    memset(&profile, 0, sizeof(profile));
}

void UI_Cod2xProfileInit(void)
{
    static const char *const fields[] = {"ui_configFilterText", "ui_configViewAll", "ui_configViewRemoved",
        "ui_configViewMissing", "ui_configPath", "ui_configToggle", "ui_configLine"};
    ProfileClose();
    for (unsigned i = 0; i < sizeof(fields)/sizeof(*fields); ++i)
        Dvar_RegisterString(fields[i], "", 0);
    Dvar_RegisterInt("ui_configView", 0, 0, 2, 0);
}

static int ProfilePath(char path[COD2_OSPATH])
{
    char file[128];
    if (!Com_HasPlayerProfile() || !fs_homepath || !fs_homepath->current.string[0])
        return 0;
    int n = Com_BuildPlayerProfilePath(file, sizeof(file), "config_mp.cfg");
    if (n <= 0 || n >= (int)sizeof(file) || strstr(file, "..") || strchr(file, '\\') ||
        strchr(file, ':') || strncmp(file, "players/", 8) || !strchr(file+8, '/') ||
        strcmp(strchr(file+8, '/'), "/config_mp.cfg") || strstr(fs_gamedir, "..") || strpbrk(fs_gamedir, "/\\:"))
        return 0;
    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, file, path, COD2_OSPATH);
    return *path && strlen(path) < COD2_OSPATH-48;
}

static int ProfileRead(const char *path, char **data)
{
    FILE *f = FS_FileOpen(path, "rb");
    if (!f)
        return -1;
    long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    char *buffer = n >= 0 && n <= CFG_BYTES ? malloc((size_t)n+1) : NULL;
    int ok = buffer && !fseek(f, 0, SEEK_SET) && fread(buffer, 1, n, f) == (size_t)n &&
             fgetc(f) == EOF && !ferror(f) && !memchr(buffer, 0, n);
    fclose(f);
    if (!ok) {
        free(buffer);
        return -1;
    }
    buffer[n] = 0;
    *data = buffer;
    return (int)n;
}

static const char *ProfileWord(const char *line, char *out, int room)
{
    line += strspn(line, " \t");
    int quoted = *line == '"';
    line += quoted;
    size_t n = strcspn(line, quoted ? "\"" : " \t");
    if (n >= (size_t)room || (quoted && line[n] != '"')) {
        *out = 0;
        return line + strlen(line);
    }
    memcpy(out, line, n);
    out[n] = 0;
    line += n+quoted;
    return line + strspn(line, " \t");
}

static const char *ProfileParse(ProfileLine *line)
{
    static const char *const builtins[] = {"cg_", "cl_", "com_", "con_", "fs_", "g_", "hud_", "in_",
        "loc_", "m_", "net_", "r_", "scr_", "snd_", "sv_", "ui_", "vid_", "voice_", "win_", "winvoice_"};
    char verb[16];
    const char *p = ProfileWord(line->text, verb, sizeof(verb));
    line->kind = CFG_OTHER;
    if (I_stricmp(verb, "set") && I_stricmp(verb, "seta") && I_stricmp(verb, "bind"))
        return NULL;
    p = ProfileWord(p, line->name, sizeof(line->name));
    if (!*line->name || !*p || strpbrk(line->name, " \t\";\\"))
        return NULL;
    if (!I_stricmp(verb, "bind")) {
        line->kind = CFG_BIND;
        return p;
    }
    /* Leave compound commands and comments alone. A quoted vstr script
       may contain semicolons inside the value. */
    const char *end = strrchr(p, '"');
    if ((*p == '"' && (end == p || end[1+strspn(end+1, " \t")])) ||
        (*p != '"' && (strchr(p, ';') || strstr(p, "//"))))
        return NULL;
    const dvar_t *d = Dvar_FindVar(line->name);
    line->kind = d && !(d->flags & 0x4000) ? CFG_GAME : CFG_UNKNOWN;
    for (unsigned i = 0; i < sizeof(builtins)/sizeof(*builtins); ++i)
        if (!I_strnicmp(line->name, builtins[i], (int)strlen(builtins[i])))
            line->kind = CFG_GAME;
    if (!I_strnicmp(line->name, "JumpersHeavenChallenge_", 23) || !I_strnicmp(line->name, "j4lChallenge_", 13) ||
        !I_stricmp(line->name, "JumpersHeavenLogin") || !I_stricmp(line->name, "j4lLogin") || !I_stricmp(line->name, "zk_login"))
        line->kind = CFG_MOD;
    return p;
}

static unsigned ProfileBucket(const char *s)
{
    unsigned h = 0;
    for (; *s; ++s)
        h = 31*h + ((unsigned char)*s | 32);
    return h % CFG_BUCKETS;
}

static int ProfileIndex(const char *name)
{
    for (int i = profile.lookup[ProfileBucket(name)]-1; i >= 0; i = profile.lines[i].next-1)
        if (!I_stricmp(profile.lines[i].name, name))
            return i;
    return -1;
}

/* Index every assignment before walking references from known commands. Each reachable
   assignment enters the queue once, even with forward references or cycles. */
static void ProfileScripts(void)
{
    int queue[CFG_ROWS], count = 0;
    for (int i = 0; i < profile.saved; ++i) {
        ProfileLine *line = profile.lines+i;
        if (line->kind == CFG_BIND || line->kind == CFG_GAME || line->kind == CFG_MOD)
            queue[count++] = i;
        if (line->kind != CFG_BIND && line->kind != CFG_OTHER) {
            unsigned bucket = ProfileBucket(line->name);
            line->next = profile.lookup[bucket];
            profile.lookup[bucket] = i+1;
        }
    }
    for (int k = 0; k < count; ++k) {
        const char *sep = " \t;\"";
        const char *p = profile.lines[queue[k]].text;
        while (*p) {
            p += strspn(p, sep);
            int length = (int)strcspn(p, sep);
            if (length == 4 && !I_strnicmp(p, "vstr", 4) && (p[4] == ' ' || p[4] == '\t')) {
                const char *target = p + 4 + strspn(p+4, " \t\"");
                size_t n = strcspn(target, sep);
                char name[96];
                if (n && n < sizeof(name)) {
                    memcpy(name, target, n);
                    name[n] = 0;
                    for (int i = ProfileIndex(name); i >= 0; i = profile.lines[i].next-1) {
                        ProfileLine *line = profile.lines+i;
                        if (!I_stricmp(line->name, name) && (line->kind == CFG_UNKNOWN || line->kind == CFG_MOD)) {
                            if (line->kind != CFG_MOD)
                                queue[count++] = i;
                            line->kind = CFG_SCRIPT;
                        }
                    }
                }
            }
            p += length;
        }
    }
    for (int i = 0; i < profile.saved; ++i)
        profile.lines[i].remove = profile.lines[i].kind == CFG_UNKNOWN;
}

static int ProfileLoad(char *bytes, int size, const char *path)
{
    /* A save or an external rewrite can reorder the file while this menu is open. */
    ProfileLine *old = profile.lines;
    int previous = !strcmp(path, profile.path) ? profile.saved : 0;
    profile.lines = NULL;
    ProfileClose();
    profile.original = bytes;
    profile.size = size;
    profile.parsed = malloc((size_t)size+1);
    profile.lines = calloc(CFG_ROWS, sizeof(ProfileLine));
    if (!profile.parsed || !profile.lines)
        goto fail;
    memcpy(profile.parsed, bytes, size+1);
    I_strncpyz(profile.path, path, sizeof(profile.path));
    for (int start = 0; start < size;) {
        if (profile.count == CFG_ROWS)
            goto fail;
        ProfileLine *line = profile.lines + profile.count++;
        line->offset = start;
        line->text = profile.parsed+start;
        int n = (int)strcspn(line->text, "\r\n");
        start += n;
        if (bytes[start] == '\r') ++start;
        if (bytes[start] == '\n') ++start;
        line->length = start-line->offset;
        line->text[n] = 0;
        ProfileParse(line);
    }
    profile.saved = profile.count;
    ProfileScripts();
    for (int i = 0; i < previous; ++i) {
        if (!old[i].chosen)
            continue;
        for (int j = ProfileIndex(old[i].name); j >= 0; j = profile.lines[j].next-1) {
            ProfileLine *line = profile.lines+j;
            if (!I_stricmp(line->name,old[i].name) &&
                (line->kind == CFG_UNKNOWN || line->kind == CFG_MOD || line->kind == CFG_SCRIPT)) {
                line->chosen = 1;
                line->remove = old[i].remove;
            }
        }
    }
    free(old);
    for (const dvar_t *d = sortedDvars; d && profile.count < CFG_ROWS; d = (const dvar_t *)d->next) {
        if (!(d->flags & 1) || d->flags & 0x4000 || ProfileIndex(d->name) >= 0 ||
            strlen(d->name) >= sizeof(profile.lines[0].name) || !strcmp(DisplaySetting(d->name), "****"))
            continue;
        ProfileLine *line = profile.lines + profile.count++;
        line->kind = CFG_MISSING;
        I_strncpyz(line->name, d->name, sizeof(line->name));
    }
    profile.selected = -1;
    profile.view = -1;
    Dvar_SetFromStringByName("ui_configPath", path);
    return 1;
fail:
    free(old);
    ProfileClose();
    return 0;
}

static const char *ProfileText(ProfileLine *line)
{
    static char value[2048];
    if (line->kind == CFG_MISSING) {
        const dvar_t *d = Dvar_FindVar(line->name);
        Com_sprintf(value, sizeof(value), "seta %s \"%s\"", line->name, d ? Dvar_DisplayableLatchedValue(d) : "");
        return value;
    }
    if (line->name[0] && !strcmp(DisplaySetting(line->name), "****"))
        return "****";
    return line->text;
}

static int ProfileMatches(const char *text, const char *filter)
{
    if (!*filter)
        return 1;
    int n = (int)strlen(filter);
    for (; *text; ++text)
        if (!I_strnicmp(text, filter, n))
            return 1;
    return 0;
}

static void ProfileLabel(const char *field, const char *ref, int count)
{
    char text[512];
    Com_sprintf(text, sizeof(text), "%s (%d)", UI_SafeTranslateString(ref), count);
    Dvar_SetFromStringByName(field, text);
}

static void ProfileToggleLabel(void)
{
    int remove = profile.selected >= 0 && profile.lines[profile.selected].remove;
    Dvar_SetFromStringByName("ui_configToggle", UI_SafeTranslateString(remove ? "COD2X_CONFIG_KEEP" : "COD2X_CONFIG_REMOVE"));
}

static void ProfileFilter(void)
{
    int found = 0;
    profile.visible = profile.removed = 0;
    profile.view = atoi(Dvar_GetVariantString("ui_configView"));
    I_strncpyz(profile.filter, Dvar_GetVariantString("ui_configFilterText"), sizeof(profile.filter));
    for (int i = 0; i < profile.count; ++i) {
        ProfileLine *line = profile.lines+i;
        profile.removed += line->remove;
        if ((profile.view == 2) != (i >= profile.saved) || (profile.view == 1 && !line->remove) ||
            !ProfileMatches(ProfileText(line), profile.filter))
            continue;
        found |= i == profile.selected;
        profile.rows[profile.visible++] = i;
    }
    if (!found)
        profile.selected = profile.visible ? profile.rows[0] : -1;
    ProfileLabel("ui_configViewAll", "COD2X_CONFIG_VIEW_ALL", profile.saved);
    ProfileLabel("ui_configViewRemoved", "COD2X_CONFIG_VIEW_REMOVED", profile.removed);
    ProfileLabel("ui_configViewMissing", "COD2X_CONFIG_VIEW_MISSING", profile.count-profile.saved);
    ProfileToggleLabel();
}

int UI_Cod2xProfileCount(displayContextDef_t *dc)
{
    if (!InMenu(Menu_GetFocused(dc), "options_game_config"))
        return profile.visible;
    if (!profile.lines || (unsigned)dc->realTime - profile.checked >= 500) {
        char path[COD2_OSPATH], *data = NULL;
        int size = ProfilePath(path) ? ProfileRead(path, &data) : -1;
        if (size < 0) {
            ProfileClose();
            return 0;
        }
        if (!profile.lines || strcmp(path, profile.path) || size != profile.size || memcmp(data, profile.original, size)) {
            if (!ProfileLoad(data, size, path))
                return 0;
        } else
            free(data);
        profile.checked = dc->realTime;
    }
    if (profile.view != atoi(Dvar_GetVariantString("ui_configView")) ||
        strcmp(profile.filter, Dvar_GetVariantString("ui_configFilterText")))
        ProfileFilter();
    return profile.visible;
}

void UI_Cod2xProfileSelect(int row)
{
    if (row >= 0 && row < profile.visible) {
        profile.selected = profile.rows[row];
        ProfileToggleLabel();
    }
}

const char *UI_Cod2xProfileCell(int row, int column)
{
    static char number[16];
    if (row < 0 || row >= profile.visible)
        return "";
    int i = profile.rows[row];
    ProfileLine *line = profile.lines+i;
    if (!column) {
        Com_sprintf(number, sizeof(number), "%d", i+1);
        return i < profile.saved ? number : "";
    }
    if (column == 1)
        return line->remove ? "-" : "";
    return column == 2 ? ProfileText(line) : "";
}

/* Never replace a newer config or fall back to truncating in place. Reserve
   both names exclusively, close and check writes before the final rename. */
static int ProfileCurrent(void)
{
    char path[COD2_OSPATH], *data = NULL;
    if (!profile.lines || !ProfilePath(path) || strcmp(path, profile.path))
        return 0;
    int n = ProfileRead(path, &data);
    int same = n == profile.size && !memcmp(data, profile.original, n);
    free(data);
    return same;
}

static int ProfileNewFile(const char *path, const char *data, size_t size)
{
    FILE *f = FS_FileOpen(path, "wbx");
    if (!f)
        return 0;
    int written = fwrite(data, 1, size, f) == size;
    if (fclose(f) == 0 && written)
        return 1;
    remove(path);
    return 0;
}

static int ProfilePublish(const char *data, int size, char *backup)
{
    if (size > CFG_BYTES || !ProfileCurrent())
        return 0;
    FILE *probe = FS_FileOpen(profile.path, "r+b");
    if (!probe || fclose(probe))
        return 0;
    char temporary[COD2_OSPATH];
    static unsigned serial;
    unsigned stamp = (unsigned)time(NULL);
    for (int attempt = 0; attempt < 32; ++attempt) {
        ++serial;
        snprintf(backup, COD2_OSPATH, "%.*s_%u_%u.cfg", (int)strlen(profile.path)-4, profile.path, stamp, serial);
        if (ProfileNewFile(backup, profile.original, profile.size))
            break;
        if (attempt == 31)
            return 0;
    }
    int n = snprintf(temporary, sizeof(temporary), "%s.tmp.%u.%u", profile.path, stamp, serial);
    if (n < 0 || (size_t)n >= sizeof(temporary))
        return 0;
    if (!ProfileNewFile(temporary, data, size))
        return 0;
    int ok = ProfileCurrent();
#if COD2_APPLE_SDK && defined(COD2_X64)
    if (ok)
        ok = FS_RenameOSPath(temporary, profile.path) == 0;
#else
    if (ok)
        ok = rename(temporary, profile.path) == 0;
#endif
    if (!ok)
        remove(temporary);
    return ok;
}

static int ProfileKey(const char *name)
{
    if (*name >= 'A' && *name <= 'Z' && !name[1])
        return *name + ('a' - 'A');
    if (*name >= 'a' && *name <= 'z' && !name[1])
        return *name;
    for (int i = 1; i < 256; ++i)
        if (!I_stricmp(name, Key_KeynumToString(i, 0)))
            return i;
    return -1;
}

static void ProfileUnsave(const ProfileLine *line)
{
    if (line->kind == CFG_BIND) {
        int key = ProfileKey(line->name);
        if (CanBind(key))
            Key_SetBinding(key, "");
    } else if (line->kind != CFG_OTHER) {
        const dvar_t *d = Dvar_FindVar(line->name);
        if (d && d->flags & 0x4000)
            ((dvar_t *)d)->flags &= ~1;
    }
}

static int ProfileSave(int cleaning, char backup[COD2_OSPATH])
{
    if (!profile.lines || (!cleaning && profile.selected < 0))
        return 0;
    char replacement[256] = "", value[256] = "";
    ProfileLine edited = {0};
    ProfileLine *old = cleaning ? NULL : profile.lines + profile.selected;
    if (old) {
        const char *input = Dvar_GetVariantString("ui_configLine");
        if (strlen(input) > 250 || strpbrk(input, "\r\n") || (!*input && old->kind == CFG_GAME))
            return -1;
        I_strncpyz(replacement, input, sizeof(replacement));
        edited.text = replacement;
        const char *arg = ProfileParse(&edited);
        if (*replacement && !arg && old->kind != CFG_OTHER)
            return -1;
        if (arg) {
            if (edited.kind == CFG_BIND && !CanBind(ProfileKey(edited.name)))
                return -1;
            if (edited.kind != CFG_BIND && strspn(edited.name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != strlen(edited.name))
                return -1;
            if (!strcmp(DisplaySetting(edited.name), "****"))
                return -1;
            int n = (int)strlen(arg);
            if (*arg == '"') {
                while (n && (arg[n-1] == ' ' || arg[n-1] == '\t')) --n;
                if (n < 2 || arg[n-1] != '"')
                    return -1;
                /* Key_WriteBindings escapes quotes, leaving literal backslashes alone. */
                if (edited.kind == CFG_BIND) {
                    int used = 0;
                    for (int i = 1; i < n-1; ++i) {
                        if (arg[i] == '\\' && i+1 < n-1 && arg[i+1] == '"')
                            ++i;
                        value[used++] = arg[i];
                    }
                } else
                    memcpy(value, arg+1, n-2);
            } else
                I_strncpyz(value, arg, sizeof(value));
            if (edited.kind != CFG_BIND && !Dvar_Cod2xCanSet(edited.name, value))
                return -1;
        }
    }
    int used = 0;
    char *next = malloc((size_t)profile.size + sizeof(replacement) + 3);
    if (!next)
        return 0;
    for (int i = 0; i < profile.saved; ++i) {
        ProfileLine *line = profile.lines+i;
        if (cleaning && line->remove)
            continue;
        int skip = 0;
        if (line == old) {
            if (!*replacement)
                continue;
            memcpy(next+used, replacement, strlen(replacement));
            used += (int)strlen(replacement);
            skip = (int)strlen(line->text);
        }
        memcpy(next+used, profile.original+line->offset+skip, line->length-skip);
        used += line->length-skip;
    }
    if (old && old->kind == CFG_MISSING && *replacement) {
        if (used && next[used-1] != '\n')
            next[used++] = '\n';
        memcpy(next+used, replacement, strlen(replacement));
        used += (int)strlen(replacement);
        next[used++] = '\n';
    }
    next[used] = 0;
    if (!ProfilePublish(next, used, backup)) {
        free(next);
        return 0;
    }
    if (cleaning) {
        for (int i = 0; i < profile.saved; ++i)
            if (profile.lines[i].remove)
                ProfileUnsave(profile.lines+i);
    } else {
        if (I_stricmp(old->name, edited.name) || old->kind != edited.kind)
            ProfileUnsave(old);
        if (edited.kind == CFG_BIND)
            Key_SetBinding(ProfileKey(edited.name), value);
        else if (edited.kind != CFG_OTHER) {
            Dvar_SetCommand(edited.name, value);
            const dvar_t *d = Dvar_FindVar(edited.name);
            if (d && !I_strnicmp(replacement+strspn(replacement, " \t"), "seta", 4))
                Dvar_AddFlags(d, 1);
        }
        Controls_GetConfig();
    }
    char path[COD2_OSPATH];
    I_strncpyz(path, profile.path, sizeof(path));
    if (ProfileLoad(next, used, path))
        ProfileFilter();
    return 1;
}

static void ProfilePopup(displayContextDef_t *dc, const char *ref, const char *detail, int confirm)
{
    Com_sprintf(profile.message, sizeof(profile.message), "%s\n%s", UI_SafeTranslateString(ref), detail);
    if (Menus_OpenByName(dc, confirm ? "cod2x_config_confirm" : "cod2x_config_message"))
        profile.dialog = Menu_GetFocused(dc);
}

void UI_Cod2xProfileCommand(displayContextDef_t *dc, const char *action, const char *arg)
{
    menuDef_t *menu = Menu_GetFocused(dc);
    if (InMenu(menu, "options_game_config")) {
        UI_Cod2xProfileCount(dc);
        if (!profile.lines)
            return;
        ProfileLine *line = profile.selected >= 0 ? profile.lines+profile.selected : NULL;
        if (!strcmp(action, "folder")) {
            Sys_RevealLocalFile(profile.path, 0);
        } else if (!strcmp(action, "view") && *arg >= '0' && *arg <= '2' && !arg[1]) {
            Dvar_SetFromStringByName("ui_configView", arg);
            ProfileFilter();
        } else if (!strcmp(action, "toggle") && line &&
                   (line->kind == CFG_UNKNOWN || line->kind == CFG_MOD || line->kind == CFG_SCRIPT)) {
            line->remove ^= 1;
            line->chosen = 1;
            ProfileFilter();
        } else if (!strcmp(action, "edit") && line) {
            const char *text = ProfileText(line);
            if (strlen(text) > 250 || !strcmp(text, "****")) {
                ProfilePopup(dc, "COD2X_CONFIG_ERROR_LONG", "", 0);
                return;
            }
            Dvar_SetFromStringByName("ui_configLine", text);
            if (Menus_OpenByName(dc, "cod2x_config_edit"))
                profile.dialog = Menu_GetFocused(dc);
        } else if (!strcmp(action, "clean")) {
            char counts[64];
            Com_sprintf(counts, sizeof(counts), "%d / %d", profile.removed, profile.saved);
            ProfilePopup(dc, profile.removed ? "COD2X_CONFIG_CONFIRM" : "COD2X_CONFIG_NOTHING", counts, profile.removed);
        }
        return;
    }
    if (!menu || menu != profile.dialog)
        return;
    int clean = InMenu(menu, "cod2x_config_confirm") && !strcmp(action, "yes");
    if (!clean && !(InMenu(menu, "cod2x_config_edit") && !strcmp(action, "ok")))
        return;
    char backup[COD2_OSPATH] = "";
    g_editingField = 0;
    int result = ProfileSave(clean, backup);
    Menus_Close(dc, menu);
    if (result <= 0)
        ProfilePopup(dc, result < 0 ? "COD2X_CONFIG_ERROR_VALUE" : "COD2X_CONFIG_ERROR_WRITE", "", 0);
    else if (clean) {
        Dvar_SetFromStringByName("ui_configView", "0");
        ProfileFilter();
        ProfilePopup(dc, "COD2X_CONFIG_DONE", backup, 0);
    }
}

static const char *ProfileInfo(int popup)
{
    static const char *const labels[] = {"COD2X_CONFIG_INFO_OTHER", "COD2X_CONFIG_INFO_GAME", "COD2X_CONFIG_INFO_BIND",
        "COD2X_CONFIG_INFO_SCRIPT", "COD2X_CONFIG_INFO_MOD", "COD2X_CONFIG_INFO_KEPT", "COD2X_CONFIG_INFO_MISSING"};
    if (popup)
        return profile.message;
    if (!profile.lines || profile.selected < 0)
        return "";
    ProfileLine *line = profile.lines+profile.selected;
    return UI_SafeTranslateString(line->remove ? "COD2X_CONFIG_INFO_REMOVED" : labels[line->kind]);
}
