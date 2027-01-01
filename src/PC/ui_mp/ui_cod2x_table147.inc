/* Each rendering reads one immutable channel set. Split the wire fields
   before unescaping any labels, including values from a previous map. */
#include "PC/qcommon/cod2x_fields147.h"
#include "PC/stringed/strings147.h"
extern const char *SEH_StringEd_GetString(const char *);
extern void GetClientState(uiClientState_t *);
extern MaterialHandle CL_RegisterMaterialNoMip(const char *, int);
static void PanelFormat(char *, int, const char *);

typedef struct {
    char *name, *heading, *icon, *rgb, *score;
    int order, show, count, gameColor;
} ViewTeam;
typedef struct {
    char *name, *heading;
    int shown, icon, align, line, hide, cell, headingRow;
    float scale, headingScale, margin, x, width;
} ViewColumn;
typedef struct {
    int slot, tag, team;
    char relation, *value[32], *layer[4];
} ViewRow;
typedef struct {
    float alpha, length;
    int shown, gradient;
} ViewLayer;
typedef struct {
    char copy[7][COD2X_DATA_LIMIT+1];
    char *menu, *order, *footer[16], *events[200], *icons[26], *side[2];
    int teams, columns, rows, layers, footers, eventsUsed, halfRounds, own, local, teamOf[64], position[68];
    ViewTeam team[68];
    ViewColumn col[32];
    ViewLayer layer[4];
    ViewRow row[128];
    float width, head, foot;
} BoardView;
static BoardView view;

static char *ViewPart(char **p, char delimiter)
{
    char *start = *p;
    if (!start)
        return NULL;
    *p = strchr(start,delimiter);
    if (*p)
        *(*p)++ = 0;
    return start;
}

static int ViewSplit(char *s, char **fields, int count, char delimiter)
{
    int n = 0;
    while (s && n < count)
        fields[n++] = ViewPart(&s,delimiter);
    return s ? -1 : n;
}

static int ViewNumber(const char *text, int low, int high, int fallback)
{
    if (!text || !*text)
        return fallback;
    char *end;
    long n = strtol(text,&end,10);
    return *end || n < low || n > high ? fallback : (int)n;
}

static int ViewPair(char *s, int *a, int *b, int max)
{
    char *first = ViewPart(&s,'.');
    *a = ViewNumber(first,-1,63,-2);
    *b = ViewNumber(s,0,max,-1);
    return *a >= -1 && *b >= 0;
}

static char *ViewDecode(char *s)
{
    if (!FieldDecode(s,s,strlen(s)+1))
        *s = 0;
    return s;
}

static const char *ViewLabel(const char *s)
{
    if (!s || !strchr("\x14\x15\x17", *s) || !*s)
        return s ? s : "";
    /* A context action can translate a label and several inline cell values.
       The text remains ours while each subsequent key is looked up. */
    static char labels[4][1024];
    static unsigned cursor;
    char *text = labels[cursor++ % 4];
    return StringRender147(text,s,SEH_StringEd_GetString,0) ? text : s+1;
}

static int ViewFindTeam(const char *name)
{
    for (int i = 0; i < view.teams; ++i)
        if (!strcmp(view.team[i].name,name))
            return i;
    return -1;
}

static int ViewTeams(char *s)
{
    char *version = ViewPart(&s,'|');
    if (!version || strcmp(version,"1"))
        return 0;
    memset(view.teamOf,-1,sizeof(view.teamOf));
    while (s) {
        char *fields[65];
        int n = ViewSplit(ViewPart(&s,'|'),fields,65,',');
        if ((n == 8 || n == 9) && !strcmp(fields[0],"t")) {
            if (view.teams == 68 || !*fields[1] || ViewFindTeam(fields[1]) >= 0)
                return 0;
            ViewTeam *team = view.team+view.teams++;
            team->name = fields[1];
            team->heading = ViewDecode(fields[2]);
            team->icon = ViewDecode(fields[3]);
            team->rgb = fields[4];
            team->score = fields[5];
            team->order = ViewNumber(fields[6],-1000000000,1000000000,0);
            team->show = *fields[7];
            team->gameColor = n == 9 && !strcmp(fields[8],"g");
        } else if (n > 1 && !strcmp(fields[0],"p")) {
            for (int i = 1; i < n; ++i) {
                int slot, team;
                if (!ViewPair(fields[i],&slot,&team,view.teams-1) || slot < 0)
                    return 0;
                view.teamOf[slot] = team;
            }
        } else
            return 0;
    }
    view.own = (unsigned)view.local < 64 ? view.teamOf[view.local] : -1;
    return view.teams != 0;
}

static int ViewDefinition(char *s, char target)
{
    char *version = ViewPart(&s,'|');
    if (!version || strcmp(version,"1"))
        return 0;
    view.width = 382;
    view.head = .31f;
    view.foot = .2f;
    view.order = "score";
    view.menu = "";
    while (s) {
        char *f[13];
        int n = ViewSplit(ViewPart(&s,'|'),f,13,',');
        if (n < 2)
            return 0;
        if (n == 3 && !strcmp(f[0],"w"))
            view.width = ViewNumber(f[target == 'i' ? 2 : 1],300,620,382);
        else if (n == 3 && !strcmp(f[0],"f")) {
            view.head = ViewNumber(f[1],50,1000,310)*.001f;
            view.foot = ViewNumber(f[2],50,1000,200)*.001f;
        } else if (!strcmp(f[0],"m"))
            view.menu = ViewDecode(f[1]);
        else if (!strcmp(f[0],"o"))
            view.order = f[1];
        else if (n >= 11 && !strcmp(f[0],"c")) {
            if (view.columns == 32)
                return 0;
            int index = view.columns++;
            ViewColumn *col = view.col+index;
            col->name = ViewDecode(f[1]);
            col->icon = *f[2] == 'i';
            col->width = ViewNumber(f[3],0,620,40);
            col->align = *f[4];
            col->heading = ViewDecode(f[5]);
            col->headingRow = ViewNumber(f[6],1,2,1);
            col->headingScale = ViewNumber(f[7],50,1000,210)*.001f;
            col->scale = ViewNumber(f[8],50,1000,220)*.001f;
            col->shown = (col->icon || *f[2] == 't') && strchr(f[9],target);
            col->line = strchr(f[10],'l') != NULL;
            col->hide = strchr(f[10],'a') != NULL;
            col->cell = n > 11 ? ViewNumber(f[11],0,index-1,-1) : -1;
            col->margin = (n > 12 ? ViewNumber(f[12],0,20000,4000) : 4000)*.001f;
        } else if (n == 6 && !strcmp(f[0],"b")) {
            if (view.layers == 4)
                return 0;
            ViewLayer *layer = view.layer+view.layers++;
            layer->gradient = *f[2] == 'g';
            layer->shown = (layer->gradient || *f[2] == 'f') && strchr(f[5],target);
            layer->length = ViewNumber(f[3],100,1000,500)*.001f;
            layer->alpha = ViewNumber(f[4],0,1000,300)*.001f;
        }
    }
    return view.columns > 0;
}

static int ViewRows(char *s)
{
    while (s && *s) {
        char *f[5];
        if (view.rows == 128 || ViewSplit(ViewPart(&s,'|'),f,5,',') != 5)
            return 0;
        ViewRow *r = view.row+view.rows;
        if (!ViewPair(f[0],&r->slot,&r->tag,999))
            return 0;
        r->relation = *f[1];
        r->team = r->slot < 0 ? ViewFindTeam(f[2]) : view.teamOf[r->slot];
        /* Team membership and the table travel separately. A departed player
           must not hide everyone else while the next table is in flight. */
        if (r->team < 0)
            continue;
        ++view.rows;
        ++view.team[r->team].count;
        char *layers = f[3], *values = f[4];
        for (int j = 0; j < view.layers; ++j)
            r->layer[j] = ViewPart(&layers,':');
        for (int j = 0; j < view.columns; ++j) {
            char *v = r->value[j] = ViewPart(&values,':');
            if (!v) {
                r->value[j] = "";
                continue;
            }
            if (!view.col[j].icon)
                ViewDecode(v);
            if (*v && view.col[j].shown) {
                int base = view.col[j].cell;
                view.col[base < 0 ? j : base].hide = 0;
            }
        }
    }
    return 1;
}

static int ViewAhead(int a, int b)
{
    ViewTeam *x = view.team+a, *y = view.team+b;
    if (x->order != y->order)
        return x->order < y->order;
    if (!strcmp(view.order,"own") && (view.own == a || view.own == b))
        return view.own == a;
    if (!strcmp(view.order,"fixed"))
        return view.side[0] && !strcmp(view.side[0],x->name);
    return ViewNumber(x->score,-1000000000,1000000000,0) > ViewNumber(y->score,-1000000000,1000000000,0);
}

static int ViewLoad(char target, int snapshot, int local)
{
    /* Zero all borrowed pointers without clearing the input storage twice. */
    memset(&view.menu,0,sizeof(view)-offsetof(BoardView,menu));
    view.local = local;
    char *data[5];
    if (snapshot) {
        int found = 0;
        for (int i = 0; i < 10; ++i) {
            const char *s = CL_Cod2xDataText(COD2X_DATA_FIRST_SNAPSHOT+i,NULL);
            char *end;
            if (strtol(s,&end,10) != snapshot || *end != ';')
                continue;
            strcpy(view.copy[0],end+1);
            found = ViewSplit(view.copy[0],data,5,';') == 5;
            break;
        }
        if (!found)
            return 0;
    } else {
        for (int i = 0; i < 5; ++i) {
            data[i] = view.copy[i];
            strcpy(data[i],CL_Cod2xDataText(i == 4 ? COD2X_DATA_TEAMS : i,NULL));
        }
    }
    if (!ViewDefinition(data[0],target) || !ViewTeams(data[4]) || !ViewRows(data[3]))
        return 0;
    char *p = data[1], *sides[3];
    if (ViewSplit(ViewPart(&p,'|'),sides,3,',') == 3) {
        view.side[0] = sides[1];
        view.side[1] = sides[2];
        if (p && ViewNumber(sides[0],-1,50,-1) >= 0) {
            view.halfRounds = ViewNumber(sides[0],0,50,0);
            int icons = ViewSplit(ViewPart(&p,'|'),view.icons,26,',');
            if (icons < 0)
                return 0;
            for (int i = 0; i < icons; ++i)
                ViewDecode(view.icons[i]);
            view.eventsUsed = ViewSplit(p,view.events,200,',');
        }
    }
    p = data[2];
    while (p && view.footers < 16) {
        char *f[3];
        if (ViewSplit(ViewPart(&p,'|'),f,3,',') == 3 && strchr(f[1],target))
            view.footer[view.footers++] = ViewDecode(f[2]);
    }
    for (int i = 0; i < view.teams; ++i) {
        int j = i;
        while (j && ViewAhead(i,view.position[j-1])) {
            view.position[j] = view.position[j-1];
            --j;
        }
        view.position[j] = i;
    }
    return 1;
}
