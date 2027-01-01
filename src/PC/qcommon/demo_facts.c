/* See demo_facts.h. The game's own decoder (msg_mp.c, huffman.c) reads the fields; this file does what
 * CL_ParseServerMessage and the game module do around it, on a state of its own and with every value checked. */
#include "common_types.h"
#if COD2_RECONCILED && !defined(DEDICATED)
#include "demo_facts.h"
#include "net_hardening.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void MSG_Init(msg_t *buf, byte *data, int length);
extern int MSG_ReadBitsCompress(byte *from, byte *to, int size);
extern int MSG_ReadBit(msg_t *msg);
extern int MSG_ReadBits(msg_t *msg, int bits);
extern int MSG_ReadByte(msg_t *msg);
extern int MSG_ReadShort(msg_t *msg);
extern int MSG_ReadLong(msg_t *msg);
extern qboolean MSG_ReadDeltaEntity(msg_t *msg, entityState_t *from, entityState_t *to, int number);
extern qboolean MSG_ReadDeltaClient(msg_t *msg, clientState_t *from, clientState_t *to, int number);
extern void MSG_ReadDeltaPlayerstate(msg_t *msg, playerState_t *from, playerState_t *to);

enum {
    SVC_NOP = 0, SVC_GAMESTATE = 1, SVC_CONFIGSTRING = 2, SVC_BASELINE = 3, SVC_COMMAND = 4,
    SVC_DOWNLOAD = 5, SVC_SNAPSHOT = 6, SVC_EOF = 7,

    CONFIG_COUNT = 2048, CONFIG_SERVERINFO = 0, CONFIG_SYSTEMINFO = 1, CONFIG_WEAPONS = 7,
    CONFIG_SOUNDS = 0x24e, CONFIG_ICONS = 0x61e, ICONS = 0x7e,
    BIG_CONFIG = 0x2000,

    ENTITIES = 1024, END_OF_ENTITIES = ENTITIES - 1, CLIENTS = 64, NO_NUMBER = 0x1869f,
    RING = 2048, SNAPSHOTS = 32, COMMANDS = 128, COMMAND_CHARS = 1024,

    ENTITY_OBITUARY = 10 + 0xc6, /* ET_EVENTS + the event */
    ATTACKER_WORLD = 0x3fe,
    ENTITY_PLAYER = 1, ENTITY_MISSILE = 4, NO_ENTITY = 1023,
    EVENT_FIRED = 0x9e, EVENT_FIRED_LAST = 0xa0, EVENT_THROWN = 0xa6, EVENTS_KEPT = 4,
    HAND_BUSY_FIRST = 12, HAND_THROWS = 15, HAND_BUSY_LAST = 16, /* the weapon states around a throw */
    CLIPS = 128,
    BEAMED = 2, /* this flag of a player turns over at every spawn */
    DEAD = 0x20000, SPECTATING = 4, /* a flag of a player; the first kind of movement without a body */
    OBJECTIVES = 16,
    /* No weapon fires faster than this, and after a longer gap a magazine tells nothing. */
    SHORTEST_SHOT_MSEC = 50, LONGEST_GAP_MSEC = 1000,

    /* A kill cam shows a kill again; the same player cannot have died twice this close together. It goes back
     * a minute at most, as the server keeps no more. The time it names is that of the followed player's view,
     * which can lie up to a second behind the world it shows. */
    SAME_DEATH_MSEC = 500, KILL_CAM_LAG_MSEC = 1500, DEATHS_KEPT = 32,
    /* A server sends 20 or 30 snapshots a second; a silence this long is not a recording of a game. */
    LONGEST_SILENCE_MSEC = 3600 * 1000,
    /* Who joins a side later than this into a round waits for the next one. */
    ROUND_JOIN_MSEC = 15 * 1000,

    PLACE_MSEC = 250, FLIGHT_MSEC = 100,
    /* A kill has the place at which a player was last seen, if that is not longer ago. */
    KILL_PLACE_MSEC = 500
};

typedef struct {
    int valid, messageNum;
    unsigned int firstEntity, firstClient; /* running numbers; the ring index is the low bits */
    int numEntities, numClients;
    playerState_t ps;
} demoSnapshot_t;

typedef struct {
    int seen;             /* the snapshot count at which it was last there */
    int victim, attacker, parm;
} demoObituary_t;

/* The events of a player as last seen, to know the new ones by. */
typedef struct {
    int seen;             /* the snapshot count at that time */
    int sequence, flags;
} demoEvents_t;

typedef struct {
    int seen;
    int client, weapon, health;
    int64_t time;
    int clips[CLIPS];
} demoHeld_t;

/* Where a player was last seen alive. */
typedef struct {
    int player;
    int64_t time;
    short at[3];
} demoSeenAt_t;

typedef struct {
    int seen;             /* the snapshot count at which it was last there */
    int flight;
    int64_t next;             /* when a place of it is kept again */
} demoFlight_t;

typedef struct {
    demoFacts_t facts;    /* first: the caller holds this part */
    demoRead_t read;
    void *context;
    int64_t offset, messageOffset;
    int messages;
#if COD2_X64
    int capacity[12]; /* demofacts also uses this layout in its web worker. */
#else
    int capacity[11];
#endif

    /* The connection, as the client keeps it */
    char *config[CONFIG_COUNT];
    int configBytes;
    char bigConfig[BIG_CONFIG];
    int bigConfigIndex;
    entityState_t baselines[ENTITIES];
    entityState_t entities[RING];
    clientState_t clients[RING];
    unsigned int entityCount, clientCount;
    demoSnapshot_t snapshots[SNAPSHOTS], snapshot;
    char commands[COMMANDS][COMMAND_CHARS];
    int commandNumbers[COMMANDS];
    int commandsReceived, commandsRun;
#if defined(COD2_CODX_147) && COD2_CODX_147
    int initialData; /* only sequence-zero S commands before the first snapshot */
#endif
    int lastMessage, haveMessage;

    /* The part being read */
    demoPart_t *part;
    int recorderSlot;
    int snapshotCount, haveTime, serverTime;
    int64_t time;
    int slotPlayer[CLIENTS];
    demoTeam_t slotTeam[CLIENTS];
    demoObituary_t obituaries[ENTITIES];
    int64_t deaths[DEMO_MAX_PLAYERS][DEATHS_KEPT]; /* the last ones of each player, plus one so that 0 is none */
    int deathCount[DEMO_MAX_PLAYERS];
    int inKillCam, killCamLag; /* the lag is -1 until a kill known from before shows it */

    /* The stretch between two restarts, which can turn out to be a round */
    demoRound_t stretch;
    int stretchDecided, stretchBomb, stretchEvents, stretchTimedOut, stretchDrawn, stretchStarting;
    int allies, axis, knownAllies, knownAxis; /* the team scores; -1 not known */
    int restarted;                            /* in the commands of this snapshot */
    int exploded;
    short stretchFirst[CLIENTS], stretchLast[CLIENTS]; /* the players on a side near its start and last, plus one */

    demoEvents_t events[CLIENTS], viewEvents;
    demoHeld_t held;                          /* by the player the view belongs to */
    int firedEntry[DEMO_MAX_PLAYERS];         /* the player's last entry in the list, plus one */

    int wantPlaces;
    int64_t nextPlace;
    demoSeenAt_t seenAt[CLIENTS];
    int stays[CLIENTS];                       /* the slot's last entry in the list, plus one */
    demoFlight_t flights[ENTITIES];
    struct {
        int state, icon, entry;               /* the last entry in the list, plus one */
        float at[3];
    } objectives[OBJECTIVES];

    byte packet[MAX_MSGLEN];
    byte plain[MAX_MSG_DECOMPRESS_BYTES];
} demoReader_t;

/* ---- Lists and text --------------------------------------------------------------------------------- */

static int Demo_Stop(demoReader_t *r, demoStop_t why)
{
    if (r->facts.stop == DEMO_STOP_NONE) {
        r->facts.stop = why;
        r->facts.stopOffset = r->messageOffset;
    }
    return 0;
}

/* Room for one more entry, zeroed; NULL when the list is full. */
static void *Demo_Add(demoReader_t *r, void *list, int *count, int *capacity, int most, size_t size)
{
    char **base = (char **)list;

    if (*count >= most) {
        Demo_Stop(r, DEMO_STOP_LIMIT);
        return NULL;
    }
    if (*count == *capacity) {
        int wanted = *capacity ? *capacity * 2 : 64;
        char *grown;

        if (wanted > most)
            wanted = most;
        grown = (char *)realloc(*base, (size_t)wanted * size);
        if (!grown) {
            Demo_Stop(r, DEMO_STOP_LIMIT);
            return NULL;
        }
        *base = grown;
        *capacity = wanted;
    }
    memset(*base + (size_t)*count * size, 0, size);
    return *base + (size_t)(*count)++ * size;
}

#define DEMO_ADD(r, list, count, which, most) \
    Demo_Add((r), &(r)->facts.list, &(r)->facts.count, &(r)->capacity[which], (most), sizeof(*(r)->facts.list))

static void Demo_Copy(char *to, size_t size, const char *from, size_t length)
{
    if (length >= size)
        length = size - 1;
    memcpy(to, from, length);
    to[length] = '\0';
}

/* The value of a key in an info string (\key\value\key\value), or an empty string. */
static void Demo_Info(const char *info, const char *key, char *value, size_t size)
{
    size_t keyLength = strlen(key);

    value[0] = '\0';
    while (*info == '\\') {
        const char *name = info + 1;
        size_t nameLength = strcspn(name, "\\"), length;
        const char *text = name + nameLength;

        if (!*text)
            return;
        length = strcspn(++text, "\\");
        if (nameLength == keyLength && !memcmp(name, key, keyLength)) {
            Demo_Copy(value, size, text, length);
            return;
        }
        info = text + length;
    }
}

/* A whole number, held within what any count here can be. */
static int Demo_Number(const char *text)
{
    long value = strtol(text, NULL, 10);

    return value > 1000000000L ? 1000000000 : value < -1000000000L ? -1000000000 : (int)value;
}

/* The next word of a command, quotes taken off; 0 at the end. */
static int Demo_Word(const char **at, char *word, size_t size)
{
    const char *p = *at;
    size_t length;

    while (*p && (unsigned char)*p <= ' ')
        ++p;
    if (!*p) {
        *at = p;
        word[0] = '\0';
        return 0;
    }
    if (*p == '"') {
        length = strcspn(++p, "\"");
        Demo_Copy(word, size, p, length);
        p += length;
        if (*p)
            ++p;
    } else {
        for (length = 0; (unsigned char)p[length] > ' '; ++length)
            ;
        Demo_Copy(word, size, p, length);
        p += length;
    }
    *at = p;
    return 1;
}

static int Demo_SameText(const char *a, const char *b)
{
    for (;; ++a, ++b) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z')
            x += 'a' - 'A';
        if (y >= 'A' && y <= 'Z')
            y += 'a' - 'A';
        if (x != y)
            return 0;
        if (!x)
            return 1;
    }
}

static const char *Demo_Config(const demoReader_t *r, int index)
{
    return r->config[index] ? r->config[index] : "";
}

static int Demo_SetConfig(demoReader_t *r, int index, const char *text)
{
    size_t length = strlen(text);
    int old = r->config[index] ? (int)strlen(r->config[index]) + 1 : 0;
    char *copy = NULL;

    if (length) {
        if ((size_t)(r->configBytes - old) + length + 1 > MAX_GAMESTATE_CHARS)
            return Demo_Stop(r, DEMO_STOP_DAMAGED);
        copy = (char *)malloc(length + 1);
        if (!copy)
            return Demo_Stop(r, DEMO_STOP_LIMIT);
        memcpy(copy, text, length + 1);
        r->configBytes += (int)length + 1;
    }
    r->configBytes -= old;
    free(r->config[index]);
    r->config[index] = copy;
    return 1;
}

/* A text of the message; one that does not end in it, or is too long, makes the message damaged. */
static int Demo_ReadText(msg_t *msg, char *text, int size)
{
    int i;

    for (i = 0; i < size; ++i) {
        int c = MSG_ReadByte(msg);
        if (c < 0)
            return 0;
        text[i] = (char)c;
        if (!c)
            return 1;
    }
    return 0;
}

/* ---- Rounds ------------------------------------------------------------------------------------------- */

static int Demo_ModeWithoutRounds(const char *mode)
{
    return Demo_SameText(mode, "dm") || Demo_SameText(mode, "tdm") || Demo_SameText(mode, "ctf") ||
           Demo_SameText(mode, "hq");
}

static void Demo_BeginStretch(demoReader_t *r, int startSeen)
{
    memset(&r->stretch, 0, sizeof(r->stretch));
    r->stretch.part = r->facts.partCount - 1;
    r->stretch.start = r->time;
    r->stretch.startSeen = startSeen;
    r->stretch.end = -1;
    r->stretch.allies = r->stretch.axis = -1;
    r->stretch.until = r->time;
    r->stretchDecided = r->stretchBomb = r->stretchEvents = 0;
    r->stretchTimedOut = r->stretchDrawn = r->stretchStarting = 0;
    memset(r->stretchFirst, 0, sizeof(r->stretchFirst));
    memset(r->stretchLast, 0, sizeof(r->stretchLast));
}

static void Demo_Sides(demoReader_t *r)
{
    int i;

    if (r->stretch.end >= 0)
        return;
    for (i = 0; i < CLIENTS; ++i) {
        int side = r->slotTeam[i] == DEMO_TEAM_AXIS || r->slotTeam[i] == DEMO_TEAM_ALLIES;
        r->stretchLast[i] = side ? (short)(r->slotPlayer[i] + 1) : 0;
        if (r->stretchLast[i] && r->time - r->stretch.start <= ROUND_JOIN_MSEC)
            r->stretchFirst[i] = r->stretchLast[i];
    }
}

/* A restart is not always a round (the start of the match, a warm-up, half-time, a timeout): a stretch counts
 * when a team scored in it or it was drawn. The one the recording stops in counts when something happened. */
static void Demo_EndStretch(demoReader_t *r, int restart)
{
    demoRound_t *round;
    int i;

    if (Demo_ModeWithoutRounds(r->part->mode))
        return;
    /* Another mode is one with rounds when it restarts between them. */
    if (!restart && !r->part->restarts && !Demo_SameText(r->part->mode, "sd"))
        return;
    r->stretch.until = restart ? r->time : r->time + 1;
    if (!r->stretchDecided) {
        if (r->stretchStarting || (restart && r->stretch.end < 0) || (!restart && r->stretch.end < 0 && !r->stretchEvents))
            return;
        if (r->stretch.end >= 0) {
            r->stretch.allies = r->allies;
            r->stretch.axis = r->axis;
            r->stretch.how = r->stretchDrawn ? DEMO_END_ELIMINATED : r->stretchTimedOut ? DEMO_END_TIME
                                                                                       : DEMO_END_NOT_RECORDED;
        } else {
            r->stretch.how = DEMO_END_NOT_RECORDED;
        }
    }
    if (r->stretch.startSeen && r->stretch.end >= 0)
        for (i = 0; i < CLIENTS; ++i)
            if (r->stretchFirst[i] && r->stretchFirst[i] == r->stretchLast[i])
                r->stretch.played[r->stretch.playedCount++] = (short)(r->stretchFirst[i] - 1);
    round = DEMO_ADD(r, rounds, roundCount, 0, DEMO_MAX_ROUNDS);
    if (round)
        *round = r->stretch;
}

/* The team scores after all commands of a snapshot. Half-time swaps both; a round won raises one. */
static void Demo_CheckScores(demoReader_t *r)
{
    int allies = r->allies, axis = r->axis;
    int alliesUp = allies > (r->knownAllies < 0 ? 0 : r->knownAllies);
    int axisUp = axis > (r->knownAxis < 0 ? 0 : r->knownAxis);
    int alliesSame = allies == r->knownAllies, axisSame = axis == r->knownAxis;

    if (r->restarted) {
        /* The scripts send both scores again: the one a round's end left out is known now. */
        demoRound_t *last = r->facts.roundCount ? &r->facts.rounds[r->facts.roundCount - 1] : NULL;
        if (last && last->part == r->facts.partCount - 1 && last->end >= 0) {
            if (last->allies < 0 && last->axis == axis)
                last->allies = allies;
            if (last->axis < 0 && last->allies == allies)
                last->axis = axis;
        }
    } else if (!r->stretchDecided && ((alliesUp && axisSame) || (axisUp && alliesSame))) {
        r->stretchDecided = 1;
        r->stretch.end = r->time;
        r->stretch.winner = alliesUp ? DEMO_TEAM_ALLIES : DEMO_TEAM_AXIS;
        r->stretch.allies = allies;
        r->stretch.axis = axis;
        if (r->stretch.how == DEMO_END_NOT_RECORDED && r->stretchTimedOut)
            r->stretch.how = DEMO_END_TIME;
    }
    r->knownAllies = allies;
    r->knownAxis = axis;
}

static void Demo_Bomb(demoReader_t *r, demoBomb_t what)
{
    demoBombEvent_t *event = DEMO_ADD(r, bombs, bombCount, 1, DEMO_MAX_BOMB_EVENTS);

    if (!event)
        return;
    event->time = r->time;
    event->part = r->facts.partCount - 1;
    event->what = what;
    r->stretchEvents = 1;
    r->stretchBomb = what == DEMO_BOMB_PLANTED;
    /* A bomb can still go off after the round was decided. */
    if (!r->stretchDecided && what != DEMO_BOMB_PLANTED)
        r->stretch.how = what == DEMO_BOMB_DEFUSED ? DEMO_END_DEFUSED : DEMO_END_EXPLODED;
}

/* ---- Server commands ---------------------------------------------------------------------------------- */

/* A line of the game itself: the name of a text of the game, after its mark. Never a player's words. */
static void Demo_GameMessage(demoReader_t *r, const char *text)
{
    char name[64];
    size_t length;

    while (*text == '\x14' || *text == '\x15' || *text == '\x16')
        ++text;
    for (length = 0; length < sizeof(name) - 1; ++length) {
        char c = text[length];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            break;
        name[length] = c;
    }
    name[length] = '\0';

    if (!strcmp(name, "MP_EXPLOSIVESPLANTED")) {
        Demo_Bomb(r, DEMO_BOMB_PLANTED);
    } else if (!strcmp(name, "MP_EXPLOSIVESDEFUSED")) {
        Demo_Bomb(r, DEMO_BOMB_DEFUSED);
    } else if (!strcmp(name, "MP_ALLIESHAVEBEENELIMINATED") || !strcmp(name, "MP_AXISHAVEBEENELIMINATED") ||
               !strcmp(name, "MP_ALLIEDMISSIONACCOMPLISHED") || !strcmp(name, "MP_AXISMISSIONACCOMPLISHED")) {
        if (r->stretch.how == DEMO_END_NOT_RECORDED)
            r->stretch.how = DEMO_END_ELIMINATED;
    } else if (!strcmp(name, "MP_TIMEHASEXPIRED") || !strcmp(name, "MP_ROUNDDRAW")) {
        if (name[3] == 'T')
            r->stretchTimedOut = 1;
        else
            r->stretchDrawn = 1;
        if (!r->stretchDecided && r->stretch.end < 0)
            r->stretch.end = r->time; /* a draw, unless a team scores with it */
    } else if (!strcmp(name, "MP_MATCHSTARTING")) {
        r->stretchStarting = 1;
    }
}

static void Demo_ScoreboardCommand(demoReader_t *r, const char *at)
{
    demoScoreboard_t *board = &r->part->scoreboard;
    char word[32];
    int count, i;

    Demo_Word(&at, word, sizeof(word));
    count = Demo_Number(word);
    if (count < 0 || count > DEMO_SCORE_ROWS)
        return;
    memset(board, 0, sizeof(*board));
    board->time = r->time;
    Demo_Word(&at, word, sizeof(word));
    board->axis = Demo_Number(word);
    Demo_Word(&at, word, sizeof(word));
    board->allies = Demo_Number(word);
    for (i = 0; i < count; ++i) {
        int value[5], k;

        for (k = 0; k < 5; ++k) {
            if (!Demo_Word(&at, word, sizeof(word)))
                return;
            value[k] = Demo_Number(word);
        }
        if ((unsigned int)value[0] < CLIENTS && r->slotPlayer[value[0]] >= 0) {
            demoScoreRow_t *row = &board->rows[board->count++];
            row->player = r->slotPlayer[value[0]];
            row->team = r->slotTeam[value[0]];
            row->score = value[1];
            row->ping = value[2];
            row->deaths = value[3];
        }
    }
}

static void Demo_BigConfig(demoReader_t *r, char kind, const char *at)
{
    char word[32];
    size_t have, more;
    int index;

    Demo_Word(&at, word, sizeof(word));
    index = Demo_Number(word);
    if (*at == ' ')
        ++at;
    if (kind == 'x') {
        r->bigConfig[0] = '\0';
        r->bigConfigIndex = index;
    } else if (index != r->bigConfigIndex) {
        r->bigConfigIndex = -1;
        return;
    }
    have = strlen(r->bigConfig);
    more = strlen(at);
    if ((unsigned int)index >= CONFIG_COUNT || have + more >= sizeof(r->bigConfig)) {
        Demo_Stop(r, DEMO_STOP_DAMAGED);
        return;
    }
    memcpy(r->bigConfig + have, at, more + 1);
    if (kind == 'z') {
        Demo_SetConfig(r, index, r->bigConfig);
        r->bigConfigIndex = -1;
    }
}

static void Demo_Command(demoReader_t *r, const char *command)
{
    const char *at = command;
    char kind[8], word[COMMAND_CHARS];
    int index;

    if (!Demo_Word(&at, kind, sizeof(kind)))
        return;
    /* As the game does, the first letter decides. */
    switch (kind[0]) {
    case 'd':
        Demo_Word(&at, word, sizeof(word));
        index = Demo_Number(word);
        if (*at == ' ')
            ++at;
        if ((unsigned int)index >= CONFIG_COUNT)
            Demo_Stop(r, DEMO_STOP_DAMAGED);
        else
            Demo_SetConfig(r, index, at);
        return;
    case 'x':
    case 'y':
    case 'z':
        Demo_BigConfig(r, kind[0], at);
        return;
    case 'B':
    case 'n':
        Demo_EndStretch(r, 1);
        Demo_BeginStretch(r, 1);
        r->part->restarts++;
        r->restarted = 1;
        return;
    case 'G':
        Demo_Word(&at, word, sizeof(word));
        r->axis = Demo_Number(word);
        return;
    case 'H':
        Demo_Word(&at, word, sizeof(word));
        r->allies = Demo_Number(word);
        return;
    case 'b':
        Demo_ScoreboardCommand(r, at);
        return;
    case 'c':
    case 'e':
    case 'f':
    case 'g':
        Demo_Word(&at, word, sizeof(word));
        Demo_GameMessage(r, word);
        return;
    case 's':
        /* The explosion has no line of its own; the announcer's sound tells everyone. */
        Demo_Word(&at, word, sizeof(word));
        index = Demo_Number(word);
        if (index >= 1 && index <= 256 && r->stretchBomb &&
            Demo_SameText(Demo_Config(r, CONFIG_SOUNDS + index), "mp_announcer_objdest")) {
            Demo_Bomb(r, DEMO_BOMB_EXPLODED);
            r->exploded = 1;
        }
        return;
#if COD2_X64
    case 'h':
    case 'i':
        if (r->facts.wantChat && Demo_Word(&at, word, sizeof(word))) {
            demoChat_t *line = DEMO_ADD(r, chat, chatCount, 11, DEMO_MAX_CHAT);
            if (line) {
                line->time = r->time;
                line->team = kind[0] == 'i';
                Demo_Copy(line->text, sizeof(line->text), word, strlen(word));
            }
        }
        return;
#endif
    default:
        return;
    }
}

/* Runs what the game module would run before this snapshot: each number once, and none that the 128 places
 * no longer hold. */
static void Demo_RunCommands(demoReader_t *r)
{
    int number = r->commandsRun;

    r->restarted = r->exploded = 0;
    if ((int64_t)r->commandsReceived - number > COMMANDS) {
        int64_t lost = (int64_t)r->commandsReceived - number - COMMANDS;
        r->facts.lostCommands += lost > INT_MAX / 2 - r->facts.lostCommands ? 0 : (int)lost;
        number = r->commandsReceived - COMMANDS;
    }
    while (number < r->commandsReceived && r->facts.stop == DEMO_STOP_NONE) {
        ++number;
        if (r->commandNumbers[number & (COMMANDS - 1)] == number)
            Demo_Command(r, r->commands[number & (COMMANDS - 1)]);
        else if (r->facts.lostCommands < INT_MAX / 2)
            r->facts.lostCommands++;
    }
    r->commandsRun = r->commandsReceived;
    Demo_CheckScores(r);
}

/* ---- Snapshots ---------------------------------------------------------------------------------------- */

static int Demo_FindPlayer(demoReader_t *r, int slot, const char *name)
{
    demoPlayer_t *player;
    int i, current = r->slotPlayer[slot];

    if (current >= 0 && !strcmp(r->facts.players[current].name, name))
        return current;
    if (current >= 0) {
        /* The same player with a new name. Someone else in the slot was missing for a snapshot first. */
        Demo_Copy(r->facts.players[current].name, sizeof(r->facts.players[current].name), name, strlen(name));
        return current;
    }
    for (i = 0; i < r->facts.playerCount; ++i)
        if (r->facts.players[i].slot == slot && !strcmp(r->facts.players[i].name, name))
            return i;
    player = DEMO_ADD(r, players, playerCount, 2, DEMO_MAX_PLAYERS);
    if (!player)
        return -1;
    Demo_Copy(player->name, sizeof(player->name), name, strlen(name));
    player->slot = slot;
    return r->facts.playerCount - 1;
}

static void Demo_Roster(demoReader_t *r, const demoSnapshot_t *snap)
{
    int present[CLIENTS] = { 0 };
    int i;

    for (i = 0; i < snap->numClients; ++i) {
        const clientState_t *client = &r->clients[(snap->firstClient + (unsigned int)i) & (RING - 1)];
        int slot = client->clientIndex, team = (int)client->team;
        char name[sizeof(client->name) + 1];

        if ((unsigned int)slot >= CLIENTS)
            continue;
        present[slot] = 1;
        r->slotTeam[slot] = (unsigned int)team <= DEMO_TEAM_SPECTATOR ? (demoTeam_t)team : DEMO_TEAM_NONE;
        /* A kill cam brings the list of that moment: its teams count for its kills, its names do not. */
        if (r->inKillCam && r->slotPlayer[slot] >= 0)
            continue;
        memcpy(name, client->name, sizeof(client->name));
        name[sizeof(client->name)] = '\0';
        if (!name[0])
            continue;
        r->slotPlayer[slot] = Demo_FindPlayer(r, slot, name);
        if (r->slotPlayer[slot] < 0)
            return;
        r->facts.players[r->slotPlayer[slot]].team = r->slotTeam[slot];
    }
    if (!r->inKillCam) {
        for (i = 0; i < CLIENTS; ++i)
            if (!present[i])
                r->slotPlayer[i] = -1;
        Demo_Sides(r);
    }
    if (r->part->recorder < 0 && r->recorderSlot >= 0)
        r->part->recorder = r->slotPlayer[r->recorderSlot];
}

static void Demo_WeaponName(const demoReader_t *r, int number, char *name, size_t size)
{
    const char *at = Demo_Config(r, CONFIG_WEAPONS);
    int i;

    name[0] = '\0';
    for (i = 1; i <= number; ++i)
        if (!Demo_Word(&at, name, size))
            return;
}

/* A place in whole units. 0 for one that no map can have. */
static int Demo_Whole(const float *from, short *to)
{
    int i;

    for (i = 0; i < 3; ++i) {
        if (!(from[i] > -32000.0f && from[i] < 32000.0f))
            return 0;
        to[i] = (short)from[i];
    }
    return 1;
}

static int Demo_KillPlace(const demoReader_t *r, int slot, int player, short *at)
{
    const demoSeenAt_t *last;

    if (!r->wantPlaces || r->inKillCam || player < 0 || (unsigned int)slot >= CLIENTS)
        return 0;
    last = &r->seenAt[slot];
    if (last->player != player + 1 || r->time - last->time > KILL_PLACE_MSEC)
        return 0;
    memcpy(at, last->at, sizeof(last->at));
    return 1;
}

static void Demo_Kill(demoReader_t *r, const entityState_t *es, int64_t time)
{
    demoKill_t *kill;
    int i, victim, attacker = -1, parm = es->eventParm;

    if ((unsigned int)es->otherEntityNum >= CLIENTS)
        return;
    victim = r->slotPlayer[es->otherEntityNum];
    if (victim < 0)
        return;
    if (r->inKillCam && r->killCamLag > 0)
        time -= r->killCamLag;
    for (i = 0; i < DEATHS_KEPT; ++i) {
        int64_t apart = time + 1 - r->deaths[victim][i];
        int most = r->inKillCam && r->killCamLag < 0 ? KILL_CAM_LAG_MSEC : SAME_DEATH_MSEC;
        if (r->deaths[victim][i] && apart < most && apart > -SAME_DEATH_MSEC) {
            if (r->inKillCam && r->killCamLag < 0)
                r->killCamLag = apart > 0 ? (int)apart : 0;
            return;
        }
    }
    if (time < r->part->start)
        return;
    r->deaths[victim][r->deathCount[victim]++ % DEATHS_KEPT] = time + 1;
    if ((unsigned int)es->attackerEntityNum < CLIENTS)
        attacker = r->slotPlayer[es->attackerEntityNum];

    kill = DEMO_ADD(r, kills, killCount, 3, DEMO_MAX_KILLS);
    if (!kill)
        return;
    kill->time = time;
    kill->part = r->facts.partCount - 1;
    kill->round = -1;
    kill->victim = victim;
    kill->victimTeam = r->slotTeam[es->otherEntityNum];
    kill->attacker = attacker;
    kill->attackerTeam = attacker >= 0 ? r->slotTeam[es->attackerEntityNum] : DEMO_TEAM_NONE;
    kill->withBomb = r->exploded;
    kill->fromKillCam = r->inKillCam;
    /* One byte holds either the weapon or the way of death. */
    if (parm & 0x80) {
        switch (parm & 0x7f) {
        case 7: kill->way = DEMO_WAY_MELEE; break;
        case 8: kill->way = DEMO_WAY_HEAD_SHOT; break;
        case 9: kill->way = DEMO_WAY_CRUSHED; break;
        case 11: kill->way = DEMO_WAY_FELL; break;
        case 12: kill->way = DEMO_WAY_SUICIDE; break;
        default: kill->way = DEMO_WAY_OTHER; break;
        }
#if !defined(COD2_ENGINE_ONLY)
        /* A mod for CoD2x that sends pictures for its kill lines sends the weapon beside them. */
        if (r->facts.extended && es->dmgFlags)
            kill->weapon = es->weapon & 0x7f;
#endif
    } else {
        kill->weapon = parm & 0x7f;
    }
    if (kill->weapon)
        Demo_WeaponName(r, kill->weapon, kill->weaponName, sizeof(kill->weaponName));
    kill->teamKill = attacker >= 0 && attacker != victim && kill->attackerTeam == kill->victimTeam &&
                     (kill->victimTeam == DEMO_TEAM_AXIS || kill->victimTeam == DEMO_TEAM_ALLIES) &&
                     !Demo_SameText(r->part->mode, "dm");
    kill->victimPlaced = Demo_KillPlace(r, es->otherEntityNum, victim, kill->victimAt);
    kill->attackerPlaced = Demo_KillPlace(r, es->attackerEntityNum, attacker, kill->attackerAt);
    r->stretchEvents = 1;
}

/* A kill is an entity that lives over several snapshots. It counts when it first appears. */
static void Demo_Obituaries(demoReader_t *r, const demoSnapshot_t *snap, int64_t time)
{
    int i;

    for (i = 0; i < snap->numEntities; ++i) {
        const entityState_t *es = &r->entities[(snap->firstEntity + (unsigned int)i) & (RING - 1)];
        demoObituary_t *last;

        if (es->eType != ENTITY_OBITUARY || (unsigned int)es->number >= ENTITIES)
            continue;
        last = &r->obituaries[es->number];
        if (last->seen != r->snapshotCount - 1 || last->victim != es->otherEntityNum ||
            last->attacker != es->attackerEntityNum || last->parm != es->eventParm)
            Demo_Kill(r, es, time);
        last->seen = r->snapshotCount;
        last->victim = es->otherEntityNum;
        last->attacker = es->attackerEntityNum;
        last->parm = es->eventParm;
    }
}

/* ---- Shots and grenades ------------------------------------------------------------------------------- */

static void Demo_Fired(demoReader_t *r, int slot, int shots, int grenades)
{
    demoFired_t *entry = NULL;
    int player = (unsigned int)slot < CLIENTS ? r->slotPlayer[slot] : -1;

    if (player < 0 || (!shots && !grenades))
        return;
    if (r->firedEntry[player]) {
        entry = &r->facts.fired[r->firedEntry[player] - 1];
        if (entry->part != r->facts.partCount - 1 || entry->start != r->stretch.start)
            entry = NULL;
    }
    if (!entry) {
        entry = DEMO_ADD(r, fired, firedCount, 7, DEMO_MAX_FIRED);
        if (!entry)
            return;
        entry->part = r->facts.partCount - 1;
        entry->round = -1;
        entry->player = player;
        entry->start = r->stretch.start;
        r->firedEntry[player] = r->facts.firedCount;
    }
    entry->shots += shots;
    entry->grenades += grenades;
}

/* The shots and throws among a player's events since the snapshot before. The last four are kept; what was there
 * when the player came into sight, or before a spawn, is not counted. */
static void Demo_NewEvents(const demoReader_t *r, demoEvents_t *last, int sequence, const int *events, int flags,
                           int *shots, int *grenades)
{
    int count = (sequence - last->sequence) & 0xff, i;

    *shots = *grenades = 0;
    if (last->seen == r->snapshotCount - 1 && !((flags ^ last->flags) & BEAMED) && count < 0x80) {
        for (i = 1; i <= count && i <= EVENTS_KEPT; ++i) {
            int event = events[(sequence - i) & (EVENTS_KEPT - 1)];
            *shots += event == EVENT_FIRED || event == EVENT_FIRED_LAST;
            *grenades += event == EVENT_THROWN;
        }
    }
    last->seen = r->snapshotCount;
    last->sequence = sequence;
    last->flags = flags;
}

/* The player the view belongs to: the one who recorded, or whom that one follows after a death. The magazine is in every
 * snapshot, so a shot counts also when its event was pushed out by others or its snapshot is missing. */
static void Demo_ViewFired(demoReader_t *r, const playerState_t *ps)
{
    demoHeld_t *held = &r->held;
    int64_t gap = r->time - held->time;
    int same = held->seen == r->snapshotCount - 1 && held->client == ps->clientNum && held->health > 0;
    int shots, grenades, spent = 0, i;

    if (!same)
        r->viewEvents.seen = 0;
    /* Nor over a new life: the teleport bit may be back where it was, but the event number then went back. */
    same = same && !((ps->eFlags ^ r->viewEvents.flags) & BEAMED)
        && ((ps->eventSequence - r->viewEvents.sequence) & 0xff) < 0x80;
    Demo_NewEvents(r, &r->viewEvents, ps->eventSequence, ps->events, ps->eFlags, &shots, &grenades);
    if (same && ps->stats[0] > 0 && ps->weapon && ps->weapon == held->weapon && gap <= LONGEST_GAP_MSEC) {
        /* Not when a script or a drop empties it at once. */
        for (i = 0; i < CLIPS; ++i) {
            int less = held->clips[i] - ps->ammoclip[i];
            if (less > spent && less <= 1 + (int)gap / SHORTEST_SHOT_MSEC)
                spent = less;
        }
        if (ps->weaponstate < HAND_BUSY_FIRST || ps->weaponstate > HAND_BUSY_LAST) {
            if (!grenades && spent > shots)
                shots = spent;
        } else if (ps->weaponstate >= HAND_THROWS && spent && !grenades) {
            grenades = 1;
        }
    }
    held->seen = r->snapshotCount;
    held->client = ps->clientNum;
    held->weapon = ps->weapon;
    held->health = ps->stats[0];
    held->time = r->time;
    for (i = 0; i < CLIPS; ++i)
        held->clips[i] = (short)ps->ammoclip[i];
    Demo_Fired(r, ps->clientNum, shots, grenades);
}

static void Demo_Shots(demoReader_t *r, const demoSnapshot_t *snap)
{
    int i, shots, grenades;

    /* A kill cam shows shots again. */
    if (r->inKillCam)
        return;
    Demo_ViewFired(r, &snap->ps);
    for (i = 0; i < snap->numEntities && r->facts.stop == DEMO_STOP_NONE; ++i) {
        const entityState_t *es = &r->entities[(snap->firstEntity + (unsigned int)i) & (RING - 1)];
        if (es->eType != ENTITY_PLAYER || (unsigned int)es->number >= CLIENTS || es->number == snap->ps.clientNum)
            continue;
        Demo_NewEvents(r, &r->events[es->number], es->eventSequence, es->events, es->eFlags, &shots, &grenades);
        Demo_Fired(r, es->number, shots, grenades);
    }
}

/* ---- Places -------------------------------------------------------------------------------------------- */

static void Demo_AddPlace(demoReader_t *r, int who, demoTeam_t team, const short *at, float yaw, int flight)
{
    demoSpot_t *place;

    if (r->time > INT_MAX || !(yaw > -100000.0f && yaw < 100000.0f))
        return;
    place = DEMO_ADD(r, places, placeCount, 8, DEMO_MAX_PLACES);
    if (!place)
        return;
    place->time = (int)r->time;
    memcpy(place->at, at, sizeof(place->at));
    place->who = (unsigned short)who;
    place->part = (unsigned char)(r->facts.partCount - 1);
    place->team = (unsigned char)team;
    place->yaw = (unsigned char)((int)(yaw * (256.0f / 360.0f)) & 0xff);
    place->flight = (unsigned char)flight;
}

static void Demo_PlayerPlace(demoReader_t *r, int slot, const float *origin, float yaw, int keep)
{
    demoSeenAt_t *seen = &r->seenAt[slot];
    int player = r->slotPlayer[slot];
    short at[3];

    if (player < 0 || r->slotTeam[slot] == DEMO_TEAM_SPECTATOR || !Demo_Whole(origin, at))
        return;
    seen->player = player + 1;
    seen->time = r->time;
    memcpy(seen->at, at, sizeof(at));
    if (keep)
        Demo_AddPlace(r, player, r->slotTeam[slot], at, yaw, 0);
}

/* A grenade or a rocket. The server sends where it set off or bounced last, and how fast. */
static void Demo_Missile(demoReader_t *r, const entityState_t *es)
{
    demoFlight_t *flight = &r->flights[es->number];
    int first = flight->seen != r->snapshotCount - 1;
    float passed = (float)(r->serverTime - es->pos.trTime) * 0.001f, where[3];
    short at[3];
    int i;

    flight->seen = r->snapshotCount;
    if (first) {
        if (r->facts.flightCount == DEMO_MAX_FLIGHTS) {
            Demo_Stop(r, DEMO_STOP_LIMIT);
            return;
        }
        flight->flight = r->facts.flightCount++;
    } else if (r->time < flight->next) {
        return;
    }
    for (i = 0; i < 3; ++i) {
        where[i] = es->pos.trBase[i];
        if ((es->pos.trType == TR_LINEAR || es->pos.trType == TR_GRAVITY) && passed > 0.0f && passed < 60.0f)
            where[i] += es->pos.trDelta[i] * passed;
    }
    if (es->pos.trType == TR_GRAVITY && passed > 0.0f && passed < 60.0f)
        where[2] -= 400.0f * passed * passed;
    /* One that lies still, a smoking one for instance, needs few places. */
    flight->next = r->time + (es->pos.trType == TR_STATIONARY ? 1000 : FLIGHT_MSEC);
    if (Demo_Whole(where, at))
        Demo_AddPlace(r, flight->flight, DEMO_TEAM_NONE, at, 0.0f, 1);
}

static void Demo_Objectives(demoReader_t *r, const playerState_t *ps)
{
    int i;

    for (i = 0; i < OBJECTIVES; ++i) {
        const objective_t *now = &ps->objective[i];
        int shown = (now->state == OBJST_ACTIVE || now->state == OBJST_CURRENT) && now->entNum == NO_ENTITY &&
                    now->icon > 0 && now->icon <= ICONS;
        demoObjective_t *entry;
        const char *icon;

        if (r->objectives[i].entry)
            r->facts.objectives[r->objectives[i].entry - 1].end = r->time;
        if (shown == (r->objectives[i].entry != 0) &&
            (!shown || (now->icon == r->objectives[i].icon && !memcmp(now->origin, r->objectives[i].at, sizeof(r->objectives[i].at)))))
            continue;
        r->objectives[i].entry = 0;
        if (!shown)
            continue;
        entry = DEMO_ADD(r, objectives, objectiveCount, 9, DEMO_MAX_OBJECTIVES);
        if (!entry)
            return;
        if (!Demo_Whole(now->origin, entry->at)) {
            --r->facts.objectiveCount;
            continue;
        }
        icon = Demo_Config(r, CONFIG_ICONS + now->icon);
        Demo_Copy(entry->icon, sizeof(entry->icon), icon, strlen(icon));
        entry->part = r->facts.partCount - 1;
        entry->start = entry->end = r->time;
        r->objectives[i].entry = r->facts.objectiveCount;
        r->objectives[i].icon = now->icon;
        memcpy(r->objectives[i].at, now->origin, sizeof(r->objectives[i].at));
    }
}

static void Demo_Stays(demoReader_t *r)
{
    int slot;

    for (slot = 0; slot < CLIENTS; ++slot) {
        demoStay_t *stay = r->stays[slot] ? &r->facts.stays[r->stays[slot] - 1] : NULL;
        int player = r->slotPlayer[slot];
        demoTeam_t team = r->slotTeam[slot];

        if (player < 0 || team == DEMO_TEAM_SPECTATOR) {
            r->stays[slot] = 0;
            continue;
        }
        if (stay)
            stay->end = r->time;
        if (stay && stay->player == player && stay->team == team)
            continue;
        stay = DEMO_ADD(r, stays, stayCount, 10, DEMO_MAX_STAYS);
        if (!stay)
            return;
        stay->part = r->facts.partCount - 1;
        stay->player = player;
        stay->team = team;
        stay->start = stay->end = r->time;
        r->stays[slot] = r->facts.stayCount;
    }
}

static void Demo_Places(demoReader_t *r, const demoSnapshot_t *snap)
{
    const playerState_t *ps = &snap->ps;
    int i, keep = r->time >= r->nextPlace;

    if (!r->wantPlaces || r->inKillCam)
        return;
    Demo_Stays(r);
    if (keep)
        r->nextPlace = r->time - r->time % PLACE_MSEC + PLACE_MSEC;
    /* The view is the recorder's own, or that of the player whom the recorder watches after a death. */
    if ((unsigned int)ps->clientNum < CLIENTS && ps->stats[0] > 0 && ps->pm_type < SPECTATING && !(ps->eFlags & DEAD))
        Demo_PlayerPlace(r, ps->clientNum, ps->origin, ps->viewangles[1], keep);
    for (i = 0; i < snap->numEntities && r->facts.stop == DEMO_STOP_NONE; ++i) {
        const entityState_t *es = &r->entities[(snap->firstEntity + (unsigned int)i) & (RING - 1)];

        if ((unsigned int)es->number >= ENTITIES)
            continue;
        if (es->eType == ENTITY_MISSILE)
            Demo_Missile(r, es);
        else if (es->eType == ENTITY_PLAYER && es->number < CLIENTS && es->number != ps->clientNum && !(es->eFlags & DEAD))
            Demo_PlayerPlace(r, es->number, es->pos.trBase, es->apos.trBase[1], keep);
    }
    Demo_Objectives(r, ps);
}

static void Demo_KillCam(demoReader_t *r, int active)
{
    if (active && !r->inKillCam) {
        demoKillCam_t *cam = DEMO_ADD(r, killCams, killCamCount, 4, DEMO_MAX_KILL_CAMS);
        if (!cam)
            return;
        cam->part = r->facts.partCount - 1;
        cam->start = cam->end = r->time;
        r->killCamLag = -1;
    } else if (r->inKillCam && r->facts.killCamCount) {
        r->facts.killCams[r->facts.killCamCount - 1].end = r->time;
    }
    r->inKillCam = active;
}

/* A snapshot the game would use: time first, then the commands before it, then what it shows. */
static int Demo_UseSnapshot(demoReader_t *r, const demoSnapshot_t *snap, int serverTime)
{
    demoIndex_t *entry;
    int64_t shown;

    if (!r->haveTime) {
        r->haveTime = 1;
        r->part->serverTime = serverTime;
    } else {
        int64_t step = (int64_t)serverTime - r->serverTime;
        if (step < 0 || step > LONGEST_SILENCE_MSEC)
            return Demo_Stop(r, DEMO_STOP_DAMAGED);
        r->time += step;
    }
    r->serverTime = serverTime;
    r->part->end = r->time;
    r->facts.length = r->time;
    r->snapshotCount++;

    entry = DEMO_ADD(r, index, indexCount, 5, DEMO_MAX_MESSAGES);
    if (!entry)
        return 0;
    entry->offset = r->messageOffset;
    entry->time = r->time;

    Demo_RunCommands(r);
    if (r->facts.stop != DEMO_STOP_NONE)
        return 0;
    /* In a kill cam the server shows the past, and says how far back. */
    shown = r->time;
    if (snap->ps.deltaTime > 0)
        shown -= snap->ps.deltaTime;
    Demo_KillCam(r, snap->ps.deltaTime != 0);
    Demo_Roster(r, snap);
    Demo_Places(r, snap);
    if (r->facts.stop != DEMO_STOP_NONE)
        return 0;
    Demo_Obituaries(r, snap, shown);
    Demo_Shots(r, snap);
    return r->facts.stop == DEMO_STOP_NONE;
}

/* The numbers in a snapshot rise, so it can hold each entity once: the rings cannot run over themselves. */
static int Demo_ReadEntities(demoReader_t *r, msg_t *msg, const demoSnapshot_t *old, demoSnapshot_t *snap)
{
    int last = -1, i = 0, count = old ? old->numEntities : 0;

    snap->firstEntity = r->entityCount;
    for (;;) {
        int number = MSG_ReadBits(msg, 10);
        entityState_t *from = NULL, *to;

        if (msg->overflowed || (number != END_OF_ENTITIES && number <= last))
            return 0;
        for (; i < count; ++i) {
            from = &r->entities[(old->firstEntity + (unsigned int)i) & (RING - 1)];
            if (from->number >= number)
                break;
            r->entities[r->entityCount++ & (RING - 1)] = *from;
            snap->numEntities++;
        }
        if (number == END_OF_ENTITIES) {
            /* Entity 1023 does not exist, so everything old has been taken over. */
            return snap->numEntities <= ENTITIES;
        }
        last = number;
        if (i < count && from->number == number)
            ++i;
        else
            from = &r->baselines[number];
        to = &r->entities[r->entityCount & (RING - 1)];
        if (!MSG_ReadDeltaEntity(msg, from, to, number)) {
            to->number = number;
            r->entityCount++;
            snap->numEntities++;
        }
        if (msg->overflowed || snap->numEntities > ENTITIES)
            return 0;
    }
}

static int Demo_ReadClients(demoReader_t *r, msg_t *msg, const demoSnapshot_t *old, demoSnapshot_t *snap)
{
    static const clientState_t nobody;
    int last = -1, i = 0, count = old ? old->numClients : 0;

    snap->firstClient = r->clientCount;
    for (;;) {
        int more = MSG_ReadBit(msg), number = NO_NUMBER;
        clientState_t *to;
        clientState_t none = nobody, *from = NULL;

        if (more == 1)
            number = MSG_ReadBits(msg, 6);
        if (msg->overflowed || number <= last)
            return 0;
        for (; i < count; ++i) {
            from = &r->clients[(old->firstClient + (unsigned int)i) & (RING - 1)];
            if (from->clientIndex >= number)
                break;
            r->clients[r->clientCount++ & (RING - 1)] = *from;
            snap->numClients++;
        }
        if (number == NO_NUMBER)
            return snap->numClients <= CLIENTS;
        last = number;
        if (i < count && from->clientIndex == number)
            ++i;
        else
            from = &none;
        to = &r->clients[r->clientCount & (RING - 1)];
        if (!MSG_ReadDeltaClient(msg, from, to, number)) {
            to->clientIndex = number;
            r->clientCount++;
            snap->numClients++;
        }
        if (msg->overflowed || snap->numClients > CLIENTS)
            return 0;
    }
}

static int Demo_ReadSnapshot(demoReader_t *r, msg_t *msg, int messageNum)
{
    demoSnapshot_t *snap = &r->snapshot, *old = NULL;
    int serverTime = MSG_ReadLong(msg);
    int back = MSG_ReadByte(msg);

    MSG_ReadByte(msg); /* the snapshot's flags: a restart also comes as a command */
    if (msg->overflowed)
        return 0;
    memset(snap, 0, sizeof(*snap));
    snap->messageNum = messageNum;
    snap->valid = 1;
    if (back && messageNum > back) {
        old = &r->snapshots[(messageNum - back) & (SNAPSHOTS - 1)];
        /* As in the game: a snapshot built on one that is not there is read, for its length, and not used. */
        snap->valid = old->valid && old->messageNum == messageNum - back &&
                      r->entityCount - old->firstEntity <= RING - 128 && r->clientCount - old->firstClient <= RING - 128;
        if (!snap->valid) {
            old->numEntities = 0;
            old->numClients = 0;
        }
    }
    MSG_ReadDeltaPlayerstate(msg, old ? &old->ps : NULL, &snap->ps);
    if (msg->overflowed)
        return 0;
    if (!Demo_ReadEntities(r, msg, old, snap) || !Demo_ReadClients(r, msg, old, snap))
        return 0;
    if (!snap->valid)
        return 1;
    r->snapshots[messageNum & (SNAPSHOTS - 1)] = *snap;
    Demo_UseSnapshot(r, snap, serverTime);
    return 1;
}

/* ---- Messages ----------------------------------------------------------------------------------------- */

static int Demo_Header(demoReader_t *r)
{
    const char *server = Demo_Config(r, CONFIG_SERVERINFO);
    demoPart_t *part = r->part;
    char value[32];

    Demo_Info(server, "mapname", part->map, sizeof(part->map));
    Demo_Info(server, "g_gametype", part->mode, sizeof(part->mode));
    Demo_Info(server, "sv_hostname", part->server, sizeof(part->server));
    if (!part->map[0])
        return Demo_Stop(r, DEMO_STOP_NOT_A_DEMO);
    if (r->facts.partCount > 1)
        return 1;
    Demo_Info(server, "shortversion", r->facts.version, sizeof(r->facts.version));
    Demo_Info(server, "protocol", value, sizeof(value));
    r->facts.protocol = Demo_Number(value);
#if !defined(COD2_ENGINE_ONLY)
    {
        char layer[32];
        Demo_Info(Demo_Config(r, CONFIG_SYSTEMINFO), "g_cod2x", layer, sizeof(layer));
        r->facts.extended = r->facts.protocol == 120 || Demo_Number(layer) > 0 || !strncmp(r->facts.version, "1.4", 3);
    }
    if (r->facts.protocol == 120)
        return 1;
#endif
    if (value[0] && r->facts.protocol != 118)
        return Demo_Stop(r, DEMO_STOP_VERSION);
    return 1;
}

static int Demo_ReadGameState(demoReader_t *r, msg_t *msg)
{
    static const entityState_t nothing;
    char text[BIG_CONFIG];
    int i, command, clientNum;

    if (r->part) {
        Demo_KillCam(r, 0);
        Demo_EndStretch(r, 0);
    }
    if (r->facts.stop != DEMO_STOP_NONE)
        return 1;
    r->part = DEMO_ADD(r, parts, partCount, 6, DEMO_MAX_PARTS);
    if (!r->part)
        return 1;
    r->part->offset = r->messageOffset;
    r->part->start = r->part->end = r->time;
    r->part->recorder = -1;
    r->part->scoreboard.time = -1;

    for (i = 0; i < CONFIG_COUNT; ++i) {
        free(r->config[i]);
        r->config[i] = NULL;
    }
    r->configBytes = 1;
    r->bigConfigIndex = -1;
    memset(r->baselines, 0, sizeof(r->baselines));
    for (i = 0; i < SNAPSHOTS; ++i)
        r->snapshots[i].valid = 0;
    for (i = 0; i < CLIENTS; ++i) {
        r->slotPlayer[i] = -1;
        r->slotTeam[i] = DEMO_TEAM_NONE;
    }
    memset(r->obituaries, 0, sizeof(r->obituaries));
    memset(r->events, 0, sizeof(r->events));
    memset(&r->viewEvents, 0, sizeof(r->viewEvents));
    memset(&r->held, 0, sizeof(r->held));
    memset(r->seenAt, 0, sizeof(r->seenAt));
    memset(r->flights, 0, sizeof(r->flights));
    memset(r->stays, 0, sizeof(r->stays));
    memset(r->objectives, 0, sizeof(r->objectives));
    r->nextPlace = 0;
    r->snapshotCount = 1; /* so that "the one before" is never 0, the value of a cleared entry */
    r->haveTime = 0;
    /* Configstrings 5 and 6 hold the score of when a player last joined, so they are not used. */
    r->allies = r->axis = r->knownAllies = r->knownAxis = -1;
    Demo_BeginStretch(r, 0);

    r->commandsReceived = r->commandsRun = MSG_ReadLong(msg);
    for (i = 0; i < COMMANDS; ++i)
        r->commandNumbers[i] = r->commandsRun;
    while ((command = MSG_ReadByte(msg)) != SVC_EOF) {
        if (command == SVC_CONFIGSTRING) {
            int index = MSG_ReadShort(msg);
            if ((unsigned int)index >= CONFIG_COUNT || !Demo_ReadText(msg, text, sizeof(text)))
                return 0;
            if (!Demo_SetConfig(r, index, text))
                return 1;
        } else if (command == SVC_BASELINE) {
            int number = MSG_ReadBits(msg, 10);
            entityState_t from = nothing;
            if (msg->overflowed || (unsigned int)number >= ENTITIES)
                return 0;
            MSG_ReadDeltaEntity(msg, &from, &r->baselines[number], number);
        } else {
            return 0;
        }
        if (msg->overflowed)
            return 0;
    }
    clientNum = MSG_ReadLong(msg);
    MSG_ReadLong(msg); /* the checksum feed */
    if (msg->overflowed || (unsigned int)clientNum >= CLIENTS)
        return 0;
    r->recorderSlot = clientNum;
    Demo_Header(r);
    return 1;
}

static int Demo_ReadCommand(demoReader_t *r, msg_t *msg)
{
    char text[COMMAND_CHARS];
    int number = MSG_ReadLong(msg);

    if (msg->overflowed || !Demo_ReadText(msg, text, sizeof(text)))
        return 0;
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (number != 0 || text[0] != 'S' || text[1] != ' ')
        r->initialData = 0;
#endif
    /* The server repeats a command until the client has confirmed it. */
    if (number <= r->commandsReceived)
        return 1;
    r->commandsReceived = number;
    r->commandNumbers[number & (COMMANDS - 1)] = number;
    memcpy(r->commands[number & (COMMANDS - 1)], text, sizeof(text));
    return 1;
}

/* 0 when the message cannot be right. */
static int Demo_ReadMessage(demoReader_t *r, int messageNum, int length)
{
    msg_t msg;

    MSG_Init(&msg, r->plain, sizeof(r->plain));
    /* The first four bytes are the client's own command number, not packed. */
    msg.cursize = MSG_ReadBitsCompress(r->packet + 4, r->plain, length - 4);

#if defined(COD2_CODX_147) && COD2_CODX_147
    /* CoD2x records its existing script data just before the first
       server packet. Several commands or packets may share its number. */
    r->initialData = r->facts.extended && r->facts.partCount == 1 && !r->haveTime &&
                     msg.cursize > 0 && msg.data[0] == SVC_COMMAND;
#endif
    while (r->facts.stop == DEMO_STOP_NONE) {
        int command = MSG_ReadByte(&msg);

#if defined(COD2_CODX_147) && COD2_CODX_147
        if (command != SVC_COMMAND && command != SVC_EOF)
            r->initialData = 0;
#endif
        if (!r->part && command != SVC_GAMESTATE && command != SVC_NOP)
            return 0;
        switch (command) {
        case SVC_NOP:
            break;
        case SVC_GAMESTATE:
            if (!Demo_ReadGameState(r, &msg))
                return 0;
            break;
        case SVC_COMMAND:
            if (!Demo_ReadCommand(r, &msg))
                return 0;
            break;
        case SVC_SNAPSHOT:
            if (!Demo_ReadSnapshot(r, &msg, messageNum))
                return 0;
            break;
        case SVC_DOWNLOAD: /* a file on its way: nothing here for the reader */
        case SVC_EOF:
            return 1;
        default:
            return 0;
        }
    }
    return 1;
}

/* ---- For the caller ----------------------------------------------------------------------------------- */

demoFacts_t *DemoFacts_Open(demoRead_t read, void *context)
{
    demoReader_t *r = (demoReader_t *)calloc(1, sizeof(*r));

    if (!r)
        return NULL;
    r->read = read;
    r->context = context;
    r->recorderSlot = -1;
    return &r->facts;
}

void DemoFacts_WantPlaces(demoFacts_t *facts)
{
    ((demoReader_t *)facts)->wantPlaces = 1;
}

int DemoFacts_Read(demoFacts_t *facts, int messages)
{
    demoReader_t *r = (demoReader_t *)facts;

    while (facts->stop == DEMO_STOP_NONE && messages-- > 0) {
        byte header[8];
        int messageNum, length, got;

        r->messageOffset = r->offset;
        got = r->read(r->context, header, sizeof(header));
        if (got != (int)sizeof(header))
            return Demo_Stop(r, r->part ? DEMO_STOP_CUT : DEMO_STOP_NOT_A_DEMO);
        memcpy(&messageNum, header, 4);
        memcpy(&length, header + 4, 4);
        if (length == -1)
            return Demo_Stop(r, r->part ? DEMO_STOP_END : DEMO_STOP_NOT_A_DEMO);
        if (length <= 4 || length > (int)sizeof(r->packet))
            return Demo_Stop(r, r->part ? DEMO_STOP_DAMAGED : DEMO_STOP_NOT_A_DEMO);
        got = r->read(r->context, r->packet, length);
        if (got != length)
            return Demo_Stop(r, r->part ? DEMO_STOP_CUT : DEMO_STOP_NOT_A_DEMO);
        if (++r->messages > DEMO_MAX_MESSAGES)
            return Demo_Stop(r, DEMO_STOP_LIMIT);
        r->offset += (int)sizeof(header) + length;
        /* The numbers rise for as long as the connection lasts, and the recording ends with it. */
#if defined(COD2_CODX_147) && COD2_CODX_147
        if (r->haveMessage && (messageNum < r->lastMessage ||
                               (messageNum == r->lastMessage && !r->initialData)))
#else
        if (r->haveMessage && messageNum <= r->lastMessage)
#endif
            return Demo_Stop(r, DEMO_STOP_DAMAGED);
        r->lastMessage = messageNum;
        r->haveMessage = 1;
        if (!Demo_ReadMessage(r, messageNum, length))
            return Demo_Stop(r, r->messages > 1 ? DEMO_STOP_DAMAGED : DEMO_STOP_NOT_A_DEMO);
    }
    return facts->stop == DEMO_STOP_NONE;
}

static int Demo_KillOrder(const void *a, const void *b)
{
    const demoKill_t *x = (const demoKill_t *)a, *y = (const demoKill_t *)b;

    if (x->part != y->part)
        return x->part < y->part ? -1 : 1;
    if (x->time != y->time)
        return x->time < y->time ? -1 : 1;
    return x->victim < y->victim ? -1 : x->victim > y->victim;
}

/* Each player's places together, one map after the other, a side at a time; the flights after them. */
static int Demo_PlaceOrder(const void *a, const void *b)
{
    const demoSpot_t *x = (const demoSpot_t *)a, *y = (const demoSpot_t *)b;

    if (x->part != y->part)
        return x->part < y->part ? -1 : 1;
    if (x->flight != y->flight)
        return x->flight ? 1 : -1;
    if (x->who != y->who)
        return x->who < y->who ? -1 : 1;
    return x->time < y->time ? -1 : x->time > y->time;
}

/* The round a moment lies in; the seconds after its end still belong to it. */
static int Demo_RoundAt(const demoFacts_t *facts, int part, int64_t time)
{
    int low = 0, high = facts->roundCount;

    while (low < high) {
        int middle = (low + high) / 2;
        const demoRound_t *round = &facts->rounds[middle];
        if (round->part < part || (round->part == part && round->start <= time))
            low = middle + 1;
        else
            high = middle;
    }
    return low > 0 && facts->rounds[low - 1].part == part && time < facts->rounds[low - 1].until ? low - 1 : -1;
}

void DemoFacts_Finish(demoFacts_t *facts)
{
    demoReader_t *r = (demoReader_t *)facts;
    int i;

    if (r->part) {
        Demo_KillCam(r, 0);
        Demo_EndStretch(r, 0);
        r->part = NULL;
        r->haveTime = 0;
    }
    if (facts->stop == DEMO_STOP_NONE) {
        facts->stopOffset = r->offset;
    }
    if (facts->killCount)
        qsort(facts->kills, (size_t)facts->killCount, sizeof(*facts->kills), Demo_KillOrder);
    if (facts->placeCount)
        qsort(facts->places, (size_t)facts->placeCount, sizeof(*facts->places), Demo_PlaceOrder);
    for (i = 0; i < facts->killCount; ++i)
        facts->kills[i].round = Demo_RoundAt(facts, facts->kills[i].part, facts->kills[i].time);
    for (i = 0; i < facts->bombCount; ++i)
        facts->bombs[i].round = Demo_RoundAt(facts, facts->bombs[i].part, facts->bombs[i].time);
    for (i = 0; i < facts->firedCount; ++i)
        facts->fired[i].round = Demo_RoundAt(facts, facts->fired[i].part, facts->fired[i].start);
}

void DemoFacts_Close(demoFacts_t *facts)
{
    demoReader_t *r = (demoReader_t *)facts;
    int i;

    if (!r)
        return;
    for (i = 0; i < CONFIG_COUNT; ++i)
        free(r->config[i]);
    free(facts->parts);
    free(facts->players);
    free(facts->rounds);
    free(facts->kills);
#if COD2_X64
    free(facts->chat);
#endif
    free(facts->bombs);
    free(facts->killCams);
    free(facts->fired);
    free(facts->index);
    free(facts->places);
    free(facts->objectives);
    free(facts->stays);
    free(r);
}
#endif
