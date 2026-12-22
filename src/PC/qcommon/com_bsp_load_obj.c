#include "common_types.h"
#include "imports.h"

extern void *Z_MallocGarbageInternal(int size);
extern void Z_FreeInternal(void *ptr);
extern int FS_FOpenFileRead(const char *filename, int *file, int uniqueFILE);
extern int FS_Read(void *buffer, int len, int f);
extern void FS_FCloseFile(fileHandle_t f);
extern unsigned int Com_BlockChecksum(const void *buffer, int length);
extern void Com_Error(int code, const char *fmt, ...);
extern char *va(const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);

/* The entity text; cm_load_obj.c copies it as CMod_LoadEntityString does. */
#define COM_BSP_LUMP_ENTITIES 37

static dheader_t *comBspGlob;
static int comBspFileSize;
static unsigned int comBspChecksum;

/* The collision code and the renderer follow the numbers in a map without a
   check. The checks below refuse a map only for what hung or crashed the game
   and has no safe stand-in. Any other number that points outside its table is
   replaced in the loaded copy by one that stands for nothing, so that a map
   which used to load still does. */
static int comBspChanges;

static void *Com_BspTable(int lump, int size, int *count)
{
    *count = comBspGlob->lumps[lump].filelen / size;
    return (byte *)comBspGlob + comBspGlob->lumps[lump].fileofs;
}

static int Com_BspCount(int lump, int size)
{
    return comBspGlob->lumps[lump].filelen / size;
}

static void Com_BspStore(void *at, int value, int size)
{
    memcpy(at, &value, size);
}

/* The first index of an empty list is not used. */
static qboolean Com_BspOutside(int first, int count, int total)
{
    return count < 0 || (count && (first < 0 || count > total || first > total - count));
}

static void Com_BspCheckRange(int *first, int *count, int total)
{
    if (!Com_BspOutside(*first, *count, total))
        return;
    Com_BspStore(first, 0, 4);
    Com_BspStore(count, 0, 4);
    ++comBspChanges;
}

/* The trees are walked by functions that call themselves once per level. The
   game's own maps are at most 69 levels deep. A tree whose parts are shared
   may be walked over and over; the longest walk in those maps is a few
   thousand entries. */
#define COM_BSP_MAX_TREE_DEPTH 1024
#define COM_BSP_MAX_TREE_WALK (1 << 20)

/* The collision loader compares each brush of a leaf or moving part with every
   other one of it, and walks every list even when many share one. The longest
   list in the game's own maps has 1155 brushes and all of them together 42,111;
   in 75 maps made by players it is 1611 and 49,579. */
#define COM_BSP_MAX_LIST_BRUSHES 4096
#define COM_BSP_MAX_LIST_TOTAL (1 << 17)

typedef struct {
    float origin[3], halfSize[3];
    unsigned short materialIndex, childCount;
    int first; /* child, or the partition of an entry without children */
} comBspAabb_t;

typedef struct {
    int *cost; /* 0 not seen yet, -1 being walked, otherwise the entries below it */
    int *height;
    const int *nodes; /* NULL when the collision trees are walked */
    comBspAabb_t *aabbs;
    int count, leafCount, planeCount, partitionCount;
} comBspWalk_t;

/* A box of less than no size is never touched, so nothing below it is read. */
#define COM_BSP_NO_BOX (-3.4028234663852886e+38f)

static void Com_BspEmptyAabb(comBspAabb_t *aabb)
{
    const float none = COM_BSP_NO_BOX;
    int bits, i;

    memcpy(&bits, &none, 4);
    for (i = 0; i < 3; i++)
        Com_BspStore(&aabb->halfSize[i], bits, 4);
    Com_BspStore(&aabb->childCount, 0, 2);
    Com_BspStore(&aabb->first, 0, 4);
    ++comBspChanges;
}

/* What is wrong with an entry itself, or NULL. */
static const char *Com_BspEnter(const comBspWalk_t *walk, int entry)
{
    if (walk->nodes) {
        const int *node = walk->nodes + entry * 9;
        int i;

        if (node[0] < 0 || node[0] >= walk->planeCount)
            return "a node names a plane that is not there";
        for (i = 1; i < 3; i++) {
            if (node[i] >= walk->count)
                return "a node names a node that is not there";
            if (node[i] < 0 && -1 - node[i] >= walk->leafCount)
                return "a node names a leaf that is not there";
        }
    } else {
        comBspAabb_t *aabb = walk->aabbs + entry;

        if (aabb->halfSize[0] != COM_BSP_NO_BOX &&
            (aabb->childCount ? Com_BspOutside(aabb->first, aabb->childCount, walk->count)
                              : Com_BspOutside(aabb->first, 1, walk->partitionCount)))
            Com_BspEmptyAabb(aabb);
    }
    return NULL;
}

static int Com_BspNextChild(const comBspWalk_t *walk, int entry, int *next)
{
    if (!walk->nodes) {
        const comBspAabb_t *aabb = walk->aabbs + entry;

        return *next < aabb->childCount ? aabb->first + (*next)++ : -1;
    }
    while (*next < 2) {
        int child = walk->nodes[entry * 9 + 1 + (*next)++];

        if (child >= 0)
            return child;
    }
    return -1;
}

static const char *Com_BspWalk(const comBspWalk_t *walk, int entry)
{
    struct { int entry, next, cost, height; } path[COM_BSP_MAX_TREE_DEPTH], *top;
    int depth = 0;
    const char *wrong;

    for (;;) {
        if (walk->cost[entry] < 0)
            return "a tree leads back to itself";
        if (!walk->cost[entry]) {
            int child;

            if (depth == COM_BSP_MAX_TREE_DEPTH)
                return "a tree is too deep";
            wrong = Com_BspEnter(walk, entry);
            if (wrong)
                return wrong;
            walk->cost[entry] = -1;
            top = &path[depth++];
            top->entry = entry;
            top->next = 0;
            top->cost = top->height = 1;
            child = Com_BspNextChild(walk, entry, &top->next);
            if (child >= 0) {
                entry = child;
                continue;
            }
            walk->cost[entry] = walk->height[entry] = 1;
            --depth;
        }
        /* The entry is done: go up to the first one that has a child left. */
        for (;;) {
            int child;

            if (!depth)
                return NULL;
            top = &path[depth - 1];
            top->cost += walk->cost[entry];
            if (top->cost > COM_BSP_MAX_TREE_WALK)
                return "a tree has too many branches";
            if (depth + walk->height[entry] > COM_BSP_MAX_TREE_DEPTH)
                return "a tree is too deep";
            if (top->height < walk->height[entry] + 1)
                top->height = walk->height[entry] + 1;
            child = Com_BspNextChild(walk, top->entry, &top->next);
            if (child >= 0) {
                entry = child;
                break;
            }
            entry = top->entry;
            walk->cost[entry] = top->cost;
            walk->height[entry] = top->height;
            --depth;
        }
    }
}

/* Many lists may name the same entries. The start and the end of each list are
   marked, and one pass over the table then meets every named entry once. */
static void Com_BspMark(int *marks, int first, int count)
{
    if (count) {
        ++marks[first];
        --marks[first + count];
    }
}

static const char *Com_BspWalkCollision(const comBspWalk_t *walk, const int *marks, int materialCount)
{
    const char *wrong = NULL;
    int lists = 0;
    int i;

    for (i = 0; i < walk->count && !wrong; i++) {
        lists += marks[i];
        if (!lists)
            continue;
        /* Only the entry a list names is asked for its material. */
        if (walk->aabbs[i].materialIndex >= materialCount) {
            Com_BspStore(&walk->aabbs[i].materialIndex, 0, 2);
            Com_BspEmptyAabb(&walk->aabbs[i]);
        }
        wrong = Com_BspWalk(walk, i);
    }
    return wrong;
}

static int *Com_BspZeros(int count)
{
    int *zeros = (int *)Z_MallocGarbageInternal(count * (int)sizeof(*zeros));

    memset(zeros, 0, count * sizeof(*zeros));
    return zeros;
}

static const char *Com_CheckBspCollision(void)
{
    int brushCount, sideCount, leafCount, leafBrushCount, modelCount, partitionCount, triangleCount, materialCount;
    const short *brushes = (const short *)Com_BspTable(6, 4, &brushCount);
    const int *sides = (const int *)Com_BspTable(5, 8, &sideCount);
    int *leafs = (int *)Com_BspTable(26, 36, &leafCount);
    const int *leafBrushes = (const int *)Com_BspTable(27, 4, &leafBrushCount);
    int *models = (int *)Com_BspTable(35, 48, &modelCount);
    byte *partitions = (byte *)Com_BspTable(33, 12, &partitionCount);
    int *triangles = (int *)Com_BspTable(31, 72, &triangleCount);
    char *materials = (char *)Com_BspTable(0, 72, &materialCount);
    lump_t *vis = &comBspGlob->lumps[36];
    int planeCount = Com_BspCount(4, 16);
    int cellCount = Com_BspCount(23, 52);
    int surfaceCount = Com_BspCount(7, 16);
    int clusterCount = 0x8000;
    const char *wrong = NULL;
    comBspWalk_t nodeWalk, aabbWalk;
    int side = 0;
    int lists = 0;
    long long brushTotal = 0, aabbTotal = 0;
    int *seen, *marks;
    int i, j;

    for (i = 0; i < brushCount; i++) {
        int count = brushes[i * 2];

        if (count < 6)
            break; /* the collision loader refuses it */
        if (count > sideCount - side)
            return "a brush names sides that are not there";
        /* The first six hold a distance, not a plane. */
        for (j = 6; j < count; j++) {
            int plane = sides[(side + j) * 2];

            if (plane < 0 || plane >= planeCount)
                return "a brush names a plane that is not there";
        }
        side += count;
    }

    for (i = 0; i < materialCount; i++) {
        if (!memchr(materials + i * 72, 0, 64)) {
            Com_BspStore(materials + i * 72 + 63, 0, 1);
            ++comBspChanges;
        }
    }

    if (vis->filelen) {
        /* A row of bits for each cluster, after the count and the row's size.
           Without the table every cluster sees every other. */
        const int *head = (const int *)((const byte *)comBspGlob + vis->fileofs);

        if (vis->filelen < 8 || head[0] < 0 || head[1] < 0 || (long long)head[1] * 8 < head[0] ||
            (long long)head[0] * head[1] > vis->filelen - 8) {
            vis->filelen = 0;
            ++comBspChanges;
        } else {
            clusterCount = head[0];
        }
    }

    aabbWalk.nodes = NULL;
    aabbWalk.aabbs = (comBspAabb_t *)Com_BspTable(34, 32, &aabbWalk.count);
    aabbWalk.partitionCount = partitionCount;
    nodeWalk.nodes = (const int *)Com_BspTable(25, 36, &nodeWalk.count);
    nodeWalk.leafCount = leafCount;
    nodeWalk.planeCount = planeCount;

    marks = Com_BspZeros(leafBrushCount + 1);
    for (i = 0; i < leafCount; i++) {
        int *leaf = leafs + i * 9;

        if (leaf[0] < -1 || leaf[0] >= clusterCount) {
            Com_BspStore(&leaf[0], -1, 4);
            ++comBspChanges;
        }
        Com_BspCheckRange(&leaf[2], &leaf[3], aabbWalk.count);
        if (Com_BspOutside(leaf[4], leaf[5], leafBrushCount)) {
            wrong = "a leaf names a brush that is not there";
            break;
        }
        brushTotal += leaf[5];
        aabbTotal += leaf[3];
        if (leaf[5] > COM_BSP_MAX_LIST_BRUSHES) {
            wrong = "a leaf has too many brushes";
            break;
        }
        Com_BspMark(marks, leaf[4], leaf[5]);
        if (leaf[6] < -1 || leaf[6] >= cellCount) {
            Com_BspStore(&leaf[6], -1, 4);
            ++comBspChanges;
        }
    }

    /* An entry no leaf uses is never followed. */
    for (i = 0; i < leafBrushCount && !wrong; i++) {
        lists += marks[i];
        if (lists && (leafBrushes[i] < 0 || leafBrushes[i] >= brushCount))
            wrong = "a leaf names a brush that is not there";
    }
    Z_FreeInternal(marks);
    if (wrong)
        return wrong;

    /* The first model is the world, whose lists are the leafs'. */
    for (i = 0; i < modelCount; i++) {
        int *model = models + i * 12;

        Com_BspCheckRange(&model[6], &model[7], surfaceCount);
        if (i) {
            Com_BspCheckRange(&model[8], &model[9], aabbWalk.count);
            Com_BspCheckRange(&model[10], &model[11], brushCount);
            brushTotal += model[11];
            aabbTotal += model[9];
            if (model[11] > COM_BSP_MAX_LIST_BRUSHES)
                return "a moving part has too many brushes";
        }
    }
    if (brushTotal > COM_BSP_MAX_LIST_TOTAL || aabbTotal > COM_BSP_MAX_LIST_TOTAL)
        return "the lists of its leafs and moving parts are too long";

    for (i = 0; i < partitionCount; i++) {
        byte *partition = partitions + i * 12;
        const int *first = (const int *)partition + 1;

        for (j = 0; j < 2; j++) {
            if (Com_BspOutside(first[j], partition[2 + j], j ? Com_BspCount(32, 28) : triangleCount)) {
                Com_BspStore(&partition[2 + j], 0, 1);
                ++comBspChanges;
            }
        }
    }
    for (i = 0; i < triangleCount; i++) {
        int *corners = triangles + i * 18 + 12;

        for (j = 0; j < 6; j++) {
            /* A side that has no vertex or edge of its own has -1. */
            if (corners[j] >= (j < 3 ? Com_BspCount(29, 16) : Com_BspCount(30, 56))) {
                Com_BspStore(&corners[j], -1, 4);
                ++comBspChanges;
            }
        }
    }

    if (!nodeWalk.count && !aabbWalk.count)
        return NULL;
    seen = Com_BspZeros((nodeWalk.count + aabbWalk.count) * 2 + aabbWalk.count + 1);
    nodeWalk.cost = seen;
    nodeWalk.height = seen + nodeWalk.count;
    aabbWalk.cost = nodeWalk.height + nodeWalk.count;
    aabbWalk.height = aabbWalk.cost + aabbWalk.count;
    marks = aabbWalk.height + aabbWalk.count;
    for (i = 0; i < leafCount; i++)
        Com_BspMark(marks, leafs[i * 9 + 2], leafs[i * 9 + 3]);
    for (i = 1; i < modelCount; i++)
        Com_BspMark(marks, models[i * 12 + 8], models[i * 12 + 9]);
    if (nodeWalk.count)
        wrong = Com_BspWalk(&nodeWalk, 0);
    if (!wrong)
        wrong = Com_BspWalkCollision(&aabbWalk, marks, materialCount);
    Z_FreeInternal(seen);
    return wrong;
}

/* The children of an entry follow the ones handed out before them, so the
   tree cannot loop, but it can ask for more than there are. */
static const char *Com_CheckBspSurfaceTrees(int surfaceCount)
{
    struct { int next, end; } path[COM_BSP_MAX_TREE_DEPTH];
    int count;
    int *trees = (int *)Com_BspTable(22, 12, &count);
    int depth = 0;
    int used = 0;
    int i;

    for (i = 0; i < count; i++)
        Com_BspCheckRange(&trees[i * 3], &trees[i * 3 + 1], surfaceCount);
    for (;;) {
        int entry, children;

        while (depth && path[depth - 1].next == path[depth - 1].end)
            --depth;
        if (!depth) {
            if (used == count)
                return NULL;
            entry = used++;
        } else {
            entry = path[depth - 1].next++;
        }
        children = trees[entry * 3 + 2];
        if (children < 0 || children > count - used)
            return "a surface tree names an entry that is not there";
        if (children) {
            /* The entry is one level, its children the next. */
            if (depth + 2 > COM_BSP_MAX_TREE_DEPTH)
                return "a tree is too deep";
            path[depth].next = used;
            used += children;
            path[depth++].end = used;
        }
    }
}

/* first plane, planes, edges, first edge, first vertex, vertices */
typedef struct {
    int firstPlane;
    short planeCount, edgeCount;
    int firstEdge, firstVert;
    short vertCount, unused;
} comBspOccluder_t;

static qboolean Com_BspOccluderIsWrong(const comBspOccluder_t *occluder, const int *wrongSides, int sideCount,
                                       const int *furthest, int edgeCount, int portalVertCount)
{
    if (Com_BspOutside(occluder->firstPlane, occluder->planeCount, sideCount) ||
        Com_BspOutside(occluder->firstEdge, occluder->edgeCount, edgeCount) ||
        Com_BspOutside(occluder->firstVert, occluder->vertCount, portalVertCount))
        return 1;
    if (occluder->planeCount && wrongSides[occluder->firstPlane + occluder->planeCount] != wrongSides[occluder->firstPlane])
        return 1;
    /* The renderer reads the edges from the table's start for each occluder. */
    return occluder->edgeCount &&
           (Com_BspOutside(occluder->firstPlane, furthest[occluder->edgeCount * 2 - 2] + 1, sideCount) ||
            Com_BspOutside(occluder->firstVert, furthest[occluder->edgeCount * 2 - 1] + 1, portalVertCount));
}

/* Leaves out the occluders that are wrong. */
static void Com_CheckBspOccluders(comBspOccluder_t *occluders, int occluderCount, int planeCount, int portalVertCount)
{
    int sideCount, edgeCount;
    const int *sides = (const int *)Com_BspTable(19, 4, &sideCount);
    const byte *edges = (const byte *)Com_BspTable(20, 4, &edgeCount);
    /* How many sides before this one are wrong, and the furthest plane and
       vertex that the edges up to this one name. */
    int *wrongSides = Com_BspZeros(sideCount + 1 + edgeCount * 2);
    int *furthest = wrongSides + sideCount + 1;
    int i, j;

    for (i = 0; i < sideCount; i++)
        wrongSides[i + 1] = wrongSides[i] + (sides[i] < 0 || sides[i] >= planeCount);
    for (i = 0; i < edgeCount * 2; i++) {
        furthest[i] = edges[i * 2] > edges[i * 2 + 1] ? edges[i * 2] : edges[i * 2 + 1];
        if (i >= 2 && furthest[i] < furthest[i - 2])
            furthest[i] = furthest[i - 2];
    }
    for (i = 0; i < occluderCount; i++) {
        if (Com_BspOccluderIsWrong(&occluders[i], wrongSides, sideCount, furthest, edgeCount, portalVertCount)) {
            for (j = 0; j < 5; j++)
                Com_BspStore((int *)&occluders[i] + j, 0, 4);
            ++comBspChanges;
        }
    }
    Z_FreeInternal(wrongSides);
}

/* A portal's outline is cut in room for this many corners. */
#define COM_BSP_MAX_PORTAL_VERTS 128
#define COM_BSP_NO_LIGHTMAP 31

static const char *Com_CheckBspPicture(void)
{
    int surfaceCount, indexCount, groupCount, groupIndexCount, occluderCount, occluderIndexCount;
    int cellCount, portalCount, pointCount;
    byte *surfaces = (byte *)Com_BspTable(7, 16, &surfaceCount);
    unsigned short *indexes = (unsigned short *)Com_BspTable(9, 2, &indexCount);
    int *groups = (int *)Com_BspTable(10, 32, &groupCount);
    int *groupIndexes = (int *)Com_BspTable(11, 4, &groupIndexCount);
    comBspOccluder_t *occluders = (comBspOccluder_t *)Com_BspTable(18, 20, &occluderCount);
    const short *occluderIndexes = (const short *)Com_BspTable(21, 2, &occluderIndexCount);
    int *cells = (int *)Com_BspTable(23, 52, &cellCount);
    int *portals = (int *)Com_BspTable(24, 16, &portalCount);
    unsigned short *points = (unsigned short *)Com_BspTable(2, 8, &pointCount);
    int planeCount = Com_BspCount(4, 16);
    int vertCount = Com_BspCount(8, 68);
    int portalVertCount = Com_BspCount(17, 12);
    int colorCount = Com_BspCount(3, 24);
    int treeCount = Com_BspCount(22, 12);
    long long indexTotal = 0;
    const char *wrong = NULL;
    int *wrongBefore;
    int i, j;

    for (i = 0; i < surfaceCount; i++) {
        unsigned short *surface = (unsigned short *)(surfaces + i * 16);
        int firstVert = *(int *)(surface + 2);
        int firstIndex = *(int *)(surface + 6);
        int count = surface[5];

        if (surface[1] > COM_BSP_NO_LIGHTMAP) {
            Com_BspStore(&surface[1], COM_BSP_NO_LIGHTMAP, 2);
            ++comBspChanges;
        }
        /* A surface without triangles is not drawn. */
        if (firstVert < 0 || firstIndex < 0 || Com_BspOutside(firstVert, surface[4], vertCount) ||
            Com_BspOutside(firstIndex, count, indexCount) || (count && firstVert >= vertCount)) {
            for (j = 1; j < 4; j++)
                Com_BspStore((int *)surface + j, 0, 4);
            ++comBspChanges;
            continue;
        }
        /* The renderer adds up the size of all lists in an int. */
        indexTotal += (count * 2 + 31) & ~31;
        if (indexTotal > 0x7fffffff)
            return "its surfaces name too many vertices";
        for (j = 0; j < count; j++) {
            int k;

            if (indexes[firstIndex + j] < vertCount - firstVert)
                continue;
            /* A triangle with one corner three times over is not seen. */
            for (k = j - j % 3; k < j - j % 3 + 3 && k < count; k++)
                Com_BspStore(&indexes[firstIndex + k], 0, 2);
            ++comBspChanges;
        }
    }

    for (i = 0; i < groupCount; i++)
        Com_BspCheckRange(&groups[i * 8 + 6], &groups[i * 8 + 7], surfaceCount);
    if (!groupCount)
        groupIndexCount = 0;
    /* A group is drawn once however many lists name it. */
    for (i = 0; i < groupIndexCount; i++) {
        if (groupIndexes[i] < 0 || groupIndexes[i] >= groupCount) {
            Com_BspStore(&groupIndexes[i], 0, 4);
            ++comBspChanges;
        }
    }

    Com_CheckBspOccluders(occluders, occluderCount, planeCount, portalVertCount);

    for (i = 0; i < portalCount; i++) {
        int *portal = portals + i * 4;

        /* Nothing is seen through a portal without corners. */
        if (portal[0] < 0 || portal[0] >= planeCount || portal[1] < 0 || portal[1] >= cellCount ||
            portal[3] > COM_BSP_MAX_PORTAL_VERTS || Com_BspOutside(portal[2], portal[3], portalVertCount)) {
            for (j = 0; j < 4; j++)
                Com_BspStore(&portal[j], 0, 4);
            ++comBspChanges;
        }
    }

    wrongBefore = Com_BspZeros(occluderIndexCount + 1);
    for (i = 0; i < occluderIndexCount; i++) {
        int occluder = occluderIndexes[i];

        wrongBefore[i + 1] = wrongBefore[i] +
            (occluder < 0 || occluder >= occluderCount ||
             (!occluders[occluder].planeCount && !occluders[occluder].vertCount));
    }
    for (i = 0; i < cellCount; i++) {
        int *cell = cells + i * 13;

        if (cell[6] < 0 || cell[6] >= treeCount) {
            wrong = "a cell names a surface tree that is not there";
            break;
        }
        Com_BspCheckRange(&cell[7], &cell[8], portalCount);
        Com_BspCheckRange(&cell[9], &cell[10], groupIndexCount);
        Com_BspCheckRange(&cell[11], &cell[12], occluderIndexCount);
        /* An occluder with nothing in it could hide the whole cell, so the
           cell goes without its occluders, which only save drawing. */
        if (cell[12] && wrongBefore[cell[11] + cell[12]] != wrongBefore[cell[11]]) {
            Com_BspStore(&cell[12], 0, 4);
            ++comBspChanges;
        }
    }
    Z_FreeInternal(wrongBefore);
    if (wrong)
        return wrong;

    if (pointCount && !colorCount) {
        comBspGlob->lumps[2].filelen = 0; /* the light grid's default colors */
        ++comBspChanges;
        pointCount = 0;
    }
    for (i = 0; i < pointCount; i++) {
        if (points[i * 4 + 3] >= colorCount) {
            Com_BspStore(&points[i * 4 + 3], 0, 2);
            ++comBspChanges;
        }
    }
    return Com_CheckBspSurfaceTrees(surfaceCount);
}

/* Gives a table that lies over the header or over an earlier table a place of
   its own after the rest of the map, so that a change in one leaves the others
   alone. The entity text, which is read up to a zero byte, gets one there if it
   has none. The game's maps need neither. Returns what is wrong, or NULL. */
static const char *Com_SeparateBspTables(void)
{
    qboolean moves[39];
    long long size = comBspFileSize;
    byte *larger;
    int i, j;

    for (i = 0; i < 39; i++) {
        const lump_t *lump = &comBspGlob->lumps[i];

        moves[i] = lump->filelen && lump->fileofs < (int)sizeof(dheader_t);
        for (j = 0; j < i && lump->filelen; j++) {
            const lump_t *other = &comBspGlob->lumps[j];

            if (other->filelen && lump->fileofs < other->fileofs + other->filelen &&
                other->fileofs < lump->fileofs + lump->filelen)
                moves[i] = 1;
        }
        if (i == COM_BSP_LUMP_ENTITIES &&
            (!lump->filelen || ((const byte *)comBspGlob)[lump->fileofs + lump->filelen - 1]))
            moves[i] = 1;
        if (moves[i])
            size += lump->filelen + 4;
    }
    if (size == comBspFileSize)
        return NULL;
    if (size > 0x7fffffff)
        return "its tables lie over each other";

    larger = (byte *)Z_MallocGarbageInternal((int)size);
    memcpy(larger, comBspGlob, comBspFileSize);
    size = comBspFileSize;
    for (i = 0; i < 39; i++) {
        lump_t *lump = &((dheader_t *)larger)->lumps[i];

        if (!moves[i])
            continue;
        if (lump->filelen)
            memcpy(larger + size, (const byte *)comBspGlob + lump->fileofs, lump->filelen);
        memset(larger + size + lump->filelen, 0, 4);
        lump->fileofs = (int)size;
        size += lump->filelen + 4;
        if (i == COM_BSP_LUMP_ENTITIES)
            lump->filelen++;
    }
    Z_FreeInternal(comBspGlob);
    comBspGlob = (dheader_t *)larger;
    comBspFileSize = (int)size;
    return NULL;
}

/* Returns what is wrong with the map, or NULL. A table of an odd size is left
   to the loader that reads it, which refuses it. */
static const char *Com_CheckBspTables(void)
{
    const char *wrong = Com_SeparateBspTables();

    comBspChanges = 0;
    if (!wrong)
        wrong = Com_CheckBspCollision();
    if (!wrong)
        wrong = Com_CheckBspPicture();
    return wrong;
}

const dheader_t *Com_GetBsp(int *fileSize, unsigned int *checksum)
{
    if (fileSize)
        *fileSize = comBspFileSize;
    if (checksum)
        *checksum = comBspChecksum;
    return comBspGlob;
}

void Com_UnloadBsp(void)
{
    Z_FreeInternal(comBspGlob);
    comBspGlob = 0;
}

void Com_LoadBsp(const char *filename)
{
    int h;
    int bytesRead;
    int i;
    const char *wrong;

    comBspFileSize = FS_FOpenFileRead(filename, &h, 0);
    if (!h) {
#if defined(COD2_X64)
        Com_Error(1, "EXE_ERR_COULDNT_LOAD\x15%s", filename);
#else
        Com_Error(1, "EXE_ERR_COULDNT_LOAD%s", filename);
#endif
    }

    comBspGlob = (dheader_t *)Z_MallocGarbageInternal(comBspFileSize);
    bytesRead = FS_Read(comBspGlob, comBspFileSize, h);
    FS_FCloseFile(h);

    if (bytesRead != comBspFileSize || (unsigned int)bytesRead <= 0x13f) {
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
#if defined(COD2_X64)
        Com_Error(1, "EXE_ERR_COULDNT_LOAD\x15%s", filename);
#else
        Com_Error(1, "EXE_ERR_COULDNT_LOAD%s", filename);
#endif
    }

    comBspChecksum = Com_BlockChecksum(comBspGlob, comBspFileSize);

    if (comBspGlob->ident != 0x50534249 || comBspGlob->version != 4) {
        /* The error's clean-up frees the map again unless it is cleared. */
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
#if defined(COD2_X64)
        Com_Error(1, "EXE_ERR_WRONG_MAP_VERSION_NUM\x15%s", filename);
#else
        Com_Error(1, "EXE_ERR_WRONG_MAP_VERSION_NUM%s", filename);
#endif
    }

    /* The original left this loop empty, so every loader trusted the
       header's lump offsets and lengths and could read past the end of the
       file. A lump with no data may point anywhere. */
    for (i = 0; i < 39; i++) {
        lump_t *lump = &comBspGlob->lumps[i];
        long long end = (long long)lump->fileofs + (long long)lump->filelen;

        if (lump->filelen == 0)
            continue;
        if (lump->filelen > 0 && lump->fileofs >= 0 && end <= comBspFileSize)
            continue;
        /* Some custom maps were compiled with an entity lump that runs past
           the end of the file; they load when it is cut at the end of the
           file. The entity text must still end in a zero byte. */
        if (i == COM_BSP_LUMP_ENTITIES && lump->filelen > 0 && lump->fileofs >= 0 &&
            lump->fileofs < comBspFileSize) {
            lump->filelen = comBspFileSize - lump->fileofs;
            ((char *)comBspGlob)[comBspFileSize - 1] = '\0';
            continue;
        }
        /* Nothing here reads these; the last holds the paths of single player's
           soldiers, where a map whose file is cut short ends. */
        if ((i >= 12 && i <= 16) || i == 38) {
            lump->filelen = 0;
            lump->fileofs = sizeof(dheader_t);
            continue;
        }
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
        Com_Error(1, "Com_LoadBsp: lump %i lies outside the file %s", i, filename);
    }

    wrong = Com_CheckBspTables();
    if (wrong) {
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
        Com_Error(1, "\x15" "The map %s is damaged: %s", filename, wrong);
    }
    if (comBspChanges)
        Com_Printf("The map %s has %i entries that point outside its tables; they are left out.\n", filename, comBspChanges);
}

void Com_CleanupBsp(void)
{
    if (comBspGlob) {
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
    }
}
