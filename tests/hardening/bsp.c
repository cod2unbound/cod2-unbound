/* Com_LoadBsp (src/PC/qcommon/com_bsp_load_obj.c) must refuse a map whose
 * lumps lie outside the file, cut an entity lump that runs past the end, and
 * load every real map unchanged. Map paths given on the command line are read
 * from disk; without them only the built-in cases run. */
#include "common_types.h"
#include <limits.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern void Com_LoadBsp(const char *filename);
extern const dheader_t *Com_GetBsp(int *size, unsigned int *checksum);
extern void Com_CleanupBsp(void);

static unsigned char *file;
static int fileSize;
static jmp_buf onDrop;
static int dropped;
static int failures;
static const char *dropFormat;
static const char *dropName;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

int FS_FOpenFileRead(const char *filename, int *f, int unique)
{
    (void)filename;
    (void)unique;
    *f = 1;
    return fileSize;
}

int FS_Read(void *buffer, int len, int f)
{
    CHECK(f == 1 && len == fileSize);
    memcpy(buffer, file, (size_t)len);
    return len;
}

void FS_FCloseFile(fileHandle_t f)
{
    CHECK(f == 1);
}

void *Z_MallocGarbageInternal(int size)
{
    return malloc((size_t)size);
}

void Z_FreeInternal(void *ptr)
{
    free(ptr);
}

unsigned int Com_BlockChecksum(const void *buffer, int length)
{
    CHECK(length == fileSize && memcmp(buffer, file, (size_t)length) == 0);
    return 42;
}

void Com_Error(int code, const char *fmt, ...)
{
    va_list args;

    dropFormat = fmt;
    dropName = NULL;
    if (strstr(fmt, "%s")) {
        va_start(args, fmt);
        dropName = va_arg(args, const char *);
        va_end(args);
    }
    CHECK(code == ERR_DROP);
    dropped = 1;
    longjmp(onDrop, 1);
}

/* The line that says how many entries were left out. */
static int printed, leftOut;
void Com_Printf(const char *fmt, ...)
{
    va_list args;

    CHECK(strstr(fmt, "%i entries") != NULL);
    va_start(args, fmt);
    (void)va_arg(args, const char *);
    leftOut = va_arg(args, int);
    va_end(args);
    ++printed;
}

char *va(const char *fmt, ...)
{
    (void)fmt;
    return (char *)"test map";
}

/* Loads the current file; returns 1 when the loader refused it. */
static int load_named(const char *name)
{
    dropped = printed = leftOut = 0;
    if (setjmp(onDrop) == 0)
        Com_LoadBsp(name);
    return dropped;
}

static int load(void)
{
    return load_named("maps/mp/test.d3dbsp");
}

enum { SYNTH_SIZE = (int)sizeof(dheader_t) + 64 };
static unsigned char synth[SYNTH_SIZE];

static dheader_t *header(void)
{
    return (dheader_t *)synth;
}

static void reset_synth(void)
{
    int i;

    memset(synth, 'x', sizeof(synth));
    memset(synth, 0, sizeof(dheader_t));
    header()->ident = 0x50534249;
    header()->version = 4;
    /* Lumps with data, inside the file; the rest are empty. */
    header()->lumps[0] = (lump_t){ 16, (int)sizeof(dheader_t) };
    header()->lumps[4] = (lump_t){ 16, (int)sizeof(dheader_t) + 16 };
    header()->lumps[37] = (lump_t){ 32, (int)sizeof(dheader_t) + 32 };
    synth[SYNTH_SIZE - 1] = '\0';
    for (i = 0; i < 39; ++i) {
        if (!header()->lumps[i].filelen)
            header()->lumps[i].fileofs = 0x7ffffff0; /* empty lumps may point anywhere */
    }
    file = synth;
    fileSize = SYNTH_SIZE;
}

static void expect_refused(int lump, int filelen, int fileofs)
{
    reset_synth();
    header()->lumps[lump] = (lump_t){ filelen, fileofs };
    if (!load()) {
        fprintf(stderr, "lump %d (len %d, ofs %d) was accepted\n", lump, filelen, fileofs);
        ++failures;
    }
    /* The refused map is not left behind for later use. */
    CHECK(Com_GetBsp(NULL, NULL) == NULL);
    Com_CleanupBsp();
}

static void test_synthetic(void)
{
    const dheader_t *bsp;
    int size;
    unsigned int checksum;

    reset_synth();
    CHECK(!load());
    bsp = Com_GetBsp(&size, &checksum);
    CHECK(bsp && size == SYNTH_SIZE && checksum == 42);
    CHECK(bsp && memcmp(bsp, synth, sizeof(synth)) == 0);
    Com_CleanupBsp();

    /* A lump that ends exactly at the end of the file is fine. */
    reset_synth();
    header()->lumps[4] = (lump_t){ SYNTH_SIZE - (int)sizeof(dheader_t), (int)sizeof(dheader_t) };
    CHECK(!load());
    Com_CleanupBsp();

    expect_refused(4, SYNTH_SIZE, (int)sizeof(dheader_t));
    expect_refused(4, 1, SYNTH_SIZE);
    expect_refused(4, 16, INT_MAX);
    expect_refused(4, INT_MAX, 16);
    expect_refused(4, -1, 16);
    expect_refused(4, 16, -1);
    expect_refused(0, 17, SYNTH_SIZE - 16);
    expect_refused(28, 4, SYNTH_SIZE);

    /* A part that is never read does not refuse the map: it is emptied. */
    for (size_t i = 0; i < 3; ++i) {
        static const int unread[] = { 12, 16, 38 };

        reset_synth();
        header()->lumps[unread[i]] = (lump_t){ 40, SYNTH_SIZE - 20 };
        CHECK(!load() && !printed);
        bsp = Com_GetBsp(NULL, NULL);
        CHECK(bsp && !bsp->lumps[unread[i]].filelen && bsp->lumps[4].filelen == 16);
        Com_CleanupBsp();
    }

    /* The entity lump of some custom maps runs past the end: it is cut at the
       end of the file and its text still ends in a zero byte. */
    reset_synth();
    synth[SYNTH_SIZE - 1] = '}';
    header()->lumps[37] = (lump_t){ 4096, (int)sizeof(dheader_t) + 32 };
    CHECK(!load());
    bsp = Com_GetBsp(NULL, NULL);
    CHECK(bsp && bsp->lumps[37].filelen == SYNTH_SIZE - (int)sizeof(dheader_t) - 32);
    CHECK(bsp && ((const char *)bsp)[SYNTH_SIZE - 1] == '\0');
    Com_CleanupBsp();

    expect_refused(37, 16, SYNTH_SIZE);
    expect_refused(37, 16, -4);
    expect_refused(37, -16, 64);

    /* A refused map's name, which a server chooses, is shown as text and is
       never read as formatting directives. */
    {
        static const char name[] = "maps/mp/100%n%s%x.d3dbsp";
        reset_synth();
        header()->version = 5;
        CHECK(load_named(name));
        CHECK(dropFormat && strchr(dropFormat, '%') && !strstr(dropFormat, "100%"));
        CHECK(dropName == name);
        CHECK(Com_GetBsp(NULL, NULL) == NULL);
        Com_CleanupBsp();

        /* A file too short to hold the header is refused the same way. */
        reset_synth();
        fileSize = 100;
        CHECK(load());
        CHECK(Com_GetBsp(NULL, NULL) == NULL);
        Com_CleanupBsp();
    }
}

/* A map with a small sound tree, in which one word can then be spoilt. */
enum { TREE_NODES = 1100, TREE_LEAFS = TREE_NODES + 1 };
static struct {
    dheader_t header;
    int nodes[TREE_NODES][9], leafs[TREE_LEAFS][9], leafBrushes[4], brushes[4], cells[2][13], aabbs[4][8];
    int vis[2 + 8], planes[4], materials[18], partitions[3], trees[3];
} treeMap;

static void set_tree_lump(int lump, const void *data, size_t size)
{
    treeMap.header.lumps[lump] = (lump_t){ (int)size, (int)((const char *)data - (const char *)&treeMap) };
}

/* Each node has a leaf on one side and the next node on the other. */
static void reset_tree(int nodes)
{
    memset(&treeMap, 0, sizeof(treeMap));
    treeMap.header.ident = 0x50534249;
    treeMap.header.version = 4;
    for (int i = 0; i < nodes; ++i) {
        treeMap.nodes[i][1] = -1 - i;
        treeMap.nodes[i][2] = i + 1 < nodes ? i + 1 : -1 - nodes;
    }
    for (int i = 0; i <= nodes; ++i) {
        treeMap.leafs[i][0] = i ? i % 3 : -1;
        treeMap.leafs[i][6] = i ? i % 2 : -1;
    }
    /* Lists that end exactly at the end of their table. */
    treeMap.leafs[1][2] = 1;
    treeMap.leafs[1][3] = 3;
    treeMap.leafs[1][4] = 2;
    treeMap.leafs[1][5] = 2;
    treeMap.leafBrushes[3] = 3;
    treeMap.vis[0] = 3;
    treeMap.vis[1] = 4;
    set_tree_lump(25, treeMap.nodes, (size_t)nodes * sizeof(treeMap.nodes[0]));
    set_tree_lump(26, treeMap.leafs, (size_t)(nodes + 1) * sizeof(treeMap.leafs[0]));
    set_tree_lump(27, treeMap.leafBrushes, sizeof(treeMap.leafBrushes));
    set_tree_lump(6, treeMap.brushes, sizeof(treeMap.brushes));
    set_tree_lump(23, treeMap.cells, sizeof(treeMap.cells));
    set_tree_lump(34, treeMap.aabbs, sizeof(treeMap.aabbs));
    set_tree_lump(4, treeMap.planes, sizeof(treeMap.planes));
    set_tree_lump(0, treeMap.materials, sizeof(treeMap.materials));
    set_tree_lump(33, treeMap.partitions, sizeof(treeMap.partitions));
    set_tree_lump(22, treeMap.trees, sizeof(treeMap.trees));
    file = (unsigned char *)&treeMap;
    fileSize = sizeof(treeMap);
}

static void expect_tree(const char *what, int refused)
{
    if (load() != refused) {
        fprintf(stderr, "tree map, %s: %s\n", what, refused ? "accepted" : "refused");
        ++failures;
    }
    CHECK(!refused || (Com_GetBsp(NULL, NULL) == NULL && dropFormat && strstr(dropFormat, "is damaged")));
    CHECK(!printed);
    Com_CleanupBsp();
}

/* The map loads, one line says that "count" entries were left out, and "size"
   bytes at "place" then name nothing. */
static void expect_left_out(const char *what, int count, const void *place, const void *nothing, size_t size)
{
    size_t at = (size_t)((const char *)place - (const char *)&treeMap);

    if (load()) {
        fprintf(stderr, "tree map, %s: refused\n", what);
        ++failures;
    } else if (printed != 1 || leftOut != count ||
               memcmp((const char *)Com_GetBsp(NULL, NULL) + at, nothing, size) != 0) {
        fprintf(stderr, "tree map, %s: %d lines, %d left out\n", what, printed, leftOut);
        ++failures;
    }
    Com_CleanupBsp();
}

static void test_tree(void)
{
    static const int none[2] = { 0, 0 }, noLeaf = -1, noTable = 0;
    static const struct { const char *what; int word, value; } leftOutCases[] = {
        { "cluster below none", 0, -2 }, { "cluster", 0, 0x8000 },
        { "collision index", 2, 2 }, { "negative collision index", 2, -1 },
        { "collision count", 3, INT_MAX }, { "negative collision count", 3, -1 },
        { "cell", 6, 2 }, { "cell below none", 6, -2 },
    };
    static const struct { const char *what; int leaf, word, value; } leafCases[] = {
        { "brush index", 1, 4, 3 }, { "negative brush index", 1, 4, -1 },
        { "brush count", 1, 5, INT_MAX }, { "negative brush count", 1, 5, -1 },
    };
    static const struct { const char *what; int node, side, value; } nodeCases[] = {
        { "a node that names itself", 3, 2, 3 }, { "a loop to the root", 3, 2, 0 },
        { "node out of range", 3, 2, 4 },
        { "far node", 0, 1, INT_MAX }, { "leaf out of range", 3, 1, -6 }, { "far leaf", 3, 1, INT_MIN },
    };

    reset_tree(4);
    expect_tree("sound", 0);
    set_tree_lump(36, treeMap.vis, 8 + 12);
    expect_tree("sound with visibility", 0);
    treeMap.leafs[1][0] = 3;
    expect_left_out("cluster outside the visibility table", 1, &treeMap.leafs[1][0], &noLeaf, 4);
    treeMap.leafs[1][0] = 1;
    set_tree_lump(36, treeMap.vis, 8 + 11);
    expect_left_out("short visibility table", 1, &treeMap.header.lumps[36].filelen, &noTable, 4);
    set_tree_lump(36, treeMap.vis, 7);
    expect_left_out("visibility table without its head", 1, &treeMap.header.lumps[36].filelen, &noTable, 4);
    set_tree_lump(36, treeMap.vis, 8 + 12);
    treeMap.vis[1] = 0;
    expect_left_out("visibility rows too short", 1, &treeMap.header.lumps[36].filelen, &noTable, 4);

    for (size_t i = 0; i < sizeof(leftOutCases) / sizeof(leftOutCases[0]); ++i) {
        int word = leftOutCases[i].word;

        reset_tree(4);
        treeMap.leafs[1][word] = leftOutCases[i].value;
        expect_left_out(leftOutCases[i].what, 1, &treeMap.leafs[1][word == 3 ? 2 : word],
                        word == 0 || word == 6 ? &noLeaf : none, word == 0 || word == 6 ? 4 : 8);
    }
    reset_tree(4);
    treeMap.leafs[1][0] = treeMap.leafs[2][6] = treeMap.leafs[3][3] = 0x8000;
    expect_left_out("three leafs", 3, &treeMap.leafs[1][0], &noLeaf, 4);

    for (size_t i = 0; i < sizeof(leafCases) / sizeof(leafCases[0]); ++i) {
        reset_tree(4);
        treeMap.leafs[leafCases[i].leaf][leafCases[i].word] = leafCases[i].value;
        expect_tree(leafCases[i].what, 1);
    }
    for (size_t i = 0; i < sizeof(nodeCases) / sizeof(nodeCases[0]); ++i) {
        reset_tree(4);
        treeMap.nodes[nodeCases[i].node][nodeCases[i].side] = nodeCases[i].value;
        expect_tree(nodeCases[i].what, 1);
    }
    reset_tree(4);
    treeMap.leafs[2][2] = treeMap.leafs[2][4] = 99; /* of empty lists */
    expect_tree("unused indexes", 0);
    treeMap.leafBrushes[0] = 4; /* no leaf uses it */
    expect_tree("unused brush out of range", 0);
    treeMap.leafBrushes[2] = 4;
    expect_tree("brush out of range", 1);

    /* A node reached twice does not loop, unless there is no end of it. */
    reset_tree(4);
    treeMap.nodes[1][1] = 3;
    expect_tree("a node reached twice", 0);
    reset_tree(18);
    for (int i = 0; i < 17; ++i)
        treeMap.nodes[i][1] = i + 1;
    expect_tree("each node reached twice, 18 levels", 0);
    reset_tree(40);
    for (int i = 0; i < 39; ++i)
        treeMap.nodes[i][1] = i + 1;
    expect_tree("each node reached twice, 40 levels", 1);

    reset_tree(1024);
    expect_tree("1024 levels", 0);
    reset_tree(1025);
    expect_tree("1025 levels", 1);
}

/* Lists that share a long table are checked at once, and refused when they are
 * more work than the collision loader should be given. */
static void test_shared_lists(void)
{
    enum { LEAFS = 60000, ENTRIES = 60000 };
    static struct {
        dheader_t header;
        int leafs[LEAFS][9], leafBrushes[ENTRIES], brushes[4], aabbs[ENTRIES][8];
        int planes[4], materials[18], partitions[3];
    } shared;
#define SHARED(lump, name) \
    (shared.header.lumps[lump] = (lump_t){ sizeof(shared.name), (int)((char *)shared.name - (char *)&shared) })

    shared.header.ident = 0x50534249;
    shared.header.version = 4;
    SHARED(26, leafs); SHARED(27, leafBrushes); SHARED(6, brushes); SHARED(34, aabbs);
    SHARED(4, planes); SHARED(0, materials); SHARED(33, partitions);
    for (int i = 0; i < LEAFS; ++i) {
        shared.leafs[i][5] = 2;
        shared.leafs[i][6] = -1;
    }
    file = (unsigned char *)&shared;
    fileSize = sizeof(shared);
    alarm(5);
#define EXPECT(leaf, word, value, refused) do { \
        int was = shared.leafs[leaf][word]; \
        shared.leafs[leaf][word] = (value); \
        if (refused) \
            CHECK(load() && dropFormat && strstr(dropFormat, "is damaged")); \
        else \
            CHECK(!load() && !printed); \
        Com_CleanupBsp(); \
        shared.leafs[leaf][word] = was; \
    } while (0)

    /* The longest list that is allowed, and one more. */
    EXPECT(7, 5, 4096, 0);
    EXPECT(7, 5, 4097, 1);
    /* 131,072 in all, and one more. */
    for (int i = 0; i < 11072; ++i)
        ++shared.leafs[i][5];
    EXPECT(LEAFS - 1, 5, 2, 0);
    EXPECT(LEAFS - 1, 5, 3, 1);
    EXPECT(7, 3, ENTRIES, 0);
    for (int i = 0; i < LEAFS; ++i)
        shared.leafs[i][3] = 2;
    EXPECT(7, 3, 11074, 0);
    EXPECT(7, 3, 11075, 1);
    /* Walking these one by one takes 7,200,000,000 steps. */
    for (int i = 0; i < LEAFS; ++i)
        shared.leafs[i][3] = shared.leafs[i][5] = ENTRIES;
    EXPECT(0, 6, -1, 1);

    for (int i = 0; i < LEAFS; ++i)
        shared.leafs[i][3] = shared.leafs[i][5] = 1;
    EXPECT(9, 4, ENTRIES - 1, 0);
    shared.leafBrushes[ENTRIES - 1] = 4;
    EXPECT(9, 4, ENTRIES - 1, 1);
    alarm(0);
}

static int test_map(const char *path)
{
    FILE *f = fopen(path, "rb");
    const dheader_t *bsp;
    long size;
    int ok = 1;

    if (!f) {
        fprintf(stderr, "cannot open %s\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    file = malloc((size_t)size);
    fileSize = (int)size;
    if (fread(file, 1, (size_t)size, f) != (size_t)size)
        ok = 0;
    fclose(f);
    if (ok && load()) {
        fprintf(stderr, "%s was refused\n", path);
        ok = 0;
    }
    bsp = Com_GetBsp(NULL, NULL);
    CHECK(!printed);
    /* Nothing in a real map is cut or changed. */
    if (ok && (!bsp || memcmp(bsp, file, (size_t)size) != 0)) {
        fprintf(stderr, "%s was changed by the loader\n", path);
        ok = 0;
    }
    Com_CleanupBsp();
    free(file);
    return ok;
}

int main(int argc, char **argv)
{
    int i;
    int maps = 0;

    test_synthetic();
    test_tree();
    test_shared_lists();
    for (i = 1; i < argc; ++i) {
        if (test_map(argv[i]))
            ++maps;
        else
            ++failures;
    }
    if (argc > 1)
        printf("bsp: %d of %d maps load unchanged\n", maps, argc - 1);
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
