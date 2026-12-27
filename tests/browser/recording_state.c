/* A jump in a recording leaves the same state as playing straight through to that moment. The browser build's own
 * message reader, decoder, list of facts and jump run on a made-up recording of two maps. Only the game module is
 * a model: it takes each snapshot and each server command once, and folds them into a sum kept in its own state,
 * so a snapshot left out, taken twice or read against the wrong one before it changes the sum.
 * Back goes to a place kept on the way, whatever fits of them, and without one to the start of the map: the same.
 * Also: the list is read in slices with the picture kept, Escape stops the wait, and a time in the launch words
 * that is not one changes nothing. */
#undef NDEBUG
#define cl parsed_client
#define va parse_va
#include "PC/client_mp/cl_parse_mp.c"
#undef cl
#undef va
#include "PC/qcommon/msg_mp.c"
#define Huff_addRef add_ref
#include "PC/qcommon/huffman.c"
#undef Huff_addRef
#include "PC/qcommon/demo_facts.c"
#include "PC/client_mp/cl_demo_places.c"
#include "PC/client_mp/cl_demo_seek.c"
#include "tests/hardening/made_recording.h"
#include <stdarg.h>
#include <strings.h>

/* ---- The engine around it ------------------------------------------------------------------------------- */

clientConnection_t clientConnections[1];
clientActive_t clients[1];
clientStatic_t cls;
cg_t cgArray[1];
unsigned char cgsArray[sizeof(cgs_t)];
static centity_t entities[1024];
centity_t *cg_entities = entities;
static LegacyHacks hacks;
LegacyHacks *legacyHacks = &hacks;
static byte *hacksPointer = (byte *)&hacks;
byte **download_ui_ptr = &hacksPointer;
static void *bgs;
void *imp_bgs = &bgs;
Bool r_skipScene;
demoControl_t cl_demoControl;
static dvar_t lan, paused_dvar, off;
const dvar_t *com_developer = &off, *com_sv_running = &off;
const dvar_t *cl_shownet, *cl_shownuments, *cl_paused = &paused_dvar, *net_lanauthorize = &lan;
int cl_connectedToPureServer;
void *parsed_client = &clients[0];
static byte *connection = (byte *)&clientConnections[0];
byte **clc_ptr = &connection;
byte cls_ptr[sizeof(void *)];
unsigned int kbitmask[33];
static int clock_ms, clock_step, no_list, printed, lists_open;
static file_source_t playing, listing;

enum { PLAYING = 3, LISTING = 7 };

int CL_DemoBarWantsFacts(void) { return cl_demoControl.active; }
int CL_DemoControlAllowed(void) { return 1; }
void CL_DemoControlStart(void) { cl_demoControl.active = 1; }
int Sys_Milliseconds(void) { return clock_ms += clock_step; }
void Com_Printf(const char *format, ...) { (void)format; ++printed; }
void Com_DPrintf(const char *format, ...) { (void)format; }
void Com_Error(int level, const char *format, ...) { (void)level, (void)format; assert(!"error"); }
void Com_Memset(void *to, const int value, int count) { memset(to, value, count); }
int I_CleanChar(char ch) { return ch; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
void I_strncpyz(char *to, const char *from, int size) { strncpy(to, from, size - 1), to[size - 1] = 0; }
const char *CL_BoxEllipsis(void) { return "..."; }
int Cmd_Argc(void) { return 1; }
char *Cmd_Argv(int arg) { (void)arg; return ""; }
static _Alignas(16) byte large[4][0x40000];
static int large_used;
void LargeLocal_LargeLocal(const LargeLocal *local, int size)
{
    assert(large_used < 4 && size <= (int)sizeof(large[0]));
    *(int *)local = large_used++;
}
void *LargeLocal_GetBuf(const LargeLocal *local) { return large[*(const int *)local]; }
void ZN10LargeLocalD1Ev(LargeLocal *local) { (void)local; --large_used; }
void Huff_addRef(void *huff, int ch) { add_ref(huff, ch); }

int FS_FOpenFileRead(const char *name, fileHandle_t *handle, qboolean unique)
{
    assert(!strcmp(name, "demos/made up.dm_1") && unique);
    *handle = no_list ? 0 : LISTING;
    listing.at = 0;
    lists_open += !no_list;
    return no_list ? -1 : 1;
}
void FS_FCloseFile(fileHandle_t f) { assert(f == LISTING); --lists_open; }
int FS_Read(void *to, int length, fileHandle_t f) { return from_memory(f == PLAYING ? &playing : &listing, to, length); }
int FS_Seek(fileHandle_t f, long offset, int origin) { assert(f == PLAYING && origin == 2); playing.at = offset; return 0; }
int FS_FTell(fileHandle_t f) { assert(f == PLAYING); return (int)playing.at; }

const dvar_t *Dvar_FindVar(const char *name) { (void)name; return NULL; }
void Dvar_SetInt(const dvar_t *dvar, int value) { (void)dvar, (void)value; }
void Con_Close(void) {}
void MatchSummary_Finish(const char *reason) { (void)reason; } /* leaves recordings out itself */
void LastMinute_MapLoad(void) {}
void LastMinute_Snapshot(int ping, int measured) { (void)ping, (void)measured; }
void LastMinute_ServerReason(const char *reason) { (void)reason; }
void MatchSummary_Snapshot(int ping, int measured, int intermission) { (void)ping, (void)measured, (void)intermission; }
/* The recording's system info holds the server's number and nothing else that matters here. */
char *Info_ValueForKey(const char *info, const char *key) { return strcmp(key, "sv_serverid") ? "" : (char *)strrchr(info, '\\') + 1; }
int Cod2x_SetClientDvar(const char *name, const char *value) { (void)name, (void)value; return 1; }
void Cod2x_IwdSystemInfo(const char *names) { (void)names; }
void CL_ClearState(void) { memset(clients, 0, sizeof(clients)); }
qboolean FS_ConditionalRestart(int feed) { (void)feed; return 0; }
qboolean Sys_IsLANAddress(netadr_t address) { (void)address; return 0; }
void CL_RequestAuthorization(void) {}
void CL_InitDownloads(void)
{
    memset(cg, 0, sizeof(*cg));
    cgs->processedSnapshotNum = clientConnections[0].serverMessageSequence;
    clientConnections[0].lastExecutedServerCommand = clientConnections[0].serverCommandSequence;
    clientConnections[0].state = CA_PRIMED;
    CL_DemoNewGame();
}

/* As CL_ReadDemoMessage, without its error texts. */
void CL_ReadDemoMessage(void)
{
    static byte data[MAX_MSGLEN];
    int head[2];
    msg_t msg;

    assert(FS_Read(head, sizeof(head), PLAYING) == sizeof(head) && head[1] > 0 && head[1] <= MAX_MSGLEN);
    MSG_Init(&msg, data, sizeof(data));
    msg.cursize = head[1];
    assert(FS_Read(data, head[1], PLAYING) == head[1]);
    clientConnections[0].serverMessageSequence = head[0];
    MSG_ReadLong(&msg);
    CL_ParseServerMessage(&msg);
    CL_DemoMessageRead();
}

/* ---- The game module: one sum over everything it was given, kept where a jump back must restore it ------- */

static unsigned int fold(unsigned int sum, const void *data, size_t size)
{
    const byte *at = data;
    while (size--)
        sum = (sum ^ *at++) * 16777619u;
    return sum;
}

/* The same for much of it: whole words. */
static unsigned int fold_words(unsigned int sum, const void *data, size_t size)
{
    const unsigned int *at = data;
    for (; size; size -= sizeof(*at))
        sum = (sum ^ *at++) * 16777619u;
    return sum;
}

static void take_one(const clSnapshot_t *now)
{
    clientActive_t *cl = &clients[0];
    clientConnection_t *conn = &clientConnections[0];
    unsigned int sum = (unsigned int)cg->weaponSelectTime;

    while (conn->lastExecutedServerCommand < now->serverCommandNum) {
        const char *text = conn->serverCommands[++conn->lastExecutedServerCommand & 127];
        sum = fold(sum, text, strlen(text));
        if (*text == 'd') { /* a config string of the server */
            char *rest;
            const int index = (int)strtol(text + 2, &rest, 10);
            cl->gameState.stringOffsets[index] = cl->gameState.dataCount;
            strcpy(cl->gameState.stringData + cl->gameState.dataCount, rest + 1);
            cl->gameState.dataCount += (int)strlen(rest);
        }
    }
    sum = fold(sum, &now->ps, sizeof(now->ps));
    for (int i = 0; i < now->numEntities; ++i)
        sum = fold(sum, &cl->parseEntities[(now->parseEntitiesNum + i) & 2047], sizeof(entityState_t));
    for (int i = 0; i < now->numClients; ++i)
        sum = fold(sum, &cl->parseClients[(now->parseClientsNum + i) & 2047], sizeof(clientState_t));
    cg->weaponSelectTime = (int)sum;
}

/* From the last one it saw to the newest, as CG_ReadNextSnapshot. */
static void take(void)
{
    static snapshot_t module_snapshot;

    while (cgs->processedSnapshotNum < clients[0].snap.messageNum) {
        const int number = ++cgs->processedSnapshotNum;
        const clSnapshot_t *now = &clients[0].snapshots[number & 31];
        assert(now->valid && now->messageNum == number);
        take_one(now);
        cg->snap = cg->nextSnap = &module_snapshot;
        cg->latestSnapshotNum = number;
    }
}

void CG_ProcessSnapshots(void) { take(); }
qboolean CG_DrawActiveFrame(int time, DemoType type, CubemapShot shot, int size, qboolean render)
{
    (void)type, (void)shot, (void)size, (void)render;
    cg->time = time;
    take();
    return 1;
}
#define NOTHING(name, args) void name args {}
static FxHelper *effects = &(FxHelper){ 0 };
void *imp_theFxHelper = &effects;
NOTHING(CG_ImpactMark, (MaterialHandle a, const vec_t *b, const vec_t *c, float d, const vec_t *e, float f))
NOTHING(CL_ClearConfigStringParts, (void)) NOTHING(CL_ResetSkeletonCache, (int a)) NOTHING(CL_SetADS, (int a))
NOTHING(CG_SafeDObjFree, (int a)) NOTHING(CG_InitLocalEntities, (void)) NOTHING(CG_InitMarkPolys, (void))
NOTHING(CG_ResetLowHealthOverlay, (void)) NOTHING(CG_StepHealthDisplay, (void)) NOTHING(CG_ParseCodinfo, (void))
NOTHING(CG_ParseFog, (void)) NOTHING(CG_PlaySmokeGrenadesAtTime, (int a)) NOTHING(CG_StartAmbient, (void))
NOTHING(Com_ClientDObjClearAllSkel, (void)) NOTHING(Con_ClearNotify, (void)) NOTHING(Con_ClearSubtitles, (void))
NOTHING(FX_FreeActive, (void)) NOTHING(R_ResetShadowCookies, (void)) NOTHING(SND_KeepLevels, (sndLevels_t *a)) NOTHING(XAnimClearTree, (XAnimTree *a))
NOTHING(SND_StopSounds, (snd_stopsounds_arg_t a)) NOTHING(SND_ReturnToLevels, (const sndLevels_t *a))
NOTHING(CG_StopAllRumbles, (void)) NOTHING(CG_KeepViewWeapons, (viewWeapon_t *a))
NOTHING(CG_ReturnToViewWeapons, (const viewWeapon_t *a)) NOTHING(CG_SkipViewWeapons, (playerState_t *a, int b))

/* ---- The recording: 40 and 20 seconds, twenty snapshots a second, everything moving ---------------------- */

enum { SECOND = 400, SNAPSHOT = 50, LONGEST = 4000 };
static int FIRST = 800; /* and once five times as long */
#define TOTAL (FIRST + SECOND)
#define LENGTH ((TOTAL - 2) * SNAPSHOT)

/* A restart with the scores, or a round won; `starts` holds where rounds begin. */
static void round_commands(int i, const int *starts, int rounds)
{
    char text[32];

    for (int k = 0; k < rounds; ++k) {
        if (i != starts[k] && i != starts[k] + 90)
            continue;
        if (i == starts[k])
            command("n");
        snprintf(text, sizeof(text), "H %d", k + (i != starts[k]));
        command(text);
        if (i == starts[k])
            command("G 0");
    }
}

static void moving(int count, const int *starts, int rounds)
{
    char text[64];

    for (int i = 0; i < count; ++i) {
        view.origin[0] = (float)(i * 7 % 900);
        view.viewangles[1] = (float)(i * 11 % 360);
        shown_count = i % 40 < 25 ? 3 : i % 3; /* some come, some go */
        for (int k = 0; k < shown_count; ++k) {
            memset(&shown[k], 0, sizeof(shown[k]));
            shown[k].number = 80 + k * 3 + i / 100;
            shown[k].eType = 3;
            shown[k].pos.trBase[k] = (float)(i * (k + 1));
        }
        snprintf(crew[i % 3].name, sizeof(crew[0].name), "Made up %d", i / 7);
        begin_message();
        if (i % 9 == 0) {
            snprintf(text, sizeof(text), "d 9 made up text %d", i);
            command(text);
        }
        round_commands(i, starts, rounds);
        snapshot(SNAPSHOT);
    }
}

static int second_message, second_command;

static void make(void)
{
    static const int end[2] = { -1, -1 };
    static const int first[] = { 100, 300, 500 }, second[] = { 101 };

    server_time = 500000;
    for (int i = 0; i < 3; ++i)
        crew[i].clientIndex = i, crew[i].team = i ? TEAM_AXIS : TEAM_ALLIES;
    game_state("mp_first", "118");
    moving(FIRST, first, 3);
    server_time = 90;
    second_command = command_number;
    game_state("mp_second", "118");
    second_message = message_number;
    moving(SECOND, second, 1);
    append(&made, end, sizeof(end));
}

/* ---- Straight through, and by jumping --------------------------------------------------------------------- */

typedef struct { unsigned int module, client; int file; } moment_t;
static moment_t straight[LONGEST + SECOND];

static moment_t moment(void)
{
    const clientActive_t *cl = &clients[0];
    const clientConnection_t *conn = &clientConnections[0];
    unsigned int sum = fold(1, &cl->snap, sizeof(cl->snap));

    sum = fold_words(sum, &cl->gameState, sizeof(cl->gameState));
    sum = fold_words(sum, cl->snapshots, sizeof(cl->snapshots));
    sum = fold_words(sum, cl->parseEntities, sizeof(cl->parseEntities));
    sum = fold_words(sum, cl->parseClients, sizeof(cl->parseClients));
    sum = fold(sum, &cl->serverId, sizeof(cl->serverId));
    /* This map's commands: a jump into it drops the texts of the one before. */
    for (int i = cl->snap.messageNum > second_message ? second_command : 0; ++i <= conn->serverCommandSequence;)
        sum = fold_words(sum, conn->serverCommands[i & 127], sizeof(conn->serverCommands[0]));
    sum = fold(sum, &conn->serverCommandSequence, sizeof(int));
    sum = fold(sum, &conn->lastExecutedServerCommand, sizeof(int));
    return (moment_t){ (unsigned int)cg->weaponSelectTime, sum, FS_FTell(PLAYING) };
}

static int same(moment_t a, moment_t b) { return a.module == b.module && a.client == b.client && a.file == b.file; }

/* The connection as `demo` leaves it: the first message read, no picture yet. */
static void begin(void)
{
    CL_DemoSeekReset();
    assert(!lists_open);
    memset(clientConnections, 0, sizeof(clientConnections));
    memset(cgArray, 0, sizeof(cgArray));
    cl_demoControl = (demoControl_t){ 0 };
    playing = listing = (file_source_t){ made.data, made.size, 0 };
    clientConnections[0].demoplaying = 1;
    clientConnections[0].demofile = PLAYING;
    clock_step = printed = no_list = 0;
    CL_DemoOpened("demos/made up.dm_1");
    CL_ReadDemoMessage();
}

static void play(int messages)
{
    while (messages--) {
        CL_ReadDemoMessage();
        clientConnections[0].state = CA_ACTIVE;
        clients[0].serverTime = cg->time = clients[0].snap.serverTime;
        clients[0].newSnapshots = 0;
        take();
    }
}

static void play_straight(void)
{
    begin();
    for (int i = 0; i < TOTAL; ++i) {
        if (i == FIRST)
            CL_ReadDemoMessage(); /* the second map */
        play(1);
        straight[i] = moment();
    }
}

/* The picture at `time` lies before the snapshot after it. */
static void check_place(int time)
{
    const int second = time >= (FIRST - 1) * SNAPSHOT;
    const int snap = second ? FIRST + (time - (FIRST - 1) * SNAPSHOT) / SNAPSHOT + 1 : time / SNAPSHOT + 1;
    const moment_t now = moment();

    assert(!cl_demoControl.seeking && CL_DemoPosition() == time);
    assert(now.file == straight[snap].file);
    assert(now.module == straight[snap].module);
    assert(now.client == straight[snap].client);
}

/* Client frames until the jump is over; each of them ends soon. */
static int frames(void)
{
    int count = 0;

    while (cl_demoControl.seeking) {
        const int before = clock_ms;
        CL_DemoSeekFrame();
        assert(clock_ms - before <= FIRST_SLICE_MSEC + 5 * clock_step && ++count < 10000);
    }
    return count;
}

static void jump(int time)
{
    assert(CL_DemoSeek(time));
    frames();
    check_place(time);
}

static void test_state(void)
{
    static const int places[] = { 30020, 30020, 12345, 1000, 39949, 39950, 0, 45000, 44000, 59899, 100, 39900, 50 };
    unsigned int random = 7;

    begin();
    play(1);
    for (size_t i = 0; i < sizeof(places) / sizeof(places[0]); ++i)
        jump(places[i]);
    clock_step = 1; /* in slices */
    for (int i = 0; i < 60; ++i) {
        random = random * 1103515245u + 12345u;
        jump((int)((random >> 8) % LENGTH));
    }
    /* Stopped in the middle, and from there on. */
    jump(100);
    clock_step = 30;
    assert(CL_DemoSeek(35000));
    CL_DemoSeekFrame();
    assert(cl_demoControl.seeking && CL_DemoSeekCancel());
    jump(36000);
    jump(2000);
    /* And playback goes on from a jump as if there had been none. */
    play(100);
    assert(same(moment(), straight[141]));
}

/* A recording of nearly four minutes, with room for all places, for a few, and for none. */
static void test_places(void)
{
    static const int room[] = { 16 << 20, 0, 1 };
    unsigned int random = 11;
    int all = 0;

    made.size = 0;
    message_number = command_number = 0;
    FIRST = LONGEST;
    make();
    play_straight();
    for (int k = 0; k < 3; ++k) {
        demoPlaces_t *places = &seek.places;
        begin();
        play(2); /* the limit is set with the first message after the start */
        places->limit = k == 1 ? all / 3 : room[k];
        for (int i = 0; i < 40; ++i) {
            random = random * 1103515245u + 12345u;
            jump((int)((random >> 8) % ((FIRST - 2) * SNAPSHOT)));
            assert(places->bytes <= places->limit);
        }
        jump(195000);
        if (k == 0) {
            all = places->bytes;
            assert(places->count == 6 && places->spacing == PLACES_MSEC);
            /* Back reads little more than the frames need, and no more at the end than at the start. */
            for (int target = 180000; target > 70000; target -= 20000) {
                const demoKept_t *kept = DemoPlaces_Find(places, seek.start->time + target - FRAMES_MSEC - PLACE_AHEAD_MSEC);
                assert(kept && seek.start->time + target - kept->time < FRAMES_MSEC + PLACE_AHEAD_MSEC + PLACES_MSEC + SNAPSHOT);
            }
        } else {
            assert(k == 1 ? places->count >= 1 && places->count <= 3 && places->spacing > PLACES_MSEC : !places->count);
        }
        /* Kept while it plays, too, and playback goes on from a place as if nothing had been. */
        jump(100000);
        play(1500);
        assert(same(moment(), straight[3501]));
        jump(149999);
        jump(150);
        /* The other map's places are not this one's. */
        jump((FIRST - 1) * SNAPSHOT + 5000);
        assert(!places->count);
        jump(150000);
    }
}

/* The list is not there yet. */
static void test_waiting(void)
{
    demoSeekState_t state;
    moment_t before;

    begin();
    play(20);
    before = moment();
    clock_step = 15; /* 24 looks at the clock: a few frames */
    assert(CL_DemoSeek(30000) && cl_demoControl.seeking && cl_demoControl.active);
    CL_DemoSeekState(&state);
    assert(state.running && state.to == 30000 && state.now == state.from);
    for (int i = 0; i < 2; ++i) {
        const int start = clock_ms;
        CL_DemoSeekFrame();
        assert(clock_ms - start <= NEXT_SLICE_MSEC + 2 * clock_step);
        assert(cl_demoControl.seeking && !CL_DemoFacts() && same(before, moment()));
    }
    /* Escape: nothing has moved, and the list is still read on for the next jump. */
    assert(CL_DemoSeekCancel() && !cl_demoControl.seeking && !CL_DemoSeekCancel());
    assert(moment().file == before.file && moment().module == before.module);
    assert(CL_DemoSeek(20000) && !CL_DemoFacts());
    assert(CL_DemoSeek(30000)); /* another place before the first was reached */
    assert(frames() > 2 && CL_DemoFacts());
    check_place(30000);

    /* No list to be had: said once, and playback goes on. */
    begin();
    play(20);
    no_list = 1;
    assert(!CL_DemoSeek(30000) && !cl_demoControl.seeking && printed == 1);
}

/* Asks before the list is there, reads on for some frames, and returns where the picture had stayed. */
static moment_t ask_first(int played)
{
    moment_t before;

    begin();
    play(played);
    before = moment();
    clock_step = 15;
    return before;
}

static void waits_from(moment_t before)
{
    for (int i = 0; i < 2; ++i) {
        assert(cl_demoControl.seeking && cl_demoControl.active && !CL_DemoFacts() && same(before, moment()));
        CL_DemoSeekFrame();
    }
    assert(cl_demoControl.seeking && !CL_DemoFacts() && same(before, moment()));
}

/* The recording has rounds at 5, 15, 25 and 45 seconds, the last in the second map. */
static int round_time(int number)
{
    static const int times[] = { 5000, 15000, 25000, 45000 };
    return times[number - 1];
}

static void test_rounds(void)
{
    moment_t before;

    /* The first thing pressed. */
    before = ask_first(220); /* the picture of 10950, in the round of 5000 */
    assert(CL_DemoSeekRound(1) && !strcmp(CL_DemoWaitingLine(), "Reading the recording ..."));
    waits_from(before);
    frames();
    check_place(round_time(2));
    assert(!CL_DemoWaitingLine() && !printed);
    before = ask_first(220);
    assert(CL_DemoSeekRound(0));
    waits_from(before);
    frames();
    check_place(round_time(1));

    /* Pressed twice while the list is read: two rounds on, or back. */
    before = ask_first(220);
    assert(CL_DemoSeekRound(1));
    CL_DemoSeekFrame();
    assert(CL_DemoSeekRound(1));
    waits_from(before);
    frames();
    check_place(round_time(3));
    before = ask_first(620); /* the picture of 30950 */
    assert(CL_DemoSeekRound(0) && CL_DemoSeekRound(0));
    waits_from(before);
    frames();
    check_place(round_time(2));
    /* The second press may come in the frame the list is finished. */
    ask_first(220);
    assert(CL_DemoSeekRound(1));
    clock_step = 0;
    CL_DemoFactsFrame();
    assert(CL_DemoFacts() && CL_DemoSeekRound(1));
    clock_step = 15;
    frames();
    check_place(round_time(3));

    /* Escape: the picture stays, and what was asked is forgotten. */
    before = ask_first(220);
    assert(CL_DemoSeekRound(1) && CL_DemoSeekRound(1));
    CL_DemoSeekFrame();
    assert(CL_DemoSeekCancel() && !cl_demoControl.seeking && !CL_DemoWaitingLine() && same(before, moment()));
    assert(CL_DemoSeekRound(1));
    waits_from(before);
    frames();
    check_place(round_time(2));

    /* Skips add up, also after a round; a place drops what came before it. */
    before = ask_first(220);
    assert(CL_DemoSkipLater(5000) && CL_DemoSkipLater(5000) && CL_DemoWaitingLine());
    waits_from(before);
    frames();
    check_place(20950);
    ask_first(220);
    assert(CL_DemoSeekRound(1) && CL_DemoSkipLater(-5000));
    frames();
    check_place(round_time(2) - 5000);
    ask_first(220);
    assert(CL_DemoSeekRound(1) && CL_DemoSeek(20000) && !CL_DemoWaitingLine());
    frames();
    check_place(20000);
    ask_first(20);
    assert(CL_DemoSkipLater(-5000));
    frames();
    check_place(0);

    /* No round follows: nothing moves, and playback goes on. */
    ask_first(20);
    assert(CL_DemoSkipLater(1000));
    for (int i = 0; i < 100; ++i) /* more than are kept */
        assert(CL_DemoSeekRound(1));
    clock_step = 1; /* each look at this clock costs a step, and so many presses look often */
    frames();
    check_place(round_time(4));
    before = moment();
    assert(!CL_DemoSeekRound(1) && !cl_demoControl.seeking && same(before, moment()));

    /* Only so many presses are kept, and a place still counts after them. */
    for (int place = 0; place < 2; ++place) {
        ask_first(20);
        for (int i = 0; i < MOST_ASKED + 8; ++i)
            assert(CL_DemoSkipLater(100));
        assert(!place || CL_DemoSeek(20000));
        clock_step = 1;
        frames();
        check_place(place ? 20000 : 950 + MOST_ASKED * 100);
    }

    /* The list is there: the bar does it itself, at once. */
    assert(!CL_DemoSkipLater(5000) && !cl_demoControl.seeking);

    /* No list to be had. */
    ask_first(20);
    no_list = 1;
    assert(!CL_DemoSeekRound(1) && !cl_demoControl.seeking && printed == 1);
}

static void test_start(void)
{
    static const char *const others[] = { "", "-5", "+5", " 5", "12x", "1.5", "abc" };
    static const char *const outside[] = { "59900", "99999999", "99999999999999999999" };

    for (int controlled = 0; controlled < 2; ++controlled) {
        begin();
        clock_step = 9;
        cl_demoControl.active = controlled;
        for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); ++i) {
            CL_DemoStartAt(others[i]);
            assert(!cl_demoControl.seeking && cl_demoControl.active == controlled);
        }
        for (size_t i = 0; i < sizeof(outside) / sizeof(outside[0]); ++i) {
            begin();
            clock_step = 9;
            cl_demoControl.active = controlled;
            CL_DemoStartAt(outside[i]);
            assert(cl_demoControl.seeking);
            frames();
            assert(cl_demoControl.active == controlled && moment().file == seek.start->file);
        }
        assert(!printed);
    }
    begin();
    clock_step = 9;
    cl_demoControl.paused = 1; /* held for the first click */
    CL_DemoStartAt("30000");
    assert(cl_demoControl.seeking);
    frames();
    check_place(30000);
    assert(cl_demoControl.paused);
    /* The desktop's words when there is no recording. */
    begin();
    clock_step = 9;
    clientConnections[0].state = CA_DISCONNECTED;
    CL_DemoStartAt("30000");
    assert(!cl_demoControl.seeking);
}

int main(void)
{
    *(void **)cls_ptr = &cls;
    make();
    play_straight();
    test_state();
    test_waiting();
    test_rounds();
    test_start();
    test_places();
    CL_DemoSeekReset();
    assert(!lists_open);
    return 0;
}
