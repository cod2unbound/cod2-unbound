/* Prefer the map's inline collision model. Some vehicles have none.
   Sweep a conservative hull there, expanded by the moving box. */
#include "probe.h"
#include "vehicle.h"

extern clipMap_t cm;
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

int VehicleClip(SpWorld *w, SpId id, SpId ignore, trace_t *hit, const float *from,
                const float *to, const float *mins, const float *maxs, int mask)
{
    SpVehicleView view;
    if (ignore.generation == id.generation || !(mask & 1) ||
        !SpVehicleViewFor(w,id,&view) || !view.wreck) return 0;
    SpPose *pose = &w->host->entities[id.slot].pose;
    float old = hit->fraction;
    if (view.hull && view.hull < (unsigned)cm.numSubModels) {
        CM_TransformedBoxTrace(hit,from,to,mins,maxs,view.hull,mask,pose->origin,pose->angles);
        return hit->fraction < old;
    }
    const float lower[3] = {-70,-70,0}, upper[3] = {70,70,70};
    float start = -INFINITY, end = INFINITY;
    int side = -1;
    for (int j = 0; j < 3; ++j) {
        float a = lower[j]+pose->origin[j]-maxs[j]-from[j];
        float b = upper[j]+pose->origin[j]-mins[j]-from[j];
        float d = to[j]-from[j];
        if (!d) {
            if (a > 0 || b < 0) return 0;
            continue;
        }
        float enter = fminf(a/d,b/d);
        if (enter > start) {
            start = enter;
            side = j;
        }
        end = fminf(end,fmaxf(a/d,b/d));
    }
    if (start > end || end <= 0 || start >= old) return 0;
    if (start < 0) {
        hit->startsolid = 1;
        hit->allsolid |= end >= 1;
        if (end < 1) return 0;
    }
    hit->fraction = fmaxf(0,start);
    hit->contents = 1;
    memset(hit->normal,0,sizeof(hit->normal));
    if (side >= 0) hit->normal[side] = to[side] > from[side] ? -1 : 1;
    return 1;
}
