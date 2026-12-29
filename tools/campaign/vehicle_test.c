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

int main(void)
{
    SpPose a[32], b[32];
    Replay(a);
    Replay(b);
    assert(!memcmp(a,b,sizeof(a)));
    return 0;
}
