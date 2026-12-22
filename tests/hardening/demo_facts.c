/* The reader of recordings (demo_facts.c) and its program (tools/demofacts), on a stranger's file.
 *
 *   demo_facts <changed files> <processes> [recording...]
 *
 * First a made-up recording, written with the engine's own message code: a warm-up, rounds, kills seen over
 * several snapshots, a repeated command, a kill cam, a bomb, half-time and a map change. Every fact is checked.
 * Then the same file damaged in the ways a file can be. Then random changes to it and to the recordings given,
 * spread over several processes. To reach deep into a long recording quickly, a reader is stopped at many places
 * and copied, and each copy goes on with changed messages: changed as they lie in the file, or unpacked, changed
 * and packed again, so that the change reaches the fields and not only the packing. */
#undef NDEBUG
#include "PC/qcommon/demo_facts.c"
#define main demofacts_main
#include "tools/demofacts/demofacts.c"
#undef main
#include "tools/demofacts/engine_parts.c"

#include <assert.h>
#include <sys/wait.h>
#include <signal.h>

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
    with_command("h \"\x14MP_EXPLOSIVESPLANTED\""); /* chat is nothing */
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

static char *json(const demoFacts_t *facts, int header, int index)
{
    outSize = 0;
    outFailed = 0;
    PutFacts(facts, header, index, 0);
    Put("", 1);
    assert(!outFailed);
    return out;
}

static demoFacts_t *read_all(const byte *data, size_t size)
{
    file_source_t source = { data, size, 0 };
    demoFacts_t *facts = DemoFacts_Open(from_memory, &source);

    assert(facts);
    while (DemoFacts_Read(facts, 7))
        ;
    DemoFacts_Finish(facts);
    return facts;
}

static void check_round(const demoRound_t *round, int64_t start, int64_t end, int64_t until, demoTeam_t winner,
                        demoRoundEnd_t how, int allies, int axis)
{
    assert(round->start == start && round->end == end && round->until == until);
    assert(round->winner == winner && round->how == how && round->allies == allies && round->axis == axis);
}

static void check_kill(const demoKill_t *kill, int64_t time, int round, int victim, int attacker, int weapon,
                       demoWay_t way, int fromKillCam)
{
    assert(kill->time == time && kill->round == round && kill->victim == victim && kill->attacker == attacker);
    assert(kill->weapon == weapon && kill->way == way && kill->fromKillCam == fromKillCam);
}

static void test_facts(void)
{
    demoFacts_t *facts = read_all(made.data, made.size);
    const char *text = json(facts, 0, 0);

    /* The names in it are made up; a failed check below is read against this. */
    puts(text);
    fflush(stdout);

    assert(facts->stop == DEMO_STOP_END && facts->stopOffset == (int64_t)made.size - 8);
    assert(facts->length == AT(30) && facts->partCount == 2 && facts->protocol == 118 && !facts->lostCommands);
#if defined(HARDENING_CODX)
    assert(facts->extended);
#else
    assert(!facts->extended);
#endif
    assert(!strcmp(facts->parts[0].map, "mp_first") && !strcmp(facts->parts[1].map, "mp_second"));
    assert(!strcmp(facts->parts[0].mode, "sd") && !strcmp(facts->parts[0].server, "^1Made \"up\""));
    assert(facts->parts[0].serverTime == 500000 + STEP && facts->parts[1].serverTime == 90 + STEP);
    assert(facts->parts[1].start == AT(29) && facts->parts[1].end == AT(30) && facts->parts[0].restarts == 5);
    assert(facts->parts[0].recorder == 1);

    assert(facts->playerCount == 4 && !strcmp(facts->players[3].name, "Dee") && facts->players[0].team == DEMO_TEAM_ALLIES);

    assert(facts->roundCount == 4);
    check_round(&facts->rounds[0], AT(8), AT(11), AT(13), DEMO_TEAM_ALLIES, DEMO_END_ELIMINATED, 1, 0);
    check_round(&facts->rounds[1], AT(13), AT(21), AT(23), DEMO_TEAM_ALLIES, DEMO_END_EXPLODED, 2, 0);
    check_round(&facts->rounds[2], AT(25), AT(26), AT(28), DEMO_TEAM_NONE, DEMO_END_ELIMINATED, 0, 2);
    check_round(&facts->rounds[3], AT(28), -1, AT(29) + 1, DEMO_TEAM_NONE, DEMO_END_NOT_RECORDED, -1, -1);

    assert(facts->killCount == 8);
    check_kill(&facts->kills[0], AT(4), -1, 2, 0, 1, DEMO_WAY_NOT_RECORDED, 0);
    check_kill(&facts->kills[1], AT(9), 0, 1, 0, 2, DEMO_WAY_NOT_RECORDED, 0);
    check_kill(&facts->kills[2], AT(9), 0, 2, 0, 0, DEMO_WAY_HEAD_SHOT, 0);
    check_kill(&facts->kills[3], AT(15), 1, 0, 1, 0, DEMO_WAY_MELEE, 0);
    check_kill(&facts->kills[4], AT(16), 1, 2, -1, 0, DEMO_WAY_NOT_RECORDED, 1);
    check_kill(&facts->kills[5], AT(21), 1, 1, -1, 0, DEMO_WAY_NOT_RECORDED, 0);
    check_kill(&facts->kills[6], AT(24), -1, 1, 1, 0, DEMO_WAY_SUICIDE, 0);
    check_kill(&facts->kills[7], AT(29), 3, 1, 0, 3, DEMO_WAY_NOT_RECORDED, 0);
    assert(!strcmp(facts->kills[1].weaponName, "second_mp") && !facts->kills[2].weaponName[0]);
    assert(facts->kills[5].withBomb && !facts->kills[4].withBomb);
    assert(facts->kills[3].victimTeam == DEMO_TEAM_ALLIES && facts->kills[3].attackerTeam == DEMO_TEAM_AXIS);

    assert(facts->bombCount == 2 && facts->bombs[0].what == DEMO_BOMB_PLANTED && facts->bombs[0].time == AT(14));
    assert(facts->bombs[1].what == DEMO_BOMB_EXPLODED && facts->bombs[1].time == AT(21) && facts->bombs[1].round == 1);
    assert(facts->killCamCount == 1 && facts->killCams[0].start == AT(18) && facts->killCams[0].end == AT(20));
    assert(facts->parts[0].scoreboard.time == AT(22) && facts->parts[0].scoreboard.count == 3);
    assert(facts->parts[0].scoreboard.allies == 2 && facts->parts[0].scoreboard.rows[0].score == 5);
    assert(facts->parts[0].scoreboard.rows[1].deaths == 2 && facts->parts[1].scoreboard.time == -1);
    assert(facts->indexCount == 32 && facts->index[0].time == 0 && facts->index[31].time == AT(30));

    text = json(facts, 0, 1);
    assert(strstr(text, "\"name\":\"^2Ann\xe2\x82\xac\"") && strstr(text, "\"server\":\"^1Made \\\"up\\\"\""));
    assert(!strstr(text, "MP_"));
    DemoFacts_Close(facts);
}

static void expect(const byte *data, size_t size, demoStop_t stop, int64_t length)
{
    demoFacts_t *facts = read_all(data, size);

    if (facts->stop != stop || (length >= 0 && facts->length != length)) {
        printf("stop %d length %lld, expected %d %lld\n", facts->stop, (long long)facts->length, stop, (long long)length);
        abort();
    }
    json(facts, 0, 1);
    DemoFacts_Close(facts);
}

static void test_damage(void)
{
    static const int lengths[] = { -2, 0, 4, 0x20001, 0x7fffffff, (int)0x80000000 };
    byte *copy = malloc(made.size + 4096);
    size_t first, second, i;
    int length;
    blob_t whole = made;

    assert(copy);
    memcpy(copy, made.data, made.size);
    memcpy(&length, copy + 4, 4);
    first = 8 + (size_t)length;
    memcpy(&length, copy + first + 4, 4);
    second = first + 8 + (size_t)length;

    /* Cut at every place: never more than "it stops early". */
    for (i = 0; i <= made.size - 8; ++i) {
        byte *exact = malloc(i ? i : 1);
        assert(exact);
        memcpy(exact, made.data, i);
        expect(exact, i, i < first ? DEMO_STOP_NOT_A_DEMO : DEMO_STOP_CUT, -1);
        free(exact);
    }
    for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i) {
        memcpy(copy + 4, &lengths[i], 4);
        expect(copy, made.size, DEMO_STOP_NOT_A_DEMO, 0);
        memcpy(copy + 4, made.data + 4, 4);
        memcpy(copy + second + 4, &lengths[i], 4);
        expect(copy, made.size, DEMO_STOP_DAMAGED, 0);
        memcpy(copy + second + 4, made.data + second + 4, 4);
    }
    /* A message number that does not rise. */
    memcpy(copy + second, made.data + first, 4);
    expect(copy, made.size, DEMO_STOP_DAMAGED, 0);
    memset(copy, 0xff, 8);
    expect(copy, 8, DEMO_STOP_NOT_A_DEMO, 0);
    free(copy);

    /* Another version of the game, and a clock that goes back or leaps. */
    memset(&made, 0, sizeof(made));
    shown_count = 0;
    game_state("mp_first", "115");
    expect(made.data, made.size, DEMO_STOP_VERSION, 0);
    made.size = 0;
    game_state("", "118");
    expect(made.data, made.size, DEMO_STOP_NOT_A_DEMO, 0);
    made.size = 0;
    game_state("mp_first", "118");
    quiet(2);
    begin_message();
    snapshot(-1);
    expect(made.data, made.size, DEMO_STOP_DAMAGED, STEP);
    made.size = 0;
    game_state("mp_first", "118");
    quiet(2);
    begin_message();
    snapshot(LONGEST_SILENCE_MSEC + 1);
    expect(made.data, made.size, DEMO_STOP_DAMAGED, STEP);
    /* Commands with numbers, words and quotes that are not there. */
    {
        static const char *const texts[] = {
            "", " ", "b", "b 64", "b 65 1 1", "b -1", "b 64 1 1 99 1 1 1 1", "d", "d 2047 x", "x 5", "y 5 a", "z", "s 0",
            "s 257", "s -5", "H", "G \"", "f \"", "f", "H 99999999999999999999", "x 7 a", "z 7 b", "y 8 b", "z 7 c"
        };
        made.size = 0;
        game_state("mp_first", "118");
        for (i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i)
            with_command(texts[i]);
        expect(made.data, made.size, DEMO_STOP_CUT, STEP * (int64_t)(sizeof(texts) / sizeof(texts[0]) - 1));
        with_command("d 2048 x");
        expect(made.data, made.size, DEMO_STOP_DAMAGED, -1);
        made.size = 0;
        game_state("mp_first", "118");
        with_command("d -1 x");
        expect(made.data, made.size, DEMO_STOP_DAMAGED, 0);
        /* Command numbers with a hole as wide as they go. */
        made.size = 0;
        command_number = -2147483647;
        game_state("mp_first", "118");
        command_number = 2147483640;
        with_command("n");
        expect(made.data, made.size, DEMO_STOP_CUT, 0);
    }
    free(made.data);
    made = whole;
}

/* ---- Random changes --------------------------------------------------------------------------------------- */

enum { PLACES = 48, WINDOW = 48 };

typedef struct {
    blob_t file;
    demoReader_t *readers[PLACES]; /* stopped there */
    size_t offsets[PLACES];
    int places;
} seed_t;

static uint64_t dice = 88172645463325252ull;

static uint32_t roll(uint32_t below)
{
    dice ^= dice << 13;
    dice ^= dice >> 7;
    dice ^= dice << 17;
    return below ? (uint32_t)((dice >> 16) % below) : 0;
}

static void *copy_of(const void *data, size_t size)
{
    void *copy = NULL;

    if (size && data) {
        copy = malloc(size);
        assert(copy);
        memcpy(copy, data, size);
    }
    return copy;
}

static demoReader_t *copy_reader(const demoReader_t *from)
{
    demoReader_t *to = copy_of(from, sizeof(*from));
    int i;

    for (i = 0; i < CONFIG_COUNT; ++i)
        if (from->config[i])
            to->config[i] = copy_of(from->config[i], strlen(from->config[i]) + 1);
#define COPY_LIST(list, which) \
    to->facts.list = copy_of(from->facts.list, (size_t)from->capacity[which] * sizeof(*from->facts.list))
    COPY_LIST(rounds, 0);
    COPY_LIST(bombs, 1);
    COPY_LIST(players, 2);
    COPY_LIST(kills, 3);
    COPY_LIST(killCams, 4);
    COPY_LIST(index, 5);
    COPY_LIST(parts, 6);
    to->part = to->facts.partCount ? &to->facts.parts[to->facts.partCount - 1] : NULL;
    return to;
}

static int count_messages(const blob_t *file)
{
    size_t at = 0;
    int count = 0, length;

    while (at + 8 <= file->size) {
        memcpy(&length, file->data + at + 4, 4);
        if (length < 0)
            break;
        at += 8 + (size_t)length;
        ++count;
    }
    return count;
}

static void prepare(seed_t *seed)
{
    int total = count_messages(&seed->file), i;
    file_source_t source = { seed->file.data, seed->file.size, 0 };
    demoFacts_t *facts = DemoFacts_Open(from_memory, &source);

    assert(facts && total > 1);
    seed->places = total < PLACES ? total : PLACES;
    for (i = 0; i < seed->places; ++i) {
        seed->readers[i] = copy_reader((demoReader_t *)facts);
        seed->offsets[i] = source.at;
        if (i + 1 < seed->places) {
            int go = (int)((int64_t)total * (i + 1) / seed->places - (int64_t)total * i / seed->places);
            if (!DemoFacts_Read(facts, go)) {
                printf("a recording given as a seed cannot be read whole (stop %d)\n", facts->stop);
                abort();
            }
        }
    }
    DemoFacts_Close(facts);
}

static void change(byte *data, size_t *size, size_t room)
{
    static const byte odd[] = { 0, 1, 6, 7, 0x7f, 0x80, 0xfe, 0xff };
    int times = 1 + (int)roll(roll(4) ? 3 : 24);

    while (times-- && *size) {
        size_t at = roll((uint32_t)*size), length;
        switch (roll(7)) {
        case 0:
        case 1:
            data[at] ^= (byte)(1u << roll(8));
            break;
        case 2:
            data[at] = (byte)roll(256);
            break;
        case 3:
            data[at] = odd[roll(sizeof(odd))];
            break;
        case 4: /* taken out */
            length = 1 + roll(8);
            if (length > *size - at)
                length = *size - at;
            memmove(data + at, data + at + length, *size - at - length);
            *size -= length;
            break;
        case 5: /* put in, a copy from elsewhere */
            length = 1 + roll(8);
            if (*size + length <= room && at + length <= *size) {
                memmove(data + at + length, data + at, *size - at);
                *size += length;
            }
            break;
        default: /* a whole number at an edge */
            if (at + 4 <= *size) {
                static const int edges[] = { 0, -1, 1, 0x7fffffff, (int)0x80000000, 0x20000, 0x20001, 1023, 1024 };
                memcpy(data + at, &edges[roll(sizeof(edges) / sizeof(edges[0]))], 4);
            }
            break;
        }
    }
}

/* What a caller may rely on, whatever the file was. */
static void check_lists(const demoFacts_t *facts, int64_t most)
{
    int i;

    assert(facts->stop != DEMO_STOP_NONE && facts->stopOffset >= 0 && facts->stopOffset <= most);
    assert(facts->length >= 0);
    for (i = 0; i < facts->partCount; ++i) {
        const demoPart_t *part = &facts->parts[i];
        assert(part->recorder >= -1 && part->recorder < facts->playerCount && part->start <= part->end && part->end <= facts->length);
        assert(part->scoreboard.count >= 0 && part->scoreboard.count <= DEMO_SCORE_ROWS);
    }
    for (i = 0; i < facts->killCount; ++i) {
        const demoKill_t *kill = &facts->kills[i];
        assert(kill->victim >= 0 && kill->victim < facts->playerCount && kill->attacker >= -1 && kill->attacker < facts->playerCount);
        assert(kill->part >= 0 && kill->part < facts->partCount && kill->round >= -1 && kill->round < facts->roundCount);
        assert(kill->time >= 0 && kill->time <= facts->length);
        assert(kill->weapon >= 0 && kill->weapon < 128 && (unsigned)kill->way <= DEMO_WAY_OTHER);
        if (i && facts->kills[i - 1].part == kill->part)
            assert(facts->kills[i - 1].time <= kill->time);
    }
    for (i = 0; i < facts->roundCount; ++i) {
        const demoRound_t *round = &facts->rounds[i];
        assert(round->start >= 0 && round->until >= round->start && (round->end < 0 || (round->end >= round->start && round->end <= round->until)));
        assert(round->part >= 0 && round->part < facts->partCount && (unsigned)round->winner <= DEMO_TEAM_ALLIES);
    }
    for (i = 0; i < facts->bombCount; ++i)
        assert(facts->bombs[i].part < facts->partCount && facts->bombs[i].round < facts->roundCount);
    for (i = 1; i < facts->indexCount; ++i)
        assert(facts->index[i - 1].time <= facts->index[i].time && facts->index[i - 1].offset <= facts->index[i].offset);
}

typedef struct { long files, controls, stopped[DEMO_STOP_VERSION + 1], messages, json; } tally_t;

static byte window[(WINDOW + 1) * 2 * MAX_MSGLEN];

static void one_file(const seed_t *seed, tally_t *tally)
{
    static byte plain[MAX_MSG_DECOMPRESS_BYTES + 64], squeezed[MAX_MSGLEN * 2 + 256];
    int place = (int)roll((uint32_t)seed->places), left = 1 + (int)roll(WINDOW), changed = 0, whole = 0, n, before;
    /* Now and then nothing is changed, only packed again: that has to be read to its end. */
    int control = !roll(32);
    size_t at = seed->offsets[place], size = 0;
    demoReader_t *r;
    file_source_t source;

    /* The next messages, some of them changed. */
    for (n = 0; n < left && at + 8 <= seed->file.size; ++n) {
        int length, number;
        memcpy(&number, seed->file.data + at, 4);
        memcpy(&length, seed->file.data + at + 4, 4);
        if (length <= 4 || at + 8 + (size_t)length > seed->file.size)
            break;
        if (!roll(6) || (!changed && n == left - 1)) {
            changed = 1;
            if (control || roll(5)) { /* inside the packing */
                size_t count;
                int squeezed_length;
                msg_t dummy;
                MSG_Init(&dummy, plain, sizeof(plain)); /* the packing tables */
                count = (size_t)MSG_ReadBitsCompress(seed->file.data + at + 12, plain, length - 4);
                if (!control)
                    change(plain, &count, MAX_MSG_DECOMPRESS_BYTES / 2);
                if (count > MAX_MSG_DECOMPRESS_BYTES / 2)
                    count = MAX_MSG_DECOMPRESS_BYTES / 2;
                squeezed_length = MSG_WriteBitsCompress(plain, squeezed + 12, (int)count) + 4;
                memcpy(squeezed, &number, 4);
                memcpy(squeezed + 4, &squeezed_length, 4);
                memset(squeezed + 8, 0, 4);
                memcpy(window + size, squeezed, 8 + (size_t)squeezed_length);
                size += 8 + (size_t)squeezed_length;
            } else {
                size_t count = 8 + (size_t)length;
                memcpy(window + size, seed->file.data + at, count);
                change(window + size, &count, count + 128);
                size += count;
            }
        } else {
            memcpy(window + size, seed->file.data + at, 8 + (size_t)length);
            size += 8 + (size_t)length;
        }
        at += 8 + (size_t)length;
        ++whole;
    }
    if (!control && !roll(8) && size)
        size -= roll(size < 64 ? (uint32_t)size : 64);

    r = copy_reader(seed->readers[place]);
    source.data = copy_of(window, size ? size : 1); /* exact, so that a read past the end is seen */
    source.size = size;
    source.at = 0;
    r->context = &source;
    before = r->messages;
    while (DemoFacts_Read(&r->facts, 3))
        ;
    tally->messages += r->messages - before;
    if (control) {
        assert(r->facts.stop == DEMO_STOP_CUT && r->messages - before == whole);
        tally->controls++;
    }
    tally->files++;
    DemoFacts_Finish(&r->facts);
    check_lists(&r->facts, (int64_t)(seed->offsets[place] + size));
    tally->stopped[r->facts.stop]++;
    if (!roll(16)) { /* the output, slower than the reading of a window */
        json(&r->facts, (int)roll(2), (int)roll(2));
        tally->json++;
    }
    DemoFacts_Close(&r->facts);
    free((void *)source.data);
}

static int random_changes(long files, int processes, int count, char **paths)
{
    seed_t *seeds = calloc((size_t)count + 1, sizeof(*seeds));
    int pipes[2], i, failed = 0;
    time_t begun = time(NULL);
    tally_t all = { 0 }, part;

    assert(seeds && !pipe(pipes));
    seeds[0].file = made;
    for (i = 0; i < count; ++i) {
        FILE *file = fopen(paths[i], "rb");
        byte buffer[65536];
        size_t got;
        assert(file);
        while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0)
            append(&seeds[i + 1].file, buffer, got);
        fclose(file);
    }
    for (i = 0; i <= count; ++i)
        prepare(&seeds[i]);
    fflush(stdout);
    for (i = 0; i < processes; ++i) {
        pid_t child = fork();
        assert(child >= 0);
        if (!child) {
            tally_t mine = { 0 };
            long n, share = files / processes + (i < files % processes);
            int k;
            dice ^= (uint64_t)(i + 1) * 0x9E3779B97F4A7C15ull;
            for (n = 0; n < share; ++n) {
                /* A reader that hangs on a file is a failure too. */
                alarm(20);
                one_file(&seeds[roll((uint32_t)count + 1)], &mine);
            }
            if (write(pipes[1], &mine, sizeof(mine)) != (ssize_t)sizeof(mine))
                _exit(3);
            for (k = 0; k < 3; ++k)
                close(k);
            _exit(0);
        }
    }
    for (i = 0; i < processes; ++i) {
        int status;
        wait(&status);
        if (status) {
            printf("a process ended with status 0x%x\n", status);
            failed = 1;
            continue;
        }
        assert(read(pipes[0], &part, sizeof(part)) == (ssize_t)sizeof(part));
        all.files += part.files;
        all.controls += part.controls;
        all.messages += part.messages;
        all.json += part.json;
        for (int k = 0; k <= DEMO_STOP_VERSION; ++k)
            all.stopped[k] += part.stopped[k];
    }
    printf("demo_facts: %ld files (%ld unchanged as a control, %ld messages, %ld also written as JSON) from %d recordings in %d processes, "
           "%.0f s: end marker %ld, cut %ld, damaged %ld, limit %ld, not a recording %ld, other version %ld\n",
           all.files, all.controls, all.messages, all.json, count + 1, processes, difftime(time(NULL), begun), all.stopped[DEMO_STOP_END],
           all.stopped[DEMO_STOP_CUT], all.stopped[DEMO_STOP_DAMAGED], all.stopped[DEMO_STOP_LIMIT],
           all.stopped[DEMO_STOP_NOT_A_DEMO], all.stopped[DEMO_STOP_VERSION]);
    return failed || all.files != files;
}

int main(int argc, char **argv)
{
    assert(argc >= 3);
    make_recording();
    test_facts();
    test_damage();
    return random_changes(atol(argv[1]), atoi(argv[2]), argc - 3, argv + 3);
}
