#include "probe.h"
#include "collision.h"

extern clipMap_t cm;
extern int CM_BoxTrace(trace_t *, const float *, const float *, const float *, const float *,
                       clipHandle_t, int);
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

int SpContactBrush(const SpBody *b, const SpPose *pose, const float *point)
{
    static const float mins[3] = {-15,-15,0}, maxs[3] = {15,15,72};
    trace_t hit = {0};
    if (!b->brush || b->brush >= (unsigned)cm.numSubModels)
        return 0;
    hit.fraction = 1;
    CM_TransformedBoxTrace(&hit, point, point, mins, maxs, b->brush, -1,
                           pose->origin, pose->angles);
    return hit.startsolid || hit.allsolid;
}

/* Preserve the world fraction while clipping against each live brush. */
SpId SpTrace(SpWorld *w, trace_t *hit, const float *from, const float *to,
             const float *mins, const float *maxs, int mask)
{
    SpId surface = {0};
    CM_BoxTrace(hit, from, to, mins, maxs, 0, mask);
    for (unsigned i = 1; i < w->host->count; i++) {
        SpBody *b = &w->bodies[i];
        if (!b->solid || !b->brush || b->brush >= (unsigned)cm.numSubModels)
            continue;
        SpEntity *e = SpResolve(w->host, b->id);
        if (!e)
            continue;
        float old = hit->fraction;
        CM_TransformedBoxTrace(hit, from, to, mins, maxs, b->brush, mask,
                               e->pose.origin, e->pose.angles);
        if (hit->fraction < old)
            surface = b->id;
    }
    return surface;
}
