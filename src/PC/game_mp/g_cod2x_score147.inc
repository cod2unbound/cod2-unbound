/* Columns and backgrounds have the same addressing and visibility rules.
   The first 64 rows belong to client slots. The others belong to scripts. */
enum { SCORE_BACKGROUND = 32, SCORE_FIELDS = 36 };
typedef struct {
    unsigned object;
    char name[64], source, visibility;
    int hide, cell;
} ScoreField;
typedef struct {
    char text[256], rgb[7], visibility;
    int scale;
} ScoreValue;
typedef struct {
    unsigned object;
    int active, team;
    char group[64];
    ScoreValue values[SCORE_FIELDS];
} ScoreRow;
typedef struct {
    unsigned object;
    char name[64], text[2048];
} ScoreFooter;

static struct {
    int columns, layers, footers, tab, end, size[4], nextUpdate;
    char order[16], menu[64], sort[1024];
    ScoreField field[SCORE_FIELDS];
    ScoreFooter footer[16];
    ScoreRow row[128];
} scores;
static struct {
    char sides[2][64], icons[26][128], events[200][8];
    int shown, rounds, swapped, iconsUsed, eventsUsed;
} rounds;
static Cod2xFields definition, progress, footerText, rowText;
extern unsigned int Scr_GetObject(unsigned index);

static int ScoreRange(double n, int low, int high)
{
    return (int)fmax(low, fmin(n+.5, high));
}

static int ScoreSize(unsigned object, const char *name, int fallback, int low, int high)
{
    double n = BoardNumber(BoardField(object, name), fallback*.001);
    return ScoreRange(n*1000., low, high);
}

static void ScoreArg(unsigned i, char *out, size_t cap)
{
    switch (BoardArgType(i)) {
    case 2: snprintf(out, cap, "%s", Scr_GetString(i)); break;
    case 3: snprintf(out, cap, "\x14%s", Scr_GetIString(i)); break;
    case 5: snprintf(out, cap, "%.1f", Scr_GetFloat(i)); break;
    case 6: snprintf(out, cap, "%d", Scr_GetInt(i)); break;
    default: *out = 0; break;
    }
}

static void ScoreReset(void)
{
    for (int i = 0; i < SCORE_FIELDS; ++i)
        BoardRelease(&scores.field[i].object);
    for (int i = 0; i < scores.footers; ++i)
        BoardRelease(&scores.footer[i].object);
    for (int i = 64; i < 128; ++i)
        BoardRelease(&scores.row[i].object);
    memset(&scores, 0, sizeof(scores));
    rounds.shown = 0;
    scores.tab = scores.end = 382;
    scores.size[0] = 220;
    scores.size[1] = 210;
    scores.size[2] = 310;
    scores.size[3] = 200;
    strcpy(scores.order, "score");
}

static int ScoreName(char out[64], int footer)
{
    const char *s = Scr_GetString(0);
    if (!*s || strlen(s) >= 64 || (!footer && strpbrk(s," ,{}"))) {
        Scr_ParamError(0, "Choose a valid scoreboard name.");
        return 0;
    }
    strcpy(out,s);
    BoardLower(out);
    return 1;
}

static void ScoreAdd(char kind, const char *fallback)
{
    if (!scores.tab)
        ScoreReset();
    int layer = kind == 'b', start = layer ? SCORE_BACKGROUND : 0;
    int *count = layer ? &scores.layers : &scores.columns;
    char name[64];
    if (fallback && (!BoardArgType(0) || !*Scr_GetString(0)))
        strcpy(name, fallback);
    else if (!ScoreName(name,0))
        return;
    for (int i = 0; i < *count; ++i)
        if (!strcmp(scores.field[start+i].name, name)) {
            Scr_ParamError(0, "Choose an unused scoreboard name.");
            return;
        }
    if (*count >= (layer ? 4 : 32)) {
        if (layer)
            Com_Printf("WARNING: The scoreboard already has four backgrounds.\n");
        else
            Scr_Error("The scoreboard already has 32 columns.");
        return;
    }
    ScoreField *field = &scores.field[start+(*count)++];
    strcpy(field->name, name);
    field->source = kind;
    BoardKeep(&field->object);
    scores.nextUpdate = 0;
}

static void ScoreText(void) { ScoreAdd('t', NULL); }
static void ScoreNick(void) { ScoreAdd('n', "name"); }
static void ScorePing(void) { ScoreAdd('p', "ping"); }
static void ScoreIcon(void) { ScoreAdd('i', NULL); }
static void ScoreLayer(void) { ScoreAdd('b', NULL); }
static void ScoreSort(void) { ScoreArg(0, scores.sort, sizeof(scores.sort)); }

static void ScoreOrder(void)
{
    const char *s = Scr_GetString(0);
    if (I_stricmp(s,"own") && I_stricmp(s,"score") && I_stricmp(s,"fixed")) {
        Scr_ParamError(0, "Use own, score or fixed.");
        return;
    }
    strcpy(scores.order, s);
    BoardLower(scores.order);
}

static void ScoreWidth(void)
{
    int n = ScoreRange(Scr_GetFloat(0), 300, 620);
    const char *s = BoardArgType(1) ? Scr_GetString(1) : "";
    if (!*s || !I_stricmp(s,"tab"))
        scores.tab = n;
    if (!*s || !I_stricmp(s,"intermission"))
        scores.end = n;
}

static void ScoreFont(void)
{
    static const char *const parts[] = {"players", "headings", "teams", "footer"};
    for (int i = 0; i < 4; ++i)
        if (!I_stricmp(Scr_GetString(0), parts[i])) {
            scores.size[i] = ScoreRange(Scr_GetFloat(1)*1000., 50, 1000);
            return;
        }
    Scr_ParamError(0, "Use players, headings, teams or footer.");
}

static void ScoreSetFooter(void)
{
    char name[64];
    if (!ScoreName(name,1))
        return;
    int index = 0;
    while (index < scores.footers && strcmp(name, scores.footer[index].name))
        ++index;
    if (index >= 16) {
        Scr_Error("The scoreboard supports 16 footer sections.");
        return;
    }
    if (index == scores.footers)
        ++scores.footers;
    ScoreFooter *f = &scores.footer[index];
    strcpy(f->name, name);
    ScoreArg(1, f->text, sizeof(f->text));
    BoardKeep(&f->object);
}

static void ScoreMenu(void)
{
    const char *s = Scr_GetString(0);
    if (*s && !ActionValid(s, 0)) {
        Scr_ParamError(0, "Use a menu name.");
        return;
    }
    strcpy(scores.menu, s);
}

static void ScoreAddRow(void)
{
    int team = TeamArgument(0);
    if (team < 0)
        return;
    for (int i = 64; i < 128; ++i) {
        ScoreRow *r = scores.row+i;
        if (r->active)
            continue;
        strcpy(r->group, boardTeams[team].name);
        r->active = 1;
        BoardKeep(&r->object);
        return;
    }
    Scr_Error("The scoreboard supports 64 extra rows.");
}

static int ScoreRowArg(void)
{
    unsigned obj = BoardArgType(0) == 1 ? Scr_GetObject(0) : 0;
    for (int i = 64; obj && i < 128; ++i)
        if (scores.row[i].object == obj)
            return i;
    Scr_ParamError(0, "Choose a row from this scoreboard.");
    return -1;
}

static void ScoreRemoveRow(void)
{
    int i = ScoreRowArg();
    if (i >= 0) {
        BoardRelease(&scores.row[i].object);
        memset(scores.row+i, 0, sizeof(ScoreRow));
    }
}

static char ScoreVisibility(const char *s)
{
    return !I_stricmp(s, "team") ? 't' : !I_stricmp(s, "enemy") ? 'e' : 'a';
}

void G_Cod2xBoardSoon(void)
{
    unsigned wait = (unsigned)scores.nextUpdate-(unsigned)level.time;
    if (wait <= 1000 && wait > 200)
        scores.nextUpdate = (int)((unsigned)level.time+200);
}

static void ScoreSet(int slot, int layer)
{
    if ((unsigned)slot >= 128)
        return;
    unsigned arg = slot >= 64;
    unsigned object = BoardArgType(arg) == 1 ? Scr_GetObject(arg) : 0;
    int first = layer ? SCORE_BACKGROUND : 0, end = first + (layer ? scores.layers : scores.columns);
    for (int i = first; i < end; ++i) {
        ScoreField *field = scores.field+i;
        if (!object || field->object != object)
            continue;
        ScoreValue value = {0};
        ++arg;
        if (!layer) {
            ScoreArg(arg++, value.text, sizeof(value.text));
            scores.row[slot].active = 1;
        }
        int icon = field->source == 'i';
        if ((icon || layer) && BoardArgType(arg) == 4) {
            float color[3];
            Scr_GetVector(arg, color);
            BoardRGB(value.rgb, color);
        }
        value.visibility = BoardArgType(arg+1) ? ScoreVisibility(Scr_GetString(arg+1)) : 'a';
        value.scale = layer ? -1 : 1000;
        if ((layer || icon) && BoardArgType(arg+2))
            value.scale = ScoreRange(Scr_GetFloat(arg+2)*1000., layer ? 0 : 100, 1000);
        if (icon || layer)
            G_Cod2xBoardSoon();
        scores.row[slot].values[i] = value;
        return;
    }
    if (layer)
        Com_Printf("WARNING: Choose a background from this scoreboard.\n");
    else
        Scr_ParamError(arg, "Choose a column from this scoreboard.");
}

void G_Cod2xScoreValue(int slot) { ScoreSet(slot, 0); }
void G_Cod2xScoreColor(int slot) { ScoreSet(slot, 1); }
static void ScoreRowValue(void) { ScoreSet(ScoreRowArg(), 0); }
static void ScoreRowColor(void) { ScoreSet(ScoreRowArg(), 1); }

static const char *RoundSide(int n)
{
    const char *a = *rounds.sides[0] ? rounds.sides[0] : "allies";
    const char *b = *rounds.sides[1] ? rounds.sides[1] : "axis";
    if (rounds.swapped && ((!strcmp(a,"allies") && !strcmp(b,"axis")) ||
                           (!strcmp(a,"axis") && !strcmp(b,"allies"))))
        n ^= 1;
    return n ? b : a;
}

static void ScoreShowProgress(void)
{
    int a = 0, b = 1;
    if (Scr_GetNumParam() > 1) {
        a = TeamArgument(1);
        b = TeamArgument(2);
        if (a < 0 || b < 0 || a == b) {
            Scr_ParamError(2, "Choose two different teams.");
            return;
        }
    }
    rounds.shown = 1;
    rounds.rounds = ScoreRange(Scr_GetInt(0), 0, 50);
    strcpy(rounds.sides[0], boardTeamCount ? boardTeams[a].name : "allies");
    strcpy(rounds.sides[1], boardTeamCount ? boardTeams[b].name : "axis");
}

static void ScoreClearProgress(void)
{
    rounds.eventsUsed = rounds.iconsUsed = rounds.swapped = 0;
}

static void ScoreProgress(void)
{
    const char *type = Scr_GetString(0);
    if (rounds.eventsUsed == 200)
        return;
    char *event = rounds.events[rounds.eventsUsed];
    if (!I_stricmp(type,"halftime")) {
        rounds.swapped ^= 1;
        strcpy(event, "H");
    } else if (!I_stricmp(type,"overtime")) {
        snprintf(event, 8, "O%d", ScoreRange(Scr_GetInt(1),0,50));
    } else if (!I_stricmp(type,"win") || !I_stricmp(type,"timeout")) {
        const char *team = Scr_GetString(1);
        int timeout = !I_stricmp(type,"timeout");
        int win = !I_stricmp(team, RoundSide(0)) ? 1 : !I_stricmp(team, RoundSide(1)) ? 2 : 0;
        if (!win && (timeout || I_stricmp(team,"draw"))) {
            Scr_ParamError(1, "Choose a team in this match.");
            return;
        }
        int n = snprintf(event, 8, "%s%d", timeout ? "T" : "", win);
        char icon[128];
        ScoreArg(2, icon, sizeof(icon));
        if (*icon) {
            int i = 0;
            while (i < rounds.iconsUsed && strcmp(rounds.icons[i],icon))
                ++i;
            if (i < 26) {
                if (i == rounds.iconsUsed)
                    strcpy(rounds.icons[rounds.iconsUsed++], icon);
                event[n] = (char)('a'+i);
                event[n+1] = 0;
            }
        }
    } else {
        Scr_ParamError(0, "Use win, timeout, halftime or overtime.");
        return;
    }
    ++rounds.eventsUsed;
}

static void ScoreTargets(unsigned object, char targets[4])
{
    int n = 0;
    if (BoardFlag(object,"showtab",1)) targets[n++] = 't';
    if (BoardFlag(object,"showmenu",1)) targets[n++] = 'm';
    if (BoardFlag(object,"showintermission",1)) targets[n++] = 'i';
    targets[n] = 0;
}

static void ScoreDefinition(void)
{
    FieldsClear(&definition);
    FieldsClear(&footerText);
    FieldsClear(&progress);
    if (!scores.columns)
        return;
    FieldsPrint(&definition, "1|w,%d,%d|o,%s|f,%d,%d", scores.tab, scores.end, scores.order, scores.size[2], scores.size[3]);
    if (*scores.menu)
        FieldsPrint(&definition, "|m,%s", scores.menu);
    for (int i = 0; i < SCORE_FIELDS; ++i) {
        ScoreField *f = scores.field+i;
        unsigned obj = f->object;
        if (!obj)
            continue;
        char targets[4], s[1024];
        ScoreTargets(obj, targets);
        BoardText(BoardField(obj,"visibility"), s, sizeof(s));
        f->visibility = ScoreVisibility(s);
        if (i >= SCORE_BACKGROUND) {
            BoardText(BoardField(obj,"style"), s, sizeof(s));
            FieldsPrint(&definition, "|b,");
            FieldsText(&definition, f->name);
            FieldsPrint(&definition, ",%c,%d,%d,%s", !I_stricmp(s,"gradient") ? 'g' : 'f',
                        ScoreSize(obj,"length",500,100,1000), ScoreSize(obj,"alpha",300,0,1000), targets);
            continue;
        }
        int icon = f->source == 'i', nick = f->source == 'n';
        VariableValue w = BoardField(obj,"width");
        BoardText(w,s,sizeof(s));
        int width = !I_stricmp(s,"auto") ? 0 : w.type ? ScoreRange(BoardNumber(w,40),1,620) : icon ? 13 : nick ? 0 : 40;
        BoardText(BoardField(obj,"align"), s, sizeof(s));
        char align = !I_stricmp(s,"right") ? 'r' : !I_stricmp(s,"center") ? 'c' : !I_stricmp(s,"left") || nick ? 'l' : 'c';
        FieldsPrint(&definition, "|c,");
        FieldsText(&definition, f->name);
        FieldsPrint(&definition, ",%c,%d,%c,", icon ? 'i' : 't', width, align);
        BoardText(BoardField(obj,"heading"), s, sizeof(s));
        FieldsText(&definition, s);
        f->hide = BoardFlag(obj,"autohide",0);
        FieldsPrint(&definition, ",%d,%d,%d,%s,%s%s", BoardInt(obj,"headingrow",1) == 2 ? 2 : 1,
                    ScoreSize(obj,"headingfontsize",scores.size[1],50,1000),
                    icon ? scores.size[0] : ScoreSize(obj,"fontsize",scores.size[0],50,1000),
                    targets, BoardFlag(obj,"line",0) ? "l" : "", f->hide ? "a" : "");
        VariableValue cell = BoardField(obj,"cell");
        f->cell = -1;
        for (int j = 0; cell.type == 1 && j < i; ++j)
            if (scores.field[j].object == cell.u.pointerValue && scores.field[j].cell < 0 &&
                (scores.field[j].source == 'i') == icon)
                f->cell = j;
        if (f->cell >= 0)
            FieldsPrint(&definition,",%d",f->cell);
        int margin = ScoreSize(obj,"margin",4000,0,20000);
        if (margin != 4000)
            FieldsPrint(&definition,"%s,%d",f->cell < 0 ? "," : "",margin);
    }
    for (int i = 0; i < scores.footers; ++i) {
        ScoreFooter *f = scores.footer+i;
        char targets[4];
        ScoreTargets(f->object, targets);
        if (*f->text && *targets) {
            if (footerText.length)
                FieldsPrint(&footerText,"|");
            FieldsText(&footerText,f->name);
            FieldsPrint(&footerText,",%s,",targets);
            FieldsText(&footerText, f->text);
        }
    }
    if (rounds.shown || rounds.swapped)
        FieldsPrint(&progress,"%d,%s,%s",rounds.shown ? rounds.rounds : -1,RoundSide(0),RoundSide(1));
    if (rounds.shown) {
        FieldsPrint(&progress,"|");
        for (int i = 0; i < rounds.iconsUsed; ++i) {
            if (i) FieldsPrint(&progress,",");
            FieldsText(&progress,rounds.icons[i]);
        }
        FieldsPrint(&progress,"|");
        for (int i = 0; i < rounds.eventsUsed; ++i)
            FieldsPrint(&progress,"%s%s",i ? "," : "",rounds.events[i]);
    }
}
