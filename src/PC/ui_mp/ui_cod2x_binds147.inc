/* Menu list 51 is a view of the real key table. Never execute the contents
   of a binding to preview, edit or restore it. */
extern menuDef_t *Menu_GetFocused(displayContextDef_t *);
extern qboolean Menus_OpenByName(displayContextDef_t *, const char *);
extern bind_t g_bindings[56];
extern void Controls_GetConfig(void);
extern void Key_GetBindingBuf(int, char *, int);
extern void Key_KeynumToStringBuf(int, char *, int);
extern void Key_SetBinding(int, const char *);
extern const dvar_t *Dvar_RegisterInt(const char *, int, int, int, unsigned short);
extern const dvar_t *Dvar_RegisterString(const char *, const char *, unsigned short);
extern const char *UI_SafeTranslateString(const char *);
extern void Menus_Close(displayContextDef_t *, menuDef_t *);
extern qboolean g_editingField;

static struct {
    int keys[256], count, selected, editing, pending, capture;
    menuDef_t *dialog;
    char previous[1024], error[96];
} binds;

enum { CHAT, TEAM_CHAT, ECHO_TEXT, TOGGLE_VAR, SET_VAR, RAW };
static const char *const verbs[] = {"say", "say_team", "echo", "toggle", "set"};
static const char *const bindLabels[] = {"MENU_CHAT", "MENU_TEAM_CHAT", "Echo", "Toggle", "Set", "COD2X_BINDS_COMMAND"};

static int InMenu(menuDef_t *menu, const char *name)
{
    return menu && menu->window.name && !I_stricmp(menu->window.name, name);
}

void UI_Cod2xBindInit(void)
{
    const char *fields[] = {"ui_customBindKey", "ui_customBindTitle", "ui_customBindText",
                            "ui_customBindCvar", "ui_customBindValue"};
    for (unsigned i = 0; i < sizeof(fields)/sizeof(*fields); ++i)
        Dvar_RegisterString(fields[i], "", 0);
    Dvar_RegisterInt("ui_customBindType", 0, 0, RAW, 0);
    Dvar_RegisterInt("ui_customBindCapture", 0, 0, 1, 0);
    memset(&binds, 0, sizeof(binds));
    binds.selected = binds.editing = binds.pending = -1;
}

static int CanBind(int key)
{
    return key > 0 && key < 256 && key != KEY_ESCAPE && key != '`' && key != '~';
}

#if defined(COD2_CODX_147) && COD2_CODX_147
extern uiInfo_t *uiInfo;
extern int I_strnicmp(const char *, const char *, size_t);

/* A command can be in the engine's binding table without a row in the
   loaded Controls pages. Leave those keys accessible in Custom. */
static int HasControlRow(const char *command)
{
    static const char prefix[] = "options_controls_";
    const displayContextDef_t *dc = uiInfo ? &uiInfo->uiDC : NULL;
    for (int i = 0; dc && i < dc->menuCount; ++i) {
        const menuDef_t *menu = dc->Menus[i];
        if (!menu || !menu->window.name || I_strnicmp(menu->window.name, prefix, sizeof(prefix)-1))
            continue;
        for (int j = 0; j < menu->itemCount; ++j) {
            const itemDef_t *item = menu->items[j];
            if (item && item->type == 14 && item->dvar && !I_stricmp(item->dvar, command))
                return 1;
        }
    }
    return 0;
}

#endif
int UI_Cod2xBindCount(void)
{
    char command[1024];
    int found = 0;
    binds.count = 0;
    for (int key = 1; key < 256; ++key) {
        if (!CanBind(key))
            continue;
        Key_GetBindingBuf(key, command, sizeof(command));
        if (!command[0])
            continue;
#if defined(COD2_CODX_147) && COD2_CODX_147
        if (HasControlRow(command))
#else
        int i = 0;
        for (; i < 56; ++i)
            if (g_bindings[i].command && !I_stricmp(command, g_bindings[i].command))
                break;
        if (i != 56)
#endif
            continue;
        binds.keys[binds.count++] = key;
        found |= key == binds.selected;
    }
    if (!found)
        binds.selected = binds.count ? binds.keys[0] : -1;
    return binds.count;
}

void UI_Cod2xBindSelect(int row)
{
    if (row >= 0 && row < binds.count)
        binds.selected = binds.keys[row];
}

static int BindParse(char *command, char **text)
{
    *text = command;
    char *space = strchr(command, ' ');
    if (!space || !space[1] || strchr(command, ';'))
        return RAW;
    *space = 0;
    int type = 0;
    while (type < RAW && I_stricmp(command, verbs[type]))
        ++type;
    *space = ' ';
    if (type == RAW)
        return RAW;
    *text = space + 1;
    if (type < TOGGLE_VAR) {
        size_t n = strlen(*text);
        if (n >= 2 && **text == '"' && (*text)[n-1] == '"') {
            (*text)[n-1] = 0;
            ++*text;
        }
        Cod2x_BindPunctuation(*text);
    }
    return type;
}

#if defined(COD2_CODX_147) && COD2_CODX_147
extern const char *SEH_StringEd_GetString(const char *);

static void BindKeyLabel(int key, char *out, int size)
{
    char name[128];
    Key_KeynumToStringBuf(key, name, sizeof(name));
    const char *text = name[0] && name[1] ? SEH_StringEd_GetString(name) : NULL;
    I_strncpyz(out, text && *text ? text : name, size);
}
#endif
const char *UI_Cod2xBindCell(int row, int column)
{
    static char cell[1024];
    char *text;
    if (row < 0 || row >= binds.count || column < 0 || column > 2)
        return "";
    int key = binds.keys[row];
    if (!column) {
#if defined(COD2_CODX_147) && COD2_CODX_147
        BindKeyLabel(key, cell, sizeof(cell));
#else
        Key_KeynumToStringBuf(key, cell, sizeof(cell));
#endif
        return cell;
    }
    Key_GetBindingBuf(key, cell, sizeof(cell));
    int type = BindParse(cell, &text);
    if (column == 2)
        return text;
    return type < ECHO_TEXT || type == RAW ? UI_SafeTranslateString(bindLabels[type]) : bindLabels[type];
}

static void BindCapture(int active)
{
    char name[128];
    binds.capture = active;
    Dvar_SetFromStringByName("ui_customBindCapture", active ? "1" : "0");
    if (active || binds.pending < 0)
        I_strncpyz(name, UI_SafeTranslateString(active ? "COD2X_BINDS_PRESS_KEY" : "KEY_UNBOUND"), sizeof(name));
    else
#if defined(COD2_CODX_147) && COD2_CODX_147
        BindKeyLabel(binds.pending, name, sizeof(name));
#else
        Key_KeynumToStringBuf(binds.pending, name, sizeof(name));
#endif
    Dvar_SetFromStringByName("ui_customBindKey", name);
}

static int BindKey(menuDef_t *menu, int key, int down)
{
    if (!binds.capture || menu != binds.dialog)
        return 0;
    if (down && key > 0 && key < 256) {
        if (CanBind(key))
            binds.pending = key;
        BindCapture(0);
    }
    return 1;
}

static const char *MakeBinding(char command[1024])
{
    int type = atoi(Dvar_GetVariantString("ui_customBindType"));
    char text[1024], variable[128];
    if (type < CHAT || type > RAW)
        return "COD2X_BINDS_ERROR_TEXT";
    int withVar = type == TOGGLE_VAR || type == SET_VAR;
    I_strncpyz(text, Dvar_GetVariantString(withVar ? "ui_customBindValue" : "ui_customBindText"), sizeof(text));
    I_strncpyz(variable, Dvar_GetVariantString("ui_customBindCvar"), sizeof(variable));
    char *s = text;
    while (*s == ' ')
        ++s;
    size_t n = strlen(s);
    while (n && s[n-1] == ' ')
        s[--n] = 0;
    if (n > (withVar ? 180 : 250) || strpbrk(s, "\r\n"))
        return "COD2X_BINDS_ERROR_LONG";
    if (withVar) {
        if (!*variable || strlen(variable) > 60 || strspn(variable, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != strlen(variable))
            return "COD2X_BINDS_ERROR_CVAR";
        const dvar_t *d = Dvar_FindVar(variable);
        if (!n && (type == SET_VAR || (d && d->type != 0 && d->type != 1 && d->type != 5 && d->type != 6)))
            return "COD2X_BINDS_ERROR_VALUE";
    } else if (!n) {
        return "COD2X_BINDS_ERROR_TEXT";
    }
    if (type < TOGGLE_VAR) {
        int pos = Com_sprintf(command, 1024, "%s \"", verbs[type]);
        for (; *s; ++s) {
            if (*s == ';') {
                command[pos++] = (char)0xcd;
                command[pos++] = (char)0xbe;
            } else {
                command[pos++] = *s == '"' ? '\'' : *s;
            }
        }
        if (command[pos-1] == '\\')
            command[pos++] = ' ';
        command[pos++] = '"';
        command[pos] = 0;
    } else {
        int quoted = 0;
        for (char *p = s; *p; ++p) {
            if (*p == '"')
                quoted = !quoted;
            if (quoted && *p == ';')
                return "COD2X_BINDS_ERROR_QUOTES";
        }
        if (withVar)
            Com_sprintf(command, 1024, "%s %s%s%s", verbs[type], variable, n ? " " : "", s);
        else
            I_strncpyz(command, s, 1024);
    }
    return NULL;
}

void UI_Cod2xBindCommand(displayContextDef_t *dc, const char *action, const char *arg)
{
    menuDef_t *menu = Menu_GetFocused(dc);
    char command[1024] = "", number[16], *text;
    if (InMenu(menu, "options_controls_custom")) {
        UI_Cod2xBindCount();
        int adding = !strcmp(action, "add");
        if (!adding && binds.selected < 0)
            return;
        binds.editing = adding ? -1 : binds.selected;
        binds.pending = binds.editing;
        if (!adding)
            Key_GetBindingBuf(binds.editing, command, sizeof(command));
        I_strncpyz(binds.previous, command, sizeof(binds.previous));
        binds.error[0] = 0;
        if (!strcmp(action, "delete")) {
            if (Menus_OpenByName(dc, "cod2x_binds_confirm"))
                binds.dialog = Menu_GetFocused(dc);
            return;
        }
        if (!adding && strcmp(action, "edit"))
            return;
        int type = adding ? CHAT : BindParse(command, &text);
        if (adding)
            text = command;
        char *value = "";
        int withVar = type == TOGGLE_VAR || type == SET_VAR;
        if (withVar && strchr(text, ' ')) {
            value = strchr(text, ' ');
            *value++ = 0;
        }
        if (strlen(text) > (withVar ? 60 : 250) || strlen(value) > 180) {
            I_strncpyz(binds.error, "COD2X_BINDS_ERROR_LONG", sizeof(binds.error));
            Menus_OpenByName(dc, "cod2x_binds_message");
            return;
        }
        Com_sprintf(number, sizeof(number), "%d", type);
        Dvar_SetFromStringByName("ui_customBindTitle", UI_SafeTranslateString(adding ? "COD2X_BINDS_ADD" : "COD2X_BINDS_EDIT"));
        Dvar_SetFromStringByName("ui_customBindType", number);
        Dvar_SetFromStringByName("ui_customBindText", withVar ? "" : text);
        Dvar_SetFromStringByName("ui_customBindCvar", withVar ? text : "");
        Dvar_SetFromStringByName("ui_customBindValue", value);
        if (Menus_OpenByName(dc, "cod2x_binds_edit")) {
            binds.dialog = Menu_GetFocused(dc);
            BindCapture(adding);
        }
        return;
    }
    if (!menu || menu != binds.dialog)
        return;
    int deleting = InMenu(menu, "cod2x_binds_confirm");
    if (deleting) {
        if (strcmp(action, "yes"))
            return;
    } else if (InMenu(menu, "cod2x_binds_edit")) {
        if (!strcmp(action, "capture")) {
            g_editingField = 0;
            BindCapture(1);
            return;
        }
        if (!strcmp(action, "type") && arg[0] >= '0' && arg[0] <= '5' && !arg[1]) {
            Dvar_SetFromStringByName("ui_customBindType", arg);
            binds.error[0] = 0;
            return;
        }
        if (strcmp(action, "ok"))
            return;
        if (!CanBind(binds.pending)) {
            BindCapture(1);
            return;
        }
        const char *error = MakeBinding(command);
        if (error) {
            I_strncpyz(binds.error, error, sizeof(binds.error));
            return;
        }
    } else {
        return;
    }
    if (CanBind(binds.editing)) {
        char current[1024];
        Key_GetBindingBuf(binds.editing, current, sizeof(current));
        if (strcmp(current, binds.previous))
            return;
        if (deleting || binds.editing != binds.pending)
            Key_SetBinding(binds.editing, "");
    }
    if (!deleting) {
        Key_SetBinding(binds.pending, command);
        binds.selected = binds.pending;
    }
    g_editingField = 0;
    Menus_Close(dc, menu);
    Controls_GetConfig();
    UI_Cod2xBindCount();
}

/* Do not turn a menu preview or console message into a way to display a
   player's private settings. Expand once, without interpreting the result. */
static const char *DisplaySetting(const char *name)
{
    char lower[128];
    size_t i;
    for (i = 0; name[i] && i + 1 < sizeof(lower); ++i)
        lower[i] = name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 'a' - 'A' : name[i];
    lower[i] = 0;
    if (name[i] || strstr(lower, "pass") || strstr(lower, "rcon") || strstr(lower, "cdkey") ||
        strstr(lower, "token") || strstr(lower, "secret") || strstr(lower, "private") || strstr(lower, "guid"))
        return "****";
    const dvar_t *d = Dvar_FindVar(name);
    if (!d)
        return "?";
    if (d->type == NUMBER_BOOL)
        return d->current.enabled ? "on" : "off";
    return Dvar_GetVariantString(name);
}

void UI_Cod2xEchoText(const char *input, char *out, int size)
{
    char source[1024];
    I_strncpyz(source, input, sizeof(source));
    Cod2x_BindPunctuation(source);
    if (size <= 0)
        return;
    int pos = 0;
    const char *p = source;
    while (*p && pos < size-1) {
        const char *end = p[0] == '$' && p[1] == '(' ? strchr(p+2, ')') : NULL;
        const char *part = p;
        int n;
        if (end && end - p <= 128) {
            char name[128];
            n = (int)(end - p - 2);
            memcpy(name, p+2, n);
            name[n] = 0;
            part = DisplaySetting(name);
            n = Cod2x_WholeBytes(part, size-pos-1);
            p = end + 1;
        } else {
            n = Cod2x_CharBytes(p);
            if (n >= size-pos)
                break;
            p += n;
        }
        memcpy(out+pos, part, n);
        pos += n;
    }
    out[pos] = 0;
}

static void BindInfo(int popup, char *out, int size)
{
    if (popup) {
        Com_sprintf(out, size, "%s\n%s", UI_SafeTranslateString(*binds.error ? binds.error : "COD2X_BINDS_CONFIRM_DELETE"), binds.previous);
    } else if (*binds.error) {
        I_strncpyz(out, UI_SafeTranslateString(binds.error), size);
    } else {
        char current[1024] = "";
        if (binds.pending != binds.editing && CanBind(binds.pending))
            Key_GetBindingBuf(binds.pending, current, sizeof(current));
        if (*current)
            Com_sprintf(out, size, "%s\n%s", UI_SafeTranslateString("COD2X_BINDS_KEY_USED"), current);
        else {
            int type = atoi(Dvar_GetVariantString("ui_customBindType"));
            if (type == TOGGLE_VAR || type == SET_VAR) {
                const char *name = Dvar_GetVariantString("ui_customBindCvar");
                I_strncpyz(out, *name && Dvar_FindVar(name) ? DisplaySetting(name) : UI_SafeTranslateString("COD2X_BINDS_NO_CVAR"), size);
            } else if (type == ECHO_TEXT)
                UI_Cod2xEchoText(Dvar_GetVariantString("ui_customBindText"), out, size);
            else
                I_strncpyz(out, Dvar_GetVariantString("ui_customBindText"), size);
        }
    }
}
