/* Exercise the same entry points as the native window, including contact
   against a moving brush and two distinct presses of the use button. */
#include "live.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

static SpMission *mission;
static int HasAlias(const char *name) { return !strcmp(name,"test_voice"); }
static SpRayHit Cast(SpWorld *world, const float *from, const float *to, SpId ignore)
{
    assert(from[2] == 80 && to[2] == 0 && ignore.slot == 0);
    assert((from[0] == 10) == !ignore.generation);
    return (SpRayHit){world->host->entities[2].pose.id,.25f,{0,0,1}};
}
static int Contact(const SpBody *b, const SpPose *pose, const float *point)
{
    assert(b->brush == 1);
    return point[0] == pose->origin[0];
}

static int Step(SpHost *h)
{
    h->entities[0].pose.origin[0] = 10 * h->state.tick;
    SpBody *lift = mission->world->bodies+2;
    if (h->state.tick == 5) {
        assert(lift->damageable == 1 && SpHurtBy(mission->world,lift->id,5,h->entities[0].pose.id));
        h->queue[h->pending-1].melee = 1;
        assert(SpHurt(mission->world,h->entities[0].pose.id,7));
        mission->projectiles[0].index = 1;
        mission->projectiles[0].origin[0] = 20;
        assert(!strcmp(SpRead(mission->world->records+2,"aimassist"),"1"));
    }
    if (h->state.tick == 6) {
        mission->projectiles[0].index = 0;
        SpEntity *refill = h->entities+h->count-1;
        assert(refill->visible && refill->pose.origin[0] == 50);
        assert(SpEmit(h,refill->pose.id,"item_taken"));
        assert(!strcmp(mission->display.menu,"invert_axis1"));
        strcpy(mission->display.reply,"try_invert");
        mission->display.inverted = 1;
        assert(lift->damageable == -1 && !SpHurtBy(mission->world,lift->id,5,h->entities[0].pose.id));
        assert(!strcmp(SpRead(mission->world->records+2,"aimassist"),"0"));
    }
    return SpWorldTick(mission->world, h->state.tick != 3, Contact) && SpMissionTick(h);
}

int main(void)
{
    SpSetLineTrace(Cast);
    SpSetAliasLookup(HasAlias);
    mission = SpMissionStart("maps/demo");
    assert(mission && !mission->stop);
    assert(mission->display.sounds[0].master && !strcmp(mission->display.sounds[0].notify,"spoken"));
    const SpBlend *rain = mission->display.blends;
    assert(rain->source.slot == 2 && rain->amount == .75f && !rain[1].source.generation);
    assert(!strcmp(rain->low,"rain_null") && !strcmp(rain->high,"rain"));
    assert(mission->world->blockedButtons == (SP_BLOCK_STAND|SP_CAMERA_CUT|0x340));
    assert(!strcmp(mission->display.music,"test_score") && mission->display.musicSerial == 1);
    const SpReverb *rooms = mission->display.reverb;
    assert(rooms[0].serial && rooms[0].fadeMs == 750 && rooms[0].wet == .25f);
    assert(!strcmp(rooms[0].room,"stonecorridor"));
    assert(rooms[1].serial && rooms[1].fadeMs == 100 && !*rooms[1].room);
    SpProjectile flying[SP_PROJECTILES] = {0};
    mission->projectiles = flying;
    mission->projectileContact = Contact;
    SpHost *h = mission->world->host;
    assert(SpAdvance(h, 6 * SP_TICK_MS, Step, NULL, NULL));
    assert(mission->stop && !strcmp(mission->stop, "function reached"));
    assert(h->entities[0].pose.origin[0] == 60);
    assert(mission->world->blockedButtons == (SP_BLOCK_STAND|SP_CAMERA_CUT|0x240));
    assert(!*mission->display.music && mission->display.musicSerial == 2 && mission->display.musicFadeMs == 750);
    assert(mission->world->bodies[2].solid == 0);
    assert(mission->display.inverted && !*mission->display.menu && mission->display.blur == 2.5f);
    SpMissionFinish();
}
