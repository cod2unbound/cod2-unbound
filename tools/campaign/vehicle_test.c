#include "vehicle_internal.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

static int obstruction;
static SpRayHit Trace(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    return (SpRayHit){.fraction=obstruction ? .5f : 1};
}

static void Replay(SpPose *poses)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"origin\" \"0 0 0\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"a\" \"origin\" \"12 0 0\" \"target\" \"b\" \"speed\" \"10\"}"
        "{\"classname\" \"info_vehicle_node_rotate\" \"targetname\" \"b\" \"origin\" \"12 30 0\" \"angles\" \"0 90 0\"}";
    SpHost h = {0};
    SpRecord r[16] = {0};
    SpWorld w;
    Fleet f;
    assert(SpBegin(&h,16,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,NULL,0));
    assert(f.nodes == 2 && f.count == 1 && !f.unresolved);
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && !RouteAttach(&f,v,v->id) && RouteAttach(&f,v,h.entities[2].pose.id));
    v->running = 1;
    v->waitNode = v->node;
    obstruction = 1;
    assert(RouteStep(&f,v) && RouteStep(&f,v) && !v->distance && h.pending == 1);
    assert(!strcmp(h.queue[0].name,"path_blocked"));
    obstruction = 0;
    for (unsigned i = 0; i < 32; ++i) {
        ++h.state.tick;
        assert(RouteStep(&f,v));
        poses[i] = h.entities[1].pose;
    }
    assert(!v->running && v->distance == 42 && poses[31].origin[1] == 30 && poses[31].angles[1] > 0);
    assert(h.pending == 3 && !strcmp(h.queue[1].name,"reached_wait_node"));
    assert(!strcmp(h.queue[2].name,"reached_end_node"));
    assert(RouteAttach(&f,v,h.entities[2].pose.id));
    v->running = 1;
    assert(SpRemove(&h,v->node) && SpSpawn(&h));
    assert(RouteStep(&f,v) && !v->running && !strcmp(h.queue[3].name,"path_blocked"));
    r[2].fields[4].value = "nan";
    assert(!FleetInit(&f,&w,NULL,NULL,0));
    SpEnd(&h);
}

static void Seats(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"test\" \"script_noteworthy\" \"startinside\"}"
        "{\"classname\" \"actor_ally_demo\"}"
        "{\"classname\" \"actor_ally_demo\"}";
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,NULL,0));
    const SpPair tags[] = {{"test","tag_player"},{"test","tag_guy1"},{"test","tag_detach"}};
    const float poses[3][4][3] = {{[3]={10,0,4}},{[3]={0,8,2}},{[3]={0,-90,0}}};
    f.tags = tags;
    f.poses = poses;
    f.tagCount = 3;
    assert(RideInit(&f));
    SpId player = h.entities[0].pose.id, one = h.entities[2].pose.id, two = h.entities[3].pose.id;
    Vehicle *v = FleetFind(&f,w.vehicle);
    assert(v && VehicleUse(&f,v,player,1));
    assert(Ride(&f,one,v->id,"tag_guy1",1,0) && !Ride(&f,two,v->id,"tag_guy1",1,0));
    h.entities[1].pose.origin[0] = 100;
    h.entities[1].pose.angles[1] = 90;
    h.entities[0].pose.angles[0] = 85;
    RidersStep(&f);
    assert(h.state.eye[0] == 100 && h.state.eye[1] == 10 && h.state.eye[2] == 64);
    assert(h.state.viewAngles[1] == 90 && h.state.viewAngles[0] == 65);
    assert(h.entities[2].pose.origin[0] == 92 && h.entities[2].pose.angles[1] == 90);
    obstruction = 1;
    assert(!LeaveRide(&f,player,1) && h.entities[0].parent.generation);
    obstruction = 0;
    assert(VehicleUse(&f,v,player,1) && !h.entities[0].parent.generation);
    assert(h.entities[0].pose.origin[0] == 190);
    assert(Ride(&f,one,v->id,"tag_turret",0,0));
    assert(Ride(&f,two,v->id,"tag_turret",0,0));
    assert(SpRemove(&h,one) && SpSpawn(&h));
    assert(Ride(&f,two,v->id,"tag_guy1",1,0));
    assert(SpRemove(&h,v->id) && SpSpawn(&h));
    RidersStep(&f);
    assert(!h.entities[two.slot].parent.generation);
    SpEnd(&h);
}

static void Damage(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\" \"health\" \"100\"}"
        "{\"classname\" \"script_vehicle_collmap\" \"targetname\" \"demo\" \"model\" \"*15\"}";
    const VehicleDef def = {.kind="tank",.name="heavy"};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,&def,1));
    const SpPair tag = {"demo","tag_left_wheel_01"};
    const float poses[1][4][3] = {{[3]={10,0,4}}};
    f.tags = &tag;
    f.poses = poses;
    f.tagCount = 1;
    assert(RideInit(&f));
    SpId id = h.entities[1].pose.id;
    Vehicle *v = FleetFind(&f,id);
    assert(v && VehicleUse(&f,v,h.entities[0].pose.id,1));
    v->speed = 10;
    assert(SpHurt(&w,id,76));
    SpCommand *hit = h.queue+h.pending-1;
    memcpy(hit->point,poses[0][3],sizeof(hit->point));
    hit->direction[0] = 1;
    assert(DamageStep(&f,v) && v->tracked && v->wheels == 1 && !v->speed && v->burning);
    assert(!v->wreck && !w.bodies[1].dead);
    for (unsigned i = 1; i <= 120; ++i) {
        h.state.tick = i;
        assert(DamageStep(&f,v));
    }
    assert(v->wreck && v->hull == 15 && w.bodies[1].dead && w.bodies[1].solid);
    assert(!h.entities[0].parent.generation && h.entities[1].visible && !SpHurt(&w,id,10));
    unsigned deaths = 0;
    for (unsigned i = 0; i < h.pending; ++i) deaths += !strcmp(h.queue[i].name,"death");
    assert(deaths == 1);
    SpEnd(&h);
}

int main(void)
{
    SpPose a[32], b[32];
    Damage();
    Seats();
    Replay(a);
    Replay(b);
    assert(!memcmp(a,b,sizeof(a)));
    return 0;
}
