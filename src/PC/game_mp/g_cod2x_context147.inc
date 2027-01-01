/* Menu entries are sorted once on insertion. Each entry keeps its overrides
   by viewer and target. Column 64 is the viewer's untargeted override. */
typedef struct {
    char menu[64], path[128], overrides[64][65];
    unsigned object;
} BoardAction;
static BoardAction actions[96];
static int actionCount, slotTags[64], overrideCount[64];

static int ActionFind(const char *menu, const char *path)
{
    for (int i = 0; i < actionCount; ++i)
        if (!strcmp(menu, actions[i].menu) && !I_stricmp(path, actions[i].path))
            return i;
    return -1;
}

static int ActionValid(const char *p, int depth)
{
    size_t n = strspn(p, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
    if (!n || n >= 64)
        return depth && !strcmp(p, "-");
    return !p[n] || (p[n] == '/' && depth == 1 && ActionValid(p+n+1, 2));
}

static void ActionClear(const char *menu)
{
    int keep = 0;
    for (int i = 0; i < actionCount; ++i) {
        BoardAction *a = actions+i;
        if (menu && strcmp(menu, a->menu)) {
            if (i != keep)
                actions[keep] = *a;
            ++keep;
            continue;
        }
        BoardRelease(&a->object);
        for (int j = 0; j < 64; ++j)
            for (int k = 0; k <= 64; ++k)
                overrideCount[j] -= !!a->overrides[j][k];
    }
    actionCount = keep;
}

static void ContextReset(void)
{
    ActionClear(Scr_GetNumParam() ? Scr_GetString(0) : NULL);
}

static void ContextAdd(void)
{
    const char *menu = Scr_GetString(0), *path = Scr_GetString(1);
    if (!ActionValid(menu, 0) || !ActionValid(path, 1)) {
        Scr_ParamError(!ActionValid(menu, 0) ? 0 : 1, "Use a menu name and an item or submenu/item.");
        return;
    }
    if (actionCount == 96 || (path[strlen(path)-1] != '-' && ActionFind(menu, path) >= 0)) {
        Scr_Error("The menu is full or already has that item.");
        return;
    }
    int i = actionCount++;
    while (i && strcmp(actions[i-1].menu, menu) > 0) {
        actions[i] = actions[i-1];
        --i;
    }
    BoardAction *a = actions+i;
    memset(a, 0, sizeof(*a));
    strcpy(a->menu, menu);
    strcpy(a->path, path);
    BoardKeep(&a->object);
}

static char ActionState(const char *s)
{
    static const char *const options[] = {"enabled", "disabled", "hidden", "info"};
    for (int i = 0; i < 4; ++i)
        if (!I_stricmp(s, options[i]))
            return *options[i];
    return 0;
}

void G_Cod2xActionState(int slot)
{
    if ((unsigned)slot >= 64)
        return;
    int index = ActionFind(Scr_GetString(0), Scr_GetString(1));
    if (index < 0) {
        Scr_ParamError(1, "Unknown menu item.");
        return;
    }
    const char *option = BoardArgType(2) ? Scr_GetString(2) : "";
    char state = ActionState(option);
    if (!state && *option) {
        Scr_ParamError(2, "Use enabled, disabled, hidden or info.");
        return;
    }
    int target = 64;
    if (BoardArgType(3)) {
        target = -1;
        if (Scr_GetType(3) == 6)
            target = Scr_GetInt(3);
        else if (Scr_GetType(3) == 1) {
            gentity_t *entity = Scr_GetEntity(3);
            if (entity && entity->client)
                target = entity->s.number;
        }
        if ((unsigned)target >= 64) {
            Scr_ParamError(3, "Choose a player.");
            return;
        }
    }
    char *entry = &actions[index].overrides[slot][target];
    if (!*entry && state && overrideCount[slot] >= 512) {
        Scr_Error("A player can have up to 512 menu overrides.");
        return;
    }
    overrideCount[slot] += !!state - !!*entry;
    *entry = state;
}

static void ActionLeave(int slot)
{
    slotTags[slot] = (slotTags[slot]+1)%1000;
    overrideCount[slot] = 0;
    for (int i = 0; i < actionCount; ++i) {
        BoardAction *a = actions+i;
        memset(a->overrides[slot], 0, sizeof(a->overrides[slot]));
        for (int j = 0; j < 64; ++j) {
            overrideCount[j] -= !!a->overrides[j][slot];
            a->overrides[j][slot] = 0;
        }
    }
}

/* A slot may have changed hands between drawing and clicking the row.
   The script is still responsible for authorizing the action. */
int G_Cod2xCheckResponse(char *response)
{
    if (strncmp(response, "contextmenu:", 12))
        return 1;
    char *s = strrchr(response, ':')+1, *dot = strchr(s, '.');
    if (!dot)
        return 1;
    if (dot == s || dot-s > 2 || !dot[1] || strlen(dot+1) > 3 ||
        s+strspn(s, "0123456789") != dot || dot[1+strspn(dot+1, "0123456789")])
        return 0;
    int slot = atoi(s);
    if (!BoardPlayer(slot) || slotTags[slot] != atoi(dot+1))
        return 0;
    *dot = 0;
    return 1;
}

static void ActionFrame(void)
{
    static Cod2xFields def, states;
    FieldsClear(&def);
    for (int i = 0; i < actionCount; ++i) {
        BoardAction *a = actions+i;
        if (!i || strcmp(a[-1].menu, a->menu))
            FieldsPrint(&def, "%s|m,%s", i ? "" : "1", a->menu);
        FieldsPrint(&def, "|i,");
        FieldsText(&def, a->path);
        char value[1024];
        BoardText(BoardField(a->object, "text"), value, sizeof(value));
        FieldsPrint(&def, ",");
        FieldsText(&def, value);
        BoardText(BoardField(a->object, "icon"), value, sizeof(value));
        FieldsPrint(&def, ",");
        FieldsText(&def, value);
        BoardText(BoardField(a->object, "who"), value, sizeof(value));
        char who = !I_stricmp(value, "team") ? 't' : !I_stricmp(value, "enemy") ? 'e' :
                   !I_stricmp(value, "spectator") ? 's' : 'a';
        BoardText(BoardField(a->object, "state"), value, sizeof(value));
        char state = ActionState(value);
        FieldsPrint(&def, ",%c,%c", who, state ? state : 'e');
    }
    if (def.failed)
        return;
    for (int slot = 0; slot < 64; ++slot) {
        if (!BoardPlayer(slot))
            continue;
        SV_Cod2xPublish(slot, COD2X_DATA_ACTIONS, def.text);
        FieldsClear(&states);
        if (overrideCount[slot])
            for (int i = 0; i < actionCount; ++i)
                for (int j = 64; j >= 0; --j) {
                    char state = actions[i].overrides[slot][j];
                    if (state) {
                        FieldsPrint(&states, "%s%d.%c", states.length ? "," : "", i, state);
                        if (j != 64)
                            FieldsPrint(&states, ".%d", j);
                    }
                }
        if (!states.failed)
            SV_Cod2xPublish(slot, COD2X_DATA_ACTION_STATES, states.text);
    }
}
