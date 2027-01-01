#include "PC/game_mp/g_cod2x_board147.c"
#include <assert.h>
#include <strings.h>

level_locals_t level;
static gclient_t clients[3];
static struct scrVarPub_t variables;
void * const imp_scrVarPub = &variables;
unsigned char scrMemTreeGlob[16];
static unsigned long long mates[3];
static int all[3], errors, objects, releases;
static unsigned last;
static char sent[3][COD2X_DATA_COUNT][COD2X_DATA_LIMIT+1];
static const char *args[16], *testStrings[64];
static VariableValue fields[64][64];

void SV_Cod2xRelations(int slot, unsigned long long mask, int seeAll)
{
    mates[slot] = mask;
    all[slot] = seeAll;
}
int SV_Cod2xPublish(int slot, int channel, const char *text)
{
    assert(strlen(text) <= COD2X_DATA_LIMIT);
    strcpy(sent[slot][channel], text);
    return 1;
}
unsigned int AllocObject(void) { assert(objects < 63); return ++objects; }
void Scr_AddObject(unsigned id) { last = id; }
void RemoveRefToObject(unsigned id) { assert(id); ++releases; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a,b); }
unsigned SL_FindString(const char *name)
{
    for (unsigned i = 0; i < sizeof(fieldNames)/sizeof(*fieldNames); ++i)
        if (!strcmp(name, fieldNames[i]))
            return i+1;
    return 0;
}
unsigned int FindVariable(unsigned object, unsigned name) { return 64*object+name; }
int GetVarType(unsigned id) { return fields[id/64][id%64].type; }
VariableUnion *GetVariableValueAddress(unsigned id) { return &fields[id/64][id%64].u; }
const char *SL_ConvertToString(unsigned id) { return testStrings[id]; }
unsigned int Scr_GetNumParam(void) { unsigned i = 0; while (args[i]) ++i; return i; }
int Scr_GetInt(unsigned i) { return atoi(args[i]); }
gentity_t *Scr_GetEntity(unsigned i) { (void)i; return NULL; }
int Scr_GetType(unsigned i) { if (i == 3 && args[i] && *args[i] == '1') return 6; return args[i] && *args[i] ? 2 : 0; }
const char *Scr_GetString(unsigned i) { assert(args[i]); return args[i]; }
void Scr_ParamError(unsigned i, const char *s) { (void)i; assert(s); ++errors; }
void Scr_Error(const char *s) { Scr_ParamError(0,s); }

static void field(const char *name, const char *text)
{
    static unsigned serial;
    unsigned n = SL_FindString(name);
    assert(n && serial < 63);
    testStrings[++serial] = text;
    fields[last][n].type = 2;
    fields[last][n].u.stringValue = serial;
}

static void testTeams(void)
{
    int type = 1;
    const char *name = "TEAMSADD";
    assert(G_Cod2xBoardFunction(&name, &type) && !strcmp(name, "teamsAdd") && type == 0);
    clients[0].sess.cs.team = TEAM_ALLIES;
    clients[1].sess.cs.team = TEAM_AXIS;
    clients[2].sess.cs.team = TEAM_SPECTATOR;
    level.teamScores[TEAM_ALLIES] = 9;
    G_Cod2xBoardFrame();
    assert(mates[0] == 1 && mates[1] == 2 && mates[2] == 4 && all[2]);
    assert(strstr(sent[0][COD2X_DATA_TEAMS], "1|t,allies,,,,9,0,p|t,axis,"));
    args[0] = "Red";
    TeamsAdd();
    unsigned red = last;
    field("group", "allies");
    field("heading", "Red | blue");
    G_Cod2xAssignTeam(1);
    TeamsGet();
    assert(last == red);
    G_Cod2xBoardFrame();
    assert(mates[0] == 3 && mates[1] == 3);
    assert(strstr(sent[2][COD2X_DATA_TEAMS], "|t,red,Red+~7c+blue,,,,0,|p,0.0,1.4,2.3"));
    field("solo", "1");
    G_Cod2xBoardFrame();
    assert(mates[1] == 2 && mates[0] == 3);
    TeamsAdd();
    args[0] = "bad,value";
    TeamsAdd();
    args[0] = "axis";
    TeamsRemove();
    assert(errors == 3);
    G_Cod2xBoardLeave(1);
    G_Cod2xBoardFrame();
    assert(mates[0] == 1);
    args[0] = "red";
    G_Cod2xAssignTeam(1);
    TeamsRemove();
    G_Cod2xBoardFrame();
    assert(mates[0] == 1 && !strstr(sent[1][COD2X_DATA_TEAMS], "|t,red,"));
    args[0] = "axis";
    TeamsGet();
    G_Cod2xBoardShutdown(0);
    assert(releases == objects && boardTeamCount == 4);
}

static void testActions(void)
{
    args[0] = "player";
    args[1] = "tools";
    ContextAdd();
    field("text", "Tools");
    args[1] = "tools/pick";
    ContextAdd();
    field("text", "Pick {name}");
    field("who", "team");
    field("state", "hidden");
    args[2] = "enabled";
    G_Cod2xActionState(0);
    args[2] = "disabled";
    args[3] = "1";
    G_Cod2xActionState(0);
    args[0] = "another";
    args[1] = "-";
    ContextAdd();
    args[1] = "bad/path/here";
    ContextAdd();
    assert(errors == 4);
    G_Cod2xBoardFrame();
    assert(strstr(sent[0][COD2X_DATA_ACTIONS], "|m,player|i,tools,Tools,,a,e|i,tools~2fpick,Pick+{name},,t,h"));
    assert(!strcmp(sent[0][COD2X_DATA_ACTION_STATES], "2.e,2.d.1"));
    assert(!*sent[1][COD2X_DATA_ACTION_STATES]);
    char before[] = "contextmenu:player:tools/pick:1.1";
    char after[] = "contextmenu:player:tools/pick:1.1";
    assert(G_Cod2xCheckResponse(before) && !strcmp(before,"contextmenu:player:tools/pick:1"));
    G_Cod2xBoardLeave(1);
    assert(!G_Cod2xCheckResponse(after));
    ContextReset();
    G_Cod2xBoardFrame();
    assert(!strcmp(sent[0][COD2X_DATA_ACTION_STATES], "1.e"));
    G_Cod2xBoardLeave(0);
    G_Cod2xBoardFrame();
    assert(!*sent[0][COD2X_DATA_ACTION_STATES]);
    memset(args, 0, sizeof(args));
    ContextReset();
    assert(releases == objects && !actionCount);
}

int main(void)
{
    unsigned short table[64];
    for (int i = 0; i < 64; ++i)
        table[i] = i;
    G_Cod2xBoardFields(table);
    level.clients = clients;
    level.maxclients = 3;
    for (int i = 0; i < 3; ++i) {
        clients[i].sess.connected = 2;
        clients[i].ps.clientNum = i;
    }
    testTeams();
    testActions();
    G_Cod2xBoardShutdown(1);
    assert(releases == objects);
    puts("CoD2x scoreboard scripts pass");
}
