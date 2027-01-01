/* Read one or more length-delimited BSPs from stdin in the same host. */
#include "probe.h"
#include "save_worker.h"
#include "collision.h"
#include "trace_counts.h"
#include "live.h"
#include "player.h"
#include "actor_vm.h"
#include "vehicle.h"
#include <stdarg.h>

extern void Com_LoadBsp(const char *);
extern const dheader_t *Com_GetBsp(int *, unsigned int *);
extern void CM_LoadMapFromBsp(const char *, int);
extern int CM_BoxTrace(trace_t *, const vec_t *, const vec_t *, const vec_t *,
                       const vec_t *, clipHandle_t, int);

clipMap_t cm;
void *imp_cm = &cm;
extern void Com_UnloadBsp(void);
static SpHost host;
static TraceThreadInfo traces;
static int length, navigation;
static byte scratch[32 << 20] __attribute__((aligned(16)));
static size_t used;

void Com_Error(errorParm_t code, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(2);
}

void Com_Printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

int FS_FOpenFileRead(const char *name, int *handle, int unique)
{
    *handle = 1;
    return length;
}
int FS_Read(void *buf, int size, int handle)
{
    int n = (int)fread(buf, 1, size, stdin);
    if (navigation && !NavHeader(buf, n))
        Com_Error(ERR_DROP, "Invalid path directory");
    return n;
}
void FS_FCloseFile(fileHandle_t handle) {}
void Com_Memset(void *dst, int c, int size) { memset(dst, c, size); }
void Com_Memcpy(void *dst, const void *src, int size) { memcpy(dst, src, size); }
void *Z_MallocGarbageInternal(int size)
{
    void *p = size >= 0 ? calloc(1, size ? size : 1) : NULL;
    if (!p)
        Com_Error(ERR_DROP, "Cannot allocate map storage");
    return p;
}
void Z_FreeInternal(void *ptr) { free(ptr); }
void *CM_Hunk_Alloc(int size, const char *name, int type)
{
    void *p = size >= 0 ? SpAlloc(&host, size) : NULL;
    if (!p)
        Com_Error(ERR_DROP, "Cannot allocate collision storage");
    return p;
}
void *CM_Hunk_AllocateTempMemoryHigh(int size, const char *name) { return CM_Hunk_Alloc(size, name, 0); }
void CM_Hunk_CheckTempMemoryClear(void) {}
void CM_Hunk_CheckTempMemoryHighClear(void) {}
void CM_Hunk_ClearTempMemory(void) {}
void CM_Hunk_ClearTempMemoryHigh(void) {}
void TempMemoryReset(void) { used = 0; }
char *TempMalloc(int size)
{
    if ((size_t)size > sizeof(scratch) - used)
        Com_Error(ERR_DROP, "Map scratch space exhausted");
    used += size;
    return (char *)scratch + used - size;
}
void *Sys_GetValue(int slot)
{
    /* The shared mantle checks format diagnostic text even when the
       probe discards it. One local worker owns the engine's va buffers. */
    static va_info_t strings;
    if (slot == 1) return &strings;
    return slot == 3 ? &traces : NULL;
}

static trace_t Sweep(const vec3_t from, const vec3_t to)
{
    static const vec3_t mins = {-15, -15, 0}, maxs = {15, 15, 72};
    trace_t hit;
    CM_BoxTrace(&hit, from, to, mins, maxs, 0, 0x02810011);
    return hit;
}

static int Ground(vec3_t feet, float drop)
{
    vec3_t end = {feet[0], feet[1], feet[2] - drop};
    trace_t hit = Sweep(feet, end);
    if (hit.startsolid || hit.allsolid || hit.fraction >= 1 || hit.normal[2] < 0.7f)
        return 0;
    feet[2] -= hit.fraction * drop;
    hit = Sweep(feet, feet);
    return !hit.startsolid && !hit.allsolid;
}

/* Walk a short segment only if the capsule fits all the way and can land.
   A step must clear the ceiling as well as the lip. Never snap across pits. */
static int Step(Player *p, float angle)
{
    for (int lift = 0; lift <= 18; lift += 18) {
        vec3_t from = {p->feet[0], p->feet[1], p->feet[2] + lift};
        vec3_t to = {from[0] + 4 * cosf(angle), from[1] + 4 * sinf(angle), from[2]};
        trace_t up = Sweep(p->feet, from), across = Sweep(from, to);
        if (!up.startsolid && up.fraction == 1 && !across.startsolid && across.fraction == 1 &&
            Ground(to, 18 + lift)) {
            memcpy(p->feet, to, sizeof(to));
            return 1;
        }
    }
    return 0;
}

static int Command(Player *p, int key)
{
    const float turn = 3.14159265f / 2;
    if (key == 'j' || key == 'l')
        p->yaw += (key == 'j' ? 1 : -1) * turn / 6;
    const char *keys = "wasd";
    const char *dir = strchr(keys, key);
    if (!dir || !key)
        return 0;
    int steps = 0;
    while (steps < 4 && Step(p, p->yaw + (dir - keys) * turn))
        ++steps;
    return steps;
}

typedef struct { int key, accepted; } Control;

static int Tick(SpHost *h)
{
    Control *c = h->context;
    c->accepted = Command(&h->state.player, c->key);
    return 1;
}

static int Input(Player *player, int key)
{
    Control control = {key, 0};
    host.state.player = *player;
    host.context = &control;
    if (!SpAdvance(&host, SP_TICK_MS, Tick, NULL, NULL))
        Com_Error(ERR_DROP, "Local frame failed");
    host.context = NULL;
    *player = host.state.player;
    return control.accepted;
}

extern void BG_RegisterDvars(void);
static int PlayerTick(SpHost *h)
{
    return SpPlayerStep(h->context);
}
static int Replay(SpWorld *scene, const char *route)
{
    static int initialized;
    if (!initialized) {
        BG_RegisterDvars();
        initialized = 1;
    }
    SpPlayer p;
    SpPlayerInit(&p, scene);
    host.context = &p;
    for (; *route; route++) {
        char key = *route;
        p.input.forward = key == 'w' ? 127 : key == 's' ? -127 : 0;
        p.input.right = key == 'd' ? 127 : key == 'a' ? -127 : 0;
        p.input.buttons = key == 'c' ? 0x200 : key == 'p' ? 0x100 : key == 'x' ? 0x400 : 0;
        p.input.use = key == 'e';
        p.input.yaw += key == 'j' ? 15 : key == 'l' ? -15 : 0;
        if (!SpAdvance(&host, SP_TICK_MS, PlayerTick, NULL, NULL))
            return 3;
        float eye[3];
        SpPlayerEye(&p, eye);
        printf("%u %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %d %d\n",
               host.state.tick, eye[0], eye[1], eye[2], p.ps.velocity[0], p.ps.velocity[1],
               p.ps.velocity[2], p.ps.viewangles[1], p.ps.viewHeightCurrent,
               p.ps.groundEntityNum != 1023, p.ps.pm_flags);
    }
    host.context = NULL;
    return 0;
}

static int RunMap(char **argv)
{
    if (!SpBegin(&host, 32768, 1))
        return 2;
    long bytes = strtol(argv[1], NULL, 10);
    if (bytes < 320 || bytes > (192 << 20))
        return 2;
    length = (int)bytes;
    Player player;
    for (int i = 0; i < 4; ++i) {
        float value = strtof(argv[i+2], NULL);
        if (!isfinite(value) || fabsf(value) > 1000000)
            return 2;
        if (i == 3)
            player.yaw = value * (3.14159265f / 180);
        else
            player.feet[i] = value;
    }
    navigation = !strncmp(argv[6], "nav:", 4);
#ifdef SP_BROWSER
    if (!freopen("/stage", "rb", stdin)) return 2;
    navigation = 1;
#endif
    Com_LoadBsp("campaign");
    const dheader_t *map = Com_GetBsp(NULL, NULL);
    CM_LoadMapFromBsp("campaign", 0);
    traces.box_model = &cm.box_model;
    traces.box_brush = cm.box_brush;
    traces.checkcount.partitions = CM_Hunk_Alloc(cm.partitionCount * sizeof(unsigned short), "partitions", 0);
    traces.checkcount.edges = CM_Hunk_Alloc(cm.edgeCount * sizeof(int), "edges", 0);
    traces.checkcount.verts = CM_Hunk_Alloc(cm.vertCount * sizeof(int), "verts", 0);
    SpClearTraceCounts(&traces.checkcount,&cm);

    SpVehicleGroundProvider(VehicleTerrain);
    SpVehicleContactProvider(CallsVehicleContacts);
    SpVehiclePushProvider(VehiclePush);
#ifdef SP_BROWSER
    extern int SpBrowserOpen(const dheader_t *, int);
    return SpBrowserOpen(map, length);
#endif
    if (!strncmp(argv[6],"walk:maps/",10)) {
        extern int CallsWalk(const void *, size_t, const char *);
        return CallsWalk(map,length,argv[6]+5);
    }
    if (!strncmp(argv[6],"drive:maps/",11)) return SpVehicleDriveProbe(argv[6]+6);
    if (!strcmp(argv[6], "nav:checkpoint")) return SpCheckpointWorker(map, length);
    if (!strncmp(argv[6],"script:maps/",12)) {
        if (!SpCampaignActors(map, length, NavCollision)) return 2;
        SpSetLineTrace(SpLine);
        SpSetMaskedLine(SpLineMask);
        return SpMissionSweepMap(argv[6]+7,SpContactBrush);
    }
    SpWorld scene;
    SpRecord *records = SpAlloc(&host, host.capacity * sizeof(*records));
    if (!records || !SpSpawn(&host) || !SpParse(&host, records, cm.entityString, cm.numEntityChars) ||
        !SpPrepare(&scene, &host, records, ""))
        Com_Error(ERR_DROP, "Cannot parse map entities");
    if (navigation)
        return NavProbe(&scene, map, length, argv[6]+4);
    unsigned checked = 0, clear = 0, supported = 0;
    for (unsigned i = 1; i < host.count; ++i) {
        const char *cls = SpRead(records+i, "classname");
        if (!cls || strcmp(cls, "info_player_start"))
            continue;
        checked++;
        vec3_t low, high, mins = {-15,-15,0}, maxs = {15,15,72};
        memcpy(low, host.entities[i].pose.origin, sizeof(low));
        memcpy(high, low, sizeof(high));
        high[2] += 1;
        low[2] -= 64;
        trace_t trace;
        SpTrace(&scene, &trace, high, low, mins, maxs, 0x02810011);
        if (!trace.startsolid && !trace.allsolid) {
            clear++;
            if (trace.fraction < 1 && trace.normal[2] >= .7f)
                supported++;
        }
    }

    if (!strncmp(argv[6], "tracefrom:", 10)) {
        memcpy(host.entities[0].pose.origin,player.feet,sizeof(player.feet));
        host.entities[0].pose.angles[1] = player.yaw*(180/(float)M_PI);
        return Replay(&scene,argv[6]+10);
    }
    if (!strncmp(argv[6], "trace:", 6))
        return Replay(&scene, argv[6] + 6);
    int show = !strcmp(argv[6], "interactive");
    int grounded = 0, steps = 0, offset = 0;
    float startZ = player.feet[2];
    /* A player start can assume a scripted platform or a different stance.
       Look for static support on the same vertical line. Record any search
       offset so a diagnostic landing never passes as an exact spawn. */
    for (int i = 0; i <= 36 && !grounded; ++i) {
        offset = ((i+1)/2) * (i % 2 ? 8 : -8);
        player.feet[2] = startZ + offset;
        if (Ground(player.feet, 512)) {
            vec3_t rest;
            memcpy(rest, player.feet, sizeof(rest));
            grounded = Ground(rest, 1) && fabsf(rest[2] - player.feet[2]) < .25f;
        }
    }
    if (!grounded) {
        offset = 0;
        player.feet[2] = startZ;
    }
    Player start = player;
    Frame before = Draw(map, &player, show);
    if (show && !grounded)
        return 3;
    if (show) {
        int key;
        while ((key = getchar()) != EOF && key != 'q') {
            steps += Input(&player, key);
            Draw(map, &player, 1);
        }
    } else if (grounded && !strcmp(argv[6], "auto")) {
        /* Try each direction from the same spawn until one is open. */
        for (const char *k = "wasd"; *k && !steps; ++k)
            steps = Input(&player, *k);
    } else if (grounded) {
        for (const char *k = argv[6]; *k; ++k)
            steps += Input(&player, *k);
    }
    host.state.player = player;
    SpFrame *snapshot = SpFreeze(&host);
    if (!snapshot)
        return 2;
    Frame after = Draw(map, &snapshot->state.player, 0);
    printf("{\"ticks\":%u,", snapshot->state.tick);
    free(snapshot);
    printf("\"starts_checked\":%u,\"starts_clear\":%u,\"starts_supported\":%u,", checked, clear, supported);
    float distance = hypotf(player.feet[0] - start.feet[0], player.feet[1] - start.feet[1]);
    printf("\"search_z\":%d,\"landing_z_delta\":%.3f,", offset, start.feet[2] - startZ);
    printf("\"brushes\":%u,\"surfaces\":%d,\"grounded\":%d,\"steps\":%d,"
           "\"distance\":%.3f,\"pixels\":[%d,%d],\"frames\":[%u,%u]}\n",
           cm.numBrushes, map->lumps[7].filelen / 16, grounded, steps, distance,
           before.pixels, after.pixels, before.hash, after.hash);
    return 0;
}


int main(int argc, char **argv)
{
#ifdef SP_BROWSER
    /* Keep the same world alive between calls from the page. */
    return argc == 7 ? RunMap(argv) : 2;
#else
    if (argc == 2 && !strcmp(argv[1], "checkpoint")) return SpCheckpointWorker(NULL, 0);
    if (argc < 7 || (argc - 1) % 6)
        return 2;
    for (int i = 0; i < argc - 1; i += 6) {
        int result = RunMap(argv + i);
        Com_UnloadBsp();
        memset(&cm, 0, sizeof(cm));
        memset(&traces, 0, sizeof(traces));
        TempMemoryReset();
        SpEnd(&host);
        if (result)
            return result;
    }
    return 0;
#endif
}
