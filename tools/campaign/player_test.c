#include "probe.h"
#include "collision.h"
#include "player.h"
#undef NDEBUG
#include <assert.h>

extern void BG_RegisterDvars(void);
int CM_PointContents(const float *point, clipHandle_t model) { return 0; }
int SpLookAtBrush(const SpBody *b, const SpPose *pose, const SpClock *clock) { abort(); }
float SpUseScore(SpWorld *w, const SpBody *b, const SpPose *pose) { abort(); }
int SpContactBrush(const SpBody *b, const SpPose *pose, const float *point) { abort(); }
void Com_Printf(const char *fmt, ...) {}

static int ceiling, deck, obstacle;
SpId SpTrace(SpWorld *world, trace_t *tr, const float *a, const float *b,
             const float *mins, const float *maxs, int mask)
{
    SpEntity *lift = world->host->entities + 2;
    float floor = lift->pose.origin[2];
    *tr = (trace_t){.fraction = 1};
    if (obstacle) {
        assert(mask == 0x02810011 && mins[0] == -15 && maxs[0] == 15);
        if (obstacle == 1 && b[0] > 1) {
            tr->fraction = .5f;
            return (SpId){0};
        }
        if (obstacle == 2 && b[0] > 1) return (SpId){0};
        if (obstacle == 3 && b[2] < a[2]) {
            tr->fraction = .25f;
            tr->normal[2] = .5f;
            return (SpId){0};
        }
    }
    if (deck && !world->host->entities[0].parent.generation && b[2] < deck) {
        tr->startsolid = tr->allsolid = a[2] < deck;
        tr->fraction = tr->allsolid ? 0 : (a[2]-deck)/(a[2]-b[2]);
        tr->normal[2] = 1;
        return world->host->entities[4].pose.id;
    }
    if (ceiling && a[2] + maxs[2] > floor + 55) {
        tr->startsolid = tr->allsolid = 1;
        tr->fraction = 0;
    } else if (a[2] + mins[2] >= floor && b[2] + mins[2] < floor) {
        tr->fraction = (a[2] + mins[2] - floor) / (a[2] - b[2]);
        tr->normal[2] = 1;
        return lift->pose.id;
    }
    return (SpId){0};
}

static int Step(SpHost *h) { return SpPlayerStep(h->context); }
static int RideStep(SpHost *h) { return SpPlayerCommand(h->context,1); }
static void Check(const SpFrame *f, void *ctx)
{
    const SpClock *s = &f->state;
    unsigned tick = s->tick;
    float z = tick < 2 ? 0 : tick < 6 ? (tick-1)*3 : 15;
    assert(s->grounded && s->player.feet[2] == z);
    assert(s->velocity[0] == 0 && s->velocity[1] == 0 && s->velocity[2] == 0);
    if (tick <= 6 || tick >= 50)
        assert(s->eye[2] == z + 60);
    if (tick >= 22 && tick <= 35)
        assert(s->eye[2] == z + 40);
    for (unsigned i = 0; i < f->commands; i++)
        if (!strcmp(f->events[i].name, "trigger"))
            ++*(int *)ctx;
}

int main(void)
{
    static const char entities[] =
        "{\"classname\" \"info_player_start\" \"origin\" \"0 0 0\"}"
        "{\"classname\" \"script_brushmodel\" \"model\" \"*1\"}"
        "{\"classname\" \"trigger_use\" \"radius\" \"16\" \"height\" \"48\"}"
        "{\"classname\" \"script_origin\" \"origin\" \"0 0 80\"}";
    SpHost h = {0};
    SpWorld world;
    SpPlayer player;
    SpRecord records[8] = {0};
    int uses = 0;
    BG_RegisterDvars();
    assert(SpBegin(&h, 8, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, entities, sizeof(entities)));
    assert(SpPrepare(&world, &h, records, "demo"));
    SpPlayerInit(&player, &world);
    h.context = &player;
    for (int tick = 1; tick <= 55; tick++) {
        if (tick == 2) {
            float goal[] = {0, 0, 15};
            assert(SpMove(&world, h.entities[2].pose.id, 0, goal, .25f, 0, 0));
        }
        player.input.use = tick <= 5 || tick == 16;
        world.blockedButtons = tick <= 6 ? 0x200 : 0;
        player.input.buttons = tick <= 22 ? 0x200 : 0;
        ceiling = tick > 22 && tick <= 35;
        assert(SpAdvance(&h, SP_TICK_MS, Step, Check, &uses));
        if (tick <= 6) assert(world.playerStance == 0);
        if (tick >= 22 && tick <= 35) assert(world.playerStance == 2);
        if (tick >= 50) assert(world.playerStance == 0);
    }
    assert(uses == 2);
    float step[] = {3,0,15};
    assert(world.pushPlayer && world.movement == &player);
    for (obstacle = 1; obstacle <= 3; ++obstacle) {
        assert(!world.pushPlayer(&player,step));
        assert(player.ps.origin[0] == 0 && h.entities[0].pose.origin[0] == 0);
    }
    obstacle = 0;
    h.state.grounded = 0;
    assert(!world.pushPlayer(&player,step));
    h.state.grounded = 1;
    assert(world.pushPlayer(&player,step));
    assert(player.ps.origin[0] == 3 && h.entities[0].pose.origin[0] == 3 && h.state.eye[0] == 3 && h.state.player.feet[0] == 3);
    assert(player.support.slot == 2 && player.supportOrigin[2] == 15);
    assert(world.pushPlayer(&player,(float[]){0,0,15}));
    player.input.buttons = 0x440;
    world.blockedButtons = SP_BLOCK_STAND | 0x40;
    for (int i = 0; i < 16; ++i) assert(SpAdvance(&h, SP_TICK_MS, Step, NULL, NULL));
    assert(!player.ps.leanf && world.playerStance == 2 && h.state.grounded);
    assert(!SpPlayerProne(&player));
    world.blockedButtons = SP_BLOCK_STAND | 0x200;
    for (int i = 0; i < 16; ++i) assert(SpAdvance(&h, SP_TICK_MS, Step, NULL, NULL));
    assert(player.ps.leanf < 0 && world.playerStance == 1);
    assert(SpPlayerProne(&player));
    player.input.buttons = 0x80;
    world.blockedButtons = SP_CAMERA_CUT | 0x80;
    assert(SpAdvance(&h, SP_TICK_MS, Step, NULL, NULL));
    assert(!player.ps.leanf && world.blockedButtons == 0x80);
    world.blockedButtons = 0;
    for (int i = 0; i < 16; ++i) assert(SpAdvance(&h, SP_TICK_MS, Step, NULL, NULL));
    assert(player.ps.leanf > 0 && world.playerStance == 0);
    assert(!SpPlayerProne(&player));
    /* A dismount path starts higher than the passenger's feet. Its full
       vertical travel would otherwise leave the player below the road. */
    SpEntity *rider = h.entities, *path = h.entities+4;
    player.input.buttons = 0;
    rider->pose.origin[2] = 30;
    assert(SpLink(&h,rider->pose.id,path->pose.id));
    assert(SpMove(&world,path->pose.id,0,(float[]){40,0,40},.5f,0,0));
    for (int i = 0; i < 10; ++i) {
        assert(SpAdvance(&h,SP_TICK_MS,Step,NULL,NULL));
        assert(rider->pose.origin[2] >= 15);
        if (!i) assert(rider->pose.origin[2] == 26);
    }
    assert(path->pose.origin[2] == 40 && rider->pose.origin[0] == 40);
    /* Transport controls keep the player in the seat. A camera link
       suppresses weapon commands, a passenger seat still allows fire. */
    player.input.forward = player.input.right = 127;
    player.input.buttons = 0x1001 | 0x400 | 0x100;
    world.blockedButtons = 0x100;
    assert(SpAdvance(&h,SP_TICK_MS,Step,NULL,NULL));
    assert(!player.previous.buttons);
    rider->pose.angles[1] = 45;
    player.input.yaw = 55;
    assert(SpAdvance(&h,SP_TICK_MS,RideStep,NULL,NULL));
    assert(player.ps.pm_type == 1 && player.ps.groundEntityNum == 1023);
    assert(player.previous.buttons == 0x1001 && fabsf(player.ps.viewangles[1]-55) < .01f);
    assert(!player.previous.forwardmove && !player.previous.rightmove);
    assert(rider->pose.origin[0] == 40 && rider->pose.origin[2] == 15);
    /* The script turns the passenger after movement. A frozen command
       must preserve that turn and ignore the old mouse direction. */
    rider->pose.angles[0] = 8;
    rider->pose.angles[1] = 138;
    player.input.use = 1;
    SpPlayerFreeze(&player);
    assert(!player.input.buttons && !player.input.use && !player.input.forward && !player.input.right);
    assert(SpAdvance(&h,SP_TICK_MS,RideStep,NULL,NULL));
    assert(fabsf(player.ps.viewangles[1]-138) < .01f && fabsf(player.ps.viewangles[0]-8) < .01f);
    /* A second frozen command sees the rotation added by the vehicle. */
    rider->pose.angles[1] += 22;
    SpPlayerFreeze(&player);
    assert(SpAdvance(&h,SP_TICK_MS,RideStep,NULL,NULL));
    assert(fabsf(player.ps.viewangles[1]-160) < .02f);
    world.blockedButtons = 0;
    assert(SpLink(&h,rider->pose.id,(SpId){0}));
    assert(SpAdvance(&h,SP_TICK_MS,Step,NULL,NULL));
    assert(!player.ps.pm_type && h.state.grounded && rider->pose.origin[2] == 15);
    /* A truck seat can be inside its collision brush. An in-place
       unlink at the end of the route must put feet on the deck. */
    deck = 42;
    world.bodies[4].contents = 0x00800000;
    assert(SpLink(&h,rider->pose.id,path->pose.id));
    assert(SpAdvance(&h,SP_TICK_MS,RideStep,NULL,NULL));
    assert(rider->pose.origin[2] == 15);
    assert(!world.pushPlayer(&player,step));
    assert(SpLink(&h,rider->pose.id,(SpId){0}));
    assert(SpAdvance(&h,SP_TICK_MS,Step,NULL,NULL));
    assert(h.state.grounded && fabsf(rider->pose.origin[2]-deck) < .125f);
    SpEnd(&h);
}

void Com_Error(int code, const char *fmt, ...) { abort(); }
void *Sys_GetValue(int slot) { abort(); }
