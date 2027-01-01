#include "PC/game_mp/g_cod2x_board147.c"
#include <assert.h>
#include <strings.h>

level_locals_t level;
static dvar_t teamTint;
const dvar_t *Dvar_FindVar(const char *name)
{
    if (!strcmp(name, "g_TeamColor_Allies")) {
        teamTint.type = 8;
        teamTint.current.color[0] = 0xcc;
        teamTint.current.color[1] = 0xaa;
        return &teamTint;
    }
    return NULL;
}
const char *Dvar_GetString(const char *name)
{
    if (!strcmp(name, "g_ScoresBanner_Allies")) return "mpflag_example";
    if (!strcmp(name, "g_TeamName_Allies")) return "TEST_NAME";
    return "";
}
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
const char *SV_Cod2xClientHwid(int i) { (void)i; return ""; }
int SV_Cod2xPlayerPing(int i) { return 50+i; }
void SV_Cod2xStripTextCodes(const char *text, char *out, size_t cap) { snprintf(out,cap,"%s",text); }
const char *Scr_GetIString(unsigned i) { return args[i]; }
float Scr_GetFloat(unsigned i) { return (float)atof(args[i]); }
void Scr_GetVector(unsigned i, float *rgb) { (void)i; rgb[0] = 1; rgb[1] = 0; rgb[2] = .5f; }
unsigned Scr_GetObject(unsigned i) { return (unsigned)atoi(args[i]+1); }
int Scr_GetInt(unsigned i) { return atoi(args[i]); }
gentity_t *Scr_GetEntity(unsigned i) { (void)i; return NULL; }
int Scr_GetType(unsigned i)
{
    if (!args[i] || !*args[i]) return 0;
    if (*args[i] == '#') return 1;
    if (*args[i] == '(') return 4;
    if (i == 3 && *args[i] == '1') return 6;
    return 2;
}
const char *Scr_GetString(unsigned i) { assert(args[i]); return args[i]; }
void Scr_ParamError(unsigned i, const char *s) { (void)i; assert(s); ++errors; }
void Scr_Error(const char *s) { Scr_ParamError(0,s); }
static int warnings;
void Com_Printf(const char *fmt, ...) { assert(fmt); ++warnings; }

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

static void testScores(void)
{
    char kills[16], flag[16], alert[16], fill[16], extra[16];
    ScoreNick();
    field("heading","Name");
    ScorePing();
    args[0] = "kills";
    ScoreText();
    snprintf(kills,sizeof(kills),"#%u",last);
    field("visibility","team");
    field("line","1");
    args[0] = "flag";
    ScoreIcon();
    snprintf(flag,sizeof(flag),"#%u",last);
    args[0] = "alert";
    ScoreText();
    snprintf(alert,sizeof(alert),"#%u",last);
    args[0] = "fill";
    ScoreLayer();
    field("style","gradient");
    snprintf(fill,sizeof(fill),"#%u",last);
    args[0] = "kills desc, name asc";
    ScoreSort();
    args[0] = "500";
    ScoreWidth();
    args[0] = "headings";
    args[1] = "0.3";
    ScoreFont();
    args[0] = "notice";
    args[1] = "First | second";
    ScoreSetFooter();
    field("showtab","0");
    args[0] = "player";
    ScoreMenu();
    args[0] = "own";
    ScoreOrder();
    args[0] = "12";
    args[1] = NULL;
    ScoreShowProgress();
    args[0] = "win";
    args[1] = "allies";
    args[2] = "bomb";
    ScoreProgress();
    args[0] = "halftime";
    ScoreProgress();
    args[0] = "timeout";
    ScoreProgress();
    strcpy(clients[0].sess.cs.name,"One");
    strcpy(clients[1].sess.cs.name,"Two");
    args[0] = kills;
    args[1] = "2";
    args[2] = NULL;
    G_Cod2xScoreValue(0);
    args[1] = "12";
    G_Cod2xScoreValue(1);
    args[0] = flag;
    args[1] = "flag1";
    args[2] = "()";
    args[3] = "all";
    args[4] = "0.5";
    G_Cod2xScoreValue(0);
    args[0] = alert;
    args[1] = "only mates";
    args[2] = "";
    args[3] = "team";
    G_Cod2xScoreValue(0);
    args[0] = fill;
    args[1] = "()";
    args[2] = "enemy";
    args[3] = "0.75";
    G_Cod2xScoreColor(0);
    args[0] = "allies";
    ScoreAddRow();
    snprintf(extra,sizeof(extra),"#%u",last);
    args[0] = extra;
    args[1] = kills;
    args[2] = "0";
    args[3] = NULL;
    ScoreRowValue();
    G_Cod2xBoardFrame();
    assert(strstr(sent[0][COD2X_DATA_BOARD],"1|w,500,500|o,own|f,310,200|m,player|c,name,t,0,l,Name,1,300,220,tmi,"));
    assert(strstr(sent[0][COD2X_DATA_BOARD],"|b,fill,g,500,300,tmi"));
    assert(!strcmp(sent[0][COD2X_DATA_FOOTER],"notice,mi,First+~7c+second"));
    assert(!strcmp(sent[0][COD2X_DATA_PROGRESS],"12,axis,allies|bomb|1a,H,T2a"));
    const char *one = sent[0][COD2X_DATA_TABLE], *two = sent[1][COD2X_DATA_TABLE], *observer = sent[2][COD2X_DATA_TABLE];
    assert(strstr(one,"1.2,e,,,Two:51:-::|0.1,t,,,One:50:2:flag1/500/ff0080:only+mates|-1.0,,allies,,::0::"));
    assert(strstr(two,"0.1,e,,ff0080.750,One:50:-:flag1/500/ff0080:") && !strstr(two,"only+mates"));
    assert(strstr(observer,"One:50:2:") && !strstr(observer,"only+mates"));
    strcpy(scores.row[64].group, "retired");
    ScorePrepare();
    ScoreTable(0,0);
    assert(strstr(rowText.text, "-1.0,,none,,::-::"));
    strcpy(scores.row[64].group, "allies");
    clients[0].ps.clientNum = 1;
    int due = scores.nextUpdate;
    G_Cod2xBoardFrame();
    assert(scores.nextUpdate == due);
    clients[2].ps.clientNum = 0;
    G_Cod2xBoardFrame();
    assert(scores.nextUpdate == level.time + 200 && !strstr(observer,"only+mates"));
    level.time += 200;
    G_Cod2xBoardFrame();
    assert(strstr(observer,"only+mates"));
    clients[2].ps.clientNum = 1;
    G_Cod2xBoardFrame();
    assert(strstr(observer,"only+mates"));
    level.time += 200;
    G_Cod2xBoardFrame();
    assert(!strstr(observer,"only+mates") && strstr(observer,"ff0080.750"));
    clients[1].sess.sessionState = SESS_STATE_INTERMISSION;
    G_Cod2xBoardFrame();
    assert(strstr(two,"One:50:2:") && !strstr(two,"only+mates"));
    assert(strstr(one,"Two:51:-:"));
    clients[0].sess.sessionState = SESS_STATE_INTERMISSION;
    G_Cod2xBoardFrame();
    assert(strstr(one,"Two:51:12:"));
    clients[0].sess.sessionState = 0;
    G_Cod2xBoardFrame();
    assert(strstr(one,"Two:51:-:"));
    ScoreRemoveRow();
    args[0] = "match";
    args[1] = "First";
    ScoreSave();
    G_Cod2xBoardFrame();
    assert(!strcmp(sent[0][COD2X_DATA_HISTORY],"1,First"));
    assert(strstr(sent[0][COD2X_DATA_FIRST_SNAPSHOT],"-1.1,,allies,,One:50:2:"));
    assert(strstr(sent[0][COD2X_DATA_FIRST_SNAPSHOT],"only+mates"));
    assert(strstr(sent[0][COD2X_DATA_FIRST_SNAPSHOT],"|t,allies,~14TEST_NAME,hudicon_example,ccaa00,9,0,p,g"));
    assert(!strstr(sent[1][COD2X_DATA_FIRST_SNAPSHOT],"only+mates"));
    args[1] = "Replacement";
    ScoreSave();
    G_Cod2xBoardLeave(0);
    assert(scores.nextUpdate == level.time + 200);
    G_Cod2xBoardShutdown(1);
    G_Cod2xBoardFrame();
    assert(!*one && !*sent[0][COD2X_DATA_BOARD]);
    assert(!strcmp(sent[0][COD2X_DATA_HISTORY],"2,Replacement"));
    assert(!strstr(sent[0][COD2X_DATA_FIRST_SNAPSHOT],"only+mates"));
    args[0] = args[1] = NULL;
    ScoreNick();
    for (int i = 0; i < 10; ++i) {
        char label[32];
        snprintf(label,sizeof(label),"game%d",i);
        args[0] = args[1] = label;
        ScoreSave();
    }
    G_Cod2xBoardFrame();
    assert(historyCount == 10 && !strstr(sent[2][COD2X_DATA_HISTORY],"Replacement"));
    assert(strstr(sent[2][COD2X_DATA_HISTORY],"12,game9"));
    G_Cod2xScoreHistoryClear();
    G_Cod2xBoardFrame();
    assert(!*sent[0][COD2X_DATA_HISTORY] && !*sent[0][COD2X_DATA_FIRST_SNAPSHOT]);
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
    testScores();
    ScoreReset();
    memset(args,0,sizeof(args));
    int prior = errors;
    args[0] = "k:d|ratio";
    ScoreText();
    args[0] = "icon+badge";
    ScoreIcon();
    args[0] = "match, round";
    args[1] = "Text";
    ScoreSetFooter();
    for (int i = 0; i < 5; ++i) {
        char label[32];
        snprintf(label, sizeof(label), "row-%d", i);
        args[0] = label;
        ScoreLayer();
    }
    assert(scores.columns == 2 && scores.layers == 4 && scores.footers == 1);
    assert(errors == prior && warnings == 1);
    ScoreDefinition();
    assert(strstr(definition.text, "|c,k~3ad~7cratio,t,") && strstr(definition.text, "|c,icon~2bbadge,i,"));
    assert(strstr(definition.text, "|b,row-3,") && strstr(footerText.text, "match~2c+round,"));
    args[0] = "bad,column";
    ScoreText();
    assert(errors == prior+1 && scores.columns == 2);
    args[0] = "#999";
    ScoreRowValue();
    G_Cod2xScoreValue(0);
    G_Cod2xScoreColor(0);
    assert(errors == prior+3 && warnings == 2);
    ScoreReset();
    memset(args,0,sizeof(args));
    ScoreNick();
    args[0] = "red";
    TeamsAdd();
    args[0] = "blue";
    TeamsAdd();
    args[0] = "6";
    args[1] = "red";
    args[2] = "blue";
    ScoreShowProgress();
    args[0] = "halftime";
    ScoreProgress();
    ScoreDefinition();
    assert(!strcmp(progress.text, "6,red,blue||H"));
    ScoreReset();
    memset(args,0,sizeof(args));
    ScoreNick();
    ScoreDefinition();
    assert(!strcmp(progress.text, "-1,red,blue"));
    args[0] = "6";
    ScoreShowProgress();
    ScoreDefinition();
    assert(!strcmp(progress.text, "6,axis,allies||H"));
    G_Cod2xBoardShutdown(1);
    assert(releases == objects);
    puts("CoD2x scoreboard scripts pass");
}
