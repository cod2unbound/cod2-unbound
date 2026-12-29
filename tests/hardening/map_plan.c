/* The drawing of a map from above (tools/mapplan), on a stranger's file.
 *
 *   map_plan <changed files> <processes> [map...]
 *
 * First a made-up map: ground, a wall with a way round it, a ramp to an upper floor, a crate, a pond, water nobody
 * reaches, a roof and an island in the air. What is drawn is checked cell by cell. Then the same map in archives of
 * both kinds. Then each damage a file can have, and random changes to it and to the maps given, plain and packed. */
#undef NDEBUG
#include "tools/mapplan/map_plan.c"
#include "tools/mapplan/archive.c"
#define main mapplan_main
#include "tools/mapplan/mapplan.c"
#undef main

#include <assert.h>
#include <stdint.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    unsigned char *data;
    size_t size;
} bytes_t;

static bytes_t made;

/* ---- The made-up map ---------------------------------------------------------------------------------------- */

static material_t paint[16];
static plane_t planeList[16];
static side_t sideList[128];
static brush_t brushList[16];
static soup_t soupList[32];
static unsigned char vertexList[128][68];
static unsigned short indexList[256];
static int paints, planes_, sides_, brushes_, soups_, vertices_, indices_;

static int Paint(const char *name, int kind, int contents, int flags)
{
    strcpy(paint[paints].name, name);
    paint[paints].surface = kind << 20 | flags;
    paint[paints].contents = contents;
    return paints++;
}

/* Four corners that face up: their heights are given for the western and the eastern side. */
static void Quad(int material, float x0, float x1, float y0, float y1, float west, float east)
{
    const float at[4][3] = { { x0, y0, west }, { x1, y0, east }, { x1, y1, east }, { x0, y1, west } };
    static const unsigned short order[6] = { 0, 1, 2, 0, 2, 3 };
    const float up[3] = { 0, 0, 1 };
    int i;

    soupList[soups_++] = (soup_t){ (unsigned short)material, 0, vertices_, 4, 6, indices_ };
    for (i = 0; i < 4; ++i, ++vertices_) {
        memcpy(vertexList[vertices_], at[i], 12);
        memcpy(vertexList[vertices_] + 12, up, 12);
        memset(vertexList[vertices_] + 24, 0xAA, 44);
    }
    memcpy(indexList + indices_, order, sizeof(order));
    indices_ += 6;
}

static void Box(int material, float x0, float x1, float y0, float y1, float z0, float z1)
{
    const float bounds[6] = { x0, x1, y0, y1, z0, z1 };
    int i;

    for (i = 0; i < 6; ++i)
        sideList[sides_++].u.bound = bounds[i];
    brushList[brushes_++] = (brush_t){ 6, (short)material };
}

static const char entities[] =
    "{\n\"classname\" \"worldspawn\"\n}\n"
    "{\n\"origin\" \"-300 -300 8\"\n\"classname\" \"mp_sd_spawn_attacker\"\n}\n"
    "{\n\"classname\" \"mp_global_intermission\"\n\"origin\" \"9000 9000 9000\"\n}\n"
    "{\n\"classname\" \"script_model\"\n\"origin\" \"1 2\"\n";

static void MakeMap(void)
{
    struct {
        int ident, version, lumps[LUMPS][2];
    } header = { IDENT, VERSION, { { 0 } } };
    int grass = Paint("ground", 10, 1, 0), wood = Paint("boards", 21, 1, 0), wall = Paint("wall", 2, 1, 0);
    int water = Paint("pond", 20, 0x20, 0), sky = Paint("sky", 0, 1, SURFACE_SKY), leaves = Paint("leaves", 8, 2, 0);
    int clip = Paint("clip", 0, CONTENTS_PLAYER_CLIP, 0);
    const void *data[PARTS] = { paint, planeList, sideList, brushList, soupList, vertexList, indexList, entities };
    int count[PARTS], i, at = sizeof(header);

    Quad(grass, -512, 512, -512, 512, 0, 0);
    Quad(wood, 200, 400, -200, 200, 128, 128);
    Quad(wood, 16, 200, -200, -120, 0, 128);   /* the ramp */
    Quad(water, -400, -200, 300, 500, 30, 30); /* over ground: a pond */
    Quad(water, 512, 800, 0, 512, -20, -20);   /* over nothing: the sea */
    Quad(wood, -500, -400, -100, 0, 400, 400); /* an island in the air */
    Quad(leaves, -512, 512, -512, 512, 40, 40);
    Quad(sky, -512, 512, -512, 512, 50, 50);
    Box(wall, -8, 8, -512, 64, 0, 300);
    Box(clip, 300, 360, -420, -360, 0, 70);
    /* a slanted brush: a side with a plane of its own cuts the box above 45 degrees */
    planeList[planes_++] = (plane_t){ { .70710678f, 0, .70710678f }, -141.42135f };
    sideList[sides_ + 6].u.plane = 0;
    Box(wall, -300, -200, -100, -50, 0, 100);
    brushList[brushes_ - 1].sides = 7;
    sides_++;
    count[MATERIALS] = paints; count[PLANES] = planes_; count[SIDES] = sides_; count[BRUSHES] = brushes_;
    count[SOUPS] = soups_; count[VERTICES] = vertices_; count[INDICES] = indices_;
    count[ENTITIES] = sizeof(entities) - 1;
    made.data = calloc(1, 1 << 16);
    for (i = PARTS - 1; i >= 0; --i) { /* not in the order of their numbers */
        header.lumps[parts[i].lump][0] = count[i] * parts[i].size;
        header.lumps[parts[i].lump][1] = at;
        memcpy(made.data + at, data[i], (size_t)count[i] * parts[i].size);
        at += (count[i] * parts[i].size + 3) & ~3;
    }
    memcpy(made.data, &header, sizeof(header));
    made.size = (size_t)at;
}

/* ---- Reading from memory, with a few bytes changed ------------------------------------------------------------ */

enum { CHANGES = 6 };

typedef struct {
    const bytes_t *from;
    size_t at, end;
    struct {
        size_t at;
        unsigned char size, bytes[4];
    } change[CHANGES];
    int changes;
} source_t;

static int Read(void *context, void *buffer, int length)
{
    source_t *s = context;
    size_t left = s->end - s->at, want = (size_t)length < left ? (size_t)length : left;
    int i, k;

    memcpy(buffer, s->from->data + s->at, want);
    for (i = 0; i < s->changes; ++i)
        for (k = 0; k < s->change[i].size; ++k)
            if (s->change[i].at + k >= s->at && s->change[i].at + k < s->at + want)
                ((unsigned char *)buffer)[s->change[i].at + k - s->at] = s->change[i].bytes[k];
    s->at += want;
    return (int)want;
}

/* In time of this process, so that other work on the machine doesn't count. */
static clock_t limit;

static int TestLate(void)
{
    return clock() > limit;
}

/* What is promised of every plan, whatever the file. */
static planEnd_t Make(source_t *source, mapPlan_t *plan)
{
    planEnd_t end;
    int i, upper = 0;

    limit = clock() + 2 * CLOCKS_PER_SEC;
    alarm(30); /* one that hangs is a failure too */
    end = MapPlan_Make(plan, Read, source, TestLate);
    if (end != PLAN_DONE) {
        assert(!plan->ground && !plan->upper);
        return end;
    }
    assert(plan->width > 0 && plan->height > 0 && plan->width <= PLAN_MAX_SIDE && plan->height <= PLAN_MAX_SIDE);
    assert(plan->unit >= UNIT && plan->low < plan->high && Usable(plan->left) && plan->top <= FARTHEST + 64);
    for (i = 0; i < plan->width * plan->height; ++i) {
        assert(plan->ground[i] < PLAN_FIRST + PLAN_KINDS * PLAN_LEVELS && plan->upper[i] < PLAN_FIRST + PLAN_KINDS * PLAN_LEVELS);
        assert(!plan->upper[i] || (plan->upper[i] >= PLAN_FIRST && plan->ground[i] >= PLAN_FIRST));
        upper |= plan->upper[i];
    }
    assert(plan->upstairs == (upper != 0));
    return end;
}

static int Cell(const mapPlan_t *plan, const unsigned char *cells, float x, float y)
{
    int cx = (int)floorf((x - plan->left) / plan->unit), cy = (int)floorf((plan->top - y) / plan->unit);

    assert(cx >= 0 && cy >= 0 && cx < plan->width && cy < plan->height);
    return cells[cy * plan->width + cx];
}

static int Kind(int value)
{
    return value < PLAN_FIRST ? -1 : (value - PLAN_FIRST) / PLAN_LEVELS;
}

static void TestPlan(void)
{
    source_t source = { &made, 0, made.size, { { 0 } }, 0 };
    mapPlan_t plan;
    int slope;

    assert(Make(&source, &plan) == PLAN_DONE && plan.upstairs && plan.unit == 4);
    assert(plan.low >= -1 && plan.low <= 1 && plan.high >= 126 && plan.high <= 129);
    assert(Kind(Cell(&plan, plan.ground, -300, -300)) == PLAN_GRASS);   /* through the leaves and the sky */
    assert(Cell(&plan, plan.ground, 0, -300) == PLAN_WALL);
    assert(Kind(Cell(&plan, plan.ground, 0, 80)) == PLAN_GRASS);        /* the way round the wall */
    assert(Kind(Cell(&plan, plan.ground, 300, 0)) == PLAN_GRASS);       /* below the upper floor */
    assert(Kind(Cell(&plan, plan.upper, 300, 0)) == PLAN_WOOD);
    assert(!Cell(&plan, plan.upper, 100, 0) && !Cell(&plan, plan.upper, -450, -50)); /* the island was not reached */
    slope = Cell(&plan, plan.ground, 60, -160);
    assert(Kind(slope) == PLAN_WOOD && (slope - PLAN_FIRST) % PLAN_LEVELS > 3);
    assert(Cell(&plan, plan.ground, 310, -380) == PLAN_WALL);           /* the crate */
    assert(Kind(Cell(&plan, plan.ground, -300, 400)) == PLAN_WATER && Kind(Cell(&plan, plan.ground, 560, 300)) == PLAN_WATER);
    /* The slanted brush leaves x + z < -200: a wall near its western side, nothing to stop a player at its eastern one. */
    assert(Cell(&plan, plan.ground, -290, -75) == PLAN_WALL && Kind(Cell(&plan, plan.ground, -206, -75)) == PLAN_GRASS);
    assert(!Cell(&plan, plan.ground, plan.left + 2, plan.top - 2));
    MapPlan_Free(&plan);
}

/* ---- Archives --------------------------------------------------------------------------------------------------- */

static void Put16(unsigned char **to, unsigned int value)
{
    *(*to)++ = (unsigned char)value;
    *(*to)++ = (unsigned char)(value >> 8);
}

static void Put32(unsigned char **to, unsigned int value)
{
    Put16(to, value & 0xffff);
    Put16(to, value >> 16);
}

/* An archive with another file first, then the map; `front` bytes stand before it all. */
static bytes_t MakeArchive(int packed, int front)
{
    static const char other[] = "readme.txt", name[] = "Maps/MP/mp_made.d3dbsp";
    bytes_t zip = { calloc(1, made.size + 4096), 0 };
    unsigned char *at = zip.data + front, *body = made.data, *list;
    unsigned int size = (unsigned int)made.size, start;

    if (packed) {
        z_stream stream;

        memset(&stream, 0, sizeof(stream));
        assert(deflateInit2(&stream, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
        body = malloc(made.size + 4096);
        stream.next_in = made.data;
        stream.avail_in = (uInt)made.size;
        stream.next_out = body;
        stream.avail_out = (uInt)made.size + 4096;
        assert(deflate(&stream, Z_FINISH) == Z_STREAM_END);
        size = (unsigned int)stream.total_out;
        deflateEnd(&stream);
    }
    Put32(&at, 0x04034b50); at += 22; Put16(&at, sizeof(other) - 1); Put16(&at, 0);
    memcpy(at, other, sizeof(other) - 1); at += sizeof(other) - 1;
    start = (unsigned int)(at - zip.data) - (unsigned int)front;
    Put32(&at, 0x04034b50); at += 22; Put16(&at, sizeof(name) - 1); Put16(&at, 3);
    memcpy(at, name, sizeof(name) - 1); at += sizeof(name) - 1 + 3;
    memcpy(at, body, size); at += size;
    list = at;
    Put32(&at, 0x02014b50); at += 24; Put16(&at, sizeof(other) - 1); at += 16;
    memcpy(at, other, sizeof(other) - 1); at += sizeof(other) - 1;
    Put32(&at, 0x02014b50); at += 6; Put16(&at, packed ? 8 : 0); at += 8; Put32(&at, size); Put32(&at, (unsigned int)made.size);
    Put16(&at, sizeof(name) - 1); at += 12; Put32(&at, start);
    memcpy(at, name, sizeof(name) - 1); at += sizeof(name) - 1;
    size = (unsigned int)(at - list);
    Put32(&at, 0x06054b50); at += 4; Put16(&at, 2); Put16(&at, 2); Put32(&at, size);
    Put32(&at, (unsigned int)(list - zip.data) - (unsigned int)front); Put16(&at, 0);
    zip.size = (size_t)(at - zip.data);
    if (packed)
        free(body);
    return zip;
}

/* The whole way of the program: the archive, the map in it, the plan, its text. */
static planEnd_t FromArchive(const unsigned char *data, size_t size, int *found)
{
    FILE *file = fmemopen((void *)(uintptr_t)data, size, "rb");
    mapArchive_t *archive;
    mapPlan_t plan;
    planEnd_t end = PLAN_DAMAGED;

    assert(file);
    limit = clock() + 2 * CLOCKS_PER_SEC;
    alarm(30);
    archive = MapArchive_Open(file, "maps/mp/mp_made.d3dbsp");
    *found = archive != NULL;
    if (archive) {
        end = MapPlan_Make(&plan, MapArchive_Read, archive, TestLate);
        MapArchive_Close(archive);
        if (end == PLAN_DONE)
            MapPlan_Free(&plan);
    }
    fclose(file);
    return end;
}

static void TestPacking(void)
{
    unsigned char cells[700];
    char text[2048], *end;

    memset(cells, 7, sizeof(cells));
    cells[699] = 0;
    /* 256, 256, 187 of seven and one of nothing: FF 07 FF 07 BA 07 00 00 */
    end = Pack(text, cells, 700);
    *end = '\0';
    assert(!strcmp(text, "/wf/B7oHAAA=") && (size_t)(end - text) <= Room(cells, 700));
    memset(cells, 0, 3);
    cells[1] = 1;
    end = Pack(text, cells, 3);
    assert(end - text == 8 && !memcmp(text, "AAAAAQAA", 8) && (size_t)(end - text) <= Room(cells, 3));
}

static void TestArchives(bytes_t zips[2])
{
    int kind, front, found;

    for (kind = 0; kind < 2; ++kind) {
        for (front = 7; front >= 0; front -= 7) {
            bytes_t zip = MakeArchive(kind, front);
            size_t cut;

            assert(FromArchive(zip.data, zip.size, &found) == PLAN_DONE && found);
            if (front) {
                free(zip.data);
                continue;
            }
            for (cut = 1; cut < zip.size; cut += cut < 400 || cut > zip.size - 400 ? 1 : 37)
                assert(FromArchive(zip.data, cut, &found) != PLAN_DONE && !found);
            zips[kind] = zip;
        }
    }
    assert(FromArchive(made.data, made.size, &found) == PLAN_DONE && found); /* a loose map */
}

/* ---- Damage ------------------------------------------------------------------------------------------------------- */

static uint64_t dice = 0x2545F4914F6CDD1Dull;

static unsigned int Roll(unsigned int most)
{
    dice ^= dice << 13;
    dice ^= dice >> 7;
    dice ^= dice << 17;
    return (unsigned int)((dice >> 16) % most);
}

static void Change(source_t *s, size_t at, unsigned int value)
{
    s->change[s->changes].at = at;
    s->change[s->changes].size = 4;
    memcpy(s->change[s->changes++].bytes, &value, 4);
}

static planEnd_t With(size_t at, unsigned int value)
{
    source_t source = { &made, 0, made.size, { { 0 } }, 0 };
    mapPlan_t plan;
    planEnd_t end;

    Change(&source, at, value);
    if ((end = Make(&source, &plan)) == PLAN_DONE)
        MapPlan_Free(&plan);
    return end;
}

static size_t LumpAt(int part)
{
    return (size_t)*(const int *)(made.data + 12 + 8 * parts[part].lump);
}

static void TestDamage(void)
{
    static const unsigned int wrong[] = { 0xffffffff, 0x80000000, 0x7fffffff, 0x7ffffffc, 0x10000000, 3 };
    size_t cut;
    unsigned int i, k;

    for (cut = 0; cut < made.size; cut += cut < 400 ? 1 : 13) {
        source_t source = { &made, 0, cut, { { 0 } }, 0 };
        mapPlan_t plan;
        planEnd_t end = Make(&source, &plan);

        if (end == PLAN_DONE)
            MapPlan_Free(&plan);
        assert(end == PLAN_DAMAGED || (end == PLAN_DONE && cut + 4 > made.size));
    }
    assert(With(0, 0x50534258) == PLAN_OTHER && With(4, 59) == PLAN_OTHER);
    for (i = 0; i < PARTS; ++i)
        for (k = 0; k < sizeof(wrong) / sizeof(*wrong); ++k) {
            planEnd_t length = With(8 + 8 * (size_t)parts[i].lump, wrong[k]), offset = With(12 + 8 * (size_t)parts[i].lump, wrong[k]);

            assert(length != PLAN_DONE || (i == ENTITIES && wrong[k] == 3));
            assert(offset != PLAN_DONE);
        }
    for (k = 0; k < 5; ++k) {
        assert(With(LumpAt(SOUPS) + 4, wrong[k]) == PLAN_DAMAGED);   /* the first vertex */
        assert(With(LumpAt(SOUPS) + 12, wrong[k]) == PLAN_DAMAGED);  /* the first index */
        assert(With(LumpAt(SOUPS) + 8, wrong[k]) == PLAN_DAMAGED || !(wrong[k] >> 16)); /* how many */
    }
    assert(With(LumpAt(SOUPS), 0x7fff) == PLAN_DAMAGED && With(LumpAt(INDICES), 4) == PLAN_DAMAGED);
    assert(With(LumpAt(BRUSHES), 0x00000005) == PLAN_DAMAGED && With(LumpAt(BRUSHES), 0x00007fff) == PLAN_DAMAGED);
    assert(With(LumpAt(BRUSHES), 0xffff0006) == PLAN_DAMAGED && With(LumpAt(SIDES) + 18 * 8, 1) == PLAN_DAMAGED);
    for (i = 0; i < 6; ++i) /* the crate, beginning or ending beyond the world */
        assert(With(LumpAt(SIDES) + 8 * (6 + (size_t)i), 0x6f95d5a8) == PLAN_DONE && With(LumpAt(SIDES) + 8 * (6 + (size_t)i), 0xef95d5a8) == PLAN_DONE);
    /* a vertex that is no number, or beyond the world, is left out */
    assert(With(LumpAt(VERTICES) + 4 * 68, 0x7fc00000) == PLAN_DONE && With(LumpAt(VERTICES) + 4 * 68 + 4, 0x7f800000) == PLAN_DONE &&
           With(LumpAt(VERTICES) + 4 * 68 + 8, 0x7149f2ca) == PLAN_DONE);
    /* no spawn point */
    assert(With(LumpAt(ENTITIES) + (size_t)(strstr(entities, "mp_sd") - entities), 0x20202020) == PLAN_NO_START);
}

typedef struct {
    long files, ends[PLAN_LATE + 1], archives, found, same;
} tally_t;

static void OneFile(const bytes_t *maps, int count, const bytes_t zips[2], tally_t *tally)
{
    static const unsigned int odd[] = { 0, 1, 0xffffffff, 0x80000000, 0x7fffffff, 0x7f800000, 0x7fc00000, 0x46fffe00, 0xc6fffe00, 0xffff };
    int map = (int)Roll((unsigned int)count), i, changes = (int)Roll(CHANGES + 1);

    ++tally->files;
    if (!map && Roll(3) == 0) { /* in an archive */
        const bytes_t *zip = &zips[Roll(2)];
        unsigned char *copy = malloc(zip->size);
        int found;

        memcpy(copy, zip->data, zip->size);
        for (i = 0; i < changes; ++i) {
            size_t at = Roll(2) ? Roll((unsigned int)zip->size) : zip->size - 1 - Roll(180); /* the list is at the end */
            copy[at] = (unsigned char)Roll(256);
        }
        ++tally->ends[FromArchive(copy, Roll(8) ? zip->size : 1 + Roll((unsigned int)zip->size), &found)];
        ++tally->archives;
        tally->found += found;
        free(copy);
        return;
    }
    {
        source_t source = { &maps[map], 0, maps[map].size, { { 0 } }, 0 };
        mapPlan_t plan;
        planEnd_t end;

        for (i = 0; i < changes; ++i) {
            int part = (int)Roll(PARTS);
            const int *lump = (const int *)(maps[map].data + 8 + 8 * parts[part].lump);
            size_t at = Roll(6) ? (size_t)lump[1] + Roll((unsigned int)lump[0]) : 8 + Roll(LUMPS * 8 - 4);
            unsigned int value;

            at &= ~(size_t)(Roll(2) ? 3 : 1);
            memcpy(&value, maps[map].data + (at < maps[map].size - 4 ? at : 0), 4);
            value = Roll(3) ? value ^ 1u << Roll(32) : Roll(2) ? odd[Roll(sizeof(odd) / sizeof(*odd))] : (unsigned int)dice;
            Change(&source, at, value);
        }
        end = Make(&source, &plan);
        ++tally->ends[end];
        if (!changes) {
            if (end != PLAN_DONE)
                printf("map %d, unchanged, ended with %d\n", map, end);
            assert(end == PLAN_DONE);
            ++tally->same;
        }
        if (end == PLAN_DONE)
            MapPlan_Free(&plan);
    }
}

int main(int argc, char **argv)
{
    long files = atol(argv[1]);
    int processes = atoi(argv[2]), count = argc - 2, pipes[2], i, k, failed = 0;
    bytes_t *maps = calloc((size_t)count, sizeof(*maps)), zips[2];
    time_t start = time(NULL);
    tally_t all = { 0 }, part;

    MakeMap();
    TestPlan();
    TestPacking();
    TestArchives(zips);
    TestDamage();
    maps[0] = made;
    for (i = 1; i < count; ++i) {
        FILE *file = fopen(argv[i + 2], "rb");

        assert(file && !fseek(file, 0, SEEK_END));
        maps[i].size = (size_t)ftell(file);
        maps[i].data = malloc(maps[i].size);
        rewind(file);
        assert(maps[i].data && fread(maps[i].data, 1, maps[i].size, file) == maps[i].size);
        fclose(file);
    }
    alarm(0); /* the others keep their own time while this one waits */
    assert(!pipe(pipes));
    fflush(stdout);
    /* Keep the same random streams and file counts even in a one-job turn. */
    const char *budget = getenv("COD2_TEST_JOBS");
    int maxActive = budget ? atoi(budget) : processes, started = 0;
    assert(maxActive > 0);
    for (i = 0; i < processes; ++i) {
        for (; started < processes && started - i < maxActive; ++started) {
            pid_t child = fork();

            assert(child >= 0);
            if (!child) {
                tally_t mine = { 0 };
                long n, share = files / processes + (started < files % processes);

                dice ^= (uint64_t)(started + 1) * 0x9E3779B97F4A7C15ull;
                for (n = 0; n < share; ++n) /* the maps given take a second each, so only one file in 40 is of them */
                    OneFile(maps, Roll(40) ? 1 : count, zips, &mine);
                _exit(write(pipes[1], &mine, sizeof(mine)) == (ssize_t)sizeof(mine) ? 0 : 3);
            }
        }
        int status;

        if (wait(&status) < 0)
            return 1;
        if (status) {
            printf("a process ended with status 0x%x\n", status);
            failed = 1;
            continue;
        }
        assert(read(pipes[0], &part, sizeof(part)) == (ssize_t)sizeof(part));
        for (k = 0; k < (int)(sizeof(part) / sizeof(long)); ++k)
            ((long *)&all)[k] += ((long *)&part)[k];
    }
    printf("map_plan: %ld files (%ld unchanged, %ld in an archive, the map found in %ld) from %d maps in %d processes (up to %d at once), %.0f s: "
           "drawn %ld, damaged %ld, other version %ld, no start %ld, limit %ld, too long %ld\n",
           all.files, all.same, all.archives, all.found, count, processes, maxActive, difftime(time(NULL), start), all.ends[PLAN_DONE],
           all.ends[PLAN_DAMAGED], all.ends[PLAN_OTHER], all.ends[PLAN_NO_START], all.ends[PLAN_LIMIT], all.ends[PLAN_LATE]);
    return failed || all.files != files;
}
