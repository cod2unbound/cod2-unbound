/* The sort is shared. The serialized rows are private to each viewer.
   Never store automatically generated names and pings in the script values. */
static struct {
    int count, index[128], keys, key[32], descending[32];
    char automatic[64][2][64];
} scoreTable;

static const char *ScoreString(int row, int column)
{
    const char *s = scores.row[row].values[column].text;
    if (row >= 64 || *s)
        return s;
    char src = scores.field[column].source;
    return src == 'n' || src == 'p' ? scoreTable.automatic[row][src == 'p'] : s;
}

static int ScoreBefore(int a, int b)
{
    for (int k = 0; k < scoreTable.keys; ++k) {
        const char *x = ScoreString(a,scoreTable.key[k]), *y = ScoreString(b,scoreTable.key[k]);
        if (!*x || !*y) {
            if (*x != *y)
                return !!*x;
            continue;
        }
        char left[256], right[256], *e, *f;
        SV_Cod2xStripTextCodes(x,left,sizeof(left));
        SV_Cod2xStripTextCodes(y,right,sizeof(right));
        double m = strtod(left,&e), n = strtod(right,&f);
        int mx = e != left && !*e && isfinite(m), ny = f != right && !*f && isfinite(n);
        int cmp = mx != ny ? ny-mx : mx ? (m>n)-(m<n) : I_stricmp(left,right);
        if (cmp)
            return scoreTable.descending[k] ? cmp > 0 : cmp < 0;
    }
    return 0;
}

static void ScorePrepare(void)
{
    scoreTable.count = scoreTable.keys = 0;
    char sort[sizeof(scores.sort)];
    strcpy(sort,scores.sort);
    for (char *p = sort, *next; p && scoreTable.keys < 32; p = next) {
        next = strchr(p, ',');
        if (next)
            *next++ = 0;
        char name[64], direction[16] = "desc";
        if (sscanf(p,"%63s %15s",name,direction) < 1)
            continue;
        for (int i = 0; i < scores.columns; ++i)
            if (!I_stricmp(scores.field[i].name,name)) {
                scoreTable.key[scoreTable.keys] = i;
                scoreTable.descending[scoreTable.keys++] = I_stricmp(direction,"asc") != 0;
                break;
            }
    }
    for (int i = 0; i < 128; ++i) {
        ScoreRow *r = scores.row+i;
        if (i < 64) {
            if (!BoardPlayer(i))
                continue;
            const clientSession_t *s = &level.clients[i].sess;
            if (!r->active)
                continue;
            r->team = boardMembership[i];
            snprintf(scoreTable.automatic[i][0],64,"%.*s",(int)sizeof(s->cs.name),s->cs.name);
            int ping = SV_Cod2xPlayerPing(i);
            *scoreTable.automatic[i][1] = 0;
            if (ping >= 0)
                snprintf(scoreTable.automatic[i][1],64,"%d",ping);
        } else {
            if (!r->active)
                continue;
            char team[64];
            BoardText(BoardField(r->object,"team"),team,sizeof(team));
            BoardLower(team);
            r->team = TeamIndex(*team ? team : r->group);
            if (r->team < 0)
                r->team = 2; /* The built-in unaffiliated team. */
        }
        int j = scoreTable.count++;
        while (j && ScoreBefore(i,scoreTable.index[j-1])) {
            scoreTable.index[j] = scoreTable.index[j-1];
            --j;
        }
        scoreTable.index[j] = i;
    }
}

static int ScoreMate(int viewer, int row)
{
    if (viewer < 0)
        return 0;
    const BoardTeam *own = boardTeams+boardMembership[viewer];
    return viewer == row || (!own->solo && !strcmp(own->group,boardTeams[scores.row[row].team].group));
}

static int ScoreAllows(char visibility, int mate, int enemy)
{
    return visibility == 't' ? mate : visibility == 'e' ? enemy : 1;
}

static void ScoreTable(int viewer, int snapshot)
{
    FieldsClear(&rowText);
    int own = viewer < 0 ? -1 : boardMembership[viewer];
    int spectator = own < 0 || boardTeams[own].all;
    int values = spectator ? -1 : viewer;
    if (own == 3 && spectator) {
        int followed = level.clients[viewer].ps.clientNum;
        if (followed != viewer && BoardPlayer(followed))
            values = followed;
    }
    int reveal = spectator || snapshot || level.clients[viewer].sess.sessionState == SESS_STATE_INTERMISSION;
    for (int n = 0; n < scoreTable.count; ++n) {
        int i = scoreTable.index[n];
        const ScoreRow *r = scores.row+i;
        const BoardTeam *team = boardTeams+r->team;
        int mate = ScoreMate(viewer,i), enemy = !mate && !team->all;
        int same = ScoreMate(values,i), opposite = values >= 0 && !same && !team->all;
        if (n)
            FieldsPrint(&rowText,"|");
        if (snapshot || i >= 64)
            FieldsPrint(&rowText,"-1.%d,,%s,",i < 64,team->name);
        else
            FieldsPrint(&rowText,"%d.%d,%c,,",i,slotTags[i],spectator ? 's' : mate ? 't' : enemy ? 'e' : 'o');
        int layers = 0;
        for (int j = 0; j < scores.layers; ++j) {
            int k = SCORE_BACKGROUND+j;
            const ScoreValue *v = r->values+k;
            if (!*v->rgb || !ScoreAllows(v->visibility,same,opposite) ||
                (!reveal && !ScoreAllows(scores.field[k].visibility,mate,enemy)))
                continue;
            while (layers < j) {
                FieldsPrint(&rowText,":");
                ++layers;
            }
            FieldsPrint(&rowText,"%s",v->rgb);
            if (v->scale >= 0)
                FieldsPrint(&rowText,".%d",v->scale);
        }
        FieldsPrint(&rowText,",");
        for (int j = 0; j < scores.columns; ++j) {
            const ScoreField *f = scores.field+j;
            const ScoreValue *v = r->values+j;
            const char *s = ScoreString(i,j);
            if (j)
                FieldsPrint(&rowText,":");
            if (!*s || !ScoreAllows(v->visibility,same,opposite))
                continue;
            if (!reveal && !ScoreAllows(f->visibility,mate,enemy)) {
                if (f->source != 'i' && !f->hide)
                    FieldsPrint(&rowText,"-");
                continue;
            }
            FieldsText(&rowText,s);
            if (f->source == 'i' && (*v->rgb || (v->scale && v->scale != 1000)))
                FieldsPrint(&rowText,"/%d/%s",v->scale,v->rgb);
        }
    }
}

/* Save complete recipient views, never a table with all private values.
   Names and device IDs do not appear in the snapshot index. */
extern const char *SV_Cod2xClientHwid(int slot);
typedef struct {
    char name[64], label[256], identity[64][128];
    int tag[64];
    unsigned id;
    char *text[65];
} ScoreHistory;
static ScoreHistory history[10];
static unsigned sequence;
static int historyOrder[10], historyCount;

static void ScoreFree(ScoreHistory *h)
{
    for (int i = 0; i <= 64; ++i)
        free(h->text[i]);
    memset(h,0,sizeof(*h));
}

void G_Cod2xScoreHistoryClear(void)
{
    for (int i = 0; i < 10; ++i)
        ScoreFree(history+i);
    historyCount = 0;
}

static void ScoreSave(void)
{
    static Cod2xFields text;
    ScoreHistory h = {0};
    ScoreArg(0,h.name,sizeof(h.name));
    ScoreArg(1,h.label,sizeof(h.label));
    if (!scores.columns || !*h.name || !*h.label) {
        Scr_Error("Choose a name and a label for a scoreboard with columns.");
        return;
    }
    BoardTeamsFrame();
    ScoreDefinition();
    ScorePrepare();
    if (teamsText.failed || definition.failed || progress.failed || footerText.failed)
        return;
    if (++sequence == 0)
        ++sequence;
    h.id = sequence;
    const char *members = strstr(teamsText.text,"|p,");
    int teamLength = members ? (int)(members-teamsText.text) : teamsText.length;
    for (int i = 0; i <= 64; ++i) {
        if (i < 64) {
            if (!BoardPlayer(i))
                continue;
            h.tag[i] = slotTags[i];
            const char *id = SV_Cod2xClientHwid(i);
            if (id && strlen(id) < sizeof(h.identity[i]))
                strcpy(h.identity[i],id);
        }
        ScoreTable(i == 64 ? -1 : i,1);
        FieldsClear(&text);
        FieldsPrint(&text,"%u;%s;%s;%s;%s;%.*s",h.id,definition.text,progress.text,footerText.text,
                    rowText.text,teamLength,teamsText.text);
        if (rowText.failed || text.failed || !(h.text[i] = malloc(text.length+1))) {
            ScoreFree(&h);
            return;
        }
        memcpy(h.text[i],text.text,text.length+1);
    }
    int index = 0;
    while (index < historyCount && I_stricmp(history[historyOrder[index]].name,h.name))
        ++index;
    if (index == 10) {
        int oldest = historyOrder[0];
        memmove(historyOrder,historyOrder+1,9*sizeof(int));
        historyOrder[9] = oldest;
        index = 9;
    } else if (index == historyCount) {
        historyOrder[index] = index;
        ++historyCount;
    }
    ScoreHistory *target = history+historyOrder[index];
    ScoreFree(target);
    *target = h;
}

static const char *ScoreSavedFor(const ScoreHistory *h, int slot)
{
    if (!h->id)
        return "";
    if (h->text[slot] && h->tag[slot] == slotTags[slot])
        return h->text[slot];
    const char *id = SV_Cod2xClientHwid(slot);
    for (int i = 0; id && *id && i < 64; ++i)
        if (!strcmp(h->identity[i],id))
            return h->text[i];
    return h->text[64];
}

static void ScoreFrame(void)
{
    static Cod2xFields list;
    static char previous[COD2X_DATA_LIMIT+1];
    static int followed[64];
    static unsigned long long lastEnd;
    static unsigned teams;
    ScoreDefinition();
    if (definition.failed || progress.failed || footerText.failed)
        return;
    FieldsClear(&list);
    for (int i = 0; i < historyCount; ++i) {
        ScoreHistory *h = history+historyOrder[i];
        FieldsPrint(&list,"%s%u,",i ? "|" : "",h->id);
        FieldsText(&list,h->label);
    }
    unsigned long long end = 0;
    for (int i = 0; i < 64; ++i) {
        if (!BoardPlayer(i))
            continue;
        SV_Cod2xPublish(i,COD2X_DATA_HISTORY,list.text);
        for (int j = 0; j < 10; ++j)
            SV_Cod2xPublish(i,COD2X_DATA_FIRST_SNAPSHOT+j,ScoreSavedFor(history+j,i));
        SV_Cod2xPublish(i,COD2X_DATA_BOARD,definition.text);
        SV_Cod2xPublish(i,COD2X_DATA_PROGRESS,progress.text);
        SV_Cod2xPublish(i,COD2X_DATA_FOOTER,footerText.text);
        if (!scores.columns) {
            SV_Cod2xPublish(i,COD2X_DATA_TABLE,"");
            continue;
        }
        if (level.clients[i].sess.sessionState == SESS_STATE_INTERMISSION)
            end |= 1ULL << i;
        if (followed[i] != level.clients[i].ps.clientNum) {
            followed[i] = level.clients[i].ps.clientNum;
            if (boardTeams[boardMembership[i]].all)
                G_Cod2xBoardSoon();
        }
    }
    if (!scores.columns)
        return;
    if (strcmp(previous,definition.text) || end != lastEnd || teams != relationChanges) {
        teams = relationChanges;
        strcpy(previous,definition.text);
        lastEnd = end;
        scores.nextUpdate = 0;
    }
    if (scores.nextUpdate && (unsigned)scores.nextUpdate-(unsigned)level.time <= 1000u &&
        scores.nextUpdate != level.time)
        return;
    scores.nextUpdate = (int)((unsigned)level.time+1000u);
    ScorePrepare();
    for (int i = 0; i < 64; ++i)
        if (BoardPlayer(i)) {
            ScoreTable(i,0);
            SV_Cod2xPublish(i,COD2X_DATA_TABLE,rowText.failed ? "" : rowText.text);
        }
}
