/* Check the same wreck trace used by the local player. The fixture has
   no inline model, so a call to the BSP service is unexpected. */
#include "probe.h"
#include "vehicle.h"
#undef NDEBUG
#include <assert.h>

clipMap_t cm;
int CM_TransformedBoxTrace(trace_t *hit, const float *from, const float *to,
                          const float *mins, const float *maxs, clipHandle_t brush,
                          int mask, const float *origin, const float *angles)
{
    abort();
}

int main(void)
{
    SpMission *m = SpMissionStart("maps/demo");
    assert(m && !m->stop);
    SpWorld *w = m->world;
    SpHost *h = w->host;
    SpId id = h->entities[1].pose.id;
    trace_t hit = {.fraction=1};
    float a[3] = {-200,0,20}, b[3] = {200,0,20}, mins[3] = {-10,-10,0}, maxs[3] = {10,10,60};
    assert(!VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,1));
    assert(SpHurt(w,id,200));
    assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL));
    assert(VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,1));
    assert(fabsf(hit.fraction-.3f) < .001f && hit.normal[0] == -1);
    hit.fraction = 1;
    assert(!VehicleClip(w,id,id,&hit,a,b,mins,maxs,1));
    assert(SpRemove(h,id) && SpSpawn(h));
    assert(!VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,1));
    SpMissionFinish();
    return 0;
}
