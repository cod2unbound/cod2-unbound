/* Every number in a map that is followed as an index, made wrong one at a
 * time. The production loader (com_bsp_load_obj.c), the collision loader, the
 * renderer's loaders and the text parser (whole files) load the map, and the test then follows
 * all they built as the game does. Each case runs in its own process with
 * every allocation of its exact size, so that the sanitizers see a step outside
 * a table. A case either loads, with one console line, or is refused. Maps named
 * on the command line are loaded and followed in the same way; they must load
 * with nothing left out, or with --report each gets a line that says what
 * became of it. */
#include "common_types.h"
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>

extern void Com_LoadBsp(const char *filename);
extern void Com_UnloadBsp(void);
extern void CM_LoadMapFromBsp(const char *name, int usePvs);
extern byte *CM_ClusterPVS(int cluster);
extern int CM_BoxLeafnums(const vec_t *mins, const vec_t *maxs, int *list, int listsize, int *lastLeaf);
extern short int CM_MeshTestInLeaf(const traceWork_t *tw, cLeaf_t *leaf, trace_t *trace);
extern void CM_TraceThroughAabbTree(const traceWork_t *tw, CollisionAabbTree *aabbTree, trace_t *trace);
extern const char *Com_Parse(const char **text);
extern GfxWorld *R_LoadWorldInternal(const char *name);

clipMap_t cm;
void *imp_cm = &cm;
GfxWorld s_world;
struct r_globals_load_t rgl;
refimport_t ri;
static dvar_t zero;
const dvar_t *r_showGroundLit = &zero;
dvar_t *r_rendererInUse = &zero;
static dvar_t *zeroDvar = &zero;
static vidConfig_t video = { .maxTextureSize = 1024 };
void *imp_r_optimizeLightmaps = &zeroDvar;
void *imp_vidConfig = &video;

enum { LOADS = 0, REFUSED = 10, REFUSED_BY_LOADER = 11, WRONG = 12 };
static int printed, leftOut;
static const char *reported;

void Com_Error(errorParm_t code, const char *fmt, ...)
{
    va_list args;

    (void)code;
    va_start(args, fmt);
    if (reported) {
        printf("%s: refused: ", reported);
        vprintf(fmt, args);
        printf("\n");
        fflush(stdout);
    }
    va_end(args);
    fprintf(stderr, "Com_Error: %s\n", fmt);
    _exit(strstr(fmt, "is damaged") ? REFUSED : REFUSED_BY_LOADER);
}
void R_Error(int level, const char *fmt, ...)
{
    (void)level;
    if (reported) {
        printf("%s: refused by the renderer: %s\n", reported, fmt);
        fflush(stdout);
    }
    fprintf(stderr, "R_Error: %s\n", fmt);
    _exit(REFUSED_BY_LOADER);
}
void Com_Printf(const char *fmt, ...)
{
    va_list args;

    if (!strstr(fmt, "%i entries"))
        return;
    va_start(args, fmt);
    (void)va_arg(args, const char *);
    leftOut = va_arg(args, int);
    va_end(args);
    ++printed;
}

static void *exact(int size)
{
    if (size < 0)
        abort();
    return calloc(1, (size_t)size);
}
void *Hunk_AllocInternal(int size) { return exact(size); }
void *Hunk_AllocateTempMemoryInternal(int size) { return exact(size); }
void Hunk_FreeTempMemory(void *p) { free(p); }
void Hunk_ClearTempMemory(void) { }
void *CM_Hunk_Alloc(int size, const char *name, int type) { (void)name; (void)type; return exact(size); }
void *CM_Hunk_AllocateTempMemoryHigh(int size, const char *name) { (void)name; return exact(size); }
void CM_Hunk_CheckTempMemoryClear(void) { }
void CM_Hunk_CheckTempMemoryHighClear(void) { }
void CM_Hunk_ClearTempMemory(void) { }
void CM_Hunk_ClearTempMemoryHigh(void) { }
static char temp[1 << 26];
static int tempUsed;
char *TempMalloc(int size)
{
    char *at = temp + 64 + tempUsed;

    tempUsed += (size + 7) & ~7;
    return tempUsed < (int)sizeof(temp) - 64 ? at : NULL;
}
void TempMemoryReset(void) { tempUsed = 0; }
void *Z_MallocGarbageInternal(int size) { return malloc((size_t)size); }
void Z_FreeInternal(void *p) { free(p); }
unsigned int Com_BlockChecksum(const void *buffer, int length) { (void)buffer; (void)length; return 1; }
void Com_Memset(void *dest, const int value, int count) { memset(dest, value, (size_t)count); }
void Com_Memcpy(void *dest, const void *src, int count) { memcpy(dest, src, (size_t)count); }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, (size_t)size, "%s", src); }
int stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }
char *Com_SkipPath(char *path) { return strrchr(path, '/') ? strrchr(path, '/') + 1 : path; }
void Com_StripExtension(const char *in, char *out) { memmove(out, in, strlen(in) + 1); }
const char *va(const char *fmt, ...) { return fmt; }

/* Every box lies on both sides, so that the whole tree is walked. */
int BoxOnPlaneSide(const vec_t *mins, const vec_t *maxs, const cplane_t *plane)
{
    (void)mins; (void)maxs; (void)plane;
    return 3;
}
void ClearBounds(float *mins, float *maxs) { (void)mins; (void)maxs; }
void AddPointToBounds(const vec_t *v, vec_t *mins, vec_t *maxs) { (void)v; (void)mins; (void)maxs; }
void ExpandBounds(const float *a, const float *b, float *c, float *d) { (void)a; (void)b; (void)c; (void)d; }
void AngleVectors(const vec_t *angles, vec_t *f, vec_t *r, vec_t *u) { (void)angles; (void)r; (void)u; memset(f, 0, 12); }
void PerpendicularVector(const float *plane, vec_t *out) { memcpy(out, plane, 12); }
void Vec3Cross(const float *a, const vec_t *b, vec_t *out) { (void)a; memcpy(out, b, 12); }
float ColorNormalize(const float *in, float *out) { memmove(out, in, 12); return 1; }
const vec_t Vec3Normalize(vec_t *v) { (void)v; return 1; }

struct XModel *R_RegisterModel(const char *name) { (void)name; return NULL; }

static Material material;
MaterialHandle Material_Register(const char *name, int track)
{
    (void)track;
    if (strlen(name) > 63)
        _exit(WRONG);
    return &material;
}
static void convert(void *self, void *out, void *in) { (void)self; memcpy(out, in, 4); }
void *CColorConverter_GetColorConverter(int mode)
{
    static void *table[] = { (void *)convert };
    static void *converter = table;

    (void)mode;
    return &converter;
}
IDirect3DVertexBuffer9 *R_CreateWorldVertexBuffer(GfxWorldVertex *v, int count) { (void)v; (void)count; return NULL; }
GfxImage *Image_Alloc(const char *name, int a, int b, int c) { (void)name; (void)a; (void)b; (void)c; return NULL; }
void Image_Generate2D(GfxImage *i, byte *p, int w, int h, int f) { (void)i; (void)p; (void)w; (void)h; (void)f; }
int MacShader_UseCachePrograms(void) { return 1; }
void R_LoadSun(const char *name, sunflare_t *sun) { (void)name; (void)sun; }
void R_RegisterOutdoorImage(GfxWorld *world) { (void)world; }
void R_PrepareStaticModelLightingCache(GfxWorld *world, int count) { (void)world; (void)count; }
void R_FinishStaticModelLightingCache(GfxWorld *world) { (void)world; }
int R_AllocStaticModels(GfxAabbTree *tree) { return tree->childCount; }
int R_SortGfxAabbTree(GfxWorld *world, GfxAabbTree *tree) { (void)world; return tree->childCount; }
static void printSink(int level, const char *fmt, ...) { (void)level; (void)fmt; }
static void textSink(int when, const char *text) { (void)when; (void)text; }

/* A small sound map. Each list ends exactly at the end of its table. */
typedef struct { int first; short planes, edges; int firstEdge, firstVert; short verts, unused; } occluder_t;
typedef struct { unsigned short material, lightmap; int firstVert; unsigned short verts, indexes; int firstIndex; } surface_t;
typedef struct { float origin[3], half[3]; unsigned short material, children; int first; } aabb_t;
typedef struct { byte check[2], tris, borders; int firstTri, firstBorder; } partition_t;
typedef struct { float plane[12]; int verts[3], edges[3]; } tri_t;
typedef struct { unsigned int high; byte low, trace; unsigned short color; } point_t;
static struct {
    dheader_t header;
    struct { char name[64]; int surface, contents; } materials[2];
    point_t points[2];
    byte colors[2][24];
    float planes[4][4];
    int sides[14][2];
    short brushes[2][2];
    surface_t surfaces[3];
    float verts[6][17];
    unsigned short indexes[12];
    struct { float box[6]; int first, count; } groups[2];
    int groupIndexes[2];
    float portalVerts[8][3];
    occluder_t occluders[2];
    int occluderPlanes[4];
    byte occluderEdges[2][4];
    short occluderIndexes[2];
    int trees[4][3];
    int cells[2][13];
    int portals[2][4];
    int nodes[2][9];
    int leafs[3][9];
    int leafBrushes[3];
    float collisionVerts[4][4];
    float collisionEdges[3][14];
    tri_t tris[2];
    float borders[2][7];
    partition_t partitions[2];
    aabb_t aabbs[4];
    int models[2][12];
    int vis[2 + 2];
    char entities[32];
    char end[4];
} map;

static void set_table(int lump, const void *data, size_t size)
{
    map.header.lumps[lump] = (lump_t){ (int)size, (int)((const char *)data - (const char *)&map) };
}
#define TABLE(lump, name) set_table(lump, map.name, sizeof(map.name))

static void reset(void)
{
    static const char text[] = "{ classname worldspawn\n}\n";
    int i;

    memset(&map, 0, sizeof(map));
    map.header.ident = 0x50534249;
    map.header.version = 4;
    for (i = 0; i < 39; ++i)
        map.header.lumps[i].fileofs = sizeof(dheader_t);
    for (i = 0; i < 2; ++i) {
        strcpy(map.materials[i].name, "stone");
        map.materials[i].contents = 1;
        map.points[i].high = (unsigned)i;
        map.points[i].color = (unsigned short)i;
    }
    for (i = 0; i < 4; ++i) {
        map.planes[i][i % 3] = 1;
        map.occluderPlanes[i] = i;
    }
    map.brushes[0][0] = 6;
    map.brushes[1][0] = 8;
    map.sides[12][0] = 3;
    map.sides[13][0] = 2;
    map.surfaces[0] = (surface_t){ 1, 31, 0, 3, 3, 0 };
    map.surfaces[1] = (surface_t){ 0, 31, 0, 3, 3, 3 };
    map.surfaces[2] = (surface_t){ 0, 31, 3, 3, 6, 6 };
    for (i = 0; i < 12; ++i)
        map.indexes[i] = (unsigned short)(i % 3);
    map.groups[0].count = 1;
    map.groups[1].first = 1;
    map.groups[1].count = 2;
    map.groupIndexes[1] = 1;
    map.occluders[0] = (occluder_t){ 0, 2, 2, 0, 0, 4, 0 };
    map.occluders[1] = (occluder_t){ 2, 2, 1, 1, 4, 4, 0 };
    map.occluderEdges[0][1] = map.occluderEdges[1][1] = 1;
    map.occluderEdges[0][3] = map.occluderEdges[1][3] = 3;
    map.occluderIndexes[1] = 1;
    /* A tree with two children, and a single entry. */
    map.trees[0][1] = 2;
    map.trees[0][2] = 2;
    map.trees[1][1] = 1;
    map.trees[2][0] = 1;
    map.trees[2][1] = 1;
    map.trees[3][0] = 2;
    map.trees[3][1] = 1;
    for (i = 0; i < 2; ++i) {
        map.cells[i][6] = i * 3;
        map.cells[i][7] = map.cells[i][9] = map.cells[i][11] = i;
        map.cells[i][8] = map.cells[i][10] = map.cells[i][12] = 1;
        map.portals[i][0] = 3 * i;
        map.portals[i][1] = 1 - i;
        map.portals[i][2] = 4 * i;
        map.portals[i][3] = 4;
    }
    map.nodes[0][0] = 3;
    map.nodes[0][1] = 1;
    map.nodes[0][2] = -1;
    map.nodes[1][1] = -2;
    map.nodes[1][2] = -3;
    for (i = 0; i < 3; ++i) {
        map.leafs[i][0] = i - 1;
        map.leafs[i][6] = i - 1;
        map.leafs[i][4] = i;
        map.leafs[i][5] = i ? 1 : 0;
        map.leafBrushes[i] = i % 2;
    }
    map.leafs[1][3] = 1;
    map.leafs[2][2] = 3;
    map.leafs[2][3] = 1;
    for (i = 0; i < 3; ++i) {
        map.collisionVerts[i][1 + i] = 10;
        map.collisionEdges[i][13] = 1;
        map.tris[0].verts[i] = map.tris[0].edges[i] = i;
        map.tris[1].verts[i] = i + 1;
        map.tris[1].edges[i] = i ? i : -1;
    }
    for (i = 0; i < 2; ++i) {
        map.tris[i].plane[i] = 1;
        map.partitions[i] = (partition_t){ { 0 }, 1, 1, i, i };
    }
    for (i = 0; i < 4; ++i) {
        map.aabbs[i].half[0] = map.aabbs[i].half[1] = map.aabbs[i].half[2] = 100;
        map.aabbs[i].material = i % 2;
    }
    map.aabbs[0].children = 2;
    map.aabbs[0].first = 1;
    map.aabbs[2].first = map.aabbs[3].first = 1;
    map.models[0][7] = 3;
    map.models[1][6] = 1;
    map.models[1][7] = 2;
    map.models[1][8] = 3;
    map.models[1][9] = 1;
    map.models[1][10] = 1;
    map.models[1][11] = 1;
    map.vis[0] = 2;
    map.vis[1] = 4;
    memcpy(map.entities, text, sizeof(text));
    TABLE(0, materials); TABLE(2, points); TABLE(3, colors); TABLE(4, planes); TABLE(5, sides); TABLE(6, brushes);
    TABLE(7, surfaces); TABLE(8, verts); TABLE(9, indexes); TABLE(10, groups); TABLE(11, groupIndexes);
    TABLE(17, portalVerts); TABLE(18, occluders); TABLE(19, occluderPlanes); TABLE(20, occluderEdges);
    TABLE(21, occluderIndexes); TABLE(22, trees); TABLE(23, cells); TABLE(24, portals); TABLE(25, nodes);
    TABLE(26, leafs); TABLE(27, leafBrushes); TABLE(29, collisionVerts); TABLE(30, collisionEdges); TABLE(31, tris);
    TABLE(32, borders); TABLE(33, partitions); TABLE(34, aabbs); TABLE(35, models); TABLE(36, vis);
    set_table(37, map.entities, sizeof(text));
}

static const void *file = &map;
static int fileSize = sizeof(map);
int FS_FOpenFileRead(const char *name, int *f, int unique) { (void)name; (void)unique; *f = 1; return fileSize; }
int FS_Read(void *buffer, int length, int f) { (void)f; memcpy(buffer, file, (size_t)length); return length; }
void FS_FCloseFile(fileHandle_t f) { (void)f; }

static volatile float touched;
static void touch(const void *at, size_t size)
{
    for (size_t i = 0; i < size; ++i)
        touched += ((const volatile byte *)at)[i];
}

static void follow_collision(void)
{
    static traceWork_t work;
    static const float mins[3] = { -200, -200, -200 }, maxs[3] = { 200, 200, 200 };
    trace_t trace;
    int list[8], last, i, j;

    work.radius = 50;
    work.contents = -1;
    for (i = 0; i < 3; ++i) {
        work.size[i] = 50;
        work.delta[i] = 1;
        work.halfDelta[i] = work.halfDeltaAbs[i] = 0.5f;
    }
    work.deltaLen = work.deltaLenSq = 3;
    work.threadInfo.checkcount.partitions = exact(cm.partitionCount * 2);
    work.threadInfo.checkcount.edges = exact(cm.edgeCount * 4);
    work.threadInfo.checkcount.verts = exact(cm.vertCount * 4);
    CM_BoxLeafnums(mins, maxs, list, 8, &last);
    for (i = 0; i < cm.numNodes; ++i)
        touch(cm.nodes[i].plane, sizeof(*cm.nodes[i].plane));
    for (i = 0; i < cm.numBrushes; ++i)
        for (j = 0; j < cm.brushes[i].numsides; ++j)
            touch(cm.brushes[i].sides[j].plane, sizeof(cplane_t));
    for (i = 0; i < cm.numLeafs + cm.numSubModels; ++i) {
        cLeaf_t *leaf = i < cm.numLeafs ? &cm.leafs[i] : &cm.cmodels[i - cm.numLeafs].leaf;

        if (i < cm.numLeafs)
            touch(CM_ClusterPVS(leaf->cluster), (size_t)cm.clusterBytes);
        memset(&trace, 0, sizeof(trace));
        trace.fraction = 1;
        ++work.threadInfo.checkcount.global;
        CM_MeshTestInLeaf(&work, leaf, &trace);
        for (j = 0; j < leaf->collAabbCount; ++j) {
            memset(&trace, 0, sizeof(trace));
            trace.fraction = 1;
            ++work.threadInfo.checkcount.global;
            CM_TraceThroughAabbTree(&work, &cm.aabbTrees[leaf->firstCollAabbIndex + j], &trace);
        }
    }
    /* What a trace that ended earlier did not come to. */
    for (i = 0; i < cm.triCount; ++i) {
        for (j = 0; j < 3; ++j) {
            if (cm.tris[i].verts[j] >= 0)
                touch(&cm.verts[cm.tris[i].verts[j]], sizeof(*cm.verts));
            if (cm.tris[i].edges[j] >= 0)
                touch(&cm.edges[cm.tris[i].edges[j]], sizeof(*cm.edges));
        }
    }
    for (i = 0; i < cm.partitionCount; ++i) {
        touch(cm.partitions[i].tris, cm.partitions[i].triCount * sizeof(*cm.tris));
        touch(cm.partitions[i].borders, cm.partitions[i].borderCount * sizeof(*cm.borders));
    }
}

static void follow_surfaces(const GfxWorld *world, int first, int count)
{
    for (int i = 0; i < count; ++i)
        touch(world->surfaces[first + i].tris, sizeof(srfTriangles_t));
}

static void follow_tree(const GfxWorld *world, const GfxAabbTree *tree)
{
    follow_surfaces(world, tree->startSurfIndex, tree->surfaceCount);
    for (int i = 0; i < tree->childCount; ++i)
        follow_tree(world, &tree->children[i]);
}

static void follow_picture(const GfxWorld *world)
{
    int i, j, k;

    for (i = 0; i < world->cellCount; ++i) {
        const GfxCell *cell = &world->cells[i];

        follow_tree(world, cell->aabbTree);
        for (j = 0; j < cell->portalCount; ++j) {
            const GfxPortal *portal = &cell->portals[j];

            touch(portal->cell, sizeof(*portal->cell));
            touch(portal->vertices, portal->vertexCount * sizeof(vec3_t));
            if (portal->vertexCount > 128)
                _exit(WRONG);
        }
        for (j = 0; j < cell->cullGroupCount; ++j) {
            const GfxCullGroup *group = &world->cullGroups[cell->cullGroups[j]];

            follow_surfaces(world, group->startSurfIndex, group->surfaceCount);
        }
        for (j = 0; j < cell->occluderCount; ++j) {
            const GfxOccluder *occluder = cell->occluders[j];

            touch(occluder->planes, (size_t)occluder->planeCount * sizeof(DpvsPlane));
            touch(occluder->vertices, (size_t)occluder->vertexCount * sizeof(vec3_t));
            if (occluder->vertexCount <= 0)
                _exit(WRONG);
            for (k = 0; k < occluder->edgeCount; ++k)
                for (int side = 0; side < 2; ++side) {
                    touch(occluder->edges[k].plane[side], sizeof(DpvsPlane));
                    touch(occluder->edges[k].vertex[side], sizeof(vec3_t));
                }
        }
    }
    for (i = 0; i < world->nodeCount; ++i) {
        if (world->nodes[i].contents == -1)
            touch(world->nodes[i].u.node.plane, sizeof(cplane_t));
        else if (world->nodes[i].cellIndex != -1)
            touch(&world->cells[world->nodes[i].cellIndex], sizeof(GfxCell));
    }
    for (i = 0; i < world->modelCount; ++i)
        follow_surfaces(world, world->models[i].startSurfIndex, world->models[i].surfaceCount);
    for (i = 0; i < world->surfaceCount; ++i) {
        const srfTriangles_t *tris = world->surfaces[i].tris;

        for (j = 0; j < tris->indexCount; ++j)
            touch(&world->vd.vertices[tris->firstVertex + ((const unsigned short *)tris->indices)[j]],
                  sizeof(GfxWorldVertex));
    }
    for (i = 0; i < world->lightGrid.pointCount; ++i)
        touch(&world->lightGrid.colors[world->lightGrid.points[i].colorsIndex], sizeof(GfxLightGridColors));
}

static int run(int expectLeftOut)
{
    ri.Printf = (void *)printSink;
    ri.Cbuf_ExecuteText = (void *)textSink;
    Com_LoadBsp("maps/mp/test.d3dbsp");
    CM_LoadMapFromBsp("maps/mp/test.d3dbsp", 1);
    follow_collision();
    follow_picture(R_LoadWorldInternal("maps/mp/test.d3dbsp"));
    /* The entity text of the collision data is read by the server and the game. */
    for (const char *text = cm.entityString; text;)
        Com_Parse(&text);
    Com_UnloadBsp();
    if (reported) {
        printf("%s: accepted", reported);
        if (printed)
            printf(", %d left out", leftOut);
        printf("\n");
        fflush(stdout);
        return LOADS;
    }
    if (printed != !!expectLeftOut || leftOut != expectLeftOut) {
        fprintf(stderr, "%d lines, %d entries left out\n", printed, leftOut);
        return WRONG;
    }
    return LOADS;
}

static int failures;
static void expect(const char *what, int expected, int left)
{
    int status;
    pid_t child = fork();

    if (!child) {
        if (!getenv("MAP_TABLES_VERBOSE"))
            (void)!freopen("/dev/null", "w", stderr);
        alarm(60);
        _exit(run(left));
    }
    waitpid(child, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != expected) {
        if (WIFEXITED(status))
            fprintf(stderr, "failed: %s: exit %d, not %d\n", what, WEXITSTATUS(status), expected);
        else
            fprintf(stderr, "failed: %s: signal %d\n", what, WTERMSIG(status));
        ++failures;
    }
}

static void read_map(const char *path)
{
    static void *last;
    FILE *f = fopen(path, "rb");
    long size;

    free(last);
    if (!f || fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) ||
        !(last = malloc((size_t)size + 1)) || fread(last, 1, (size_t)size, f) != (size_t)size) {
        fprintf(stderr, "cannot read %s\n", path);
        exit(1);
    }
    fclose(f);
    file = last;
    fileSize = (int)size;
}

int main(int argc, char **argv)
{
#define WORD(expected, place, value) { #place " = " #value, &map.place, sizeof(map.place), value, expected }
    static const struct { const char *what; void *place; size_t size; long long value; int expected; } cases[] = {
        /* Only a number that has no safe "nothing" refuses the map. */
        WORD(REFUSED, brushes[1][0], 9), WORD(REFUSED, brushes[1][0], 32767),
        WORD(REFUSED, sides[13][0], 4), WORD(REFUSED, sides[12][0], -1), WORD(REFUSED, sides[12][0], INT_MAX),
        WORD(REFUSED, nodes[1][0], 4), WORD(REFUSED, nodes[1][0], INT_MIN),
        WORD(REFUSED, nodes[1][1], 0), WORD(REFUSED, nodes[1][1], 2), WORD(REFUSED, nodes[1][2], -4),
        WORD(REFUSED, leafs[2][4], 3), WORD(REFUSED, leafs[2][5], 2), WORD(REFUSED, leafBrushes[2], 2),
        WORD(REFUSED, aabbs[0].first, 0), WORD(REFUSED, cells[1][6], 4), WORD(REFUSED, cells[1][6], -1),
        WORD(REFUSED, trees[0][2], 4), WORD(REFUSED, trees[3][2], 1), WORD(REFUSED, trees[0][2], -1),
        /* A shared child does not loop. */
        WORD(LOADS, nodes[0][2], 1),
        WORD(LOADS + 1, leafs[1][0], 2), WORD(LOADS + 1, leafs[1][0], -2), WORD(LOADS + 1, leafs[1][0], 99999),
        WORD(LOADS + 1, leafs[2][2], 4), WORD(LOADS + 1, leafs[2][2], 99999), WORD(LOADS + 1, leafs[2][3], -1),
        WORD(LOADS + 1, leafs[2][6], 2), WORD(LOADS + 1, leafs[2][6], INT_MIN),
        WORD(LOADS + 1, vis[0], 5), WORD(LOADS + 1, vis[1], 0), WORD(LOADS + 1, vis[1], INT_MAX),
        WORD(LOADS + 1, aabbs[0].children, 4), WORD(LOADS + 1, aabbs[0].first, 3), WORD(LOADS + 1, aabbs[0].first, -1),
        WORD(LOADS + 1, aabbs[3].first, 2), WORD(LOADS + 1, aabbs[3].first, INT_MAX),
        WORD(LOADS + 1, aabbs[2].first, -1), WORD(LOADS + 1, aabbs[3].material, 2),
        WORD(LOADS + 1, aabbs[3].material, 65535),
        WORD(LOADS + 1, partitions[1].tris, 2), WORD(LOADS + 1, partitions[1].firstTri, INT_MAX),
        WORD(LOADS + 1, partitions[1].borders, 2), WORD(LOADS + 1, partitions[1].firstBorder, -1),
        WORD(LOADS + 1, tris[1].verts[1], 4), WORD(LOADS + 1, tris[1].verts[1], INT_MAX),
        WORD(LOADS + 1, tris[1].edges[1], 3), WORD(LOADS + 1, tris[1].edges[1], INT_MAX),
        WORD(LOADS + 1, models[1][6], 2), WORD(LOADS + 1, models[1][7], 3), WORD(LOADS + 1, models[0][6], -1),
        WORD(LOADS + 1, models[1][8], 4), WORD(LOADS + 1, models[1][9], -1),
        WORD(LOADS + 1, models[1][10], 2), WORD(LOADS + 1, models[1][11], -1), WORD(LOADS + 1, models[1][11], 60000),
        WORD(LOADS + 1, points[1].color, 2), WORD(LOADS + 1, points[1].color, 65535),
        WORD(LOADS + 1, surfaces[2].lightmap, 32), WORD(LOADS + 1, surfaces[2].lightmap, 65535),
        WORD(LOADS + 1, surfaces[2].firstVert, INT_MAX), WORD(LOADS + 1, surfaces[2].firstIndex, INT_MAX),
        WORD(LOADS + 1, surfaces[2].firstVert, -1), WORD(LOADS + 1, surfaces[2].verts, 4),
        WORD(LOADS + 1, surfaces[2].indexes, 9),
        WORD(LOADS + 1, indexes[11], 3), WORD(LOADS + 1, indexes[6], 65535),
        WORD(LOADS + 1, groups[1].first, 2), WORD(LOADS + 1, groups[1].count, -1), WORD(LOADS + 1, groups[1].first, INT_MAX),
        WORD(LOADS + 1, groupIndexes[1], 2), WORD(LOADS + 1, groupIndexes[1], INT_MIN),
        WORD(LOADS + 1, occluders[1].first, 3), WORD(LOADS + 1, occluders[1].planes, -1),
        WORD(LOADS + 1, occluders[1].firstEdge, 2), WORD(LOADS + 1, occluders[1].edges, 32767),
        WORD(LOADS + 1, occluders[1].firstVert, 5), WORD(LOADS + 1, occluders[1].verts, -1),
        WORD(LOADS + 1, occluderPlanes[3], 4), WORD(LOADS + 1, occluderPlanes[3], INT_MIN),
        WORD(LOADS + 1, occluderEdges[0][0], 2), WORD(LOADS + 1, occluderEdges[0][2], 4),
        WORD(LOADS + 1, occluderIndexes[1], 2), WORD(LOADS + 1, occluderIndexes[1], -1),
        WORD(LOADS + 1, trees[3][0], 3), WORD(LOADS + 1, trees[3][1], -1), WORD(LOADS + 1, trees[0][1], INT_MAX),
        WORD(LOADS + 1, cells[1][7], 2), WORD(LOADS + 1, cells[1][8], -1), WORD(LOADS + 1, cells[1][8], INT_MAX),
        WORD(LOADS + 1, cells[1][9], 2), WORD(LOADS + 1, cells[1][10], 2), WORD(LOADS + 1, cells[1][11], -1),
        WORD(LOADS + 1, cells[1][12], 2),
        WORD(LOADS + 1, portals[1][0], 4), WORD(LOADS + 1, portals[1][1], 2), WORD(LOADS + 1, portals[1][1], -1),
        WORD(LOADS + 1, portals[1][2], 5), WORD(LOADS + 1, portals[1][3], 5), WORD(LOADS + 1, portals[1][3], INT_MIN),
    };
    size_t i;

    reset();
    expect("a sound map", LOADS, 0);
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        int loads = cases[i].expected <= LOADS + 1, left = cases[i].expected == LOADS + 1;

        reset();
        memcpy(cases[i].place, &cases[i].value, cases[i].size);
        /* A wrong occluder is left out, and so is the list of the cell that names it. */
        if (left && ((char *)cases[i].place >= (char *)map.occluders && (char *)cases[i].place < (char *)map.occluderEdges))
            left = 2;
        /* Both occluders read the first edge; it is only wrong for the second. */
        if (left && (char *)cases[i].place >= (char *)map.occluderEdges && (char *)cases[i].place < (char *)map.occluderIndexes)
            left = 2;
        expect(cases[i].what, loads ? LOADS : cases[i].expected, left);
    }

    reset();
    memset(map.materials[1].name, 'a', 64);
    map.materials[1].surface = -1;
    expect("a material name without an end", LOADS, 1);
    reset();
    TABLE(3, colors);
    map.header.lumps[3].filelen = 0;
    expect("light grid points without colors", LOADS, 1);
    reset();
    --map.header.lumps[37].filelen;
    expect("entity text without an end", LOADS, 0);
    reset();
    map.header.lumps[37].filelen = 0;
    map.header.lumps[37].fileofs = 0x7fffff00;
    expect("no entity text", LOADS, 0);
    reset();
    strcpy(map.entities, "{ classname \"worldspawn");
    set_table(37, map.entities, strlen(map.entities) + 1);
    expect("entity text that ends within quotes", LOADS, 0);
    reset();
    map.header.lumps[33] = map.header.lumps[26];
    map.header.lumps[33].filelen = 24;
    expect("partitions that lie over the leafs", LOADS, 2);
    for (int report = 0, j = 1; j < argc; ++j) {
        if (!strcmp(argv[j], "--report")) {
            report = 1;
            continue;
        }
        read_map(argv[j]);
        reported = report ? argv[j] : NULL;
        expect(argv[j], LOADS, 0);
    }
    if (failures)
        fprintf(stderr, "%d of %d cases failed\n", failures, (int)i + 6 + argc);
    return failures != 0;
}
