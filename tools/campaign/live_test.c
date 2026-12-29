/* Exercise the same entry points as the native window, including contact
   against a moving brush and two distinct presses of the use button. */
#include "live.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

static SpMission *mission;
static int Contact(const SpBody *b, const SpPose *pose, const float *point)
{
    assert(b->brush == 1);
    return point[0] == pose->origin[0];
}

static int Step(SpHost *h)
{
    h->entities[0].pose.origin[0] = 10 * h->state.tick;
    return SpWorldTick(mission->world, h->state.tick != 3, Contact) && SpMissionTick(h);
}

int main(void)
{
    mission = SpMissionStart("maps/demo");
    assert(mission && !mission->stop);
    SpHost *h = mission->world->host;
    assert(SpAdvance(h, 6 * SP_TICK_MS, Step, NULL, NULL));
    assert(mission->stop && !strcmp(mission->stop, "function reached"));
    assert(h->entities[0].pose.origin[0] == 60);
    assert(mission->world->bodies[2].solid == 0);
    SpMissionFinish();
}
