/* The whole of cl_demo_seek.c against a made-up recording of two maps: what is read, in which order the game
 * module sees it, what is put back, and where every jump ends. The engine around it is a model that fails the
 * test when the end marker or a message past the last good one is read. */
#undef NDEBUG
#include "PC/client_mp/cl_demo_places.c"
#include "PC/client_mp/cl_demo_seek.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <strings.h>
#include <math.h>
#include "demo_weapon_idle.h"

/* ---- The recording: message k lies at offset k * 100 -------------------------------------------------- */

enum { SNAP_MSEC = 50, FIRST_PART = 1201, SECOND_PART = 801, MESSAGES = FIRST_PART + SECOND_PART,
       FIRST_SERVER_TIME = 3000, SECOND_SERVER_TIME = 9000, LENGTH = (FIRST_PART - 2 + SECOND_PART - 2) * SNAP_MSEC };

clientConnection_t clientConnections[1];
clientActive_t clients[1];
clientStatic_t cls;
cg_t cgArray[1];
unsigned char cgsArray[sizeof(cgs_t)];
static centity_t entities[1024];
centity_t *cg_entities = entities;
static LegacyHacks hacks;
LegacyHacks *legacyHacks = &hacks;
static void *bgs;
void *imp_bgs = &bgs;
Bool r_skipScene;
int msg_unpackByTable;
demoControl_t cl_demoControl;
static int barShown;
int CL_DemoBarWantsFacts(void) { return barShown || cl_demoControl.active; }

static demoFacts_t facts;
static demoPart_t map_parts[2];
static demoRound_t rounds[4];
static int file, last, clock_ms, clock_step, clock_reads, factReads, factsOpen, files;
static int maps, processed, stepped, quietSteps, healthSteps, fogs, codinfos, ambients, musics, stops, cleared, freed, colours;
static int lastTaken, printed, disconnectAt, headsRead;
static char lastLine[256], dvarValue[64];
static snapshot_t module_snap;
static float loudness; /* this and the weapon in hand are numbers that follow the recording */
static int weapon;

/* Use the production angle calculation both for undrawn steps and for
 * the first picture at rest. The test weapon has one degree of idle motion. */
static void idle_angles(int *clock, int msec, vec3_t angles)
{
    static WeaponDef def = {.fHipIdleAmount = 100, .hipIdleSpeed = 1};
    static playerState_t ps;
    weaponState_t ws = {.ps = &ps, .frametime = (float)msec * 0.001f,
                        .fLastIdleFactor = 1, .weapIdleTime = clock};
    BG_AddWeaponIdleAngles(&ws, angles, &def);
}

static void check_idle(int expected)
{
    vec3_t straight = {0}, returned = {0};
    idle_angles(&expected, 0, straight);
    idle_angles(&cg->weapIdleTime, 0, returned);
    for (int i = 0; i < 3; ++i)
        assert(fabsf(straight[i] - returned[i]) < 0.00001f);
    assert(cg->weapIdleTime == expected);
}

static int part_of(int message) { return message >= FIRST_PART; }
static int time_of(int message)
{
    return part_of(message) ? SECOND_SERVER_TIME + (message - FIRST_PART - 1) * SNAP_MSEC
                            : FIRST_SERVER_TIME + (message - 1) * SNAP_MSEC;
}

void CL_ReadDemoMessage(void)
{
    const int message = file / 100;
    clientActive_t *cl = &clients[0];

    assert(msg_unpackByTable == (cl_demoControl.seeking && message != 0 && message != FIRST_PART));

    assert(message < last); /* the end marker, or what follows the last good message */
    file += 100;
    if (disconnectAt && message == disconnectAt) {
        CL_DemoServerLeft();
        return;
    }
    clientConnections[0].serverMessageSequence = message + 1;
    if (message == 0 || message == FIRST_PART) {
        memset(cl, 0, sizeof(*cl));
        memset(cg, 0, sizeof(*cg));
        cl->serverId = message + 1;
        clientConnections[0].state = CA_PRIMED;
        ++maps;
        CL_DemoNewGame();
    } else {
        cl->snap.valid = 1;
        cl->snap.serverTime = time_of(message);
        cl->snap.messageNum = message;
        cl->newSnapshots = 1;
        clientConnections[0].serverCommandSequence = message;
    }
    CL_DemoMessageRead();
}

static void take(void)
{
    cg->snap = cg->nextSnap = &module_snap;
    cg->latestSnapshotNum = clients[0].snap.messageNum;
    if (lastTaken < 100 && clients[0].snap.messageNum >= 100 && clients[0].snap.messageNum < FIRST_PART) {
        CL_DemoRememberDvar("cg_objectiveText");
        strcpy(dvarValue, "changed by the server");
        CL_DemoDvarChanged("cg_objectiveText");
    }
    lastTaken = clients[0].snap.messageNum;
    cg->weaponSelect = weapon = lastTaken;
    loudness = 1.0f / lastTaken;
    if (lastTaken == 300)
        CL_DemoSeekMusic("made up");
    if (lastTaken == 1000)
        CL_DemoSeekMusic("");
}

void CG_ProcessSnapshots(void)
{
    assert(cl_demoSeekStage == DEMO_SEEK_QUIET && cl_demoSeekStepping && bgs == &cg->bgs);
    assert(cg->time == clients[0].snap.serverTime);
    assert(lastTaken + 1 == clients[0].snap.messageNum || !cg->snap); /* none is left out */
    ++processed;
    clock_ms += clock_step;
    take();
}

qboolean CG_DrawActiveFrame(int time, DemoType type, CubemapShot shot, int size, qboolean render)
{
    (void)type, (void)shot, (void)size, (void)render;
    assert(cl_demoSeekStage != DEMO_SEEK_NONE && cl_demoSeekStepping && r_skipScene);
    assert(time < clients[0].snap.serverTime && time >= cg->time);
    assert(lastTaken + 2 >= clients[0].snap.messageNum || !cg->snap); /* the module takes what came since */
    if (cl_demoSeekStage == DEMO_SEEK_QUIET) {
        assert(!cg->snap || time - cg->time <= SNAP_MSEC);
        ++quietSteps;
    } else {
        assert(!cg->snap || time - cg->time <= 8); /* a longer one puts a weapon's animation ahead at a round's start */
        ++stepped;
    }
    vec3_t angles = {0};
    idle_angles(&cg->weapIdleTime, time - cg->time, angles);
    cg->time = time;
    clock_ms += clock_step;
    take();
    return 1;
}

/* ---- Services ----------------------------------------------------------------------------------------- */

int Sys_Milliseconds(void) { return clock_ms += clock_reads; }
int Cmd_Argc(void) { return 1; }
char *Cmd_Argv(int arg) { (void)arg; return ""; }
void Cmd_AddCommand(const char *name, void (*command)(void)) { (void)name, (void)command; }
void Cmd_RemoveCommand(const char *name) { (void)name; }
void Com_Printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(lastLine, sizeof(lastLine), format, args);
    va_end(args);
    ++printed;
}
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
void I_strncpyz(char *to, const char *from, int size) { snprintf(to, size, "%s", from); }
int FS_FOpenFileRead(const char *name, fileHandle_t *handle, qboolean unique)
{
    assert(!strcmp(name, "demos/made up.dm_1") && unique);
    *handle = 7;
    ++files;
    return 1;
}
void FS_FCloseFile(fileHandle_t f) { assert(f == 7); --files; }
/* The next message's number and length: only the end marker is told apart. */
int FS_Read(void *buffer, int length, fileHandle_t f)
{
    const int head[2] = { file / 100 + 1, file / 100 < last ? 92 : -1 };
    assert(f == 3 && length == sizeof(head));
    ++headsRead;
    memcpy(buffer, head, sizeof(head));
    file += sizeof(head);
    return sizeof(head);
}
int FS_Seek(fileHandle_t f, long int offset, int origin) { assert(f == 3 && origin == 2); file = (int)offset; return 0; }
int FS_FTell(fileHandle_t f) { assert(f == 3); return file; }
static const dvar_t known;
const dvar_t *Dvar_FindVar(const char *name) { (void)name; return &known; }
const char *Dvar_GetVariantString(const char *name) { (void)name; return dvarValue; }
const char *Dvar_DisplayableLatchedValue(const dvar_t *dvar) { (void)dvar; return dvarValue; }
Bool Dvar_HasLatchedValue(const dvar_t *dvar) { (void)dvar; return 0; }
const dvar_t *Dvar_SetFromStringByNameFromSource(const char *name, const char *value, DvarSetSource source)
{ (void)name, (void)value, (void)source; abort(); }
void Dvar_SetFromStringByName(const char *name, const char *value)
{
    assert(!strcmp(name, "cg_objectiveText"));
    strcpy(dvarValue, value);
}
static snd_alias_t looping = { .flags = 1 };
snd_alias_t *CL_PickSoundAlias(const char *name) { (void)name; return &looping; }
void CL_ClearConfigStringParts(void) { ++cleared; }
void CL_ResetSkeletonCache(int val) { (void)val; }
void CL_SetADS(int ads) { assert(!ads); }
void CG_SafeDObjFree(int entity) { (void)entity; ++freed; }
void CG_InitLocalEntities(void) {}
void CG_InitMarkPolys(void) {}
void CG_ImpactMark(MaterialHandle material, const vec_t *origin, const vec_t *dir, float orientation, const vec_t *color, float radius)
{
    (void)material, (void)origin, (void)dir, (void)orientation, (void)color, (void)radius;
}
static FxHelper *effects = &(FxHelper){ 0 };
void *imp_theFxHelper = &effects;
void CG_ResetLowHealthOverlay(void) {}
void CG_StepHealthDisplay(void) { ++healthSteps; }
void CG_ParseCodinfo(void) { ++codinfos; }
void CG_ParseFog(void) { ++fogs; }
void CG_PlaySmokeGrenadesAtTime(int time) { assert(time == cg->time && bgs == &cg->bgs); }
void CG_StartAmbient(void) { assert(cl_demoSeekStage == DEMO_SEEK_NONE); ++ambients; }
void Com_ClientDObjClearAllSkel(void) {}
void Con_ClearNotify(void) {}
void Con_ClearSubtitles(void) {}
void CL_UpdateColor(void) { ++colours; }
void FX_FreeActive(void) {}
static int shadowsAfresh;
void R_ResetShadowCookies(void) { ++shadowsAfresh; }
void SND_StopSounds(snd_stopsounds_arg_t which) { (void)which; ++stops; }
void SND_KeepLevels(sndLevels_t *levels) { memset(levels, 0, sizeof(*levels)); levels->all = loudness; }
void SND_ReturnToLevels(const sndLevels_t *levels) { loudness = levels->all; }
void CG_KeepViewWeapons(viewWeapon_t *to) { memset(to, 0, VIEW_WEAPONS * sizeof(*to)); to[1].last = (short)weapon; }
void CG_ReturnToViewWeapons(const viewWeapon_t *from) { weapon = from[1].last; }
void CG_SkipViewWeapons(playerState_t *ps, int msec) { assert(ps == &cg->nextSnap->ps && msec >= 0 && msec <= 2 * SNAP_MSEC); }
void CL_SystemInfoChanged(void) {}
#if defined(COD2_CODX) && COD2_CODX
int Cod2x_SetClientDvar(const char *name, const char *value) { (void)name, (void)value; return 0; }
#endif
void SND_PlayMusicAlias(const snd_alias_t *alias, snd_alias_system_t system) { (void)system; assert(alias == &looping); ++musics; }
void XAnimClearTree(XAnimTree *tree) { (void)tree; }
void CG_StopAllRumbles(void) {}

int CL_DemoControlAllowed(void) { return 1; }
void CL_DemoControlStart(void)
{
    if (!cl_demoControl.active) {
        cl_demoControl.active = 1;
        cl_demoControl.speed = 20;
    }
}

demoFacts_t *DemoFacts_Open(demoRead_t read, void *context) { (void)read, (void)context; ++factsOpen; return &facts; }
int DemoFacts_Read(demoFacts_t *f, int messages) { (void)messages; assert(f == &facts); return ++factReads % 40 != 0; }
void DemoFacts_Finish(demoFacts_t *f) { assert(f == &facts); }
void DemoFacts_Close(demoFacts_t *f) { if (f) --factsOpen; }

/* ---- The test ------------------------------------------------------------------------------------------ */

/* Client frames until the jump is over; returns how many. */
static int frames(void)
{
    int count = 0;

    while (cl_demoControl.seeking) {
        CL_DemoSeekFrame();
        ++count;
        assert(count < 100000 && !cl_demoSeekStepping && !r_skipScene && !bgs);
        if (cl_demoControl.seeking) {
            demoSeekState_t state;
            CL_DemoSeekState(&state);
            assert(state.running && state.now >= 0 && state.now <= LENGTH);
        }
    }
    return count;
}

/* The recording's own time of a server time, and what the game module must have taken by then. */
static void at(int time)
{
    const int second = time >= map_parts[1].start && last > FIRST_PART + 2;
    const int server = time - (int)map_parts[second].start + map_parts[second].serverTime;
    clientActive_t *cl = &clients[0];

    assert(cl->serverTime == server && cl->oldServerTime == server && cg->time == server);
    assert(cl->snap.serverTime > server && cl->snap.serverTime - SNAP_MSEC <= server);
    assert(lastTaken == cl->snap.messageNum && part_of(lastTaken) == second);
    assert(weapon == lastTaken && cg->weaponSelect == lastTaken && loudness == 1.0f / lastTaken);
    assert(cl_demoControl.targetTime == server && cl_demoControl.clockStarted && !cl_demoControl.pendingSteps);
    assert(cl->oldFrameServerTime == cl->snap.serverTime && !cl->newSnapshots);
    assert(cl_demoSeekStage == DEMO_SEEK_NONE && !cl_demoControl.seeking && CL_DemoPosition() == time);
}

static void jump(int time, int lands)
{
    const int before = shadowsAfresh;

    assert(CL_DemoSeek(time));
    frames();
    at(lands);
    assert(shadowsAfresh == before + 1);
}

static void begin(int messages, demoStop_t stop)
{
    CL_DemoSeekReset();
    memset(clientConnections, 0, sizeof(clientConnections));
    cl_demoControl = (demoControl_t){ .cameraMode = 2, .followClientNum = 5 };
    last = messages;
    clientConnections[0].demoplaying = 1;
    clientConnections[0].demofile = 3;
    CL_DemoOpened("demos/made up.dm_1");
    file = lastTaken = disconnectAt = printed = 0;
    strcpy(dvarValue, "mine");

    map_parts[0] = (demoPart_t){ .offset = 0, .start = 0, .end = (FIRST_PART - 2) * SNAP_MSEC, .serverTime = FIRST_SERVER_TIME };
    map_parts[1] = (demoPart_t){ .offset = FIRST_PART * 100, .start = map_parts[0].end, .end = LENGTH, .serverTime = SECOND_SERVER_TIME };
    if (messages <= FIRST_PART + 2)
        map_parts[0].end = ((messages < FIRST_PART ? messages : FIRST_PART) - 2) * SNAP_MSEC;
    facts = (demoFacts_t){ .parts = map_parts, .partCount = messages > FIRST_PART + 2 ? 2 : 1, .rounds = rounds,
                           .stop = stop, .stopOffset = messages * 100 };
    if (messages > FIRST_PART + 2)
        map_parts[1].end = map_parts[1].start + (messages - FIRST_PART - 2) * SNAP_MSEC;

    /* As playback starts: the first message, then the first snapshot. */
    CL_ReadDemoMessage();
    CL_ReadDemoMessage();
    clientConnections[0].state = CA_ACTIVE;
    clients[0].newSnapshots = 0;
    clients[0].serverTime = FIRST_SERVER_TIME;
    cg->time = FIRST_SERVER_TIME;
    take();
}

int main(void)
{
    int reads, before;

    /* Forward: every snapshot is taken, the last seconds frame by frame, and pause stays as it was. */
    begin(MESSAGES, DEMO_STOP_END);
    CL_DemoControlStart();
    cl_demoControl.paused = 1;
    processed = stepped = quietSteps = healthSteps = 0;
    jump(50020, 50020);
    assert(healthSteps == stepped + quietSteps);
    /* From thirty to five seconds before the target the players' legs move, without effects. */
    assert(quietSteps >= 500 && quietSteps <= 502);
    assert(processed > 380 && processed <= 401 && stepped >= EFFECTS_MSEC / STEP_MSEC && stepped <= (EFFECTS_MSEC + SNAP_MSEC) / STEP_MSEC + 2);
    assert(maps == 1 && !fogs && cl_demoControl.paused && !strcmp(dvarValue, "changed by the server"));
    reads = file;
    jump(50020, 50020); /* where it is already */
    assert(file == reads);
    jump(50040, 50040);
    /* A second on from there: frames all the way, and no other. */
    processed = quietSteps = 0;
    jump(51000, 51000);
    assert(!processed && !quietSteps);

    /* Back: the same map in place, with the fog read again, ambience once, and the camera left alone. */
    ambients = musics = freed = 0;
    jump(12345, 12345);
    assert(maps == 1 && fogs == 1 && codinfos == 1 && ambients == 1 && freed == 1024 && !colours && !musics);
    assert(cl_demoControl.cameraMode == 2 && cl_demoControl.followClientNum == 5 && cl_demoControl.paused);
    jump(1000, 1000);
    assert(!strcmp(dvarValue, "mine")); /* a setting the server changes later */
    jump(20000, 20000);
    assert(!strcmp(dvarValue, "changed by the server"));
    for (int i = 0; i < 20; ++i)
        jump(i & 1 ? 25000 : 24000 - i, i & 1 ? 25000 : 24000 - i);
    assert(maps == 1);

    /* The other map, both ways, and its own start. */
    jump(70000, 70000);
    assert(maps == 2 && part_of(lastTaken));
    jump(65000, 65000);
    assert(maps == 2);
    jump(5000, 5000);
    assert(maps == 3 && !part_of(lastTaken) && !strcmp(dvarValue, "changed by the server"));

    /* Before the start and past the end. */
    jump(-100, 0);
    jump(INT_MAX, LENGTH - 1);
    assert(!CL_DemoAtEnd() || file == MESSAGES * 100);

    /* The end is held, with nothing said about it, and a jump back works from there. */
    clients[0].serverTime = clients[0].snap.serverTime;
    printed = 0;
    assert(CL_DemoHoldAtEnd() && CL_DemoHoldAtEnd() && cl_demoControl.ended && !printed);
    assert(clients[0].serverTime == clients[0].snap.serverTime - 1);
    jump(100, 100);
    assert(!cl_demoControl.ended && !CL_DemoHoldAtEnd());

    /* Music that loops starts once at the end, and none that was stopped on the way; it plays from 14950 to 49950. */
    musics = 0;
    jump(9000, 9000);
    assert(!musics);
    CL_DemoSeek(20000);
    CL_DemoSeekFrame();
    assert(musics == 1);
    jump(21000, 21000); /* on from there: it plays all the time */
    assert(musics == 2);
    jump(55000, 55000);
    assert(musics == 2);
    jump(40000, 40000);
    assert(musics == 3);

    /* Places kept on the way, here every second: back reads the snapshots of one second and then the frames, with
     * the setting, the music, the loudness and the weapon of that moment. Without room for one it is the start. */
    for (int room = 1; room >= 0; --room) {
        begin(MESSAGES, DEMO_STOP_END);
        jump(100, 100);
        assert(seek.places.spacing == PLACES_MSEC && seek.places.limit > 16 << 20);
        seek.places.spacing = 1000;
        seek.places.limit = room ? seek.places.limit : 1;
        jump(59000, 59000);
        assert(room ? seek.places.count > 50 : !seek.places.count);
        for (int time = 58000; time > 40000; time -= 700) {
            processed = 0;
            strcpy(dvarValue, "changed by the server");
            musics = 0;
            jump(time, time);
            assert(room ? processed <= 1000 / SNAP_MSEC * 2 + 2 : processed > 150);
            assert(!strcmp(dvarValue, "changed by the server") && musics == (time < 49950));
        }
        jump(4000, 4000);
        assert(!strcmp(dvarValue, "mine"));
        jump(59500, 59500);
        jump(70000, 70000); /* the other map has none of them */
        assert(!seek.places.count);
        jump(50000, 50000);
        assert(maps && !strcmp(dvarValue, "changed by the server"));
    }
    begin(MESSAGES, DEMO_STOP_END);
    CL_DemoControlStart();

    /* Rounds. */
    facts.roundCount = 3;
    rounds[0].start = 0, rounds[1].start = 10000, rounds[2].start = 65000;
    jump(500, 500);
    assert(CL_DemoSeekRound(1)), frames(), at(10000);
    assert(CL_DemoSeekRound(1)), frames(), at(65000);
    assert(!CL_DemoSeekRound(1));
    assert(CL_DemoSeekRound(0)), frames(), at(10000);
    jump(15000, 15000);
    assert(CL_DemoSeekRound(0)), frames(), at(10000);
    assert(CL_DemoSeekRound(0)), frames(), at(0);

    /* A long jump lives in slices; Escape stops it where it is, and the next jump is right again. */
    clock_step = 1;
    before = clock_ms;
    CL_DemoSeek(50000);
    CL_DemoSeekFrame();
    assert(cl_demoControl.seeking && clock_ms - before >= FIRST_SLICE_MSEC && clock_ms - before < FIRST_SLICE_MSEC + 50);
    CL_DemoSeekFrame();
    assert(cl_demoControl.seeking && CL_DemoSeekCancel() && !CL_DemoSeekCancel());
    assert(cl_demoSeekStage == DEMO_SEEK_NONE && cg->snap && cl_demoControl.targetTime == clients[0].serverTime);
    assert(CL_DemoPosition() > 10000 && CL_DemoPosition() < 45000);
    jump(3000, 3000);
    assert(frames() == 0);
    clock_step = 0;

    /* A display change starts the game module again: the kept place is gone, so the map is read from its start. */
    before = maps;
    CL_DemoNewGame();
    jump(2000, 2000);
    assert(maps == before + 1);
    jump(1000, 1000);
    assert(maps == before + 1);

    /* A damaged and a cut recording end at the last good moment, with one line. */
    for (int cut = 0; cut < 2; ++cut) {
        begin(700, cut ? DEMO_STOP_CUT : DEMO_STOP_DAMAGED);
        jump(60000, 698 * SNAP_MSEC - 1);
        printed = 0;
        assert(CL_DemoHoldAtEnd() && CL_DemoHoldAtEnd() && printed == 1 && strstr(lastLine, "any further"));
        jump(20000, 20000);
    }

    /* The list of a very long recording stops at its own limit, the recording does not: playback goes on past it
     * and is held at the real end, with nothing said. */
    begin(MESSAGES, DEMO_STOP_LIMIT);
    facts.partCount = 1;
    facts.stopOffset = 700 * 100;
    map_parts[0].end = 698 * SNAP_MSEC;
    jump(INT_MAX, 698 * SNAP_MSEC - 1);
    printed = headsRead = 0;
    while (file < MESSAGES * 100) {
        assert(!CL_DemoHoldAtEnd());
        CL_ReadDemoMessage();
        clients[0].serverTime = clients[0].snap.serverTime;
    }
    assert(CL_DemoHoldAtEnd() && file == MESSAGES * 100 && headsRead && !printed);

    /* The same before the list is there. */
    begin(MESSAGES, DEMO_STOP_END);
    CL_DemoControlStart();
    file = MESSAGES * 100;
    factReads = 0;
    clock_ms += 1000;
    clock_reads = 10;
    assert(CL_DemoHoldAtEnd() && !CL_DemoFacts());
    clock_reads = 0;

    /* Starting at a time: only a whole number inside the recording counts. */
    begin(MESSAGES, DEMO_STOP_END);
    clientConnections[0].state = CA_PRIMED;
    static const char *const others[] = { "", "-5", "+5", " 5", "12x", "1.5", "abc", "99999999", "99999999999999999999" };
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); ++i) {
        CL_DemoStartAt(others[i]);
        assert(!cl_demoControl.seeking && !cl_demoControl.active);
    }
    assert(!printed);
    CL_DemoStartAt("30000");
    frames();
    at(30000);
    assert(!cl_demoControl.paused);

    /* The second map holds only its game state, or one snapshot: nothing there can be shown. */
    begin(FIRST_PART + 1, DEMO_STOP_CUT);
    jump(INT_MAX, (FIRST_PART - 2) * SNAP_MSEC - 1);

    /* The recording stopped while that map loaded: playback ends on the last picture of the map before it. */
    for (int snapshots = 0; snapshots < 2; ++snapshots) {
        begin(FIRST_PART + 1 + snapshots, snapshots ? DEMO_STOP_END : DEMO_STOP_CUT);
        facts.partCount = 2;
        map_parts[1].end = map_parts[1].start;
        jump(INT_MAX, (FIRST_PART - 2) * SNAP_MSEC - 1);
        while (!CL_DemoHoldAtEnd())
            CL_ReadDemoMessage();
        assert(file == FIRST_PART * 100 && clientConnections[0].state == CA_ACTIVE && cl_demoControl.ended);
        assert(clients[0].serverTime == time_of(FIRST_PART - 1) - 1);
        jump(20000, 20000);
        assert(!cl_demoControl.ended);
    }

    /* The server's goodbye is the end of the recording. */
    begin(MESSAGES, DEMO_STOP_END);
    disconnectAt = 900;
    CL_DemoSeek(55000);
    frames();
    assert(clientConnections[0].state == CA_ACTIVE && clients[0].snap.messageNum == 899 && clients[0].serverTime == time_of(899) - 1);
    CL_ReadDemoMessage(); /* playback goes on to the goodbye once more */
    assert(CL_DemoHoldAtEnd());
    jump(40000, 40000);

    /* The bar has gone again before the list was complete: the reading goes on. */
    begin(MESSAGES, DEMO_STOP_END);
    factReads = 0;
    clock_reads = 10;
    barShown = 1;
    CL_DemoFactsFrame();
    barShown = 0;
    assert(!CL_DemoFacts());
    for (int i = 0; i < 40; ++i)
        CL_DemoFactsFrame();
    assert(CL_DemoFacts() && !cl_demoControl.active);
    clock_reads = 0;

    /* Straight playback accumulated a different phase before this stretch (weapon changes, scope
     * and per-frame rounding). A jump back skips twenty seconds of frames. The phase must still
     * agree both at a sample and in between, and must not carry over to a different map. */
    begin(MESSAGES, DEMO_STOP_END);
    for (int i = 1; i < 1100; ++i) {
        cg->time = clients[0].serverTime = time_of(i);
        cg->weapIdleTime = 1731 + cg->time - FIRST_SERVER_TIME;
        CL_ReadDemoMessage();
        take();
    }
    jump(50000, 50000);
    check_idle(51731);
    jump(43217, 43217);
    check_idle(44948);
    jump(70000, 70000);
    assert(cg->weapIdleTime == SECOND_SERVER_TIME + 70000 - map_parts[1].start);

    /* Untouched playback and a timedemo hold nothing and jump nowhere. */
    begin(MESSAGES, DEMO_STOP_END);
    CL_DemoFactsFrame();
    file = MESSAGES * 100;
    assert(!CL_DemoHoldAtEnd() && !CL_DemoFacts() && !cl_demoControl.active);
    clientConnections[0].isTimeDemo = 1;
    assert(!CL_DemoSeek(1000) && !cl_demoControl.active);
    clientConnections[0].isTimeDemo = clientConnections[0].demoplaying = 0;
    assert(!CL_DemoSeek(1000) && !CL_DemoSeekRound(1) && !CL_DemoSeekCancel());

    CL_DemoSeekReset();
    assert(!factsOpen && !files);
    puts("jumping in a recording: ok");
    return 0;
}
