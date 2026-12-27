/* See map_plan.h. */
#include "map_plan.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- The file ------------------------------------------------------------------------------------------- */

#define IDENT 0x50534249 /* "IBSP" */
#define VERSION 4
#define LUMPS 39

enum { MATERIALS, PLANES, SIDES, BRUSHES, SOUPS, VERTICES, INDICES, ENTITIES, PARTS };

/* Which of the file's lumps are read, the size of one record, and how many there may be. */
static const struct {
    unsigned char lump, size;
    int most;
} parts[PARTS] = {
    [MATERIALS] = { 0, 72, 1 << 16 }, [PLANES] = { 4, 16, 1 << 21 },    [SIDES] = { 5, 8, 1 << 22 },
    [BRUSHES] = { 6, 4, 1 << 18 },    [SOUPS] = { 7, 16, 1 << 19 },     [VERTICES] = { 8, 68, 1 << 21 },
    [INDICES] = { 9, 2, 1 << 23 },    [ENTITIES] = { 37, 1, 8 << 20 },
};

typedef struct {
    char name[64];
    int surface, contents;
} material_t;

typedef struct {
    float normal[3], distance;
} plane_t;

typedef struct {
    union {
        int plane;
        float bound;
    } u;
    int material;
} side_t;

typedef struct {
    short sides, material;
} brush_t;

typedef struct {
    unsigned short material, lightmap;
    int firstVertex;
    unsigned short vertices, indices;
    int firstIndex;
} soup_t;

/* All that is kept of a vertex; the file has its colour and texture places too. */
typedef struct {
    float at[3], up;
} vertex_t;

enum { SURFACE_SKY = 4, CONTENTS_SOLID = 1, CONTENTS_WATER = 0x20, CONTENTS_PLAYER_CLIP = 0x10000 };

/* The kind of ground for the 23 kinds of surface the game knows. */
static const unsigned char kinds[32] = {
    [0] = PLAN_EARTH,  [1] = PLAN_WOOD,   [2] = PLAN_STONE,  [3] = PLAN_WOOD,   [4] = PLAN_WOOD,  [5] = PLAN_STONE,
    [6] = PLAN_EARTH,  [7] = PLAN_EARTH,  [8] = PLAN_GRASS,  [9] = PLAN_METAL,  [10] = PLAN_GRASS, [11] = PLAN_STONE,
    [12] = PLAN_SNOW,  [13] = PLAN_METAL, [14] = PLAN_EARTH, [15] = PLAN_WOOD,  [16] = PLAN_STONE, [17] = PLAN_STONE,
    [18] = PLAN_SAND,  [19] = PLAN_SNOW,  [20] = PLAN_WATER, [21] = PLAN_WOOD,  [22] = PLAN_STONE,
};

/* ---- The work ------------------------------------------------------------------------------------------- */

#define UNIT 4.0f            /* the game's units a cell */
#define STEP_UP 40.0f        /* a step, or a jump onto something */
#define DROP 400.0f
#define HEADROOM 60.0f
#define SAME_FLOOR 18.0f     /* closer surfaces are one floor: a rug, a decal, a kerb */
#define UPSTAIRS 90.0f
#define FARTHEST 32000.0f    /* no place in a map is farther from its middle */
#define AROUND 3000.0f       /* ground beyond the spawn points that can belong to the match */
#define MARGIN 25            /* cells around what was reached */
#define WALL_CELLS 6
#define STRIP 48             /* rows worked on at a time */
#define MOST_SPAWNS 1024
#define MOST_HITS (1 << 23)
#define MOST_FLOORS (1 << 24)

typedef struct {
    float z;
    int next;
    unsigned char kind, floor, water;
} hit_t;

typedef struct {
    float bottom, top;
    int next;
} span_t;

typedef struct {
    short z, ceiling;
    unsigned char kind, reached;
} floor_t;

typedef struct {
    void *data;
    int count, room;
} list_t;

typedef struct {
    planRead_t read;
    void *context;
    planLate_t late;
    unsigned int asked;
    void *part[PARTS];
    int count[PARTS];
    float spawns[MOST_SPAWNS][3];
    int spawnCount;
    float left, bottom, unit;
    int width, height;
    int *first;          /* the first floor of each cell, one more at the end */
    unsigned char *openWater; /* the cells with nothing above their water */
    list_t floors, hits, spans, queue;
    int *hitHead, *spanHead;
} work_t;

/* Room for one more of a list. */
static void *More(list_t *list, size_t size, int most)
{
    if (list->count == list->room) {
        int room = list->room ? list->room * 2 : 4096;
        void *grown;

        if (room > most || !(grown = realloc(list->data, (size_t)room * size)))
            return NULL;
        list->data = grown;
        list->room = room;
    }
    return (char *)list->data + (size_t)list->count++ * size;
}

static int Late(work_t *w)
{
    return !(++w->asked & 1023) && w->late && w->late();
}

static int Usable(float value)
{
    return value > -FARTHEST && value < FARTHEST; /* false for what is no number */
}

/* The parts that are needed, taken from the stream as they pass by. They can lie in any order. */
static planEnd_t ReadFile_(work_t *w)
{
    static unsigned char piece[1 << 16];
    struct {
        int ident, version;
        struct {
            int length, offset;
        } lumps[LUMPS];
    } header;
    int64_t from[PARTS], to[PARTS], at = sizeof(header), end = 0;
    int i;

    if (w->read(w->context, &header, sizeof(header)) != (int)sizeof(header))
        return PLAN_DAMAGED;
    if (header.ident != IDENT || header.version != VERSION)
        return PLAN_OTHER;
    for (i = 0; i < PARTS; ++i) {
        int length = header.lumps[parts[i].lump].length, offset = header.lumps[parts[i].lump].offset;

        if (length < 0 || offset < 0 || length % parts[i].size || (length && offset < (int)sizeof(header)))
            return PLAN_DAMAGED;
        if ((int64_t)offset + length > PLAN_MAX_FILE || length / parts[i].size > parts[i].most)
            return PLAN_LIMIT;
        w->count[i] = length / parts[i].size;
        from[i] = offset;
        to[i] = (int64_t)offset + length;
        if (length && to[i] > end)
            end = to[i];
        if (!(w->part[i] = calloc((size_t)w->count[i] + 1, i == VERTICES ? sizeof(vertex_t) : parts[i].size)))
            return PLAN_LIMIT;
    }
    while (at < end) {
        int want = end - at < (int64_t)sizeof(piece) ? (int)(end - at) : (int)sizeof(piece);

        if (w->read(w->context, piece, want) != want)
            return PLAN_DAMAGED;
        for (i = 0; i < PARTS; ++i) {
            int64_t a = from[i] > at ? from[i] : at, b = to[i] < at + want ? to[i] : at + want;

            if (a >= b)
                continue;
            if (i != VERTICES) {
                memcpy((char *)w->part[i] + (a - from[i]), piece + (a - at), (size_t)(b - a));
                continue;
            }
            /* The place, and the third number of the normal: bytes 0 to 12 and 20 to 24 of 68. */
            for (; a < b; ++a) {
                int byte = (int)((a - from[i]) % 68);
                unsigned char *vertex = (unsigned char *)((vertex_t *)w->part[i] + (a - from[i]) / 68);

                if (byte < 12)
                    vertex[byte] = piece[a - at];
                else if (byte >= 20 && byte < 24)
                    vertex[byte - 8] = piece[a - at];
                else
                    a += (byte < 20 ? 20 : 68) - byte - 1;
            }
        }
        at += want;
        if (w->late && w->late())
            return PLAN_LATE;
    }
    return PLAN_DONE;
}

static planEnd_t CheckFile(work_t *w)
{
    const soup_t *soups = w->part[SOUPS];
    const brush_t *brushes = w->part[BRUSHES];
    const side_t *sides = w->part[SIDES];
    const unsigned short *indices = w->part[INDICES];
    int64_t side = 0;
    int i, k;

    for (i = 0; i < w->count[SOUPS]; ++i) {
        const soup_t *s = &soups[i];

        if (s->material >= w->count[MATERIALS] || s->firstVertex < 0 || s->firstIndex < 0 || s->indices % 3 ||
            (int64_t)s->firstVertex + s->vertices > w->count[VERTICES] ||
            (int64_t)s->firstIndex + s->indices > w->count[INDICES])
            return PLAN_DAMAGED;
        for (k = 0; k < s->indices; ++k)
            if (indices[s->firstIndex + k] >= s->vertices)
                return PLAN_DAMAGED;
        if (Late(w))
            return PLAN_LATE;
    }
    for (i = 0; i < w->count[BRUSHES]; ++i) {
        const brush_t *b = &brushes[i];

        if (b->sides < 6 || b->material < 0 || b->material >= w->count[MATERIALS] || side + b->sides > w->count[SIDES])
            return PLAN_DAMAGED;
        for (k = 6; k < b->sides; ++k)
            if (sides[side + k].u.plane < 0 || sides[side + k].u.plane >= w->count[PLANES])
                return PLAN_DAMAGED;
        side += b->sides;
    }
    return PLAN_DONE;
}

/* ---- Spawn points: "classname" "mp_..._spawn..." with an "origin" ----------------------------------------- */

/* The text between the next two quotation marks, at most `room` - 1 of it. Returns where to go on, NULL at the end
 * of the entity or of the text. */
static const char *Quoted(const char *at, char *word, int room)
{
    int length = 0;

    while (*at && *at != '"' && *at != '}')
        ++at;
    if (*at != '"')
        return NULL;
    for (++at; *at && *at != '"'; ++at)
        if (length < room - 1)
            word[length++] = *at;
    word[length] = '\0';
    return *at ? at + 1 : NULL;
}

static int Place(const char *text, float place[3])
{
    int i;

    for (i = 0; i < 3; ++i) {
        char *end;

        place[i] = strtof(text, &end);
        if (end == text || !Usable(place[i]))
            return 0;
        text = end;
    }
    return 1;
}

static void FindSpawns(work_t *w)
{
    const char *at = w->part[ENTITIES]; /* ends with a zero of its own */

    while ((at = strchr(at, '{')) && w->spawnCount < MOST_SPAWNS) {
        char key[32], value[128];
        const char *next;
        float place[3];
        int spawn = 0, placed = 0;

        for (++at; (next = Quoted(at, key, sizeof(key))) && (next = Quoted(next, value, sizeof(value))); at = next) {
            if (!strcmp(key, "classname"))
                spawn = !strncmp(value, "mp_", 3) && strstr(value, "_spawn");
            else if (!strcmp(key, "origin"))
                placed = Place(value, place);
        }
        if (spawn && placed)
            memcpy(w->spawns[w->spawnCount++], place, sizeof(place));
    }
}

/* ---- The floors of each cell, a strip of rows at a time ---------------------------------------------------- */

/* The cells whose middle a triangle covers, in the rows from `row` to `row` + STRIP. */
static planEnd_t AddTriangle(work_t *w, const vertex_t *const corner[3], const hit_t *kind, int row)
{
    float x[3], y[3], low = FARTHEST, high = -FARTHEST, area, slopeX, slopeY;
    int i, cy, from, to;

    for (i = 0; i < 3; ++i) {
        x[i] = (corner[i]->at[0] - w->left) / w->unit - .5f;
        y[i] = (corner[i]->at[1] - w->bottom) / w->unit - .5f;
        low = fminf(low, corner[i]->at[2]);
        high = fmaxf(high, corner[i]->at[2]);
    }
    from = (int)ceilf(fmaxf(fminf(y[0], fminf(y[1], y[2])), (float)row));
    to = (int)floorf(fminf(fmaxf(y[0], fmaxf(y[1], y[2])), (float)(row + STRIP < w->height ? row + STRIP : w->height) - .5f));
    if (from > to)
        return PLAN_DONE;
    area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
    if (fabsf(area) < 1e-4f)
        return PLAN_DONE;
    slopeX = ((corner[1]->at[2] - corner[0]->at[2]) * (y[2] - y[0]) - (corner[2]->at[2] - corner[0]->at[2]) * (y[1] - y[0])) / area;
    slopeY = ((corner[2]->at[2] - corner[0]->at[2]) * (x[1] - x[0]) - (corner[1]->at[2] - corner[0]->at[2]) * (x[2] - x[0])) / area;
    for (cy = from; cy <= to; ++cy) {
        float left = 1e9f, right = -1e9f;
        int cx, last;

        for (i = 0; i < 3; ++i) {
            int j = (i + 1) % 3;
            float a = y[i], b = y[j], middle = (float)cy, cross;

            if ((a > middle) == (b > middle) && a != middle && b != middle)
                continue;
            if (a == b) {
                left = fminf(left, fminf(x[i], x[j]));
                right = fmaxf(right, fmaxf(x[i], x[j]));
                continue;
            }
            cross = x[i] + (x[j] - x[i]) * (middle - a) / (b - a);
            left = fminf(left, cross);
            right = fmaxf(right, cross);
        }
        cx = (int)ceilf(fmaxf(left - 1e-3f, 0));
        last = (int)floorf(fminf(right + 1e-3f, (float)w->width - 1));
        if (Late(w))
            return PLAN_LATE;
        for (; cx <= last; ++cx) {
            int cell = (cy - row) * w->width + cx;
            hit_t *hit = More(&w->hits, sizeof(*hit), MOST_HITS);

            if (!hit)
                return PLAN_LIMIT;
            *hit = *kind;
            hit->z = fminf(high, fmaxf(low, corner[0]->at[2] + slopeX * ((float)cx - x[0]) + slopeY * ((float)cy - y[0])));
            hit->next = w->hitHead[cell];
            w->hitHead[cell] = w->hits.count - 1;
        }
    }
    return PLAN_DONE;
}

static planEnd_t AddSurfaces(work_t *w, int row)
{
    const material_t *materials = w->part[MATERIALS];
    const soup_t *soups = w->part[SOUPS];
    const unsigned short *indices = w->part[INDICES];
    float north = w->bottom + (float)(row + STRIP) * w->unit, south = w->bottom + (float)row * w->unit;
    int i, k, n;

    for (i = 0; i < w->count[SOUPS]; ++i) {
        const soup_t *s = &soups[i];
        const material_t *m = &materials[s->material];
        const vertex_t *vertices = (const vertex_t *)w->part[VERTICES] + s->firstVertex;
        hit_t kind = { 0, -1, kinds[(m->surface >> 20) & 31], 0, 0 };
        unsigned char walkable;

        kind.water = kind.kind == PLAN_WATER || (m->contents & CONTENTS_WATER) != 0;
        /* What a player walks through is no floor and no ceiling: leaves, curtains, the sky, a painted horizon. */
        if ((m->surface & SURFACE_SKY) || !memcmp(m->name, "backdrop", 8) ||
            (!kind.water && !(m->contents & (CONTENTS_SOLID | CONTENTS_PLAYER_CLIP))))
            continue;
        walkable = !kind.water;
        for (k = 0; k < s->indices; k += 3) {
            const vertex_t *corner[3];
            float a[3], b[3], normal[3], length;
            planEnd_t end;

            for (n = 0; n < 3; ++n) {
                corner[n] = &vertices[indices[s->firstIndex + k + n]];
                if (!Usable(corner[n]->at[0]) || !Usable(corner[n]->at[1]) || !Usable(corner[n]->at[2]))
                    break;
            }
            if (Late(w))
                return PLAN_LATE;
            if (n < 3 || (corner[0]->at[1] < south && corner[1]->at[1] < south && corner[2]->at[1] < south) ||
                (corner[0]->at[1] > north && corner[1]->at[1] > north && corner[2]->at[1] > north))
                continue;
            for (n = 0; n < 3; ++n) {
                a[n] = corner[1]->at[n] - corner[0]->at[n];
                b[n] = corner[2]->at[n] - corner[0]->at[n];
            }
            for (n = 0; n < 3; ++n)
                normal[n] = a[(n + 1) % 3] * b[(n + 2) % 3] - a[(n + 2) % 3] * b[(n + 1) % 3];
            length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            kind.floor = walkable && length > 0 && fabsf(normal[2]) > .7f * length &&
                         corner[0]->up + corner[1]->up + corner[2]->up > 0;
            if ((end = AddTriangle(w, corner, &kind, row)) != PLAN_DONE)
                return end;
        }
    }
    return PLAN_DONE;
}

/* The brushes that stop a player: walls, and what only stands for a crate, a car, a gun. */
static planEnd_t AddBrushes(work_t *w, int row)
{
    const material_t *materials = w->part[MATERIALS];
    const brush_t *brushes = w->part[BRUSHES];
    const plane_t *planes = w->part[PLANES];
    const side_t *side = w->part[SIDES];
    int i, k;

    for (i = 0; i < w->count[BRUSHES]; side += brushes[i++].sides) {
        float low[3], high[3];
        int cx, cy, x0, x1, y0, y1;

        if (!(materials[brushes[i].material].contents & (CONTENTS_SOLID | CONTENTS_PLAYER_CLIP)))
            continue;
        for (k = 0; k < 3; ++k) {
            low[k] = fmaxf(side[2 * k].u.bound, -FARTHEST);
            high[k] = fminf(side[2 * k + 1].u.bound, FARTHEST);
            if (!(low[k] < high[k]))
                break;
        }
        if (k < 3)
            continue;
        x0 = (int)ceilf(fmaxf((low[0] - w->left) / w->unit - .5f, 0));
        x1 = (int)floorf(fminf((high[0] - w->left) / w->unit - .5f, (float)w->width - 1));
        y0 = (int)ceilf(fmaxf((low[1] - w->bottom) / w->unit - .5f, (float)row));
        y1 = (int)floorf(fminf((high[1] - w->bottom) / w->unit - .5f, (float)(row + STRIP < w->height ? row + STRIP : w->height) - 1));
        for (cy = y0; cy <= y1; ++cy) {
            float y = w->bottom + ((float)cy + .5f) * w->unit;

            for (cx = x0; cx <= x1; ++cx) {
                float x = w->left + ((float)cx + .5f) * w->unit, bottom = low[2], top = high[2];
                span_t *span;

                for (k = 6; k < brushes[i].sides && bottom < top; ++k) {
                    const plane_t *p = &planes[side[k].u.plane];
                    float rest = p->distance - p->normal[0] * x - p->normal[1] * y;

                    if (fabsf(p->normal[2]) < 1e-4f) {
                        if (!(rest >= 0))
                            top = bottom;
                    } else if (p->normal[2] > 0) {
                        top = fminf(top, rest / p->normal[2]);
                    } else {
                        bottom = fmaxf(bottom, rest / p->normal[2]);
                    }
                }
                if (Late(w))
                    return PLAN_LATE;
                if (!(bottom < top))
                    continue;
                if (!(span = More(&w->spans, sizeof(*span), MOST_HITS)))
                    return PLAN_LIMIT;
                span->bottom = bottom;
                span->top = top;
                span->next = w->spanHead[(cy - row) * w->width + cx];
                w->spanHead[(cy - row) * w->width + cx] = w->spans.count - 1;
            }
        }
    }
    return PLAN_DONE;
}

static int ByHeight(const void *a, const void *b)
{
    float x = ((const hit_t *)a)->z, y = ((const hit_t *)b)->z;

    return (x > y) - (x < y);
}

/* The floors of one cell with room to stand on. Water is neither a floor nor a ceiling: whoever stands under its
 * surface stands in the water. */
static planEnd_t AddFloors(work_t *w, int cell, unsigned char *openWater)
{
    const span_t *spans = w->spans.data;
    hit_t column[PLAN_MAX_LAYERS];
    int count = 0, i, k;

    for (i = w->hitHead[cell]; i >= 0 && count < PLAN_MAX_LAYERS; i = ((const hit_t *)w->hits.data)[i].next)
        column[count++] = ((const hit_t *)w->hits.data)[i];
    qsort(column, (size_t)count, sizeof(*column), ByHeight);
    *openWater = count && column[count - 1].water;
    for (i = 0; i < count; ++i) {
        float z = column[i].z, ceiling = FARTHEST;
        int water = 0;
        floor_t *floor;

        if (!column[i].floor)
            continue;
        for (k = i + 1; k < count && ceiling == FARTHEST; ++k)
            if (!column[k].water && column[k].z > z + 8)
                ceiling = column[k].z;
        for (k = w->spanHead[cell]; k >= 0; k = spans[k].next)
            if (spans[k].top > z + 20 && spans[k].bottom < ceiling)
                ceiling = spans[k].bottom;
        if (ceiling < z + HEADROOM)
            continue;
        for (k = i + 1; k < count; ++k)
            water |= column[k].water && column[k].z > z + 8 && column[k].z < ceiling;
        if (!(floor = More(&w->floors, sizeof(*floor), MOST_FLOORS)))
            return PLAN_LIMIT;
        floor->z = (short)z;
        floor->ceiling = (short)ceiling;
        floor->kind = water ? PLAN_WATER : column[i].kind;
        floor->reached = 0;
    }
    return PLAN_DONE;
}

static planEnd_t FindFloors(work_t *w)
{
    size_t strip = (size_t)w->width * STRIP;
    int row, i;

    w->first = malloc(((size_t)w->width * w->height + 1) * sizeof(int));
    w->openWater = calloc((size_t)w->width, (size_t)w->height);
    w->hitHead = malloc(strip * sizeof(int));
    w->spanHead = malloc(strip * sizeof(int));
    if (!w->first || !w->openWater || !w->hitHead || !w->spanHead)
        return PLAN_LIMIT;
    for (row = 0; row < w->height; row += STRIP) {
        int cells = w->width * (row + STRIP < w->height ? STRIP : w->height - row);
        planEnd_t end;

        memset(w->hitHead, 0xff, strip * sizeof(int));
        memset(w->spanHead, 0xff, strip * sizeof(int));
        w->hits.count = w->spans.count = 0;
        if ((end = AddSurfaces(w, row)) != PLAN_DONE || (end = AddBrushes(w, row)) != PLAN_DONE)
            return end;
        for (i = 0; i < cells; ++i) {
            w->first[row * w->width + i] = w->floors.count;
            if ((end = AddFloors(w, i, &w->openWater[row * w->width + i])) != PLAN_DONE)
                return end;
        }
        if (w->late && w->late())
            return PLAN_LATE;
    }
    w->first[w->width * w->height] = w->floors.count;
    return PLAN_DONE;
}

/* ---- The walk ---------------------------------------------------------------------------------------------- */

/* A place in the queue is a cell and the number of its floor. */
static planEnd_t Reach(work_t *w, int cell, int number)
{
    unsigned int *place = More(&w->queue, sizeof(*place), MOST_FLOORS);

    if (!place)
        return PLAN_LIMIT;
    *place = (unsigned int)cell * PLAN_MAX_LAYERS + (unsigned int)number;
    ((floor_t *)w->floors.data)[w->first[cell] + number].reached = 1;
    return PLAN_DONE;
}

static planEnd_t Walk(work_t *w)
{
    floor_t *floors = w->floors.data;
    planEnd_t end;
    int i, k, at;

    for (i = 0; i < w->spawnCount; ++i) {
        int x = (int)floorf((w->spawns[i][0] - w->left) / w->unit), y = (int)floorf((w->spawns[i][1] - w->bottom) / w->unit);
        int cell = y * w->width + x, best = -1;

        if (x < 0 || y < 0 || x >= w->width || y >= w->height)
            continue;
        for (k = w->first[cell]; k < w->first[cell + 1]; ++k)
            if (floors[k].z < w->spawns[i][2] + STEP_UP)
                best = k;
        if (best >= 0 && !floors[best].reached && (end = Reach(w, cell, best - w->first[cell])) != PLAN_DONE)
            return end;
    }
    for (at = 0; at < w->queue.count; ++at) {
        unsigned int place = ((const unsigned int *)w->queue.data)[at];
        int cell = (int)(place / PLAN_MAX_LAYERS), x = cell % w->width, y = cell / w->width;
        float z = floors[w->first[cell] + (int)(place % PLAN_MAX_LAYERS)].z;
        int beside[4];

        beside[0] = x > 0 ? cell - 1 : -1;
        beside[1] = x < w->width - 1 ? cell + 1 : -1;
        beside[2] = y > 0 ? cell - w->width : -1;
        beside[3] = y < w->height - 1 ? cell + w->width : -1;
        for (i = 0; i < 4; ++i) {
            if (beside[i] < 0)
                continue;
            for (k = w->first[beside[i]]; k < w->first[beside[i] + 1]; ++k) {
                const floor_t *f = &floors[k];

                /* A way down must be open above, too. */
                if (f->reached || f->z > z + STEP_UP || f->z < z - DROP || f->ceiling < z + 50)
                    continue;
                if ((end = Reach(w, beside[i], k - w->first[beside[i]])) != PLAN_DONE)
                    return end;
            }
        }
        if (Late(w))
            return PLAN_LATE;
    }
    return w->queue.count ? PLAN_DONE : PLAN_NO_START;
}

/* ---- The pictures ------------------------------------------------------------------------------------------ */

static unsigned char Value(const mapPlan_t *plan, const floor_t *floor)
{
    float level = (floor->z - plan->low) / (plan->high - plan->low) * (PLAN_LEVELS - 1) + .5f;

    return (unsigned char)(PLAN_FIRST + floor->kind * PLAN_LEVELS + (int)fminf(PLAN_LEVELS - 1, fmaxf(0, level)));
}

/* The heights the levels are spread over, without the last half percent on either side: one deep well would
 * otherwise make a whole village flat. */
static planEnd_t FindHeights(mapPlan_t *plan, const work_t *w)
{
    const floor_t *floors = w->floors.data;
    int *heights = calloc(65536, sizeof(int)), i, sum = 0, spare = w->queue.count / 200;

    if (!heights)
        return PLAN_LIMIT;
    for (i = 0; i < w->floors.count; ++i)
        heights[floors[i].z + 32768] += floors[i].reached;
    for (i = 0; (sum += heights[i]) <= spare; ++i)
        ;
    plan->low = (float)(i - 32768);
    for (i = 65535, sum = 0; (sum += heights[i]) <= spare; --i)
        ;
    plan->high = fmaxf((float)(i - 32768), plan->low + 1);
    free(heights);
    return PLAN_DONE;
}

static planEnd_t Draw(mapPlan_t *plan, const work_t *w)
{
    const floor_t *floors = w->floors.data;
    int left = w->width, right = 0, bottom = w->height, top = 0, i, x, y;
    planEnd_t end = FindHeights(plan, w);

    if (end != PLAN_DONE)
        return end;
    for (i = 0; i < w->queue.count; ++i) {
        int cell = (int)(((const unsigned int *)w->queue.data)[i] / PLAN_MAX_LAYERS);

        x = cell % w->width;
        y = cell / w->width;
        left = x < left ? x : left;
        right = x > right ? x : right;
        bottom = y < bottom ? y : bottom;
        top = y > top ? y : top;
    }
    left = left > MARGIN ? left - MARGIN : 0;
    bottom = bottom > MARGIN ? bottom - MARGIN : 0;
    right = right + MARGIN < w->width ? right + MARGIN : w->width - 1;
    top = top + MARGIN < w->height ? top + MARGIN : w->height - 1;
    plan->width = right - left + 1;
    plan->height = top - bottom + 1;
    plan->unit = w->unit;
    plan->left = w->left + (float)left * w->unit;
    plan->top = w->bottom + (float)(top + 1) * w->unit;
    plan->ground = calloc((size_t)plan->width, (size_t)plan->height);
    plan->upper = calloc((size_t)plan->width, (size_t)plan->height);
    if (!plan->ground || !plan->upper)
        return PLAN_LIMIT;
    for (y = 0; y < plan->height; ++y)
        for (x = 0; x < plan->width; ++x) {
            int cell = (top - y) * w->width + left + x, k;
            const floor_t *lowest = NULL, *highest = NULL;

            for (k = w->first[cell]; k < w->first[cell + 1]; ++k)
                if (floors[k].reached) {
                    lowest = lowest ? lowest : &floors[k];
                    highest = &floors[k];
                }
            if (!lowest) {
                /* Water nobody gets into still says where on the map one is. */
                if (w->openWater[cell])
                    plan->ground[y * plan->width + x] = PLAN_FIRST + PLAN_WATER * PLAN_LEVELS + PLAN_LEVELS / 2;
                continue;
            }
            plan->ground[y * plan->width + x] = Value(plan, lowest);
            if (highest->z > lowest->z + UPSTAIRS) {
                plan->upper[y * plan->width + x] = Value(plan, highest);
                plan->upstairs = 1;
            }
        }
    return PLAN_DONE;
}

/* What was not reached but lies next to a floor is a wall: along the rows first, then along the columns. */
static void DrawWalls(mapPlan_t *plan)
{
    int pass, line, i, k;

    for (pass = 0; pass < 2; ++pass) {
        int lines = pass ? plan->width : plan->height, length = pass ? plan->height : plan->width, step = pass ? plan->width : 1;

        for (line = 0; line < lines; ++line) {
            unsigned char *cells = plan->ground + (pass ? line : line * plan->width);

            for (i = 0; i < length; ++i) {
                if (cells[i * step] < PLAN_FIRST)
                    continue;
                for (k = i - 1; k >= 0 && k >= i - WALL_CELLS && cells[k * step] < PLAN_FIRST; --k)
                    cells[k * step] = PLAN_WALL;
                for (k = i + 1; k < length && k <= i + WALL_CELLS && cells[k * step] < PLAN_FIRST; ++k)
                    cells[k * step] = PLAN_WALL;
            }
        }
    }
}

/* The part of the map around the spawn points, in cells of UNIT, or of twice that and so on for a very large one. */
static void SetGrid(work_t *w)
{
    float low[2] = { FARTHEST, FARTHEST }, high[2] = { -FARTHEST, -FARTHEST }, side;
    int i, k;

    for (i = 0; i < w->spawnCount; ++i)
        for (k = 0; k < 2; ++k) {
            low[k] = fminf(low[k], w->spawns[i][k]);
            high[k] = fmaxf(high[k], w->spawns[i][k]);
        }
    for (k = 0; k < 2; ++k) {
        const vertex_t *vertices = w->part[VERTICES];
        float from = FARTHEST, to = -FARTHEST;

        for (i = 0; i < w->count[VERTICES]; ++i)
            if (Usable(vertices[i].at[k])) {
                from = fminf(from, vertices[i].at[k]);
                to = fmaxf(to, vertices[i].at[k]);
            }
        low[k] = floorf(fmaxf(low[k] - AROUND, fminf(from, low[k]))) - MARGIN * UNIT;
        high[k] = ceilf(fminf(high[k] + AROUND, fmaxf(to, high[k]))) + MARGIN * UNIT;
    }
    side = fmaxf(high[0] - low[0], high[1] - low[1]);
    for (w->unit = UNIT; side / w->unit + 2 > (float)PLAN_MAX_SIDE; w->unit *= 2)
        ;
    w->left = low[0];
    w->bottom = low[1];
    w->width = (int)((high[0] - low[0]) / w->unit) + 1;
    w->height = (int)((high[1] - low[1]) / w->unit) + 1;
}

planEnd_t MapPlan_Make(mapPlan_t *plan, planRead_t read, void *context, planLate_t late)
{
    work_t *w = calloc(1, sizeof(*w));
    planEnd_t end = PLAN_LIMIT;
    int i;

    memset(plan, 0, sizeof(*plan));
    if (!w)
        return PLAN_LIMIT;
    w->read = read;
    w->context = context;
    w->late = late;
    if ((end = ReadFile_(w)) == PLAN_DONE && (end = CheckFile(w)) == PLAN_DONE) {
        FindSpawns(w);
        if (!w->spawnCount) {
            end = PLAN_NO_START;
        } else {
            SetGrid(w);
            if ((end = FindFloors(w)) == PLAN_DONE && (end = Walk(w)) == PLAN_DONE && (end = Draw(plan, w)) == PLAN_DONE)
                DrawWalls(plan);
        }
    }
    for (i = 0; i < PARTS; ++i)
        free(w->part[i]);
    free(w->floors.data);
    free(w->hits.data);
    free(w->spans.data);
    free(w->queue.data);
    free(w->first);
    free(w->openWater);
    free(w->hitHead);
    free(w->spanHead);
    free(w);
    if (end != PLAN_DONE)
        MapPlan_Free(plan);
    return end;
}

void MapPlan_Free(mapPlan_t *plan)
{
    free(plan->ground);
    free(plan->upper);
    memset(plan, 0, sizeof(*plan));
}
