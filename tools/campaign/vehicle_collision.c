/* Prefer the map's inline collision model. Some vehicles have none.
   Sweep a conservative hull there, expanded by the moving box. */
#include "probe.h"
#include "vehicle.h"

extern clipMap_t cm;
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

/* A moving tank can become a solid wreck around the player. A single
   walking step is too short to get out, so an allsolid result would
   trap the player forever. Allow ground checks and steps away from
   the hull centre only while already embedded. Keep point traces,
   incoming sweeps and the results of all other colliders intact. */
static int LeavingWreck(const SpPose *pose, const float *from, const float *to,
                        const float *mins, const float *maxs, int mask)
{
    const int playerClip = 0x10000;
    if (!(mask & playerClip) || maxs[0] <= mins[0] || maxs[1] <= mins[1]) return 0;
    return (from[0]-pose->origin[0])*(to[0]-from[0]) +
           (from[1]-pose->origin[1])*(to[1]-from[1]) >= 0;
}

int VehicleClip(SpWorld *w, SpId id, SpId ignore, trace_t *hit, const float *from,
                const float *to, const float *mins, const float *maxs, int mask)
{
    SpVehicleView view;
    if (ignore.generation == id.generation || !(mask & 1)) return 0;
    /* A mounted gunner can be behind the vehicle's collision brush.
       Never block the gunner's own ray, or give a moving vehicle the
       estimated solid box used for wrecks. */
    int incoming = ignore.slot && id.generation == w->host->entities[0].parent.generation &&
                   !mins[0] && !mins[1] && !mins[2] && !maxs[0] && !maxs[1] && !maxs[2] &&
                   SpPlayerAtGun(w);
    /* Looking up suspension on a passenger vehicle can itself probe
       the road. Reject those links before querying the vehicle view. */
    SpBody *body = SpBodyFor(w,id);
    if (!body || (!incoming && !body->dead) || !SpVehicleViewFor(w,id,&view)) return 0;
    if (!view.wreck && !incoming) return 0;
    SpPose *pose = &w->host->entities[id.slot].pose;
    float old = hit->fraction;
    if (view.hull && view.hull < (unsigned)cm.numSubModels) {
        trace_t next = *hit;
        /* A dedicated script_vehicle_collmap can consist entirely of
           clip brushes outside the world bullet mask. Query just that
           inline model, as for vehicle contact volumes. */
        CM_TransformedBoxTrace(&next,from,to,mins,maxs,view.hull,view.wreck ? mask : -1,
                               pose->origin,pose->angles);
        if (next.allsolid && LeavingWreck(pose,from,to,mins,maxs,mask)) return 0;
        *hit = next;
        return hit->fraction < old;
    }
    if (!view.wreck) return 0;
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
        if (end >= 1 && LeavingWreck(pose,from,to,mins,maxs,mask)) return 0;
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
