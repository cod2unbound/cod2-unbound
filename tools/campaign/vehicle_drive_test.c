/* The local VM receives the same input sample as the native scene. */
#include "probe.h"
#include "vehicle.h"
#undef NDEBUG
#include <assert.h>

int main(int argc, char **argv)
{
    assert(argc == 2);
    SpMission *m = SpMissionStart(argv[1]);
    assert(m && !m->stop);
    SpWorld *w = m->world;
    SpHost *h = w->host;
    SpId id = w->vehicle;
    SpEntity *e = SpResolve(h,id);
    assert(e && h->entities[0].parent.generation == id.generation);
    float start[3], yaw = e->pose.angles[1];
    memcpy(start,e->pose.origin,sizeof(start));
    for (unsigned i = 0; i < 50; ++i) {
        SpVehicleInput(127,i >= 10 && i < 20 ? 127 : 0,i == 2 || i == 45,0,0,yaw);
        assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL) && !m->stop);
        SpVehicleView view;
        assert(SpVehicleViewFor(w,id,&view));
        printf("drive %u %a %a %a %a %a %a\n",i,e->pose.origin[0],e->pose.origin[1],
               e->pose.angles[1],view.speed,h->state.viewAngles[1],h->state.eye[2]);
    }
    assert(hypotf(e->pose.origin[0]-start[0],e->pose.origin[1]-start[1]) > 50);
    assert(fabsf(remainderf(e->pose.angles[1]-yaw,360)) > 1);
    assert(fabsf(remainderf(h->state.viewAngles[1]-yaw,360)) < .1f);
    assert(m->checkpoint && !strcmp(m->checkpoint,"second_shot"));
    SpMissionFinish();
    return 0;
}
