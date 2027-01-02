#include "probe.h"
#include "vehicle_internal.h"
#include "turret.h"
#include "combat.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include <math.h>

static int obstruction;
static SpRayHit Trace(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    return (SpRayHit){.fraction=obstruction ? .5f : 1};
}

static SpRayHit Road(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    assert(ignore.slot == 1 && from[2] == 302 && to[2] == -754);
    return (SpRayHit){.fraction=301.f/1056,.normal={0,0,1}};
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
    assert(!VehicleRole(v));
    VehicleSetLabel(v,"Name with spaces","VEHICLE_TYPE");
    assert(!strcmp(v->label,"Name with spaces VEHICLE_TYPE"));
    assert(v->nameLength == strlen("Name with spaces") && !strcmp(VehicleRole(v),"VEHICLE_TYPE"));
    VehicleSetLabel(v,"Second","Role with spaces");
    assert(!strcmp(VehicleRole(v),"Role with spaces"));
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
    const VehicleDef road = {.kind="tank"};
    v->def = &road;
    h.entities[1].pose.origin[2] = 270;
    f.line = Road;
    float offset[3];
    VehicleSuspension(&f,v,offset);
    assert(offset[0] == -269 && h.entities[1].pose.origin[2] == 270);
    v->grounded = 1;
    VehicleSuspension(&f,v,offset);
    assert(!offset[0]);
    r[2].fields[4].value = "nan";
    assert(!FleetInit(&f,&w,NULL,NULL,0));
    SpEnd(&h);
}

static void SlowMarker(void)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"origin\" \"0 0 0\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"slow\" \"target\" \"end\" \"origin\" \"480 0 0\" \"speed\" \"5\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"end\" \"origin\" \"900 0 0\"}";
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,NULL,0));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && RouteAttach(&f,v,h.entities[2].pose.id));
    v->speed = v->cruise = 20;
    v->override = 20;
    v->running = 1;
    v->waitNode = v->node;
    assert(RouteStep(&f,v) && v->speed == 20);
    v->override = -1;
    for (unsigned i = 0; i < 100 && !h.pending; ++i) {
        float old = v->speed;
        assert(RouteStep(&f,v));
        assert(v->speed <= old && old-v->speed <= v->rate*STEP_SECONDS);
    }
    assert(h.pending == 1 && !strcmp(h.queue[0].name,"reached_wait_node"));
    assert(v->speed >= 5 && v->speed <= 5+v->rate*STEP_SECONDS);
    assert(v->running && v->node.slot == 3 && v->distance >= 480);
    SpEnd(&h);
}

static void FlightPath(void)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"vehicletype\" \"bomber\" \"origin\" \"0 0 500\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"end\" \"origin\" \"8 0 500\"}";
    const VehicleDef plane = {.name="bomber", .kind="plane", .maximum=10};
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,&plane,1));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && RouteAttach(&f,v,h.entities[2].pose.id));
    v->running = 1;
    v->waitNode = v->node;
    obstruction = 1;
    assert(RouteStep(&f,v) && !v->blocked && !v->running && v->distance == 8);
    assert(h.pending == 2 && !strcmp(h.queue[0].name,"reached_wait_node"));
    assert(!strcmp(h.queue[1].name,"reached_end_node"));
    obstruction = 0;
    SpEnd(&h);
}

static SpRayHit Post(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    if (from[1] < 2 && to[1] >= 2 && (obstruction || from[0] < 3))
        return (SpRayHit){.fraction=(2-from[1])/(to[1]-from[1]),.normal={0,-1,0}};
    return (SpRayHit){.fraction=1};
}

static void RoadsidePost(void)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"vehicletype\" \"car\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"end\" \"origin\" \"24 32 0\"}";
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const VehicleDef def = {.kind="4_wheel",.name="car",.maximum=10};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Post,&def,1));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && RouteAttach(&f,v,h.entities[2].pose.id));
    v->running = 1;
    v->override = 10;
    v->waitNode = v->node;
    /* A continuous wall must still block the turn. */
    obstruction = 1;
    assert(RouteStep(&f,v) && v->blocked && !v->distance && h.pending == 1);
    obstruction = 0;
    assert(RouteStep(&f,v) && !v->blocked && v->running && h.pending == 1);
    float *p = h.entities[1].pose.origin;
    assert(p[0] > 3 && !p[1] && p[0] == v->distance);
    for (int i = 0; i < 10 && v->running; ++i) assert(RouteStep(&f,v));
    assert(!v->running && p[0] == 24 && p[1] == 32 && v->distance > 40);
    assert(h.pending == 3 && !strcmp(h.queue[1].name,"reached_wait_node"));
    assert(!strcmp(h.queue[2].name,"reached_end_node"));
    SpEnd(&h);
}

static SpRayHit TurnWall(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    float edge = obstruction ? 65 : 86;
    if (to[0] > edge && from[0] <= edge)
        return (SpRayHit){.fraction=(edge-from[0])/(to[0]-from[0]),.normal={-1,0,0}};
    return (SpRayHit){.fraction=1};
}

static void StreetTurn(int wait, int wide)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"vehicletype\" \"car\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"a\" \"target\" \"b\" \"origin\" \"0 0 0\"}"
        "{\"classname\" \"info_vehicle_node_rotate\" \"targetname\" \"b\" \"target\" \"c\" \"origin\" \"100 100 0\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"c\" \"origin\" \"0 200 0\"}";
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const VehicleDef def = {.kind="4_wheel",.name="car",.maximum=10};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,TurnWall,&def,1));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && RouteAttach(&f,v,h.entities[2].pose.id));
    v->running = 1;
    v->waitNode = h.entities[wait ? 3 : 4].pose.id;
    obstruction = wide;
    if (wide) FleetPoint(&f,h.entities[3].pose.id)->rotate = 0;
    float *p = h.entities[1].pose.origin;
    float peak = 0;
    for (int i = 0; i < 50 && v->running; ++i) {
        assert(RouteStep(&f,v) && p[0] <= (wide ? 65 : 86));
        peak = fmaxf(peak,p[0]);
    }
    if (wait) {
        assert(v->blocked && v->waitNode.slot == 3 && h.pending == 1);
        assert(!strcmp(h.queue[0].name,"path_blocked"));
    } else {
        assert(!v->running && peak > (wide ? 45 : 70) && !p[0] && p[1] == 200);
        assert(h.pending == 2 && !strcmp(h.queue[0].name,"reached_wait_node"));
        assert(!strcmp(h.queue[1].name,"reached_end_node"));
    }
    obstruction = 0;
    SpEnd(&h);
}

static SpRayHit Rise(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    float road = 30+.25f*from[0];
    /* The downward ray can miss a one-sided terrain triangle from
       below. A ray across the hillside still collides. */
    if (from[2] <= road) return (SpRayHit){.fraction=from[0] == to[0] ? 1 : 0};
    if (from[0] == to[0] && to[2] < road)
        return (SpRayHit){.fraction=(from[2]-road)/(from[2]-to[2]),.normal={-.24f,0,.97f}};
    if (to[2] <= 30+.25f*to[0] || (obstruction && to[0] > 16))
        return (SpRayHit){.fraction=.5f};
    return (SpRayHit){.fraction=1};
}

static void BuriedMarker(void)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"vehicletype\" \"heavy\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"end\" \"origin\" \"64 0 0\"}";
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const VehicleDef def = {.kind="tank",.name="heavy",.maximum=10,.acceleration=10};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Rise,&def,1));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && RouteAttach(&f,v,h.entities[2].pose.id));
    v->running = 1;
    v->override = 10;
    obstruction = 1;
    for (int i = 0; i < 40; ++i) assert(RouteStep(&f,v));
    assert(v->blocked && v->distance > 8 && v->distance <= 16);
    obstruction = 0;
    for (int i = 0; i < 40; ++i) assert(RouteStep(&f,v));
    assert(!v->blocked && !v->running && v->distance == 64);
    assert(h.entities[1].pose.origin[2] == 0);
    assert(fabsf(VehicleBody(&f,v->id).origin[2]-46) < .01f);
    SpEnd(&h);
}

static SpRayHit FlatRoad(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    if (from[2] <= 1 || to[2] >= 1) return (SpRayHit){.fraction=1};
    return (SpRayHit){.fraction=(from[2]-1)/(from[2]-to[2]),.normal={0,0,1}};
}

static void RaisedMarker(void)
{
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"origin\" \"0 0 270\" \"model\" \"demo\" \"vehicletype\" \"tracked\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"a\" \"origin\" \"0 0 270\" \"target\" \"b\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"b\" \"origin\" \"100 0 270\"}"
        "{\"classname\" \"trigger_use\" \"radius\" \"48\" \"height\" \"64\"}";
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const VehicleDef road = {.name="tracked",.kind="tank",.maximum=10,.acceleration=10};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Road,&road,1));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && RouteAttach(&f,v,h.entities[2].pose.id));
    assert(h.entities[1].pose.origin[2] == 1 && h.entities[2].pose.origin[2] == 270);
    assert(RouteStep(&f,v) && h.entities[1].pose.origin[2] == 1);
    f.line = Trace;
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    assert(SpCheckTriggers(&w,1,NULL) && h.pending == 1 && h.queue[0].source.slot == 4);
    assert(TryUse(&f) && !v->owner.generation && !h.entities[0].parent.generation && h.pending == 1);
    h.pending = 0;
    assert(SpCheckTriggers(&w,0,NULL));
    h.entities[0].pose.origin[0] = 60;
    assert(SpCheckTriggers(&w,1,NULL) && TryUse(&f) && v->owner.generation);
    assert(TryUse(&f) && !v->owner.generation);
    v->running = 1;
    assert(RouteStep(&f,v) && h.entities[1].pose.origin[0] > 0);
    assert(h.entities[1].pose.origin[2] == 270 && fabsf(v->distance-h.entities[1].pose.origin[0]) < .001f);
    /* A halftrack cresting a hill must not keep the spawn slope when
       the rear passengers jump onto flat ground. */
    f.line = FlatRoad;
    h.entities[1].pose.angles[0] = -24;
    h.entities[1].pose.angles[2] = 12;
    for (int i = 0; i < 8; ++i) assert(RouteStep(&f,v));
    SpPose body = VehicleBody(&f,v->id);
    float rear[3];
    LocalPoint(&body,(float[3]){-150,0,0},rear);
    assert(fabsf(rear[2]-1) < .001f && fabsf(body.angles[2]) < .001f);
    assert(h.entities[1].pose.origin[2] == 270);
    SpEnd(&h);
}

static int seatX;
static int SeatPose(const SpCastMember *a, const char *tag, float (*pose)[3])
{
    if (!seatX || strcmp(tag,"tag_player")) return 0;
    for (int i = 0; i < 3; ++i) pose[i][i] = 1;
    pose[3][0] = seatX;
    pose[3][1] = -3;
    pose[3][2] = 6;
    return 1;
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
        "{\"classname\" \"actor_ally_demo\"}"
        "{\"classname\" \"script_origin\"}";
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
    assert(!PassengerSeat(&f));
    assert(Ride(&f,one,v->id,"tag_guy1",1,0) && !Ride(&f,two,v->id,"tag_guy1",1,0));
    SpId anchor = h.entities[4].pose.id;
    assert(Ride(&f,anchor,v->id,"tag_guy1",0,0));
    assert(!Ride(&f,two,v->id,"tag_guy1",1,0));
    h.entities[1].pose.origin[0] = 100;
    h.entities[1].pose.angles[1] = 90;
    h.entities[0].pose.angles[0] = 85;
    RidersStep(&f);
    assert(h.state.eye[0] == 100 && h.state.eye[1] == 10 && h.state.eye[2] == 64);
    assert(h.state.viewAngles[1] == 90 && h.state.viewAngles[0] == 65);
    assert(h.entities[2].pose.origin[0] == 92 && h.entities[2].pose.angles[1] == 90);
    VehicleJolt(v,&h.entities[1].pose,h.state.tick,(float[3]){100,0,64},.5f);
    ++h.state.tick;
    RidersStep(&f);
    assert(h.entities[1].pose.origin[2] == 0 && h.entities[2].pose.origin[2] < 2);
    VehicleJolt(v,&h.entities[1].pose,h.state.tick,(float[3]){77,33,64},3);
    ++h.state.tick;
    RidersStep(&f);
    assert(h.entities[2].pose.angles[0] > 0 && h.entities[2].pose.angles[2] < 0);
    h.state.tick += 24;
    RidersStep(&f);
    assert(h.entities[2].pose.origin[2] == 2 && !h.entities[2].pose.angles[0] && !h.entities[2].pose.angles[2]);
    obstruction = 1;
    assert(!LeaveRide(&f,player,1) && h.entities[0].parent.generation);
    obstruction = 0;
    assert(VehicleUse(&f,v,player,1) && !h.entities[0].parent.generation);
    assert(h.entities[0].pose.origin[0] == 190);
    assert(Ride(&f,player,v->id,"tag_player",1,1) && !PassengerSeat(&f));
    assert(Ride(&f,player,v->id,"tag_player",1,0) && PassengerSeat(&f));
    h.state.eye[2] = h.state.player.feet[2]+40;
    RidersStep(&f);
    assert(h.state.eye[2] == h.state.player.feet[2]+40);
    /* The truck's active animation moves the passenger seat away
       from its bind position, including on the first frame. */
    SpCastMember truck = {.id=v->id,.body="test",.motion.animation="ride"};
    SpCastMember *cast[8] = {[1]=&truck};
    SpMission live = {.world=&w,.actors=cast,.propTag=SeatPose};
    f.mission = &live;
    seatX = 25;
    assert(Ride(&f,player,v->id,"tag_player",1,0));
    assert(h.entities[0].pose.origin[0] == 103 && h.entities[0].pose.origin[1] == 25);
    seatX = 21;
    RidersStep(&f);
    assert(h.entities[0].pose.origin[1] == 21 && h.entities[0].pose.origin[2] == 6);
    seatX = 0;
    RidersStep(&f);
    assert(h.entities[0].pose.origin[1] == 10);
    f.mission = NULL;
    assert(LeaveRide(&f,player,0) && !PassengerSeat(&f));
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

static int Clear(void *ctx, const float *from, const float *to, int stance)
{
    return obstruction;
}

static int PushActor(SpWorld *w, unsigned hull, const SpPose *old, const SpPose *next,
                     SpPose *pose, int height)
{
    assert(hull == 15 && pose->id.slot == 2 && height == 50);
    pose->origin[0] += next->origin[0]-old->origin[0];
    return 1;
}

static float shield;
static float ReadShield(SpId id, const char *field)
{
    assert(id.slot == 3 && !strcmp(field,"magic_bullet_shield"));
    return shield;
}

static int PushAlly(SpWorld *w, unsigned hull, const SpPose *old, const SpPose *next,
                    SpPose *pose, int height)
{
    assert(pose->id.slot == 3);
    if (height != 30) return -1;
    pose->origin[0] += next->origin[0]-old->origin[0];
    return 1;
}

static void Pedestrians(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    SpSquad squad;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\"}"
        "{\"classname\" \"actor_axis_demo\" \"origin\" \"55 0 0\"}"
        "{\"classname\" \"actor_ally_demo\"}"
        "{\"classname\" \"script_vehicle_collmap\" \"targetname\" \"demo\" \"model\" \"*15\"}";
    const VehicleDef def = {.kind="tank",.name="heavy",.collisionDamage=200,.collisionSpeed=15};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,&def,1));
    Nav nav = {.world=&w,.trace=Clear};
    assert(ActorInit(&squad,&nav,8,1,NULL));
    f.squad = &squad;
    SpPose *truck = &h.entities[1].pose;
    Vehicle *v = FleetFind(&f,truck->id);
    h.entities[0].parent = truck->id;
    SpSoldier *a = ActorAdd(&squad,h.entities[2].pose.id,NAV_AXIS,0);
    SpSoldier *b = ActorAdd(&squad,h.entities[3].pose.id,NAV_ALLY,0);
    assert(v && a && b);
    a->stance = NAV_CROUCH;
    b->noclip = 1;
    SpPose old = *truck;
    truck->origin[0] = 20;
    assert(VehicleTouch(&f,v,&old,PushActor));
    assert(h.entities[2].pose.origin[0] == 75 && w.bodies[2].dead && squad.deaths == 1);
    assert(h.queue[h.pending-1].attacker.generation == truck->id.generation);
    assert(!w.bodies[0].dead && !w.bodies[3].dead);

    /* A blocked push and a prone frontal impact both used to take
       exactly the remaining health, even under the mission shield. */
    b->noclip = 0;
    f.scriptNumber = ReadShield;
    shield = 1;
    h.entities[3].pose.origin[0] = 55;
    w.bodies[3].health = 100000000;
    assert(VehicleTouch(&f,v,&old,PushAlly));
    assert(!w.bodies[3].dead && w.bodies[3].health == 100000000);
    b->stance = NAV_PRONE;
    assert(VehicleTouch(&f,v,&old,PushAlly));
    assert(h.entities[3].pose.origin[0] == 75 && !w.bodies[3].dead);
    shield = 0;
    b->stance = NAV_STAND;
    assert(VehicleTouch(&f,v,&old,PushAlly));
    assert(w.bodies[3].dead && squad.deaths == 2);
    SpEnd(&h);
}

static void Mounts(void)
{
    SpHost h = {0};
    SpRecord r[12] = {0};
    SpWorld w;
    Fleet f;
    SpSquad squad;
    const char map[] =
        "{\"classname\" \"misc_turret\" \"origin\" \"36 0 0\" \"leftarc\" \"30\"}"
        "{\"classname\" \"actor_ally_demo\" \"origin\" \"-60 0 0\"}"
        "{\"classname\" \"actor_ally_demo\" \"origin\" \"-60 100 0\"}"
        "{\"classname\" \"actor_axis_demo\" \"origin\" \"240 0 0\"}";
    assert(SpBegin(&h,12,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,NULL,0));
    Nav nav = {.world=&w,.trace=Clear};
    assert(ActorInit(&squad,&nav,8,1,NULL));
    f.squad = &squad;
    SpId one = h.entities[2].pose.id, two = h.entities[3].pose.id, target = h.entities[4].pose.id;
    assert(ActorAdd(&squad,one,NAV_ALLY,0) && ActorAdd(&squad,two,NAV_ALLY,0));
    assert(ActorAdd(&squad,target,NAV_AXIS,1));
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    Gun *g = GunFor(&f,h.entities[1].pose.id);
    assert(g && GunUse(&f,g,one) && !GunUse(&f,g,two) && !g->mounted);
    assert(ActorFor(&squad,one)->order == ACT_POSITION);
    for (int i = 0; i < 10; ++i) {
        ++h.state.tick;
        assert(GunsStep(&f));
        if (g->mounted) break;
        h.entities[2].pose.origin[0] += 6;
    }
    assert(g->mounted && g->owner.generation == one.generation);
    g->target = target;
    g->offset[2] = 12;
    obstruction = 1;
    assert(GunsStep(&f) && !g->firing);
    obstruction = 0;
    assert(GunsStep(&f) && g->firing && w.bodies[4].health == 80);
    ++h.state.tick;
    assert(GunsStep(&f) && !g->firing);
    for (unsigned elapsed = 2; elapsed < 14; ++elapsed) {
        ++h.state.tick;
        assert(GunsStep(&f));
        assert(g->firing == (elapsed < 8 && !(elapsed%2)));
    }
    assert(w.bodies[4].health == 20);
    h.entities[4].pose.origin[1] = 500;
    for (int i = 0; i < 20; ++i) {
        ++h.state.tick;
        assert(GunsStep(&f) && !g->firing);
    }
    assert(g->angles[1] == 30);
    assert(ActorDamage(&squad,ActorFor(&squad,one),1));
    assert(GunUse(&f,g,h.entities[0].pose.id) && g->mounted && !g->owner.slot);
    assert(!h.entities[2].parent.generation && GunRelease(&f,g));
    assert(GunUse(&f,g,two));
    assert(ActorOrder(&squad,ActorFor(&squad,two),ACT_HOLD,-1,NULL,(SpId){0}));
    assert(GunsStep(&f) && !g->owner.generation);
    SpEnd(&h);
}

static const WeaponDef *MountWeapon(int index)
{
    static const WeaponDef weapon = {.playerSpread=.5f};
    return index == 1 ? &weapon : NULL;
}

static void PlayerSpread(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] = "{\"classname\" \"misc_turret\" \"origin\" \"36 0 0\"}";
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,NULL,NULL,0));
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    Gun *g = GunFor(&f,h.entities[1].pose.id);
    assert(g && GunUse(&f,g,h.entities[0].pose.id));
    SpMission live = {.world=&w,.definition=MountWeapon};
    live.inventory.count = 1;
    strcpy(live.inventory.items[1].name,"demo");
    strcpy(g->def.name,"demo");
    f.mission = &live;
    f.input.active = f.input.attack = 1;
    h.state.tick = 20;
    assert(PlayerGun(&f,g) && g->firing);
    SpCommand first = h.queue[h.pending-1];
    assert(!strcmp(first.name,"turret_fire"));
    float offset = hypotf(first.direction[1],first.direction[2]);
    assert(offset > 0 && offset <= first.direction[0]*tanf(.5f*(float)(M_PI/180)));
    assert(!g->angles[0] && !g->angles[1] && !h.state.viewAngles[0] && !h.state.viewAngles[1]);
    assert(PlayerGun(&f,g) && !g->firing);
    /* Replaying the same tick must trace exactly the same shot. */
    g->next = h.state.tick;
    assert(PlayerGun(&f,g) && g->firing);
    assert(!memcmp(first.direction,h.queue[h.pending-1].direction,sizeof(first.direction)));
    h.state.tick = g->next;
    assert(PlayerGun(&f,g) && g->firing);
    assert(memcmp(first.direction,h.queue[h.pending-1].direction,sizeof(first.direction)));
    /* An explicit zero takes precedence over the weapon definition. */
    SpPair field = {"playerSpread","0"};
    r[1] = (SpRecord){&field,1};
    h.state.tick = g->next;
    assert(PlayerGun(&f,g) && g->firing);
    const float *dir = h.queue[h.pending-1].direction;
    assert(dir[0] == g->def.range && !dir[1] && !dir[2]);
    SpEnd(&h);
}

static SpRayHit Valley(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    if (from[2] < 0 && to[2] < -1600 && from[0] == to[0] && from[1] == to[1])
        return (SpRayHit){.fraction=(from[2]+1600)/(from[2]-to[2]),.normal={0,0,1}};
    if (from[2] > 0 && to[2] < 0 && from[0] == to[0] && from[1] == to[1])
        return (SpRayHit){.fraction=from[2]/(from[2]-to[2]),.normal={0,0,1}};
    return (SpRayHit){.fraction=1};
}

static void HighRoad(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\"}"
        "{\"classname\" \"script_vehicle\" \"model\" \"target\" \"vehicletype\" \"heavy\" \"origin\" \"400 0 1700\"}";
    const VehicleDef def = {.kind="tank",.name="heavy",.weapon="main",.maximum=30};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Valley,&def,1));
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    Vehicle *target = FleetFind(&f,h.entities[2].pose.id);
    target->distance = 400;
    float offset[3], muzzle[3];
    VehicleSuspension(&f,target,offset);
    assert(fabsf(offset[0]+1700) < .01f);
    /* In Libya a route dips 136 units below the slope. A long ray
       from under that surface hits the distant floor of the map. */
    h.entities[2].pose.origin[2] = -136;
    assert(fabsf(VehicleBody(&f,target->id).origin[2]) < .01f);
    assert(h.entities[2].pose.origin[2] == -136);
    h.entities[2].pose.origin[2] = 1700;
    Gun *gun = GunAdd(&f,h.entities[1].pose.id), *other = GunAdd(&f,target->id);
    assert(gun && other);
    GunMuzzle(&f,other,muzzle);
    assert(fabsf(muzzle[2]-12) < .01f);
    assert(GunForward(&f,gun,(float[3]){0,0,20}));
    assert(w.bodies[2].health == 980 && h.entities[2].pose.origin[2] == 1700);
    assert(SpHurt(&w,target->id,980) && DamageStep(&f,target));
    assert(target->wreck && fabsf(h.entities[2].pose.origin[2]) < .01f);
    SpEnd(&h);
}

static const WeaponDef *Shell(int index)
{
    static const WeaponDef def = {.iExplosionRadius=120,.iExplosionInnerDamage=60,.iExplosionOuterDamage=30,
                                  .iProjectileSpeed=9000,.weapType=WEAPTYPE_PROJECTILE};
    return index == 1 ? &def : NULL;
}

static SpRayHit Wall(SpWorld *world, const float *a, const float *b, SpId ignore)
{
    float t = (300-a[0])/(b[0]-a[0]);
    return (SpRayHit){.fraction=t >= 0 && t < 1 ? t : 1};
}

/* The passenger leans into the line of fire, away from the seat. */
static int PassengerTrace(const SpPose *pose, const SpCastMember *member, int rifle,
                          const float *from, const float *to, float *fraction)
{
    if (from[1] != 0 || to[1] != 0) return 0;
    float t = (pose->origin[0]-from[0])/(to[0]-from[0]);
    if (t <= 0 || t >= *fraction) return 0;
    *fraction = t;
    return HITLOC_TORSO_UPR;
}

static void PassengerShot(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    SpSquad squad;
    const char map[] =
        "{\"classname\" \"misc_turret\" \"mode\" \"manual_ai\"}"
        "{\"classname\" \"actor_axis_demo\" \"origin\" \"240 100 0\"}"
        "{\"classname\" \"actor_allies_demo\" \"origin\" \"10 0 0\"}";
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Wall,NULL,0));
    Nav nav = {.world=&w,.trace=Clear};
    assert(ActorInit(&squad,&nav,8,1,NULL));
    f.squad = &squad;
    SpId target = h.entities[2].pose.id;
    assert(ActorAdd(&squad,target,NAV_AXIS,1));
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    h.entities[2].visible = 1;
    SpCastMember rider = {.id=target,.body="demo"};
    SpCastMember *actors[8] = {[2]=&rider};
    SpMission live = {.world=&w,.actors=actors,.tracePose=PassengerTrace};
    f.mission = &live;
    Gun *g = f.guns[1];
    float muzzle[] = {50,0,42};
    assert(g && GunDirected(&f,g,muzzle,0) && w.bodies[2].health == 80);
    muzzle[1] = 100;
    assert(GunDirected(&f,g,muzzle,0) && w.bodies[2].health == 80);
    muzzle[1] = 0;
    h.entities[2].pose.origin[0] = 500;
    assert(GunDirected(&f,g,muzzle,0) && w.bodies[2].health == 80);
    h.entities[2].pose.origin[0] = 240;
    SpSoldier *victim = ActorFor(&squad,target);
    g->owner = h.entities[3].pose.id;
    assert(ActorAdd(&squad,g->owner,NAV_ALLY,1));
    victim->ignoreMe = 1;
    rider.scripted = 1;
    assert(GunDirected(&f,g,muzzle,0) && g->firing && w.bodies[2].health == 80);
    assert(GunForward(&f,g,muzzle) && w.bodies[2].health == 60);
    rider.scripted = 0;
    assert(GunDirected(&f,g,muzzle,0) && w.bodies[2].health == 40);
    rider.scripted = 1;
    victim->ignoreMe = 0;
    assert(GunDirected(&f,g,muzzle,0) && w.bodies[2].health == 20);
    w.bodies[2].contents = 0;
    assert(GunForward(&f,g,muzzle) && w.bodies[2].health == 20);
    SpEnd(&h);
}

static void ShellImpact(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    SpSquad squad;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\"}"
        "{\"classname\" \"actor_axis_demo\" \"origin\" \"240 0 0\"}";
    const VehicleDef def = {.kind="tank",.name="heavy",.weapon="cannon"};
    const GunDef cannon = {.name="cannon",.damage=20,.range=1000};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Wall,&def,1));
    Nav nav = {.world=&w,.trace=Clear};
    assert(ActorInit(&squad,&nav,8,1,NULL));
    f.squad = &squad;
    SpId target = h.entities[2].pose.id;
    assert(ActorAdd(&squad,target,NAV_AXIS,1));
    assert(RideInit(&f) && GunsInit(&f,&cannon,1));
    SpMission live = {.world=&w,.definition=Shell};
    live.inventory.count = 1;
    strcpy(live.inventory.items[1].name,"cannon");
    f.mission = &live;
    Gun *g = GunAdd(&f,h.entities[1].pose.id);
    assert(g);
    g->target = target;
    float muzzle[] = {50,0,42};
    /* Aim wide, then just off the shoulder, then at the torso. */
    assert(GunShot(&f,g,muzzle,(float[3]){240,180,42}));
    assert(w.bodies[2].health == 100 && g->target.generation == target.generation);
    assert(GunShot(&f,g,muzzle,(float[3]){240,45,42}));
    int health = w.bodies[2].health;
    assert(health < 70 && health > 40);
    assert(GunShot(&f,g,muzzle,(float[3]){240,0,42}));
    assert(w.bodies[2].health == health-20);
    SpEnd(&h);
}

static const WeaponDef *MountRound(int index)
{
    static const WeaponDef rounds[] = {
        {.weapType=WEAPTYPE_BULLET}, {.weapType=WEAPTYPE_BULLET,.armorPiercing=1},
        {.weapType=WEAPTYPE_PROJECTILE},
        {.weapType=WEAPTYPE_BULLET,.aiSpread=45}
    };
    return index >= 1 && index <= 4 ? rounds+index-1 : NULL;
}

static void Suppression(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"misc_turret\"}"
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\" \"origin\" \"400 0 0\"}"
        "{\"classname\" \"script_origin\" \"origin\" \"600 0 12\"}";
    const VehicleDef def = {.kind="tank",.name="heavy"};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,NULL,&def,1));
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    Gun *g = f.guns[1];
    assert(g);
    h.entities[0].pose.origin[1] = 200;
    /* The marker directs fire through the intervening hull. Keep the
       marker for the next burst, even after hitting something else. */
    g->burst = 7*g->def.cooldown;
    g->target = h.entities[3].pose.id;
    GunRequest(&f,g);
    assert(GunsStep(&f) && g->firing);
    assert(w.bodies[2].health == 980 && g->target.slot == 3);
    h.state.tick += g->def.cooldown;
    g->target = (SpId){0};
    g->aimPoint = 1;
    g->offset[0] = 600;
    g->offset[2] = 12;
    GunRequest(&f,g);
    assert(GunsStep(&f) && g->firing && w.bodies[2].health == 960);
    /* A protected vehicle still intercepts fire aimed at the marker.
       Switching to a cannon should damage the same hull. */
    VehicleDef protected = def;
    protected.protection = SP_HIT_BULLET;
    FleetFind(&f,h.entities[2].pose.id)->def = &protected;
    h.state.tick += g->def.cooldown;
    GunRequest(&f,g);
    assert(GunsStep(&f) && g->firing && w.bodies[2].health == 960);
    /* A tank crossing the burst stops ordinary bullets without losing
       health. Keep the shot event and the original aim order. */
    SpMission live = {.world=&w,.definition=MountRound};
    live.inventory.count = 3;
    f.mission = &live;
    memset(g->offset,0,sizeof(g->offset));
    const char *names[] = {"ball","piercing","shell"};
    for (int i = 0; i < 3; ++i) {
        strcpy(live.inventory.items[i+1].name,names[i]);
        strcpy(g->def.name,names[i]);
        h.state.tick += g->def.cooldown;
        g->aimPoint = 0;
        g->target = h.entities[3].pose.id;
        GunRequest(&f,g);
        assert(GunsStep(&f) && g->firing && g->target.slot == 3);
        assert(w.bodies[2].health == 960-20*i);
    }
    /* With no script or map override the mount uses its weapon.
       Test the outgoing ray independently of damage protection. */
    strcpy(live.inventory.items[++live.inventory.count].name,"wide");
    strcpy(g->def.name,"wide");
    assert(GunPlayerSpread(&f,g) == 0);
    h.state.tick += g->def.cooldown;
    unsigned first = h.pending;
    GunRequest(&f,g);
    assert(GunsStep(&f) && g->firing && g->target.slot == 3);
    assert(h.pending > first && !strcmp(h.queue[first].name,"turret_fire"));
    const float *ray = h.queue[first].direction;
    assert(fabsf(ray[1]) + fabsf(ray[2]) > 0);
    SpEnd(&h);
}

static void OrderedShot(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\"}"
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\" \"origin\" \"400 0 0\"}";
    const VehicleDef def = {.kind="tank",.name="heavy",.weapon="main",.traverse=60,
                            .left=180,.right=180,.up=30,.down=15};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,NULL,&def,1));
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    Gun *g = GunAdd(&f,h.entities[1].pose.id);
    assert(g);
    h.entities[0].pose.origin[1] = 200;
    /* A script points the gun at a spot and calls FireTurret from
       its turret_fire listener. The round must cross the hull. */
    g->aimPoint = 1;
    g->offset[0] = 600;
    g->offset[2] = 12;
    GunRequest(&f,g);
    assert(GunsStep(&f) && g->firing);
    assert(w.bodies[2].health == 980);
    /* Re-enter the listener on the shot event. Merely tracking the
       next vehicle afterwards must not fire a second round. */
    GunRequest(&f,g);
    assert(!g->requested);
    g->aimPoint = 0;
    g->target = h.entities[2].pose.id;
    g->offset[0] = 0;
    for (unsigned i = 0; i <= g->def.cooldown; ++i) {
        ++h.state.tick;
        assert(GunsStep(&f) && !g->firing && w.bodies[2].health == 980);
    }
    GunRequest(&f,g);
    assert(GunsStep(&f) && g->firing && w.bodies[2].health == 960);
    SpEnd(&h);
}

static void Driver(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"demo\" \"vehicletype\" \"heavy\"}"
        "{\"classname\" \"script_vehicle\" \"model\" \"target\" \"origin\" \"400 0 0\"}";
    const VehicleDef def = {.kind="tank",.name="heavy",.maximum=30,.acceleration=15,.turn=60,
                            .weapon="main",.left=180,.right=180,.up=30,.down=15,.traverse=60};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,NULL,&def,1));
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v && VehicleUse(&f,v,h.entities[0].pose.id,1));
    f.input.active = 1;
    f.input.attack = 1;
    f.input.forward = 127;
    f.input.right = 127;
    Gun *g = GunAdd(&f,v->id);
    assert(g);
    ++h.state.tick;
    assert(Drive(&f,v) && GunsStep(&f));
    assert(v->speed > 0 && h.entities[1].pose.origin[0] > 0 && h.entities[1].pose.angles[1] == -3);
    assert(h.state.viewAngles[1] == 0 && g->firing && w.bodies[2].health == 980);
    int credited = 0;
    for (unsigned i = 0; i < h.pending; ++i) {
        const SpCommand *event = h.queue+i;
        if (strcmp(event->name,"damage")) continue;
        assert(event->attacker.generation == v->id.generation);
        ++credited;
    }
    assert(credited == 1);
    const SpPair wheel = {"target","tag_wheel_back_right"};
    const float axle[1][4][3] = {{[3]={0,-50,20}}};
    f.tags = &wheel;
    f.poses = axle;
    f.tagCount = 1;
    g->target = h.entities[2].pose.id;
    assert(GunShot(&f,g,(float[3]){0},(float[3]){400,-50,20}));
    assert(FleetFind(&f,g->target)->wheels == 1);
    g->target = (SpId){0};
    const SpPair mounts[] = {{"demo","tag_turret"},{"demo","tag_barrel"},{"demo","tag_flash"}};
    const float poses[3][4][3] = {{[3]={10,0,20}},{[3]={20,0,20}},{[3]={40,0,20}}};
    f.tags = mounts;
    f.poses = poses;
    f.tagCount = 3;
    SpPose old = h.entities[1].pose;
    h.entities[1].pose = (SpPose){.id=v->id};
    g->angles[1] = 90;
    g->angles[0] = -30;
    float muzzle[3];
    GunMuzzle(&f,g,muzzle);
    assert(fabsf(muzzle[0]-10) < .001f && fabsf(muzzle[1]-27.32051f) < .001f &&
           fabsf(muzzle[2]-30) < .001f);
    g->angles[1] = g->angles[0] = 0;
    h.entities[1].pose = old;
    f.input.pitch = -85;
    f.input.yaw = 90;
    ++h.state.tick;
    assert(Drive(&f,v) && GunsStep(&f));
    assert(!g->firing && h.state.viewAngles[1] == 3 && h.state.viewAngles[0] == -3);
    f.input.forward = -127;
    for (unsigned i = 0; i < 15; ++i) {
        ++h.state.tick;
        assert(Drive(&f,v) && GunsStep(&f));
    }
    assert(v->speed < 0 && h.state.viewAngles[0] == -30);
    assert(VehicleScriptSpeed(v) == -v->speed*INCHES_PER_MPH);
    f.line = Trace;
    obstruction = 1;
    assert(Drive(&f,v) && v->blocked && !v->speed);
    obstruction = 0;
    SpEnd(&h);
}

static SpRayHit RiverBed(SpWorld *w, const float *from, const float *to, SpId ignore, int mask)
{
    assert(ignore.slot == 1 && from[2] > to[2]);
    int station = (int)(from[0]/200);
    float z = 0, slope = 1;
    if (mask == 1) {
        z = station < 2 ? -160 : 6;
        if (station == 2) slope = .54f;
    } else if (mask == 0x20 && station < 2) z = 10;
    else if (mask == 0x200 && !station) z = -20;
    else if (mask == 0x200 && station == 3) z = 204;
    else return (SpRayHit){.fraction=1};
    return (SpRayHit){.fraction=(from[2]-z)/(from[2]-to[2]),.normal={0,0,slope}};
}

static int BankContact(SpWorld *w, SpId id, unsigned hull, const float *from, const float *to)
{
    assert(id.slot == 1 && from[0] == 600 && to[0] == 800);
    assert(fabsf(from[2]-6) < .001f && fabsf(to[2]-6) < .001f);
    assert(!memcmp(w->host->entities[id.slot].pose.origin,from,sizeof(vec3_t)));
    return 1;
}

static void Crossing(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"origin\" \"0 0 258\" \"model\" \"demo\" \"vehicletype\" \"carrier\"}"
        "{\"classname\" \"actor_ally_demo\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"bank\" \"origin\" \"800 0 258\"}";
    const VehicleDef def = {.kind="4_wheel",.name="carrier",.weapon="main",.left=60,.traverse=60};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,&def,1));
    const SpPair mounts[] = {{"demo","tag_turret"},{"demo","tag_flash"},{"demo","tag_player"},{"demo","tag_guy1"}};
    const float poses[4][4][3] = {{[3]={8,31,100}},{[3]={32,31,109}},{[3]={-14,33,56}},{[3]={-13,1,34}}};
    f.tags = mounts;
    f.poses = poses;
    f.tagCount = 4;
    f.masked = RiverBed;
    assert(RideInit(&f) && GunsInit(&f,NULL,0));
    Vehicle *v = FleetFind(&f,h.entities[1].pose.id);
    assert(v);
    v->wakeHeight = 44;
    VehiclePlace(&f,v);
    SpId player = h.entities[0].pose.id;
    assert(VehicleUse(&f,v,player,1));
    assert(Ride(&f,h.entities[2].pose.id,v->id,"tag_guy1",1,0));
    Gun *g = GunAdd(&f,v->id);
    assert(g);
    /* Temporary ramp, open water, steep bank, vertical vehicle barrier. */
    const float expected[] = {-20,-34,6,6};
    for (int step = 0; step < 4; ++step) {
        float z = expected[step], muzzle[3];
        h.entities[1].pose.origin[0] = 200*step;
        ++h.state.tick;
        assert(RouteStep(&f,v));
        RidersStep(&f);
        assert(PlayerGun(&f,g));
        GunMuzzle(&f,g,muzzle);
        /* Scripts copy the entity origin when spawning sinking pieces. */
        assert(fabsf(h.entities[1].pose.origin[2]-z) < .001f);
        assert(v->routeHeight == 258);
        assert(fabsf(VehicleBody(&f,v->id).origin[2]-z) < .001f);
        assert(fabsf(h.state.eye[2]-z-116) < .001f);
        assert(fabsf(h.state.eye[0]-(200*step-14)) < .001f);
        assert(fabsf(h.entities[2].pose.origin[2]-z-34) < .001f);
        assert(fabsf(h.state.player.feet[2]-z-56) < .001f);
        assert(fabsf(muzzle[2]-z-109) < .001f);
    }
    /* The head follows the turret ring while the boots stay on deck.
       A thirty degree turn moves the head, not the player or the hull. */
    g->angles[1] = f.input.yaw = 30;
    assert(PlayerGun(&f,g));
    assert(fabsf(h.state.eye[0]-(608-22*cosf(M_PI/6)-1)) < .001f);
    assert(fabsf(h.state.eye[1]-(31-11+2*cosf(M_PI/6))) < .001f);
    assert(fabsf(h.state.player.feet[0]-586) < .001f);
    h.entities[1].pose.angles[2] = 10;
    g->angles[1] = f.input.yaw = 0;
    RidersStep(&f);
    assert(PlayerGun(&f,g));
    assert(fabsf(h.state.eye[1]-(33*cosf(M_PI/18)-116*sinf(M_PI/18))) < .001f);
    /* The gunner holds a target relative to the moving deck. After
       a turn the barrel may still be catching up with that target. */
    f.input.active = 1;
    f.input.yaw = 17;
    h.entities[1].pose.angles[1] = 359;
    RidersStep(&f);
    assert(fabsf(f.input.yaw-16) < .001f);
    h.entities[1].pose.angles[1] = 1;
    RidersStep(&f);
    assert(fabsf(f.input.yaw-18) < .001f);
    assert(PlayerGun(&f,g));
    assert(g->angles[1] > 0 && g->angles[1] < f.input.yaw);
    RidersStep(&f);
    assert(fabsf(f.input.yaw-18) < .001f);
    assert(LeaveRide(&f,player,0));
    assert(fabsf(VehicleBody(&f,v->id).origin[2]-6) < .001f);
    /* Sweep the actual hull across trigger volumes, charging only
       the distance between waypoints, even high above the bank. */
    assert(RouteAttach(&f,v,h.entities[3].pose.id));
    f.contacts = BankContact;
    v->running = 1;
    v->override = 250;
    assert(RouteStep(&f,v) && !v->running && v->distance == 200);
    assert(v->routeHeight == 258 && fabsf(h.entities[1].pose.origin[2]-6) < .001f);
    assert(SpHurt(&w,v->id,2000));
    h.entities[1].visible = 0; /* The script substituted a sinking model. */
    assert(DamageStep(&f,v) && v->wreck && !h.entities[1].visible);
    SpEnd(&h);
}

static SpRayHit RoadContact(SpWorld *w, const float *from, const float *to, SpId ignore, int mask)
{
    assert(mask == 0x211 && ignore.slot == 1 && fabsf(from[2]-to[2]-320) < .001f);
    if (obstruction == 1 && from[0] < 0) return (SpRayHit){.fraction=1};
    float z = 20 + .1f*from[0] - .05f*from[1];
    if (obstruction == 2 && from[0]*from[1] < 0) z += 8;
    return (SpRayHit){.fraction=(from[2]-z)/320};
}

static void ParkedTruck(void)
{
    SpHost h = {0};
    SpRecord r[8] = {0};
    SpWorld w;
    Fleet f;
    const char map[] =
        "{\"classname\" \"script_vehicle\" \"model\" \"truck\" \"vehicletype\" \"vehicle\" \"origin\" \"0 0 42\"}"
        "{\"classname\" \"info_vehicle_node\" \"targetname\" \"start\" \"origin\" \"0 0 150\"}";
    const VehicleDef def = {.kind="4_wheel",.name="vehicle",.suspensionTravel=3};
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,r,map,sizeof(map)));
    assert(SpPrepare(&w,&h,r,"test") && FleetInit(&f,&w,Trace,&def,1));
    const SpPair tags[] = {{"truck","tag_wheel_front_left"},{"truck","tag_wheel_front_right"},
                           {"truck","tag_wheel_back_left"},{"truck","tag_wheel_back_right"}};
    const float poses[4][4][3] = {{[3]={60,32,0}},{[3]={60,-32,0}},
                                  {[3]={-60,32,0}},{[3]={-60,-32,0}}};
    f.tags = tags;
    f.poses = poses;
    f.tagCount = 4;
    f.masked = RoadContact;
    SpPose *pose = &h.entities[1].pose;
    SpId node = h.entities[2].pose.id;
    Vehicle *v = FleetFind(&f,pose->id);
    assert(v);
    SpBody *b = w.bodies+1;
    b->deck = 1;
    b->solid = 1;
    b->contents = 0x800000;
    v->hull = 0;
    assert(RouteAttach(&f,v,node) && b->deck && pose->origin[2] == 42);
    v->hull = 1;
    v->wakeHeight = 32;
    assert(RouteAttach(&f,v,node) && b->deck && pose->origin[2] == 42);
    v->wakeHeight = 0;
    h.entities[2].pose.origin[2] = 42;
    assert(RouteAttach(&f,v,node) && b->deck && pose->origin[2] == 42);
    h.entities[2].pose.origin[2] = 150;
    obstruction = 1;
    assert(RouteAttach(&f,v,node) && b->deck && pose->origin[2] == 42);
    obstruction = 0;
    assert(RouteAttach(&f,v,node) && !b->deck && fabsf(pose->origin[2]-20) < .001f);
    assert(fabsf(pose->angles[0]+5.71f) < .02f && fabsf(pose->angles[2]+2.86f) < .02f);
    assert(!pose->angles[1] && !v->distance && h.entities[2].pose.origin[2] == 150);
    b->deck = 1;
    pose->angles[0] = pose->angles[2] = 0;
    obstruction = 2;
    assert(RouteAttach(&f,v,node) && !b->deck && fabsf(pose->origin[2]-25) < .001f);
    obstruction = 0;
    SpEnd(&h);
}

int main(void)
{
    ParkedTruck();
    SpPose a[32], b[32];
    RaisedMarker();
    Crossing();
    RoadsidePost();
    StreetTurn(1,0);
    StreetTurn(0,0);
    StreetTurn(1,1);
    StreetTurn(0,1);
    BuriedMarker();
    HighRoad();
    ShellImpact();
    PassengerShot();
    Suppression();
    OrderedShot();
    Driver();
    Mounts();
    PlayerSpread();
    Damage();
    Pedestrians();
    Seats();
    SlowMarker();
    FlightPath();
    Replay(a);
    Replay(b);
    assert(!memcmp(a,b,sizeof(a)));
    return 0;
}
