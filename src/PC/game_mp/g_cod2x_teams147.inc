/* Teams are a presentation and visibility layer. They never change the
   physical side a player belongs to in the simulation. */
typedef struct {
    char name[64], group[64];
    unsigned object;
    int solo, all;
} BoardTeam;
static BoardTeam boardTeams[68];
static int boardTeamCount, boardPlayerTeam[64], boardMembership[64];
static Cod2xFields teamsText;
static unsigned long long boardRelations[64];
static unsigned relationChanges;

static void TeamsReset(void)
{
    static const char *const names[] = {"allies", "axis", "none", "spectator"};
    for (int i = 0; i < boardTeamCount; ++i)
        BoardRelease(&boardTeams[i].object);
    memset(boardTeams, 0, sizeof(boardTeams));
    memset(boardPlayerTeam, 0, sizeof(boardPlayerTeam));
    boardTeamCount = 4;
    for (int i = 0; i < 4; ++i)
        strcpy(boardTeams[i].name, names[i]);
}

static int TeamIndex(const char *name)
{
    if (!boardTeamCount)
        TeamsReset();
    for (int i = 0; i < boardTeamCount; ++i)
        if (!strcmp(boardTeams[i].name, name))
            return i;
    return -1;
}

static int TeamArgument(unsigned parameter)
{
    char name[64];
    if (!BoardIdentifier(parameter, name))
        return -1;
    int index = TeamIndex(name);
    if (index < 0)
        Scr_ParamError(parameter, "Unknown team.");
    return index;
}

static void TeamsAdd(void)
{
    char name[64];
    if (!BoardIdentifier(0, name))
        return;
    if (TeamIndex(name) >= 0 || !strcmp(name, "draw")) {
        Scr_ParamError(0, "Choose an unused team name.");
        return;
    }
    if (boardTeamCount >= 68) {
        Scr_Error("The game supports 64 extra teams.");
        return;
    }
    BoardTeam *team = boardTeams+boardTeamCount++;
    memset(team, 0, sizeof(*team));
    strcpy(team->name, name);
    BoardKeep(&team->object);
}

static void TeamsGet(void)
{
    int index = TeamArgument(0);
    if (index >= 0)
        BoardKeep(&boardTeams[index].object);
}

static void TeamsRemove(void)
{
    int index = TeamArgument(0);
    if (index < 0)
        return;
    if (index < 4) {
        Scr_ParamError(0, "The four built-in teams stay in the game.");
        return;
    }
    BoardRelease(&boardTeams[index].object);
    --boardTeamCount;
    memmove(boardTeams+index, boardTeams+index+1, (boardTeamCount-index)*sizeof(BoardTeam));
    for (int i = 0; i < 64; ++i) {
        if (boardPlayerTeam[i] == index+1)
            boardPlayerTeam[i] = 0;
        else if (boardPlayerTeam[i] > index+1)
            --boardPlayerTeam[i];
    }
}

void G_Cod2xAssignTeam(int slot)
{
    if ((unsigned)slot >= 64)
        return;
    if (!Scr_GetNumParam() || !Scr_GetType(0)) {
        boardPlayerTeam[slot] = 0;
        return;
    }
    int index = TeamArgument(0);
    if (index >= 0)
        boardPlayerTeam[slot] = index+1;
}

static int BoardTeamOf(int slot)
{
    if (boardPlayerTeam[slot])
        return boardPlayerTeam[slot]-1;
    switch (level.clients[slot].sess.cs.team) {
    case TEAM_ALLIES: return 0;
    case TEAM_AXIS: return 1;
    case TEAM_SPECTATOR: return 3;
    default: return 2;
    }
}

extern const dvar_t *Dvar_FindVar(const char *);
extern const char *Dvar_GetString(const char *);

static void BoardTeamRecord(int i, int archived)
{
    BoardTeam *team = boardTeams+i;
    unsigned object = team->object;
    char heading[512], icon[128], rgb[7] = "";
    BoardText(BoardField(object, "heading"), heading, sizeof(heading));
    BoardText(BoardField(object, "icon"), icon, sizeof(icon));
    VariableValue color = BoardField(object, "color");
    if (color.type == 4)
        BoardRGB(rgb, SCR_VEC_PTR(color.u));
    /* A saved game may be opened after the next map has changed the factions. */
    int gameColor = 0;
    if (archived && i < 2) {
        if (!*heading) {
            const char *s = Dvar_GetString(i ? "g_TeamName_Axis" : "g_TeamName_Allies");
            int localized = strchr(s,'_') && !s[strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")];
            snprintf(heading,sizeof(heading),"%s%s",localized ? "\x14" : "",s);
        }
        if (!*icon) {
            const char *s = Dvar_GetString(i ? "g_ScoresBanner_Axis" : "g_ScoresBanner_Allies");
            if (!strncmp(s,"mpflag_",7))
                snprintf(icon,sizeof(icon),"hudicon_%s",s+7);
        }
        if (!*rgb) {
            const dvar_t *tint = Dvar_FindVar(i ? "g_TeamColor_Axis" : "g_TeamColor_Allies");
            if (tint && tint->type == 8) {
                const byte *c = tint->current.color;
                snprintf(rgb,sizeof(rgb),"%02x%02x%02x",c[0],c[1],c[2]);
                gameColor = 1;
            }
        }
    }
    BoardText(BoardField(object, "group"), team->group, sizeof(team->group));
    if (!team->group[0])
        strcpy(team->group, team->name);
    BoardLower(team->group);
    team->solo = BoardFlag(object, "solo", i == 2);
    int all = BoardFlag(object, "seesall", i == 3);
    if (team->all != all)
        ++relationChanges;
    team->all = all;
    FieldsPrint(&teamsText, "|t,%s,", team->name);
    FieldsText(&teamsText, heading);
    FieldsPrint(&teamsText, ",");
    FieldsText(&teamsText, icon);
    FieldsPrint(&teamsText, ",%s,", rgb);
    VariableValue score = BoardField(object, "score");
    double points = BoardNumber(score, NAN);
    if (isfinite(points))
        FieldsPrint(&teamsText, "%d", (int)fmax(-1e9, fmin(1e9, points)));
    else if (!score.type && i < 2)
        FieldsPrint(&teamsText, "%d", level.teamScores[i == 0 ? TEAM_ALLIES : TEAM_AXIS]);
    int order = BoardInt(object, "order", i == 2 ? 1 : i == 3 ? 2 : 0);
    int show = BoardFlag(object, "showempty", -1);
    FieldsPrint(&teamsText, ",%d,%s", order, !BoardField(object, "showempty").type ?
                (i < 2 ? "p" : "") : (show ? "s" : ""));
    if (gameColor)
        FieldsPrint(&teamsText,",g");
}

static int BoardMates(int viewer, int slot)
{
    BoardTeam *own = boardTeams+boardMembership[viewer];
    BoardTeam *other = boardTeams+boardMembership[slot];
    return slot == viewer || (!own->solo && !strcmp(own->group, other->group));
}

static void BoardTeamsFrame(void)
{
    if (!boardTeamCount)
        TeamsReset();
    FieldsClear(&teamsText);
    FieldsPrint(&teamsText, "1");
    for (int i = 0; i < boardTeamCount; ++i)
        BoardTeamRecord(i,0);
    int first = 1;
    for (int i = 0; i < 64; ++i) {
        if (!BoardPlayer(i))
            continue;
        if (boardMembership[i] != BoardTeamOf(i))
            ++relationChanges;
        boardMembership[i] = BoardTeamOf(i);
        FieldsPrint(&teamsText, "%s,%d.%d", first ? "|p" : "", i, boardMembership[i]);
        first = 0;
    }
    for (int i = 0; i < 64; ++i) {
        if (!BoardPlayer(i))
            continue;
        unsigned long long mates = 0;
        for (int j = 0; j < 64; ++j)
            if (BoardPlayer(j) && BoardMates(i, j))
                mates |= 1ULL << j;
        if (boardRelations[i] != mates)
            ++relationChanges;
        boardRelations[i] = mates;
        SV_Cod2xRelations(i, mates, boardTeams[boardMembership[i]].all);
        if (!teamsText.failed)
            SV_Cod2xPublish(i, COD2X_DATA_TEAMS, teamsText.text);
    }
}
