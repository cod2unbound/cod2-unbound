/* A player is killed and sees it again through the killer's eyes. The server keeps every frame; the dead player's client
 * gets the past as if it were now. Everything between the script's four values and the client's picture is the game's.
 *
 * A frame is 50 ms. The killer (0) and a third player (2) walk ten units in each, the victim (1) too until the kill;
 * a grenade (100) flies from frame 30 on; the kill's own entity (200) lives for one frame. */
#include "PC/server_mp/sv_snapshot_mp.c"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void SpectatorClientEndFrame(gentity_t *ent);
extern void CL_ParseSnapshot(msg_t *msg);
extern int MSG_ReadByte(msg_t *msg);
extern void CG_SetFrameInterpolation(void);
extern void CG_PredictPlayerState(void);
cg_t cgArray[1];
static centity_t observed[4];
centity_t *cg_entities = observed;
static WeaponDef rifle;
WeaponDef *BG_GetWeaponDef(int index) { assert(index == 7); return &rifle; }
void BG_EvaluateTrajectory(const trajectory_t *tr, int time, vec_t *out)
{
    (void)time;
    assert(tr->trType == TR_STATIONARY);
    memcpy(out, tr->trBase, sizeof(vec3_t));
}
void BG_PlayerStateToEntityState(playerState_t *ps, entityState_t *es, int snap, int handler)
{
    assert(ps->clientNum == es->number && !snap && !handler);
    memcpy(es->pos.trBase, ps->origin, sizeof(vec3_t));
}

enum { KILLER, VICTIM, THIRD, LATE, GRENADE = 100, KILL = 200, ENTITIES = 201, THROWN = 30, KILLED = 60, SEEN_AGAIN = 80 };

server_t sv;
serverStatic_t svs;
void *imp_sv = &sv, *imp_svs = &svs;
static dvar_t maxclients, fps, none;
const dvar_t *sv_maxclients = &maxclients, *sv_fps = &fps, *sv_maxRate = &none, *sv_padPackets = &none;
byte *sv_maxclients_dvar = (byte *)&sv_maxclients, *sv_fps_dvar = (byte *)&sv_fps;
byte *sv_maxRate_dvar = (byte *)&sv_maxRate, *sv_padPackets_dvar = (byte *)&sv_padPackets;
const dvar_t *cl_shownet = &none, *cl_shownuments = &none;
level_locals_t level;
gentity_t g_entities[1024];
#define entities g_entities
static gclient_t clients[4];
static clientActive_t active;
static clientConnection_t connection;
void *cl = &active;
static byte *connectionPointer = (byte *)&connection;
byte **clc_ptr = &connectionPointer;
static clientStatic_t station;
static byte *stationPointer = (byte *)&station;
byte **cls_ptr = &stationPointer;
static unsigned char visible[1] = {0xff};
static int frame;

enum { INTERVALS = 60, SAMPLES = SEEN_AGAIN + INTERVALS + 1 };
static struct { int size; byte *data; } recording[SAMPLES];
static int recordingPackets;

/* The parts of the server around it. */
byte *SV_GentityNum(int number) { return (byte *)&entities[number]; }
byte *SV_SvEntityForGentity(byte *ent) { return (byte *)&sv.svEntities[(gentity_t *)ent - entities]; }
clientState_t *G_GetClientState(int number) { return &clients[number].sess.cs; }
playerState_t *SV_GameClientNum(int number) { return &clients[number].ps; }
int G_GetClientArchiveTime(int number) { return clients[number].sess.archiveTime; }
void G_SetClientArchiveTime(int number, int time) { clients[number].sess.archiveTime = time; }
float G_GetFogOpaqueDistSqrd(void) { return 3.4028234663852886e+38f; }
int CM_PointLeafnum(byte *point) { (void)point; return 0; }
int CM_LeafCluster(int leaf) { (void)leaf; return 0; }
byte *CM_ClusterPVS(int cluster) { (void)cluster; return visible; }
int CM_BoxLeafnums(byte *mins, byte *maxs, int *list, int size, int *last) { (void)mins; (void)maxs; (void)size; *list = *last = 0; return 1; }
void HudElem_UpdateClient(gclient_t *client, int number, byte which) { (void)client; (void)number; (void)which; }
void StopFollowing(gentity_t *ent) { ent->client->ps.clientNum = (int)(ent - entities); ent->client->ps.origin[0] = -999; }
void LastMinute_Snapshot(int ping, int measured) { (void)ping; (void)measured; }
void MatchSummary_Snapshot(int ping, int measured, int ended) { (void)ping; (void)measured; (void)ended; }
void Cmd_FollowCycle_f(gentity_t *ent, int step) { (void)ent; (void)step; abort(); }
unsigned int kbitmask[33];
/* Two of them nest: reading a kept frame needs the one it builds on. */
static byte buffers[4][0x20000];
static int buffersUsed;
void LargeLocal_LargeLocal(byte *local, int size) { assert(size <= 0x20000 && buffersUsed < 4); *(int *)local = buffersUsed++; }
void *LargeLocal_GetBuf(const LargeLocal *local) { return buffers[*(const int *)local]; }
void ZN10LargeLocalD1Ev(byte *local) { (void)local; --buffersUsed; }

static int Time(int f) { return 1000 + 50 * f; }
static float Place(int player, int f) { return 1000.0f * player + 10.0f * f; }

static void Show(int number, int type, float x)
{
    gentity_t *ent = &entities[number];
    ent->s.number = number;
    ent->s.eType = type;
    ent->s.pos.trBase[0] = ent->r.currentOrigin[0] = x;
    ent->r.linked = 1;
    sv.svEntities[number].numClusters = 1;
}

static void Join(int player)
{
    gclient_t *client = &clients[player];
    memset(client, 0, sizeof(*client));
    entities[player].client = client;
    svs.clients[player].state = 4;
    svs.clients[player].bIsTestClient = player == KILLER;
    *(void **)&svs.clients[player].gentity = &entities[player];
    client->sess.connected = CON_CONNECTED;
    client->sess.sessionState = SESS_STATE_PLAYING;
    client->sess.cs.clientIndex = client->ps.clientNum = player;
    client->sess.cs.team = player == KILLER ? TEAM_AXIS : TEAM_ALLIES;
    client->sess.forceSpectatorClient = client->spectatorClient = -1;
    snprintf(client->sess.cs.name, sizeof(client->sess.cs.name), "player%d", player);
}

static void Setup(void)
{
    for (int i = 1; i <= 32; ++i)
        kbitmask[i] = kbitmask[i - 1] << 1 | 1;
    maxclients.current.integer = 4;
    fps.current.integer = 20;
    svs.clients = calloc(4, sizeof(client_t));
    svs.numSnapshotEntities = 4 << 11;
    svs.numSnapshotClients = 4 * 4 * 32;
    svs.snapshotEntities = calloc(svs.numSnapshotEntities, sizeof(entityState_t));
    *(void **)&svs.snapshotClients = calloc(svs.numSnapshotClients, sizeof(clientState_t));
    svs.archiveEnabled = 1;
    *(void **)&svs.archivedSnapshotFrames = calloc(1200, sizeof(archivedSnapshot_t));
    svs.archivedSnapshotBuffer = calloc(1, 0x2000000);
    *(void **)&svs.cachedSnapshotFrames = calloc(512, sizeof(cachedSnapshot_t));
    *(void **)&svs.cachedSnapshotEntities = calloc(0x4000, sizeof(archivedEntity_t));
    *(void **)&svs.cachedSnapshotClients = calloc(4096, sizeof(cachedClient_t));
    sv.state = 2;
    sv.num_entities = ENTITIES;
    level.clients = clients;
    level.gentities = entities;
    level.maxclients = 4;
    for (int i = 0; i < 1024; ++i)
        sv.svEntities[i].baseline.s.number = active.entityBaselines[i].number = i;
    for (int i = 0; i < 3; ++i)
        Join(i);
}

/* What the game does in a frame. */
static void Play(void)
{
    svs.time = level.time = Time(frame);
    for (int i = 0; i < 4; ++i) {
        gclient_t *client = &clients[i];
        if (svs.clients[i].state != 4)
            continue;
        if (client->sess.sessionState != SESS_STATE_PLAYING) {
            SpectatorClientEndFrame(&entities[i]);
            entities[i].r.linked = 0;
            continue;
        }
        client->ps.commandTime = svs.time;
        client->ps.pm_flags = 0x03800000; /* playing, so others can watch; and what lets a watcher switch, to be taken away */
        client->ps.origin[0] = Place(i, frame);
        client->ps.weapon = 7 + i;
        client->ps.stats[0] = i == VICTIM && frame >= KILLED ? 0 : 100;
        client->sess.score = client->sess.cs.modelindex = i == KILLER ? frame >= KILLED : 0;
        Show(i, 1, Place(i, frame));
    }
    if (frame == THROWN) {
        Show(GRENADE, 4, 500);
        entities[GRENADE].s.pos.trType = TR_GRAVITY;
        entities[GRENADE].s.pos.trTime = svs.time;
        entities[GRENADE].s.pos.trDelta[0] = 300;
    }
    if (frame == KILLED) {
        Show(KILL, 20, 0);
        entities[KILL].r.svFlags = 8; /* to everyone */
        entities[KILL].s.otherEntityNum = VICTIM;
        entities[KILL].s.attackerEntityNum = KILLER;
    } else {
        entities[KILL].r.linked = 0;
    }
}

/* The victim's client asks for its snapshot and reads it. */
static clSnapshot_t *Receive(void)
{
    static byte data[0x20000];
    client_t *client = &svs.clients[VICTIM];
    msg_t msg;
    client->netchan.outgoingSequence = connection.serverMessageSequence = frame + 1;
    client->deltaMessage = frame > 3 ? frame - 1 : 0; /* a hundred milliseconds of road */
    SV_BuildClientSnapshotLocal(client);
    MSG_Init(&msg, data, sizeof(data));
    SV_WriteSnapshotToClientLocal(client, &msg);
    assert(!msg.overflowed);
    if (recordingPackets) {
        assert(frame < SAMPLES);
        recording[frame].size = msg.cursize;
        recording[frame].data = malloc(msg.cursize);
        memcpy(recording[frame].data, data, msg.cursize);
        return NULL;
    }
    msg.readcount = msg.bit = 0;
    assert(MSG_ReadByte(&msg) == SV_SVC_SNAPSHOT);
    CL_ParseSnapshot(&msg);
    assert(msg.readcount == msg.cursize && active.snap.valid && active.snap.serverTime == svs.time);
    return &active.snap;
}

static entityState_t *Sees(const clSnapshot_t *snap, int number)
{
    for (int i = 0; i < snap->numEntities; ++i) {
        entityState_t *ent = &active.parseEntities[(snap->parseEntitiesNum + i) & 0x7ff];
        if (ent->number == number)
            return ent;
    }
    return NULL;
}

static clientState_t *Knows(const clSnapshot_t *snap, int player)
{
    for (int i = 0; i < snap->numClients; ++i) {
        clientState_t *client = &active.parseClients[(snap->parseClientsNum + i) & 0x7ff];
        if (client->clientIndex == player)
            return client;
    }
    return NULL;
}

/* The whole picture is that of an earlier frame, with its times moved to now. */
static void Past(const clSnapshot_t *snap, int then)
{
    int moved = Time(frame) - Time(then);
    entityState_t *ent;
    assert(snap->ps.clientNum == KILLER && snap->ps.weapon == 7 && snap->ps.stats[0] == 100);
    assert(snap->ps.origin[0] == Place(KILLER, then));
    assert(snap->ps.commandTime == Time(then) + moved && snap->ps.deltaTime == moved);
    assert((snap->ps.pm_flags & 0x00400000) && !(snap->ps.pm_flags & 0x03000000)); /* watching, with no way to change it */
    assert(!Sees(snap, KILLER)); /* from inside */
    ent = Sees(snap, VICTIM); /* the player sees themself, until they began to watch */
    assert(!ent == (then >= SEEN_AGAIN) && (!ent || ent->pos.trBase[0] == Place(VICTIM, then)));
    ent = Sees(snap, THIRD);
    assert(ent && ent->pos.trBase[0] == Place(THIRD, then));
    ent = Sees(snap, GRENADE);
    assert(!ent == (then < THROWN));
    if (ent) /* as long in the air as it was then */
        assert(snap->serverTime - ent->pos.trTime == Time(then) - Time(THROWN) && ent->pos.trDelta[0] == 300);
    ent = Sees(snap, KILL);
    assert(!ent == (then != KILLED));
    if (ent)
        assert(ent->otherEntityNum == VICTIM && ent->attackerEntityNum == KILLER);
    assert(Knows(snap, KILLER) && Knows(snap, KILLER)->modelindex == (then >= KILLED));
    assert(!strcmp(Knows(snap, VICTIM)->name, "player1"));
}

static void Now(const clSnapshot_t *snap)
{
    assert(snap->ps.clientNum == VICTIM && snap->ps.origin[0] == Place(VICTIM, frame) && !snap->ps.deltaTime);
    assert(!Sees(snap, VICTIM) && Sees(snap, KILLER)->pos.trBase[0] == Place(KILLER, frame));
}

/* A frame: the game, the victim's snapshot, and into the archive, in the server's order. */
static const clSnapshot_t *Frame(void)
{
    const clSnapshot_t *snap;
    Play();
    snap = Receive();
    SV_ArchiveSnapshot();
    return snap;
}

/* What a game type's script sets for its killcam. */
static void Watch(int player, int milliseconds)
{
    clients[VICTIM].sess.sessionState = SESS_STATE_SPECTATOR;
    clients[VICTIM].sess.forceSpectatorClient = player;
    clients[VICTIM].sess.archiveTime = milliseconds;
}

static void TwoSecondsBack(void)
{
    Setup();
    for (; frame < SEEN_AGAIN; ++frame) {
        Now(Frame());
    }
    Watch(KILLER, 2000);
    float last = 0;
    for (; frame < SEEN_AGAIN + 60; ++frame) {
        const clSnapshot_t *snap = Frame();
        Past(snap, frame - 40);
        assert(frame == SEEN_AGAIN || snap->ps.origin[0] == last + 10); /* it moves in every frame */
        last = snap->ps.origin[0];
    }
    Watch(-1, 0);
    clients[VICTIM].sess.sessionState = SESS_STATE_PLAYING;
    memset(&clients[VICTIM].ps, 0, sizeof(playerState_t));
    clients[VICTIM].ps.clientNum = VICTIM;
    Now(Frame());
}

static void LongerThanTheGame(void)
{
    Setup();
    for (; frame < SEEN_AGAIN; ++frame)
        Frame();
    Watch(KILLER, 60000);
    for (int i = 0; i < 20; ++i, ++frame) {
        Past(Frame(), i); /* from the first frame there is */
        assert(clients[VICTIM].sess.archiveTime == 50 * SEEN_AGAIN);
    }
}

static void JoinedLater(void)
{
    /* The one to watch wasn't there yet: it begins where they came in. */
    Setup();
    for (; frame < SEEN_AGAIN; ++frame) {
        if (frame == 70)
            Join(LATE);
        Frame();
    }
    Watch(LATE, 2000);
    for (int i = 0; i < 20; ++i, ++frame) {
        const clSnapshot_t *snap = Frame();
        assert(snap->ps.clientNum == LATE && snap->ps.origin[0] == Place(LATE, 70 + i));
        assert(clients[VICTIM].sess.archiveTime == 500);
    }
}

static void KillerLeft(void)
{
    /* They leave during the killcam: it goes on, and nobody is watched when the archive ends too. */
    Setup();
    for (; frame < SEEN_AGAIN; ++frame)
        Frame();
    Watch(KILLER, 2000);
    svs.clients[KILLER].state = 0;
    entities[KILLER].r.linked = 0;
    clients[KILLER].sess.connected = CON_DISCONNECTED;
    for (; frame < SEEN_AGAIN + 40; ++frame)
        Past(Frame(), frame - 40);
    const clSnapshot_t *snap = Frame();
    assert(clients[VICTIM].sess.forceSpectatorClient == -1 && clients[VICTIM].spectatorClient == -1);
    assert(!clients[VICTIM].sess.archiveTime);
    assert(snap->ps.clientNum == VICTIM && !Knows(snap, KILLER) && Sees(snap, THIRD)->pos.trBase[0] == Place(THIRD, frame));
}

/* Keep the actual delta packets, then run the client separately with five
 * display samples per server tick. A moving snapshot alone is insufficient:
 * freezing between snapshots must fail the same check. */
static void Motion(int replay)
{
    static snapshot_t pictures[2];
    cg_t *view = &cgArray[0];
    int moved = 0, sampled = 0;
    float last = 0;

    Setup();
    recordingPackets = 1;
    for (frame = 0; frame < SAMPLES; ++frame) {
        if (frame == SEEN_AGAIN) {
            Watch(replay ? KILLER : -1, replay ? 2000 : 0);
            if (!replay) clients[VICTIM].spectatorClient = KILLER;
        }
        Frame();
    }
    recordingPackets = 0;
    for (frame = 0; frame < SAMPLES; ++frame) {
        msg_t msg;
        connection.serverMessageSequence = frame + 1;
        MSG_Init(&msg, recording[frame].data, recording[frame].size);
        msg.cursize = recording[frame].size;
        assert(MSG_ReadByte(&msg) == SV_SVC_SNAPSHOT);
        CL_ParseSnapshot(&msg);
        assert(!msg.overflowed && msg.readcount == msg.cursize);
        assert(active.snap.valid && active.snap.serverTime == Time(frame));
        free(recording[frame].data);
        if (frame < SEEN_AGAIN) continue;

        if (replay) Past(&active.snap, frame - 40);
        else {
            assert(active.snap.ps.clientNum == KILLER && (active.snap.ps.pm_flags & 0x00400000));
            assert(!active.snap.ps.deltaTime && active.snap.ps.origin[0] == Place(KILLER, frame));
        }
        snapshot_t *current = &pictures[frame & 1];
        current->ps = active.snap.ps;
        current->serverTime = active.snap.serverTime;
        if (frame == SEEN_AGAIN) {
            last = current->ps.origin[0];
            continue;
        }
        view->snap = &pictures[(frame - 1) & 1];
        view->nextSnap = current;
        for (int step = 10; step <= 50; step += 10) {
            view->time = view->snap->serverTime + step;
            CG_SetFrameInterpolation();
            CG_PredictPlayerState();
            float x = observed[KILLER].lerpOrigin[0];
            assert(x == view->predictedPlayerState.origin[0]);
            assert(isfinite(x) && x >= last && x <= current->ps.origin[0]);
            moved += x > last;
            ++sampled;
            last = x;
        }
    }
    fprintf(stderr, "%s: movement in %d of %d client frames\n", replay ? "killcam" : "follow", moved, sampled);
    assert(sampled == 5 * INTERVALS && moved * 100 >= 97 * sampled);
}

static void FollowMotion(void) { Motion(0); }
static void KillcamMotion(void) { Motion(1); }

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"two-seconds-back", TwoSecondsBack}, {"longer-than-the-game", LongerThanTheGame},
        {"joined-later", JoinedLater}, {"killer-left", KillerLeft},
        {"follow-motion", FollowMotion}, {"killcam-motion", KillcamMotion}};
    assert(argc == 2);
    for (unsigned int i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        if (!strcmp(argv[1], cases[i].name)) {
            cases[i].run();
            return 0;
        }
    abort();
}
