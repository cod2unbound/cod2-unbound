#include "probe.h"
#include "nav.h"

extern clipMap_t cm;
extern int CM_BoxTrace(trace_t *, const float *, const float *, const float *, const float *,
                       clipHandle_t, int);
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

typedef struct {
    SpId id;
    float origin[3], angles[3];
    int solid, closed;
} Brush;

typedef struct {
    SpWorld *world;
    unsigned count;
    int dirty;
    Brush items[];
} Obstacles;

static int Hit(const trace_t *t)
{
    return t->startsolid || t->allsolid || t->fraction < 1;
}

/* Return 1 for the world and 2 for a live solid brush. Positions in the
   graph are feet, sight positions are already at eye level. */
static int Trace(void *context, const float *from, const float *to, int stance)
{
    Obstacles *list = context;
    float width = stance ? 15 : 0;
    float height = stance == NAV_STAND ? 72 : stance == NAV_CROUCH ? 50 : stance ? 30 : 0;
    vec3_t mins = {-width, -width, 0}, maxs = {width, width, height};
    int mask = stance ? 0x02810011 : 0x02802001;
    trace_t hit;
    CM_BoxTrace(&hit, from, to, mins, maxs, 0, mask);
    /* Authored feet can sit a few units inside sloping ground. Recheck
       with the ordinary step clearance, keeping the full torso and head. */
    if (stance && Hit(&hit)) {
        mins[2] = 18;
        CM_BoxTrace(&hit, from, to, mins, maxs, 0, mask);
    }
    if (Hit(&hit))
        return 1;
    for (unsigned i = 0; i < list->count; i++) {
        SpBody *b = SpBodyFor(list->world, list->items[i].id);
        if (!b || (!b->solid && !(stance && list->items[i].closed)) ||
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
        CM_TransformedBoxTrace(&hit, from, to, mins, maxs, b->brush, mask,
                               pose->origin, pose->angles);
        if (Hit(&hit))
            return 2;
    }
    return 0;
}

static int BlockBrush(void *context, SpId id, int closed)
{
    Obstacles *list = context;
    for (unsigned i = 0; i < list->count; i++) {
        Brush *item = list->items+i;
        if (item->id.generation == id.generation && item->id.slot == id.slot) {
            list->dirty |= item->closed != closed;
            item->closed = closed;
            return 1;
        }
    }
    return 0;
}

static int Changed(void *context)
{
    Obstacles *list = context;
    int changed = list->dirty;
    list->dirty = 0;
    for (unsigned i = 0; i < list->count; i++) {
        Brush *item = list->items+i;
        SpBody *b = SpBodyFor(list->world, item->id);
        int solid = b && (b->solid || item->closed);
        if (solid != item->solid) {
            item->solid = solid;
            changed = 1;
        }
        if (!solid)
            continue;
        SpPose *pose = &list->world->host->entities[item->id.slot].pose;
        if (memcmp(item->origin, pose->origin, sizeof(item->origin)) ||
            memcmp(item->angles, pose->angles, sizeof(item->angles))) {
            memcpy(item->origin, pose->origin, sizeof(item->origin));
            memcpy(item->angles, pose->angles, sizeof(item->angles));
            changed = 1;
        }
    }
    return changed;
}

int NavCollision(Nav *g)
{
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
    g->blockBrush = BlockBrush;
    g->changed = Changed;
    Changed(list);
    g->trace = Trace;
    g->context = list;
    NavCheckLinks(g);
    return 1;
}
