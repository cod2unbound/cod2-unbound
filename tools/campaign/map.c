/* One process per BSP. Its only file is a length-delimited stream on stdin. */
#include "probe.h"
#include <stdarg.h>

extern void Com_LoadBsp(const char *);
extern const dheader_t *Com_GetBsp(int *, unsigned int *);
extern void CM_LoadMapFromBsp(const char *, int);
extern int CM_BoxTrace(trace_t *, const vec_t *, const vec_t *, const vec_t *,
                       const vec_t *, clipHandle_t, int);

clipMap_t cm;
void *imp_cm = &cm;
static TraceThreadInfo traces;
static int length;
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
int FS_Read(void *buf, int size, int handle) { return (int)fread(buf, 1, size, stdin); }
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
void *CM_Hunk_Alloc(int size, const char *name, int type) { return Z_MallocGarbageInternal(size); }
void *CM_Hunk_AllocateTempMemoryHigh(int size, const char *name) { return Z_MallocGarbageInternal(size); }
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
void *Sys_GetValue(int slot) { return slot == 3 ? &traces : NULL; }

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

int main(int argc, char **argv)
{
    if (argc != 7)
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
    Com_LoadBsp("campaign");
    const dheader_t *map = Com_GetBsp(NULL, NULL);
    CM_LoadMapFromBsp("campaign", 0);
    traces.box_model = &cm.box_model;
    traces.box_brush = cm.box_brush;
    traces.checkcount.partitions = Z_MallocGarbageInternal(cm.partitionCount * sizeof(unsigned short));
    traces.checkcount.edges = Z_MallocGarbageInternal(cm.edgeCount * sizeof(int));
    traces.checkcount.verts = Z_MallocGarbageInternal(cm.vertCount * sizeof(int));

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
            steps += Command(&player, key);
            Draw(map, &player, 1);
        }
    } else if (grounded && !strcmp(argv[6], "auto")) {
        /* Try each direction from the same spawn until one is open. */
        for (const char *k = "wasd"; *k && !steps; ++k)
            steps = Command(&player, *k);
    } else if (grounded) {
        for (const char *k = argv[6]; *k; ++k)
            steps += Command(&player, *k);
    }
    Frame after = Draw(map, &player, 0);
    float distance = hypotf(player.feet[0] - start.feet[0], player.feet[1] - start.feet[1]);
    printf("{\"search_z\":%d,\"landing_z_delta\":%.3f,", offset, start.feet[2] - startZ);
    printf("\"brushes\":%u,\"surfaces\":%d,\"grounded\":%d,\"steps\":%d,"
           "\"distance\":%.3f,\"pixels\":[%d,%d],\"frames\":[%u,%u]}\n",
           cm.numBrushes, map->lumps[7].filelen / 16, grounded, steps, distance,
           before.pixels, after.pixels, before.hash, after.hash);
    return 0;
}
