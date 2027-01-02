/* The trigger fixture has one inline brush. The wreck fixture checks
   the same bounds trace used by the local player without an inline model. */
#include "probe.h"
#include "vehicle.h"
#undef NDEBUG
#include <assert.h>

clipMap_t cm;
static int wall;

SpId SpTrace(SpWorld *w, trace_t *hit, const float *from, const float *to,
             const float *mins, const float *maxs, int mask)
{
    assert(mask == 0x02810011 && mins[0] == -15 && maxs[0] == 15);
    int blocked = wall || from[2] < 0;
    *hit = (trace_t){.fraction=blocked ? 0 : 1,.startsolid=blocked,.allsolid=blocked};
    return (SpId){0};
}

int CM_TransformedBoxTrace(trace_t *hit, const float *from, const float *to,
                          const float *mins, const float *maxs, clipHandle_t brush,
                          int mask, const float *origin, const float *angles)
{
    if (brush == 3) {
        assert(mask == -1 && mins[0] == -15 && maxs[0] == 15);
        assert(maxs[2] == 70 || maxs[2] == 30);
        if (fabsf(from[0]-origin[0]) < 53 && fabsf(from[1]-origin[1]) < 53)
            *hit = (trace_t){.fraction=0,.startsolid=1,.allsolid=1};
        return 0;
    }
    if (brush == 2) {
        assert(mins[0] == -10 && maxs[2] == 60);
        if (from[0] < -80) {
            assert(mask == -1);
            hit->fraction = fminf(hit->fraction,.3f);
            return 0;
        }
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

static void Moving(const char *scenario)
{
    cm.numSubModels = 4;
    SpVehiclePushProvider(VehiclePush);
    SpMission *m = SpMissionStart("maps/demo",NULL);
    assert(m && !m->stop);
    SpWorld *w = m->world;
    SpHost *h = w->host;
    SpPose *player = &h->entities[0].pose;
    SpPose *truck = &h->entities[1].pose;
    player->origin[0] = 55;
    wall = !strcmp(scenario,"wall");
    w->playerStance = !strcmp(scenario,"prone");
    w->healthShield = 0;
    if (!strcmp(scenario,"hidden")) h->entities[1].visible = 0;
    if (!strcmp(scenario,"passenger")) assert(SpLink(h,player->id,truck->id));
    if (!strcmp(scenario,"ghost")) w->bodies[1].solid = 0;
    if (!strcmp(scenario,"miss")) player->origin[1] = 60;
    if (!strcmp(scenario,"side")) player->origin[1] = 50;
    assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL));
    assert(fabsf(truck->origin[0]-8.8f) < .001f);
    if (!strcmp(scenario,"passenger")) {
        assert(fabsf(player->origin[0]-63.8f) < .001f && w->bodies[0].health == 100);
    } else if (!strcmp(scenario,"miss") || !strcmp(scenario,"hidden") || !strcmp(scenario,"ghost")) {
        assert(player->origin[0] == 55 && w->bodies[0].health == 100);
    } else if (wall) {
        assert(player->origin[0] == 55 && w->bodies[0].dead);
    } else {
        assert(fabsf(player->origin[0]-63.8f) < .001f);
        if (w->playerStance) assert(w->bodies[0].dead);
        else if (!strcmp(scenario,"side")) assert(w->bodies[0].health == 100);
        else assert(w->bodies[0].health == 60);
    }
    if (!strcmp(scenario,"side")) {
        assert(fabsf(h->state.eye[0]-8.8f) < .001f);
        SpPose old = {0}, turn = {.angles={0,90,0}};
        player->origin[0] = 40;
        player->origin[1] = 0;
        assert(VehiclePush(w,3,&old,&turn,player,70) == 1);
        assert(fabsf(player->origin[0]) < .001f && fabsf(player->origin[1]-40) < .001f);
        assert(player->angles[1] == 90 && h->state.viewAngles[1] == 90);
        /* A tank descending a slight grade can push a pedestrian whose
           feet are already flat on the ground. The floor is not a wall. */
        SpPose slope = {.origin={-5,1,-.5f}};
        player->origin[0] = -55;
        player->origin[1] = 0;
        assert(VehiclePush(w,3,&old,&slope,player,70) == 1);
        assert(player->origin[0] == -64 && player->origin[1] == -3);
        assert(player->origin[2] == 3.5f && h->state.eye[2] == 3.5f);
    }
    SpMissionFinish();
}

static SpRayHit Clear(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    return (SpRayHit){.fraction=1};
}

static SpRayHit Lake(SpWorld *w, const float *from, const float *to, SpId ignore, int mask)
{
    if (mask != 0x20 || from[2] <= 10 || to[2] >= 10)
        return (SpRayHit){.fraction=1};
    return (SpRayHit){.fraction=(from[2]-10)/(from[2]-to[2]),.normal={0,0,1}};
}

static void Landing(void)
{
    SpSetLineTrace(Clear);
    SpSetMaskedLine(Lake);
    SpMission *m = SpMissionStart("maps/demo",NULL);
    assert(m && !m->stop);
    SpHost *h = m->world->host;
    SpEntity *live = h->entities+2;
    /* The first marker is directly above the launch. The next one
       is 100 units ahead. At 10 mph each tick covers 8.8 units. */
    for (int tick = 1; tick <= 26; ++tick) {
        assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL) && !m->stop);
        assert(fabsf(live->pose.origin[2]+34) < .001f);
        if (tick <= 12) assert(!live->pose.origin[0]);
        if (tick == 13) assert(fabsf(live->pose.origin[0]-4.4f) < .01f);
        if (tick == 24) {
            assert(live->pose.origin[0] == 100);
            assert(SpHurt(m->world,live->pose.id,2000));
        }
    }
    assert(m->world->bodies[2].dead && !live->visible);
    SpEntity *copy = h->entities+5;
    assert(h->count > 5 && copy->visible);
    assert(copy->pose.origin[0] == 100 && fabsf(copy->pose.origin[2]+34) < .001f);
    SpMissionFinish();
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        if (!strcmp(argv[1],"landing")) Landing();
        else Moving(argv[1]);
        return 0;
    }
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
    const int walk = 0x02810011;
    SpId tank = h->entities[4].pose.id;
    cm.numSubModels = 3;
    SpVehicleLabel label;
    assert(!SpVehicleIdentity(w,car,&label));
    assert(SpVehicleIdentity(w,tank,&label) && label.hull == 2);
    assert(!strcmp(label.name,"Lucky Star") && !strcmp(label.role,"VEHICLENAME_TEST_TANK"));
    /* A linked player keeps the seat. A player on foot must stop at
       the same tank before it takes damage or becomes a wreck. */
    SpId parent = h->entities[0].parent;
    assert(parent.generation && !VehicleClip(w,tank,(SpId){0},&hit,a,b,mins,maxs,walk));
    /* A passenger does not turn off collision for soldiers on foot. */
    assert(VehicleClip(w,tank,(SpId){0},&hit,a,b,mins,maxs,0x02820011));
    assert(hit.fraction == .3f);
    hit = (trace_t){.fraction=1};
    h->entities[0].parent = (SpId){0};
    assert(!VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,walk));
    assert(!VehicleClip(w,tank,(SpId){0},&hit,a,b,mins,maxs,1));
    assert(VehicleClip(w,tank,(SpId){0},&hit,a,b,mins,maxs,walk));
    assert(hit.fraction == .3f);
    unsigned n = 0;
    while (n < w->traceCount && w->traceSlots[n] != tank.slot) ++n;
    assert(n < w->traceCount);
    hit = (trace_t){.fraction=1};
    w->bodies[tank.slot].solid = 0;
    assert(!VehicleClip(w,tank,(SpId){0},&hit,a,b,mins,maxs,walk));
    w->bodies[tank.slot].solid = 1;
    h->entities[0].parent = parent;
    cm.numSubModels = 2;
    assert(SpHurt(w,id,200));
    assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL));
    assert(w->traceCount && w->traceSlots[0] == id.slot);
    assert(VehicleClip(w,id,(SpId){0},&hit,a,b,mins,maxs,1));
    assert(fabsf(hit.fraction-.3f) < .001f && hit.normal[0] == -1);
    hit.fraction = 1;
    assert(!VehicleClip(w,id,id,&hit,a,b,mins,maxs,1));
    /* A tank can become solid around a player before the next step.
       Preserve the ground hit while the player walks out of the wreck. */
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
    assert(SpHurt(w,tank,200));
    assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL));
    SpVehicleView view;
    assert(!SpVehicleIdentity(w,tank,&label));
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
