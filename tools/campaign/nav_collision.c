#include "probe.h"
#include "nav.h"
#include "vehicle.h"
#include "collision.h"

extern clipMap_t cm;
extern int CM_BoxTrace(trace_t *, const float *, const float *, const float *, const float *,
                       clipHandle_t, int);
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

typedef struct {
    SpId id;
    float origin[3], angles[3];
    int solid, closed;
    unsigned brush;
    int recheck;
} Brush;

typedef struct {
    SpWorld *world;
    Nav *graph;
    unsigned count;
    int dirty;
    NavBounds *bounds;
    Brush items[];
} Obstacles;

static int Hit(const trace_t *t)
{
    return t->startsolid || t->allsolid || t->fraction < 1;
}

/* A movement sweep stops on the first obstruction. A downward probe
   must keep the highest supporting surface across all live brushes. */
static int Brushes(Obstacles *list, trace_t *hit, const float *from, const float *to,
                   const float *mins, const float *maxs, int mask, int walking, int stop)
{
    for (unsigned i = 0; i < list->count; i++) {
        SpBody *b = SpBodyFor(list->world, list->items[i].id);
        if (!b || (!b->solid && !(walking && list->items[i].closed)) ||
            !b->brush || b->brush >= (unsigned)cm.numSubModels)
            continue;
        SpPose *pose = &list->world->host->entities[b->id.slot].pose;
        cmodel_t *model = cm.cmodels+b->brush;
        if (!pose->angles[0] && !pose->angles[1] && !pose->angles[2]) {
            int k = 0;
            for (; k < 3; k++)
                if (fmaxf(from[k], to[k])+maxs[k]+1 < pose->origin[k]+model->mins[k] ||
                    fminf(from[k], to[k])+mins[k]-1 > pose->origin[k]+model->maxs[k])
                    break;
            if (k < 3)
                continue;
        }
        CM_TransformedBoxTrace(hit, from, to, mins, maxs, b->brush, mask,
                               pose->origin, pose->angles);
        if (stop && Hit(hit)) return 2;
    }
    return 0;
}

/* Keep authored coordinates for script distances and graph costs. Use the
   same short drop as the character renderer for the physical hull. A mark
   high above a drop, in solid ground or over a steep slope stays put. */
static int Feet(Obstacles *list, const float *mark, float *feet, int mask)
{
    vec3_t to, mins = {-4,-4,0}, maxs = {4,4,8};
    memcpy(feet,mark,sizeof(vec3_t));
    memcpy(to,mark,sizeof(to));
    to[2] -= NAV_MARK_DROP;
    trace_t hit;
    CM_BoxTrace(&hit,mark,to,mins,maxs,0,mask);
    Brushes(list,&hit,mark,to,mins,maxs,mask,0,0);
    if (hit.startsolid || hit.fraction >= 1 || hit.normal[2] <= .65f) return 0;
    feet[2] -= hit.fraction*NAV_MARK_DROP;
    return 1;
}

/* Return 1 for the world, 2 for a brush or NAV_HIT_VEHICLE. Sight positions
   are already at eye level. The graph audit tests raw authored links. */
static int Trace(void *context, const float *from, const float *to, int stance)
{
    Obstacles *list = context;
    vec3_t start, end;
    int airborne = stance & NAV_AIR;
    int climb = stance & NAV_CLIMB;
    int step = stance & NAV_STEP;
    int walking = stance & NAV_WALK;
    int mask = (stance & NAV_PLAYER) || !list->graph->groundMarks ? NAV_PLAYER_MASK : NAV_SOLDIER_MASK;
    if (!(stance & NAV_ANY)) mask = NavRayMask(stance);
    stance &= NAV_ANY;
    if (stance && !airborne && list->graph->groundMarks) {
        int supported = Feet(list,from,start,mask);
        supported &= Feet(list,to,end,mask);
        if (step && (!supported || fabsf(end[2]-start[2]) > 18)) return 1;
        from = start;
        to = end;
    }
    /* A climbing actor faces the rungs with hands and feet on the
       surface. Sweep the torso separately from the walking hull. */
    float width = climb ? 6 : stance ? 15 : 0;
    float height = stance == NAV_STAND ? 72 : stance == NAV_CROUCH ? 50 : stance ? 30 : 0;
    vec3_t mins = {-width, -width, 0}, maxs = {width, width, height};
    trace_t hit;
    CM_BoxTrace(&hit, from, to, mins, maxs, 0, mask);
    /* Authored feet can sit a few units inside sloping ground. Recheck
       with the ordinary step clearance, keeping the full torso and head. */
    if (stance && !airborne && Hit(&hit)) {
        mins[2] = 18;
        CM_BoxTrace(&hit, from, to, mins, maxs, 0, mask);
    }
    if (Hit(&hit))
        return 1;
    /* A vehicle can cross a link and leave between two steps. Keep
       its current position out of the graph's cached clearance. */
    if (walking && stance && mask == NAV_SOLDIER_MASK) {
        SpWorld *w = list->world;
        for (unsigned j = 0; j < w->traceCount; ++j) {
            SpBody *b = w->bodies+w->traceSlots[j];
            if (b->solid && !b->brush && VehicleClip(w,b->id,(SpId){0},&hit,
                    from,to,mins,maxs,mask)) return NAV_HIT_VEHICLE;
        }
    }
    if (!Brushes(list,&hit,from,to,mins,maxs,mask,stance,1)) return 0;
    /* A low step can belong to a solid script brush just as it can to
       the world. Check the same raised hull against all brushes. */
    if (!stance || airborne || mins[2]) return 2;
    mins[2] = 18;
    hit = (trace_t){.fraction=1};
    return Brushes(list,&hit,from,to,mins,maxs,mask,stance,1);
}

static int BlockBrush(void *context, SpId id, int closed)
{
    Obstacles *list = context;
    for (unsigned i = 0; i < list->count; i++) {
        Brush *item = list->items+i;
        if (item->id.generation == id.generation && item->id.slot == id.slot) {
            if (item->closed != closed)
                list->dirty = item->recheck = 1;
            item->closed = closed;
            return 1;
        }
    }
    return 0;
}

/* Rechecking every path in a large map for every step of a moving door
   can stall the player. Cover both old and new bounds, including the
   actor hull. A rotated brush uses a conservative radius about its pivot. */
static NavBounds Bounds(const Brush *item)
{
    NavBounds box;
    cmodel_t *m = cm.cmodels+item->brush;
    float r = 0;
    for (int i = 0; i < 3; ++i)
        r += fmaxf(fabsf(m->mins[i]),fabsf(m->maxs[i]));
    int turn = item->angles[0] || item->angles[1] || item->angles[2];
    for (int i = 0; i < 3; ++i) {
        float a = item->origin[i] + (turn ? -r : m->mins[i]);
        float b = item->origin[i] + (turn ? r : m->maxs[i]);
        box.lo[i] = a - (i == 2 ? 138 : 17);
        /* Recheck elevated marks whose grounded hull can touch the brush. */
        box.hi[i] = b + (i == 2 ? NAV_MARK_DROP+2 : 17);
    }
    return box;
}

static int Changed(void *context)
{
    Obstacles *list = context;
    unsigned count = 0;
    list->dirty = 0;
    for (unsigned i = 0; i < list->count; i++) {
        Brush *item = list->items+i;
        SpBody *b = SpBodyFor(list->world, item->id);
        int solid = b && b->brush && b->brush < (unsigned)cm.numSubModels &&
                    (b->solid || item->closed);
        SpPose *pose = &list->world->host->entities[item->id.slot].pose;
        if (!item->recheck && solid == item->solid && (!solid ||
            (!memcmp(item->origin,pose->origin,sizeof(item->origin)) &&
             !memcmp(item->angles,pose->angles,sizeof(item->angles)) && item->brush == b->brush)))
            continue;
        item->recheck = 0;
        if (item->solid) list->bounds[count++] = Bounds(item);
        item->solid = solid;
        if (!solid) continue;
        item->brush = b->brush;
        memcpy(item->origin,pose->origin,sizeof(item->origin));
        memcpy(item->angles,pose->angles,sizeof(item->angles));
        list->bounds[count++] = Bounds(item);
    }
    if (list->graph && count)
        NavCheckNear(list->graph,list->bounds,count);
    return 0;
}

static float ItemTrace(SpWorld *w, const float *from, const float *to, float *normal)
{
    trace_t hit = {0};
    SpTrace(w,&hit,from,to,(vec3_t){-1,-1,-1},(vec3_t){1,1,1},0x491);
    if (hit.startsolid) return -1;
    if (hit.fraction < 1) memcpy(normal,hit.normal,sizeof(hit.normal));
    return hit.fraction;
}

int NavCollision(Nav *g)
{
    g->world->itemTrace = ItemTrace;
    SpHost *h = g->world->host;
    Obstacles *list = SpAlloc(h, sizeof(*list)+h->count*sizeof(Brush));
    if (!list)
        return 0;
    list->world = g->world;
    for (unsigned i = 1; i < h->count; i++) {
        SpBody *b = g->world->bodies+i;
        if (b->brush && !b->trigger) {
            if (b->brush >= (unsigned)cm.numSubModels)
                return 0;
            list->items[list->count++].id = b->id;
        }
    }
    /* A moved brush can uncover links at its old pose and block others
       at its new one. The list is scratch space for one update. */
    list->bounds = SpAlloc(h,2*list->count*sizeof(*list->bounds));
    if (!list->bounds) return 0;
    g->blockBrush = BlockBrush;
    g->changed = Changed;
    Changed(list);
    list->graph = g;
    g->trace = Trace;
    g->context = list;
    NavCheckLinks(g);
    return 1;
}

#include "save_nav.inc"
