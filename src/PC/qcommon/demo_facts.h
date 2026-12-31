#ifndef COD2_DEMO_FACTS_H
#define COD2_DEMO_FACTS_H

/* What happens in a recording: maps, players, rounds, kills, bomb events, the last scoreboard, and where each
 * message lies in the file. The reader keeps a state of its own over the engine's message code. It touches no
 * engine state, needs no game files, prints nothing and never reports an error by any other way than `stop`.
 *
 * A recording can come from a stranger. Every length, index and count in it is checked before use, and every
 * list here has a limit. The first thing that cannot be right ends the reading; what was read so far stays.
 *
 *     demoFacts_t *facts = DemoFacts_Open(read, context);
 *     while (DemoFacts_Read(facts, 2000))  ...        a slice at a time; 1 reads the first message only
 *     DemoFacts_Finish(facts);                        sorts and links the lists; needed before they are used
 *     DemoFacts_Close(facts);
 *
 * All times are milliseconds from the first snapshot of the recording. A map change does not add to them:
 * the next map's first snapshot has the time of the last map's last one. The server's own time of a moment is
 * part->serverTime + (time - part->start). */

#include <stdint.h>

enum {
    DEMO_MAX_PARTS = 64,
    DEMO_MAX_PLAYERS = 1024,
    DEMO_MAX_ROUNDS = 2000,
    DEMO_MAX_KILLS = 20000,
#if COD2_X64
    DEMO_MAX_CHAT = 20000,
#endif
    DEMO_MAX_BOMB_EVENTS = 2000,
    DEMO_MAX_KILL_CAMS = 20000,
    DEMO_MAX_FIRED = 30000,
    DEMO_MAX_PLACES = 1 << 21,
    DEMO_MAX_FLIGHTS = 20000,
    DEMO_MAX_OBJECTIVES = 20000,
    DEMO_MAX_STAYS = 20000,
    DEMO_MAX_MESSAGES = 2000000,
    DEMO_SCORE_ROWS = 64,
    DEMO_ROUND_PLAYERS = 64
};

typedef enum {
    DEMO_STOP_NONE,       /* still reading */
    DEMO_STOP_END,        /* the end marker */
    DEMO_STOP_CUT,        /* the file ends without one */
    DEMO_STOP_DAMAGED,    /* a message that cannot be right */
    DEMO_STOP_LIMIT,      /* one of the limits above, or no memory */
    DEMO_STOP_NOT_A_DEMO, /* the first message is not a game state */
    DEMO_STOP_VERSION     /* made with a version of the game whose messages differ */
} demoStop_t;

typedef enum { DEMO_TEAM_NONE, DEMO_TEAM_AXIS, DEMO_TEAM_ALLIES, DEMO_TEAM_SPECTATOR } demoTeam_t;

/* The way of death, when the recording holds it. */
typedef enum {
    DEMO_WAY_NOT_RECORDED,
    DEMO_WAY_MELEE,
    DEMO_WAY_HEAD_SHOT,
    DEMO_WAY_CRUSHED,
    DEMO_WAY_FELL,
    DEMO_WAY_SUICIDE,
    DEMO_WAY_OTHER
} demoWay_t;

typedef enum { DEMO_BOMB_PLANTED, DEMO_BOMB_DEFUSED, DEMO_BOMB_EXPLODED } demoBomb_t;

typedef enum {
    DEMO_END_NOT_RECORDED,
    DEMO_END_ELIMINATED,
    DEMO_END_TIME,
    DEMO_END_EXPLODED,
    DEMO_END_DEFUSED
} demoRoundEnd_t;

/* Text is as the server sent it: the game's 8-bit characters, colour codes included. */
typedef struct {
    char name[32];
    demoTeam_t team;      /* the last one seen */
    int slot;             /* the client number; another player can have it later */
} demoPlayer_t;

typedef struct {
    int64_t time;
    int part, round;      /* round is -1 outside a round: warm-up, or a mode without rounds */
    int victim, attacker; /* players; attacker -1 is the world, attacker == victim the player's own doing */
    demoTeam_t victimTeam, attackerTeam;
    int weapon;           /* the number in the server's list, 0 when none was recorded */
    char weaponName[64];  /* empty when none was recorded */
    demoWay_t way;
    int withBomb;         /* in the snapshot in which the bomb went off */
    int fromKillCam;      /* seen only in a kill cam: the recorder was watching one when it happened */
    int teamKill;         /* by a player of the victim's own team, in a mode with teams */
    /* Where both were, when the server had just sent them; only with DemoFacts_WantPlaces. */
    int victimPlaced, attackerPlaced;
    short victimAt[3], attackerAt[3];
} demoKill_t;

/* What one player fired and threw between two restarts; nothing is listed for a player who did neither.
 * For the player who recorded it is all of it: that player's own state is in every snapshot. Of the others a recording
 * has what the server sent to that player, so it is the least they can have fired. A shot of a machine gun on a mount is not in it. */
typedef struct {
    int part, round;      /* round is -1 outside a round */
    int player;
    int64_t start;        /* of that stretch */
    int shots, grenades;  /* smoke grenades too */
} demoFired_t;

typedef struct {
    int64_t time;
    int part, round;
    demoBomb_t what;
} demoBombEvent_t;

typedef struct {
    int part;
    int64_t start, end;   /* end: when it was decided, -1 when the recording stops first */
    int64_t until;        /* the restart after it; what happens before that still belongs to the round */
    int startSeen;        /* 0: the recording began inside the round */
    demoTeam_t winner;    /* DEMO_TEAM_NONE: a draw, or not ended */
    demoRoundEnd_t how;
    int allies, axis;     /* the score after it, -1 when not recorded */
    /* Who was on a side from its start until it was decided. Nobody when either is not in the recording. */
    short played[DEMO_ROUND_PLAYERS];
    int playedCount;
} demoRound_t;

typedef struct {
    int player;
    demoTeam_t team;
    int score, deaths, ping;
} demoScoreRow_t;

typedef struct {
    int64_t time;         /* -1: the server sent none */
    int allies, axis;
    int count;
    demoScoreRow_t rows[DEMO_SCORE_ROWS];
} demoScoreboard_t;

typedef struct {
    int part;
    int64_t start, end;
} demoKillCam_t;

/* Where a living player was, about four times a second for as long as the server sent that player, or where a grenade was
 * in the air. A gap means that nothing was sent; a kill cam shows the past and is left out. In whole units of the game. */
typedef struct {
    int time;
    short at[3];
    unsigned short who;       /* the player, or the number of the flight */
    unsigned char part, team; /* the side at that moment */
    unsigned char yaw;        /* where the player looks: 256 steps, 0 is east, 64 is north */
    unsigned char flight;     /* a grenade or a rocket */
} demoSpot_t;

/* From when to when a player was in the match on one side, seen or not. Spectators are not in it. */
typedef struct {
    int part, player;
    demoTeam_t team;
    int64_t start, end;
} demoStay_t;

/* What the server marks on the compass, such as a bomb site or the planted bomb. */
typedef struct {
    int part;
    int64_t start, end;
    char icon[32];
    short at[3];
} demoObjective_t;

#if COD2_X64
/* Local recording export only. The command carries up to 1023 bytes. */
typedef struct {
    int64_t time;
    int team;
    char text[1024];
} demoChat_t;
#endif

/* One map. */
typedef struct {
    char map[64], mode[32], server[256];
    int64_t offset;       /* of the message with the game state */
    int64_t start, end;
    int serverTime;       /* at `start` */
    int recorder;         /* the player who recorded, -1 until seen */
    int restarts;
    demoScoreboard_t scoreboard;
} demoPart_t;

/* One message with a usable snapshot. */
typedef struct {
    int64_t offset;
    int64_t time;
} demoIndex_t;

typedef struct {
    demoStop_t stop;
    int64_t stopOffset;   /* of the message that could not be read, or of the end */
    int64_t length;
    int extended;         /* a server of the extended edition, not of the original one */
    int protocol;
    char version[32];
    int lostCommands;     /* server commands the recording lacks */

    demoPart_t *parts;
    demoPlayer_t *players;
    demoRound_t *rounds;
    demoKill_t *kills;
#if COD2_X64
    demoChat_t *chat;
    int wantChat, chatCount;
#endif
    demoBombEvent_t *bombs;
    demoKillCam_t *killCams;
    demoFired_t *fired;
    demoIndex_t *index;
    demoSpot_t *places;
    demoObjective_t *objectives;
    demoStay_t *stays;
    int partCount, playerCount, roundCount, killCount, bombCount, killCamCount, firedCount, indexCount;
    int placeCount, flightCount, objectiveCount, stayCount;
} demoFacts_t;

/* Fills `buffer` with up to `length` bytes and returns how many; fewer means the end. */
typedef int (*demoRead_t)(void *context, void *buffer, int length);

demoFacts_t *DemoFacts_Open(demoRead_t read, void *context); /* NULL: no memory */
void DemoFacts_WantPlaces(demoFacts_t *facts);               /* before the first message; without it there are none */
int DemoFacts_Read(demoFacts_t *facts, int messages);        /* 0 when the reading has ended */
void DemoFacts_Finish(demoFacts_t *facts);
void DemoFacts_Close(demoFacts_t *facts);

#endif
