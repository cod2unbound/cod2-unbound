/* A made-up recording, written with the engine's own message code: a warm-up, rounds, kills seen over several
 * snapshots, a repeated command, a kill cam, a bomb, half-time and a map change. Include demo_facts.c first. */
#ifndef MADE_RECORDING_H
#define MADE_RECORDING_H

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int MSG_WriteBitsCompress(byte *from, byte *to, int size);
extern void MSG_WriteByte(msg_t *msg, int c);
extern void MSG_WriteShort(msg_t *msg, int c);
extern void MSG_WriteLong(msg_t *msg, int c);
extern void MSG_WriteBits(msg_t *msg, int value, int bits);
extern void MSG_WriteBit0(msg_t *msg);
extern void MSG_WriteString(msg_t *msg, const char *s);
extern void MSG_WriteBigString(msg_t *msg, const char *s);
extern void MSG_WriteDeltaEntity(msg_t *msg, entityState_t *from, entityState_t *to, qboolean force);
extern void MSG_WriteDeltaClient(msg_t *msg, clientState_t *from, clientState_t *to, qboolean force);
extern void MSG_WriteDeltaPlayerstate(msg_t *msg, playerState_t *from, playerState_t *to);

typedef struct { byte *data; size_t size, room; } blob_t;
typedef struct { const byte *data; size_t size, at; } file_source_t;

static void append(blob_t *blob, const void *data, size_t size)
{
    if (blob->size + size > blob->room) {
        blob->room = (blob->size + size) * 2;
        blob->data = realloc(blob->data, blob->room);
        assert(blob->data);
    }
    memcpy(blob->data + blob->size, data, size);
    blob->size += size;
}

static int from_memory(void *context, void *buffer, int length)
{
    file_source_t *source = context;
    size_t left = source->size - source->at, count = (size_t)length < left ? (size_t)length : left;

    memcpy(buffer, source->data + source->at, count);
    source->at += count;
    return (int)count;
}

/* ---- A made-up recording ------------------------------------------------------------------------------- */

/* Between two snapshots: long enough that nobody dies twice too soon. */
#define STEP 600
#define AT(place) ((place) * STEP)

static blob_t made;
static msg_t message;
static byte message_data[MAX_MSGLEN], packed[MAX_MSGLEN * 2];
static int message_number, command_number, server_time, first_snapshot;
static playerState_t view, view_before;
static entityState_t shown[8], shown_before[8];
static int shown_count, shown_count_before;
static clientState_t crew[3], crew_before[3];

static void begin_message(void)
{
    MSG_Init(&message, message_data, sizeof(message_data));
    MSG_WriteLong(&message, 0);
}

static void end_message(blob_t *to)
{
    int length;

    MSG_WriteByte(&message, 7);
    assert(!message.overflowed);
    length = MSG_WriteBitsCompress(message.data + 4, packed + 4, message.cursize - 4) + 4;
    memcpy(packed, message.data, 4);
    ++message_number;
    append(to, &message_number, 4);
    append(to, &length, 4);
    append(to, packed, (size_t)length);
}

static void configstring(int index, const char *text)
{
    MSG_WriteByte(&message, 2);
    MSG_WriteShort(&message, index);
    MSG_WriteBigString(&message, text);
}

static void game_state(const char *map, const char *protocol)
{
    char info[512];
    entityState_t nothing = { 0 }, base = { 0 };

    begin_message();
    MSG_WriteByte(&message, 1);
    MSG_WriteLong(&message, command_number);
    snprintf(info, sizeof(info), "\\g_gametype\\sd\\mapname\\%s\\protocol\\%s\\shortversion\\1.3\\sv_hostname\\^1Made \"up\"\\sv_maxclients\\3",
             map, protocol);
    configstring(0, info);
#if defined(HARDENING_CODX)
    configstring(1, "\\g_cod2x\\6\\sv_serverid\\1");
#else
    configstring(1, "\\sv_serverid\\1");
#endif
    configstring(7, "first_mp second_mp third_mp");
    configstring(CONFIG_SOUNDS + 9, "MP_announcer_objdest");
    configstring(CONFIG_ICONS + 1, "objectiveA");
    configstring(CONFIG_ICONS + 2, "objective");
    base.number = 70;
    base.eType = 3;
    MSG_WriteByte(&message, 3);
    MSG_WriteDeltaEntity(&message, &nothing, &base, 1);
    MSG_WriteByte(&message, 7);
    MSG_WriteLong(&message, 1);
    MSG_WriteLong(&message, 1234);
    end_message(&made);
    first_snapshot = 1;
}

static void command(const char *text)
{
    MSG_WriteByte(&message, 4);
    MSG_WriteLong(&message, ++command_number);
    MSG_WriteString(&message, text);
}

static void snapshot(int msec)
{
    static const entityState_t nothing;
    int i, j;

    server_time += msec;
    MSG_WriteByte(&message, 6);
    MSG_WriteLong(&message, server_time);
    MSG_WriteByte(&message, first_snapshot ? 0 : 1);
    MSG_WriteByte(&message, 0);
    view.commandTime = server_time;
    MSG_WriteDeltaPlayerstate(&message, first_snapshot ? NULL : &view_before, &view);
    if (first_snapshot)
        shown_count_before = 0;
    for (i = j = 0; i < shown_count || j < shown_count_before;) {
        int now = i < shown_count ? shown[i].number : 9999, then = j < shown_count_before ? shown_before[j].number : 9999;
        entityState_t base = nothing;
        if (now == then) {
            MSG_WriteDeltaEntity(&message, &shown_before[j++], &shown[i++], 0);
        } else if (now < then) {
            base.number = now == 70 ? 70 : 0;
            base.eType = now == 70 ? 3 : 0;
            MSG_WriteDeltaEntity(&message, &base, &shown[i++], 1);
        } else {
            MSG_WriteDeltaEntity(&message, &shown_before[j++], NULL, 1);
        }
    }
    MSG_WriteBits(&message, 1023, 10);
    for (i = 0; i < 3; ++i)
        MSG_WriteDeltaClient(&message, first_snapshot ? NULL : &crew_before[i], &crew[i], 1);
    MSG_WriteBit0(&message);
    end_message(&made);
    view_before = view;
    memcpy(shown_before, shown, sizeof(shown));
    memcpy(crew_before, crew, sizeof(crew));
    shown_count_before = shown_count;
    first_snapshot = 0;
}

static void show_kill(int entity, int victim, int attacker, int parm)
{
    entityState_t *es = &shown[shown_count++];

    memset(es, 0, sizeof(*es));
    es->number = entity;
    es->eType = 208;
    es->otherEntityNum = victim;
    es->attackerEntityNum = attacker;
    es->eventParm = parm;
}

static void quiet(int count)
{
    while (count--) {
        begin_message();
        snapshot(STEP);
    }
}

static void with_command(const char *text)
{
    begin_message();
    command(text);
    snapshot(STEP);
}

static void restart(int allies, int axis)
{
    char text[32];

    begin_message();
    command("n");
    snprintf(text, sizeof(text), "H %d", allies);
    command(text);
    snprintf(text, sizeof(text), "G %d", axis);
    command(text);
    snapshot(STEP);
}

static void make_recording(void)
{
    int i, end[2] = { -1, -1 };

    message_number = 40;
    command_number = 1000;
    server_time = 500000;
    memset(crew, 0, sizeof(crew));
    for (i = 0; i < 3; ++i) {
        crew[i].clientIndex = i;
        crew[i].team = i == 0 ? TEAM_ALLIES : TEAM_AXIS;
    }
    strcpy(crew[0].name, "^2Ann\x80");
    strcpy(crew[1].name, "Ben");
    strcpy(crew[2].name, "Cas");
    game_state("mp_first", "118");
    quiet(4);                                       /* 0 to 3: the end of a warm-up */
    show_kill(100, 2, 0, 1);
    quiet(3);                                       /* 4: a kill outside a round, in three snapshots */
    shown_count = 0;
    with_command("f \"\x14MP_MATCHSTARTING\"");     /* 7 */
    restart(0, 0);                                  /* 8: round 1 */
    show_kill(100, 1, 0, 2);
    show_kill(101, 2, 0, 8 | 0x80);
    quiet(2);                                       /* 9: two kills in one snapshot */
    shown_count = 0;
    begin_message();                                /* 11: decided */
    command("f \"\x14MP_AXISHAVEBEENELIMINATED\"");
    command("H 1");
    --command_number;
    command("H 1");                                 /* the same number again */
    snapshot(STEP);
    quiet(1);
    restart(1, 0);                                  /* 13: round 2 */
    with_command("e \"\x14MP_EXPLOSIVESPLANTED\""); /* 14 */
    show_kill(100, 0, 1, 7 | 0x80);
    quiet(2);                                       /* 15 */
    shown_count = 0;
    quiet(1);                                       /* 17 */
    view.deltaTime = 3 * STEP;                           /* a kill cam: the kill of 15 again, and one nobody saw */
    show_kill(100, 0, 1, 7 | 0x80);
    quiet(1);                                       /* 18, shows 15 */
    shown_count = 0;
    show_kill(102, 2, 1022, 0);
    quiet(1);                                       /* 19, shows 16 */
    shown_count = 0;
    view.deltaTime = 0;
    quiet(1);                                       /* 20 */
    show_kill(103, 1, 1022, 0);
    begin_message();                                /* 21: the bomb, with a death */
    command("s 9");
    command("H 2");
    snapshot(STEP);
    shown_count = 0;
    with_command("b 3 0 2 0 5 40 1 0 1 -1 50 2 0 2 0 60 3 0"); /* 22 */
    restart(0, 2);                                  /* 23: half-time, the sides change; a warm-up */
    show_kill(100, 1, 1, 12 | 0x80);
    quiet(1);                                       /* 24 */
    shown_count = 0;
    restart(0, 2);                                  /* 25: round 3 */
    with_command("e \"\x14MP_ROUNDDRAW\"");         /* 26 */
    with_command("h \"\x14MP_EXPLOSIVESPLANTED\""); /* chat must never trigger a bomb event */
    restart(0, 2);                                  /* 28: round 4 */
    show_kill(100, 1, 0, 3);
    quiet(1);                                       /* 29 */
    shown_count = 0;
    server_time = 90;
    game_state("mp_second", "118");                 /* a new map, another clock */
    strcpy(crew[2].name, "Dee");
    quiet(2);                                       /* 29, 30 */
    append(&made, end, sizeof(end));
}

#endif
