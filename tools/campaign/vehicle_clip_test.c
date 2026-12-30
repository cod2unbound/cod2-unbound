/* The trigger fixture has one inline brush. The wreck fixture checks
   the same bounds trace used by the local player without an inline model. */
#include "probe.h"
#include "vehicle.h"
#undef NDEBUG
#include <assert.h>

clipMap_t cm;
int CM_TransformedBoxTrace(trace_t *hit, const float *from, const float *to,
                          const float *mins, const float *maxs, clipHandle_t brush,
                          int mask, const float *origin, const float *angles)
{
    if (brush == 2) {
        assert(mins[0] == -10 && maxs[2] == 60);
        hit->allsolid = hit->startsolid = 1;
        hit->fraction = 0;
        return 0;
    }
    assert(brush == 1);
    if (!mins[0] && !maxs[2]) {
        /* Vehicle collision brushes can omit every world bullet bit. */
        if (mask & 0x8031640) hit->fraction = fminf(hit->fraction,.4f);
        return 0;
    }
    assert(mins[0] == -70 && maxs[2] == 70);
    hit->startsolid = from[0] >= -70;
    hit->fraction = hit->startsolid ? 0 : to[0] >= -70 ? .5f : 1;
    return 0;
}

static void Crossings(void)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\"}"
        "{\"classname\" \"trigger_multiple\" \"model\" \"*1\" \"spawnflags\" \"16\"}"
        "{\"classname\" \"trigger_multiple\" \"model\" \"*1\"}"
        "{\"classname\" \"trigger_once\" \"model\" \"*1\" \"spawnflags\" \"24\"}";
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test"));
    cm.numSubModels = 2;
    SpId id = h.entities[1].pose.id;
    vec3_t a = {-200,0,0}, b = {200,0,0}, c = {0,0,0};
    assert(CallsVehicleContacts(&w,id,0,a,b) && h.pending == 2);
    assert(h.queue[0].source.slot == 2 && h.queue[0].attacker.generation == id.generation);
    assert(h.queue[1].source.slot == 4 && w.bodies[4].fired);
    assert(CallsVehicleContacts(&w,id,0,c,b) && h.pending == 2);
    assert(CallsVehicleContacts(&w,id,0,a,c) && h.pending == 3 && !w.bodies[2].inside);
    SpEnd(&h);
    cm.numSubModels = 0;
}

int main(void)
{
    Crossings();
    SpMission *m = SpMissionStart("maps/demo",NULL);
    assert(m && !m->stop);
    SpWorld *w = m->world;
    SpHost *h = w->host;
    SpId id = h->entities[1].pose.id;
    trace_t hit = {.fraction=1};
    float a[3] = {-200,0,20}, b[3] = {200,0,20}, mins[3] = {-10,-10,0}, maxs[3] = {10,10,60};
    SpId car = h->entities[2].pose.id;
    assert(SpPlayerAtGun(w));
    cm.numSubModels = 2;
    vec3_t point = {0};
    assert(VehicleClip(w,car,id,&hit,a,b,point,point,0x2806831));
    assert(hit.fraction == .4f);
    hit.fraction = 1;
    assert(!VehicleClip(w,car,car,&hit,a,b,point,point,0x2806831));
    assert(!VehicleClip(w,car,h->entities[0].pose.id,&hit,a,b,point,point,0x2806831));
    assert(!VehicleClip(w,car,id,&hit,a,b,mins,maxs,1));
    assert(!VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,1));
    assert(SpHurt(w,id,200));
    assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL));
    assert(w->traceCount && w->traceSlots[0] == id.slot);
    assert(VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,1));
    assert(fabsf(hit.fraction-.3f) < .001f && hit.normal[0] == -1);
    hit.fraction = 1;
    assert(!VehicleClip(w,id,id,&hit,a,b,mins,maxs,1));
    /* A tank can become solid around a player before the next step.
       Preserve the ground hit while the player walks out of the wreck. */
    const int walk = 0x02810011;
    vec3_t in = {-42,0,20}, out = {-46,0,20};
    hit = (trace_t){.fraction=.75f};
    assert(!VehicleClip(w,id,(SpId){0},&hit,in,out,mins,maxs,walk));
    assert(!hit.startsolid && !hit.allsolid && hit.fraction == .75f);
    assert(!VehicleClip(w,id,(SpId){0},&hit,in,in,mins,maxs,walk));
    assert(!hit.startsolid && !hit.allsolid && hit.fraction == .75f);
    assert(VehicleClip(w,id,(SpId){0},&hit,out,in,mins,maxs,walk));
    assert(hit.startsolid && hit.allsolid);
    hit = (trace_t){.fraction=1};
    assert(VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,walk));
    assert(fabsf(hit.fraction-.3f) < .001f);
    hit = (trace_t){.fraction=1};
    assert(VehicleClip(w,id,(SpId){0},&hit,in,out,point,point,walk));
    assert(hit.startsolid && hit.allsolid);
    /* A second wreck has an authored inline hull. */
    SpId tank = h->entities[4].pose.id;
    assert(SpHurt(w,tank,200));
    assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL));
    SpVehicleView view;
    assert(SpVehicleViewFor(w,tank,&view) && view.hull == 2 && view.wreck);
    cm.numSubModels = 3;
    hit = (trace_t){.fraction=.75f};
    assert(!VehicleClip(w,tank,(SpId){0},&hit,in,out,mins,maxs,walk));
    assert(!hit.startsolid && !hit.allsolid && hit.fraction == .75f);
    assert(VehicleClip(w,tank,(SpId){0},&hit,out,in,mins,maxs,walk));
    assert(hit.startsolid && hit.allsolid);
    hit = (trace_t){.fraction=1};
    assert(SpRemove(h,id) && SpSpawn(h));
    assert(!VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,1));
    SpMissionFinish();
    return 0;
}
