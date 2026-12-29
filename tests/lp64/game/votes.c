/* Players call a vote and cast theirs; what everyone is told, and what the server does then.
 * main_votes.c has the borders of the count; this is the whole way with three players and a spectator. */
#include "common_types.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern void Cmd_CallVote_f(gentity_t *ent);
extern void Cmd_Vote_f(gentity_t *ent);
extern void CheckVote(void);
extern void CalculateRanks(void);

enum { TIME = 15, TEXT = 16, YES = 17, NO = 18, SPECTATOR = 3 };

level_locals_t level;
static client_t slots[8];
serverStatic_t svs = { .clients = slots };
gentity_t g_entities[1024];
static gclient_t clients[8];
static dvar_t on, oldVoting, abstain;
const dvar_t *g_allowVote = &on, *g_oldVoting = &oldVoting, *g_voteAbstainWeight = &abstain;
static char shown[32][128], told[8][128], everyone[128], executed[128], script[64];
static const char *words[4];
static int executions;

char *va(const char *format, ...)
{
    static char text[4][1024];
    static int next;
    char *out = text[next++ & 3];
    va_list args;
    va_start(args, format);
    vsnprintf(out, 1024, format, args);
    va_end(args);
    return out;
}
int Com_sprintf(char *out, int size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int length = vsnprintf(out, size, format, args);
    va_end(args);
    return length;
}
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
void SV_Cmd_ArgvBuffer(int index, char *out, int size) { snprintf(out, size, "%s", words[index] ? words[index] : ""); }
void SV_GameSendServerCommand(int client, svscmd_type type, const char *text)
{
    (void)type;
    snprintf(client < 0 ? everyone : told[client], 128, "%s", text);
}
void SV_SetConfigstring(const int index, const char *text) { snprintf(shown[index], 128, "%s", text); }
void Cbuf_ExecuteText(int when, const char *text)
{
    assert(when == 2);
    snprintf(executed, sizeof(executed), "%s", text);
    ++executions;
}
void Scr_VoteCalled(gentity_t *ent, char *a, char *b, char *c) { snprintf(script, 64, "%d called %s %s %s", (int)(ent - g_entities), a, b, c); }
void Scr_PlayerVote(gentity_t *ent, char *vote) { snprintf(script, 64, "%d voted %s", (int)(ent - g_entities), vote); }

static void Setup(void)
{
    memset(&level, 0, sizeof(level));
    memset(clients, 0, sizeof(clients));
    memset(shown, 0, sizeof(shown));
    memset(told, 0, sizeof(told));
    everyone[0] = executed[0] = script[0] = 0;
    executions = 0;
    on.current.enabled = oldVoting.current.enabled = 1;
    abstain.current.value = 0.5f; /* the game's own value */
    level.time = 10000;
    level.clients = clients;
    level.maxclients = 8;
    for (int i = 0; i < 8; ++i)
        g_entities[i].client = &clients[i];
    for (int i = 0; i < 4; ++i) { /* 0, 1 and 2 play, 3 watches */
        clients[i].sess.connected = CON_CONNECTED;
        clients[i].sess.cs.team = i == SPECTATOR ? TEAM_SPECTATOR : i == 1 ? TEAM_AXIS : TEAM_ALLIES;
        snprintf(clients[i].sess.cs.name, sizeof(clients[i].sess.cs.name), "player%d", i);
    }
    CalculateRanks();
    assert(level.numVotingClients == 3);
}

static void Call(int player, const char *what)
{
    words[0] = "callvote";
    words[1] = what;
    Cmd_CallVote_f(&g_entities[player]);
}

static void Vote(int player, const char *what)
{
    words[0] = "vote";
    words[1] = what;
    Cmd_Vote_f(&g_entities[player]);
}

static void Pass(int milliseconds) /* as the server's frames do */
{
    for (int end = level.time + milliseconds; level.time < end;) {
        level.time += 50;
        CheckVote();
    }
}

static int Says(const char *text, const char *what) { return strstr(text, what) != NULL; }
static void Count(const char *yes, const char *no) { assert(!strcmp(shown[YES], yes) && !strcmp(shown[NO], no)); }
static void Running(void) { assert(level.voteTime && shown[TIME][0] && !executions); }

static void Ended(const char *how)
{
    assert(Says(everyone, how));
    assert(!level.voteTime && !shown[TIME][0]);
}

static void Passes(void)
{
    Setup();
    Call(0, "map_restart");
    assert(Says(everyone, "GAME_CALLEDAVOTE\x15player0"));
    assert(!strcmp(shown[TEXT], "GAME_VOTE_MAPRESTART") && atoi(shown[TIME]) == 40000);
    Count("1", "0");
    Pass(5000);
    Running(); /* one of three is not enough */
    Vote(1, "yes");
    Count("2", "0");
    Pass(50);
    Ended("GAME_VOTEPASSED");
    int passed = level.time;
    while (!executions) {
        assert(level.time <= passed + 3050);
        Pass(50);
    }
    assert(level.time == passed + 3050 && !strcmp(executed, "fast_restart\n"));
    Pass(60000);
    assert(executions == 1);
}

static void TestClient(void)
{
    Setup();
    clients[2].sess.connected = CON_DISCONNECTED;
    slots[1].bIsTestClient = 1;
    CalculateRanks();
    assert(level.numConnectedClients == 3 && level.numVotingClients == 1);
    Call(0, "map_restart");
    Pass(50);
    Ended("GAME_VOTEPASSED");
    Pass(3050);
    assert(executions == 1);
    /* A player taking over the same slot counts again. */
    slots[1].bIsTestClient = 0;
    CalculateRanks();
    assert(level.numVotingClients == 2);
    Call(0, "map_restart");
    Pass(50);
    assert(level.voteTime && shown[TIME][0] && executions == 1);
    Vote(1, "no");
    Pass(50);
    Ended("GAME_VOTEFAILED");
}

static void Fails(void)
{
    Setup();
    Call(2, "map_rotate");
    Vote(0, "no");
    Count("1", "1");
    Pass(1000);
    Running(); /* the third can still decide it */
    Vote(1, "no");
    Count("1", "2");
    Pass(50);
    Ended("GAME_VOTEFAILED");
    Pass(60000);
    assert(!executions);
}

static void Abstains(void)
{
    /* Nobody but the caller votes: two silent players count as one no, and one yes is not more. */
    Setup();
    Call(0, "map_restart");
    Pass(29950);
    Running();
    Pass(50);
    Ended("GAME_VOTEFAILED");
    Pass(60000);
    assert(!executions);

    /* Silence counts for nothing: the caller's yes is enough at the end, not before. */
    Setup();
    abstain.current.value = 0;
    Call(0, "map_restart");
    Pass(29950);
    Running();
    Pass(50);
    Ended("GAME_VOTEPASSED");
    Pass(3050);
    assert(executions == 1);

    /* One for it, one against it, one silent. */
    Setup();
    Call(0, "map_restart");
    Vote(1, "no");
    Pass(30000);
    Ended("GAME_VOTEFAILED");
}

static void OneVoteEach(void)
{
    Setup();
    Call(0, "map_rotate");
    Vote(0, "yes"); /* the caller has voted by calling */
    assert(Says(told[0], "GAME_VOTEALREADYCAST"));
    Count("1", "0");
    Vote(1, "no");
    assert(Says(told[1], "GAME_VOTECAST"));
    Vote(1, "no");
    assert(Says(told[1], "GAME_VOTEALREADYCAST"));
    Count("1", "1");
    Pass(50);
    Running();
    Vote(2, "no");
    Pass(50);
    Ended("GAME_VOTEFAILED");
    /* All of them have a vote again in the next one. */
    Call(1, "map_restart");
    Count("1", "0");
    Vote(0, "yes");
    Count("2", "0");
    Pass(50);
    Ended("GAME_VOTEPASSED");
}

static void Refused(void)
{
    Setup();
    Vote(0, "yes");
    assert(Says(told[0], "GAME_NOVOTEINPROGRESS"));
    Call(SPECTATOR, "map_restart");
    assert(Says(told[SPECTATOR], "GAME_NOSPECTATORCALLVOTE") && !level.voteTime);
    Call(0, "map_restart; quit");
    assert(Says(told[0], "GAME_INVALIDVOTESTRING") && !level.voteTime);
    told[0][0] = 0;
    words[2] = "mp_toujane; quit";
    Call(0, "map");
    words[2] = NULL;
    assert(Says(told[0], "GAME_INVALIDVOTESTRING") && !level.voteTime);
    Call(0, "quit");
    assert(!level.voteTime);
    on.current.enabled = 0;
    Call(0, "map_restart");
    assert(Says(told[0], "GAME_VOTINGNOTENABLED") && !level.voteTime);
    on.current.enabled = 1;
    Call(0, "map_restart");
    Call(1, "map_rotate");
    assert(Says(told[1], "GAME_VOTEALREADYINPROGRESS") && !strcmp(level.voteString, "fast_restart"));
    Vote(SPECTATOR, "yes");
    assert(Says(told[SPECTATOR], "GAME_NOSPECTATORVOTE"));
    Count("1", "0");
    Pass(50);
    Running();
}

static void ByScript(void)
{
    /* Without g_oldVoting the game type's script holds the vote. */
    Setup();
    oldVoting.current.enabled = 0;
    words[2] = "mp_toujane";
    Call(1, "map");
    words[2] = NULL;
    assert(!strcmp(script, "1 called map mp_toujane ") && !level.voteTime);
    Vote(2, "yes");
    assert(!strcmp(script, "2 voted yes"));
    Vote(0, "no");
    assert(!strcmp(script, "0 voted no") && !shown[YES][0] && !shown[NO][0]);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"test-client", TestClient}, {"pass", Passes}, {"fail", Fails}, {"abstain", Abstains},
        {"one-vote-each", OneVoteEach}, {"refused", Refused}, {"by-script", ByScript}};
    assert(argc == 2);
    for (unsigned int i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        if (!strcmp(argv[1], cases[i].name)) {
            cases[i].run();
            return 0;
        }
    abort();
}
