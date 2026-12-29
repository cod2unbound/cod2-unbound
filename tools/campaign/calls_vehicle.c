/* Keep vehicle-enabled volumes independent of the player's overlap bit.
   Trace each actual path segment, including a complete crossing in one
   tick. Starting in the volume is not another entry. */
#include "probe.h"
#include "vehicle.h"
#include <string.h>

extern clipMap_t cm;
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

int CallsVehicleContacts(SpWorld *w, SpId id, unsigned hull, const float *from, const float *to)
{
    SpHost *h = w->host;
    SpEntity *car = SpResolve(h,id);
    if (!car || !memcmp(from,to,sizeof(vec3_t))) return 1;
    /* Use the same fallback as VehicleClip when no hull was supplied. */
    vec3_t mins = {-70,-70,0}, maxs = {70,70,70};
    if (hull && hull < (unsigned)cm.numSubModels) {
        const cmodel_t *m = cm.cmodels+hull;
        float yaw = car->pose.angles[1]*(M_PI/180);
        float c = cosf(yaw), s = sinf(yaw);
        for (int j = 0; j < 2; ++j) {
            float x = j ? s : c, y = j ? c : -s;
            mins[j] = x*m->mins[0] + y*m->mins[1];
            float dx = x*(m->maxs[0]-m->mins[0]), dy = y*(m->maxs[1]-m->mins[1]);
            maxs[j] = mins[j]+fmaxf(dx,0)+fmaxf(dy,0);
            mins[j] += fminf(dx,0)+fminf(dy,0);
        }
        mins[2] = m->mins[2];
        maxs[2] = m->maxs[2];
    }
    for (unsigned i = 1; i < h->count; ++i) {
        SpBody *b = w->bodies+i;
        if ((b->trigger != SP_TOUCH && b->trigger != SP_ONCE) ||
            b->dead || b->fired || !b->brush || b->brush >= (unsigned)cm.numSubModels ||
            !SpResolve(h,b->id)) continue;
        const char *flags = SpRead(w->records+i,"spawnflags");
        if (!flags || !(atoi(flags)&16)) continue;
        SpPose *pose = &h->entities[i].pose;
        trace_t hit = {.fraction=1};
        CM_TransformedBoxTrace(&hit,from,to,mins,maxs,b->brush,-1,pose->origin,pose->angles);
        if (hit.startsolid || hit.allsolid || hit.fraction >= 1) continue;
        if (!SpEmit(h,b->id,"trigger")) return 0;
        h->queue[h->pending-1].attacker = id;
        b->fired = b->trigger == SP_ONCE;
    }
    return 1;
}
