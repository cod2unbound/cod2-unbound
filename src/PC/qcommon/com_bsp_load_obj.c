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

static int *Com_BspWords(int lump, int wordsEach, int *count)
{
    *count = comBspGlob->lumps[lump].filelen / (wordsEach * 4);
    return (int *)((byte *)comBspGlob + comBspGlob->lumps[lump].fileofs);
}

/* Bounds the walks of the node tree: they call themselves once per level.
   The game's own maps are at most 69 levels deep. */
#define COM_BSP_MAX_TREE_DEPTH 1024

/* The collision code and the renderer follow the tree's words and the leafs'
   words without a check. A tree or a list of brushes that is wrong hung or
   crashed the game: the map is refused, and this returns why. The other words
   were mostly read without harm, so a map with a wrong one still loads: in the
   loaded copy the word is made to name nothing, and *changes counts it. A lump
   of an odd size is left to the loader that reads it, which refuses it. */
static const char *Com_CheckBspTree(int *changes)
{
    struct { int child, depth; } later[COM_BSP_MAX_TREE_DEPTH];
    int nodeCount, leafCount, cellCount, aabbCount, leafBrushCount, brushCount;
    const int *nodes = Com_BspWords(25, 9, &nodeCount);
    int *leafs = Com_BspWords(26, 9, &leafCount);
    const int *leafBrushes = Com_BspWords(27, 1, &leafBrushCount);
    lump_t *vis = &comBspGlob->lumps[36];
    const char *wrong = NULL;
    int laterCount = 0;
    int child = 0;
    int depth = 0;
    int clusterCount = 0x8000;
    byte *seen;
    int i, j;

    *changes = 0;
    Com_BspWords(23, 13, &cellCount);
    Com_BspWords(34, 8, &aabbCount);
    Com_BspWords(6, 1, &brushCount);

    if (vis->filelen) {
        /* A row of bits for each cluster, after the count and the row's size.
           Without the table every cluster sees every other. */
        const int *head = (const int *)((const byte *)comBspGlob + vis->fileofs);

        if (vis->filelen < 8 || head[0] < 0 || head[1] < 0 || (long long)head[1] * 8 < head[0] ||
            (long long)head[0] * head[1] > vis->filelen - 8) {
            vis->filelen = 0;
            ++*changes;
        } else {
            clusterCount = head[0];
        }
    }
    for (i = 0; i < leafCount; i++) {
        int *leaf = leafs + i * 9;

        if (leaf[0] < -1 || leaf[0] >= clusterCount) {
            leaf[0] = -1;
            ++*changes;
        }
        /* The first index of an empty list is not used. */
        if (leaf[3] < 0 || (leaf[3] && (leaf[2] < 0 || leaf[3] > aabbCount || leaf[2] > aabbCount - leaf[3]))) {
            leaf[2] = leaf[3] = 0;
            ++*changes;
        }
        if (leaf[5] < 0 || (leaf[5] && (leaf[4] < 0 || leaf[5] > leafBrushCount || leaf[4] > leafBrushCount - leaf[5])))
            return "a leaf names a brush that is not there";
        /* An entry no leaf uses is never followed. */
        for (j = 0; j < leaf[5]; j++) {
            int brush = leafBrushes[leaf[4] + j];

            if (brush < 0 || brush >= brushCount)
                return "a leaf names a brush that is not there";
        }
        if (leaf[6] < -1 || leaf[6] >= cellCount) {
            leaf[6] = -1;
            ++*changes;
        }
    }

    if (!nodeCount)
        return NULL;
    seen = (byte *)Z_MallocGarbageInternal(nodeCount);
    for (i = 0; i < nodeCount; i++)
        seen[i] = 0;
    for (;;) {
        if (child >= 0) {
            if (child >= nodeCount)
                wrong = "a node names a node that is not there";
            else if (seen[child])
                wrong = "a node is reached twice";
            else if (depth == COM_BSP_MAX_TREE_DEPTH)
                wrong = "the tree is too deep";
            if (wrong)
                break;
            seen[child] = 1;
            /* At most one waits for each level above. */
            later[laterCount].child = nodes[child * 9 + 2];
            later[laterCount++].depth = ++depth;
            child = nodes[child * 9 + 1];
            continue;
        }
        if (-1 - child >= leafCount) {
            wrong = "a node names a leaf that is not there";
            break;
        }
        if (!laterCount)
            break;
        child = later[--laterCount].child;
        depth = later[laterCount].depth;
    }
    Z_FreeInternal(seen);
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
    int changes;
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
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
        Com_Error(1, "Com_LoadBsp: lump %i lies outside the file %s", i, filename);
    }

    wrong = Com_CheckBspTree(&changes);
    if (wrong) {
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
        Com_Error(1, "\x15" "The map %s is damaged: %s", filename, wrong);
    }
    if (changes)
        Com_Printf("The map %s has %i entries that point outside its tables; they are left out.\n", filename, changes);
}

void Com_CleanupBsp(void)
{
    if (comBspGlob) {
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
    }
}
