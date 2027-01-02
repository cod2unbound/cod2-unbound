#include "world.h"
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>

static int Looking(const SpBody *b, const SpPose *pose, const SpClock *clock)
{
    return b->trigger == SP_USE ? clock->viewAngles[1] == 45 :
           b->brush == 2 && clock->viewAngles[1] == 90;
}

static int Count(SpHost *h, const char *event)
{
    int n = 0;
    for (unsigned i = 0; i < h->pending; i++)
        n += !strcmp(h->queue[i].name, event);
    return n;
}

static float Reach(SpWorld *w, const SpBody *b, const SpPose *pose)
{
    if (!b->brush && b->id.slot == 4) return -150;
    assert(b->brush == 3);
    return -100;
}

static void OneUse(void)
{
    const char map[] =
        "{\"classname\" \"trigger_use_touch\" \"radius\" \"8\" \"height\" \"64\" \"hintstring\" \"FIRST\"}"
        "{\"classname\" \"trigger_use_touch\" \"radius\" \"8\" \"height\" \"64\" \"hintstring\" \"SECOND\"}"
        "{\"classname\" \"trigger_use\" \"model\" \"*3\" \"hintstring\" \"REACH\"}"
        "{\"classname\" \"actor\" \"hintstring\" \"TAKE\" \"useable\" \"1\"}";
    SpHost h = {0};
    SpRecord records[5] = {0};
    SpWorld w;
    assert(SpBegin(&h, 5, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, map, sizeof(map)));
    assert(SpPrepare(&w, &h, records, "demo"));
    assert(w.traceCount == 1 && w.traceSlots[0] == 3);
    SpIndexCollider(&w,4);
    SpIndexCollider(&w,1);
    SpIndexCollider(&w,3);
    assert(w.traceCount == 3 && w.traceSlots[0] == 1 &&
           w.traceSlots[1] == 3 && w.traceSlots[2] == 4);
    w.useScore = Reach;
    assert(SpCheckTriggers(&w, 0, NULL));
    assert(!strcmp(SpUseHint(&w), "FIRST"));
    assert(SpCheckTriggers(&w, 1, NULL) && SpCheckTriggers(&w, 1, NULL));
    assert(h.pending == 1 && h.queue[0].source.slot == 1);
    h.entities[0].pose.origin[0] = 50;
    assert(SpCheckTriggers(&w, 0, NULL) && !w.bodies[3].inside);
    assert(!strcmp(SpUseHint(&w), "REACH"));
    assert(SpCheckTriggers(&w, 1, NULL) && h.pending == 2 && h.queue[1].source.slot == 3);
    h.entities[4].visible = 1;
    assert(!strcmp(SpUseHint(&w), "TAKE"));
    assert(SpCheckTriggers(&w, 1, NULL) && h.pending == 2);
    assert(SpCheckTriggers(&w, 0, NULL) && SpCheckTriggers(&w, 1, NULL));
    assert(h.pending == 3 && h.queue[2].source.slot == 4);
    w.bodies[4].dead = 1;
    assert(!strcmp(SpUseHint(&w), "REACH"));
    w.bodies[4].dead = 0;
    records[4].fields[2].value = "0";
    assert(!strcmp(SpUseHint(&w), "REACH"));
    SpEnd(&h);
}

static int Crossing(const SpBody *b, const SpPose *pose, const float *point)
{
    return b->brush == 3 && point[0] > pose->origin[0];
}

static void SustainedContact(void)
{
    const char map[] =
        "{\"classname\" \"trigger_multiple\" \"model\" \"*3\"}"
        "{\"classname\" \"trigger_once\" \"model\" \"*3\"}"
        "{\"classname\" \"trigger_multiple\" \"model\" \"*3\" \"spawnflags\" \"10\"}";
    SpHost h = {0};
    SpRecord records[4] = {0};
    SpWorld w;
    assert(SpBegin(&h, 4, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, map, sizeof(map)));
    assert(SpPrepare(&w, &h, records, "demo"));
    h.entities[0].pose.origin[0] = 1;
    assert(SpCheckTriggers(&w, 0, Crossing) && h.pending == 2);
    ++h.state.tick;
    assert(SpCheckTriggers(&w, 0, Crossing) && h.pending == 3 && h.queue[2].source.slot == 1);
    h.entities[0].pose.origin[0] = -1;
    ++h.state.tick;
    assert(SpCheckTriggers(&w, 0, Crossing) && h.pending == 3);
    SpEnd(&h);
}

static void FriendlyChain(void)
{
    const char map[] =
        "{\"classname\" \"trigger_friendlychain\" \"model\" \"*3\" \"origin\" \"50 0 0\"}";
    SpHost h = {0};
    SpRecord records[4] = {0};
    SpWorld w;
    assert(SpBegin(&h, 4, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, map, sizeof(map)));
    assert(SpPrepare(&w, &h, records, "demo"));
    assert(SpCheckTriggers(&w, 0, Crossing) && !h.pending);
    for (unsigned i = 1; i <= 2; ++i) {
        h.entities[0].pose.origin[0] = 51;
        assert(SpCheckTriggers(&w, 0, Crossing) && SpCheckTriggers(&w, 0, Crossing));
        assert(h.pending == i && Count(&h, "trigger") == (int)i);
        h.entities[0].pose.origin[0] = 49;
        assert(SpCheckTriggers(&w, 0, Crossing) && h.pending == i);
    }
    SpEnd(&h);
}

static void RadiusContact(void)
{
    const char map[] =
        "{\"classname\" \"trigger_radius\" \"radius\" \"8\" \"height\" \"10\"}"
        "{\"classname\" \"trigger_radius\" \"radius\" \"8\" \"height\" \"10\" \"wait\" \"0\"}"
        "{\"classname\" \"trigger_radius\" \"radius\" \"8\" \"height\" \"10\" \"spawnflags\" \"16\"}";
    SpHost h = {0};
    SpRecord records[4] = {0};
    SpWorld w;
    assert(SpBegin(&h, 4, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, map, sizeof(map)));
    assert(SpPrepare(&w, &h, records, "demo"));
    assert(SpCheckTriggers(&w, 0, NULL) && h.pending == 3);
    ++h.state.tick;
    assert(SpCheckTriggers(&w, 0, NULL) && h.pending == 4 && h.queue[3].source.slot == 1);
    h.entities[0].pose.origin[0] = 9;
    ++h.state.tick;
    assert(SpCheckTriggers(&w, 0, NULL) && h.pending == 4);
    h.entities[0].pose.origin[0] = 0;
    ++h.state.tick;
    assert(SpCheckTriggers(&w, 0, NULL) && h.pending == 5 && h.queue[4].source.slot == 1);
    SpEnd(&h);
}

static int traces;
static float Floor(SpWorld *w, const float *from, const float *to, float *normal)
{
    assert(from[0] == to[0] && from[1] == to[1] && to[2] == 100-4096);
    traces++;
    if (from[0] == 1) {
        normal[0] = -0.6f;
        normal[1] = 0;
        normal[2] = 0.8f;
        return 40.0f / 4096;
    }
    assert(from[2] == 100 || from[2] == 85);
    return from[0] == 2 && from[2] == 85 ? 1 : -1;
}

static void MapPickups(void)
{
    const char map[] =
        "{\"classname\" \"weapon_one\" \"origin\" \"1 0 100\" \"spawnflags\" \"2\"}"
        "{\"classname\" \"weapon_two\" \"origin\" \"2 0 100\" \"angles\" \"10 20 30\"}"
        "{\"classname\" \"weapon_three\" \"origin\" \"3 0 100\"}"
        "{\"classname\" \"weapon_four\" \"origin\" \"4 0 100\" \"spawnflags\" \"1\"}";
    SpHost h = {0};
    SpRecord records[6] = {0};
    SpWorld w;
    assert(SpBegin(&h, 6, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, map, sizeof(map)));
    assert(SpPrepare(&w, &h, records, "demo"));
    w.itemTrace = Floor;
    SpPose *gun = &h.entities[1].pose;
    assert(SpPlaceMapPickup(&w,gun->id));
    assert(traces == 1 && gun->origin[2] == 60);
    assert(fabsf(gun->angles[0]+36.87f) < 0.01f && gun->angles[1] == 0 && gun->angles[2] == 90);
    gun = &h.entities[2].pose;
    assert(SpPlaceMapPickup(&w,gun->id));
    assert(traces == 3 && gun->origin[2] == 100-4096 && gun->angles[2] == 30);
    assert(!SpPlaceMapPickup(&w,h.entities[3].pose.id) && traces == 5);
    gun = &h.entities[4].pose;
    assert(SpPlaceMapPickup(&w,gun->id) && gun->origin[2] == 100 && gun->angles[2] == 0);
    assert(SpRemove(&h,h.entities[1].pose.id) && SpSpawn(&h));
    assert(SpPlaceMapPickup(&w,h.entities[1].pose.id) && traces == 5);
    SpEnd(&h);
}

int main(void)
{
    MapPickups();
    OneUse();
    FriendlyChain();
    SustainedContact();
    RadiusContact();
    const char map[] =
        "{\"classname\" \"info_player_start\" \"origin\" \"0 0 0\"}"
        "{\"classname\" \"trigger_radius\" \"radius\" \"8\" \"height\" \"10\" \"target\" \"lift\"}"
        "{\"classname\" \"script_brushmodel\" \"model\" \"*1\" \"targetname\" \"lift\" \"health\" \"10\"}"
        "{\"classname\" \"trigger_use\" \"hintstring\" \"PLANT\" \"radius\" \"12\" \"height\" \"10\"}"
        "{\"classname\" \"trigger_once\" \"radius\" \"10\" \"height\" \"10\"}"
        "{\"classname\" \"trigger_lookat\" \"model\" \"*2\"}"
        "{\"classname\" \"trigger_radius\" \"spawnflags\" \"9\" \"radius\" \"16\" \"height\" \"30\"}";
    SpHost h = {0};
    SpRecord records[8] = {0};
    SpWorld w;
    assert(SpBegin(&h, 8, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, map, sizeof(map)));
    assert(SpPrepare(&w, &h, records, "demo"));
    assert(w.starts == 1 && w.triggers == 5 && w.targets == 1 && w.brushes == 2);
    SpId lift = w.bodies[2].target;
    assert(SpResolve(&h, lift) == h.entities+3);
    assert(SpWorldTick(&w, 1, NULL) && SpWorldTick(&w, 1, NULL));
    assert(Count(&h, "trigger") == 4);
    assert(SpUseHint(&w) && !strcmp(SpUseHint(&w),"PLANT"));
    h.entities[0].pose.origin[0] = 50;
    assert(SpWorldTick(&w, 0, NULL));
    assert(!SpUseHint(&w));
    h.entities[0].pose.origin[0] = 0;
    assert(SpWorldTick(&w, 0, NULL) && Count(&h, "trigger") == 5);
    w.look = Looking;
    assert(SpCheckTriggers(&w,0,NULL) && Count(&h,"trigger") == 6);
    h.state.viewAngles[1] = 90;
    assert(SpCheckTriggers(&w,0,NULL) && Count(&h,"trigger") == 8);
    assert(SpCheckTriggers(&w,0,NULL) && Count(&h,"trigger") == 10);
    h.state.viewAngles[1] = 0;
    assert(SpCheckTriggers(&w,0,NULL) && Count(&h,"trigger") == 11);
    assert(SpLink(&h, h.entities[0].pose.id, lift));
    float goal[3] = {0, 0, 60};
    assert(SpMove(&w, lift, 0, goal, .2f, .05f, .05f));
    assert(SpMove(&w, lift, 1, goal, .1f, 0, 0));
    for (h.state.tick = 1; h.state.tick <= 6; h.state.tick++) {
        assert(SpWorldTick(&w, 0, NULL));
        if (h.state.tick == 2)
            assert(h.state.player.feet[2] == 30);
    }
    assert(h.state.player.feet[2] == 60);
    assert(Count(&h, "movedone") == 1 && Count(&h, "rotatedone") == 1);
    float velocity[3] = {20,0,40};
    assert(SpGravity(&w,lift,velocity,.2f,800));
    h.state.tick += 2;
    assert(SpAdvanceMovers(&w) && h.entities[3].pose.origin[0] == 2 && h.entities[3].pose.origin[2] == 60);
    h.state.tick += 2;
    assert(SpAdvanceMovers(&w) && h.entities[3].pose.origin[2] == 52);
    assert(SpHurt(&w, lift, 6) && SpHurtBy(&w, lift, 4, h.entities[0].pose.id) && !SpHurt(&w, lift, 4));
    assert(Count(&h, "damage") == 2 && Count(&h, "death") == 1);
    assert(h.queue[h.pending-1].attacker.generation == h.entities[0].pose.id.generation);
    assert(!w.bodies[lift.slot].solid);
    /* A moving gunner offers use only in reach and in view. Holding
       the key does not repeat it, and the offer ends on death. */
    SpBody *gunner = w.bodies+7;
    SpPair fields[] = {{"classname","actor_ally_demo"},{"hintstring","TAKE_OVER"}};
    records[7] = (SpRecord){.fields=fields,.count=2};
    gunner->trigger = SP_USE;
    gunner->radius = 96;
    gunner->height = 72;
    h.entities[7].pose.origin[0] = h.entities[0].pose.origin[0]+97;
    h.state.viewAngles[1] = 45;
    assert(SpCheckTriggers(&w,0,NULL) && !SpUseHint(&w));
    h.entities[7].pose.origin[0] -= 47;
    h.state.viewAngles[1] = 0;
    assert(SpCheckTriggers(&w,0,NULL) && !SpUseHint(&w));
    h.state.viewAngles[1] = 45;
    assert(SpCheckTriggers(&w,0,NULL) && !strcmp(SpUseHint(&w),"TAKE_OVER"));
    unsigned first = h.pending;
    assert(SpCheckTriggers(&w,1,NULL) && SpCheckTriggers(&w,1,NULL));
    assert(h.pending == first+1 && h.queue[first].source.slot == 7);
    gunner->dead = 1;
    assert(!SpUseHint(&w));
    assert(!SpParse(&h, records, "{\"unclosed", 10));
    SpEnd(&h);
}
