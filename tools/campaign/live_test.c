/* Exercise the same entry points as the native window, including contact
   against a moving brush and two distinct presses of the use button. */
#include "probe.h"
#include "actor_vm.h"
#include "controls.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

static SpMission *mission;
static int MovingTag(const SpCastMember *a, const char *tag, float (*out)[3])
{
    assert(a->motion.animation && !strcmp(a->motion.animation,"swing"));
    if (strcmp(tag,"joint")) return 0;
    float pose[4][3] = {{0,1,0},{-1,0,0},{0,0,1},{5,0,7}};
    pose[3][2] += a->motion.duration ? mission->world->host->state.tick : 4;
    memcpy(out,pose,sizeof(pose));
    return 1;
}

static int ScriptThrow(int index, const float *from, const float *to, float fuse)
{
    assert(index == 1 && from[0] == 20 && to[1] == 80 && fuse == 7);
    SpProjectile *g = SpFreeProjectile(mission->projectiles);
    assert(g);
    g->index = index;
    return 1;
}

static int Profile(int index, float *speed, float *fuse, int *gravity)
{
    assert(index == 1);
    *speed = 900;
    *fuse = 3;
    *gravity = 800;
    return 1;
}
static const WeaponDef *Explosive(int index)
{
    static const WeaponDef gun = {.iExplosionRadius=256};
    assert(index == 1);
    return &gun;
}

static int NoWall(void *context, const float *from, const float *to, int stance)
{
    return 0;
}

static int ThrowMap(Nav *graph)
{
    graph->trace = NoWall;
    return 1;
}

static SpRayHit ThrowLine(SpWorld *world, const float *from, const float *to, SpId ignore)
{
    /* A distant wall, a nearby wall and level ground below them. */
    if (from[0] < 700 && to[0] > 700)
        return (SpRayHit){.fraction=(700-from[0])/(to[0]-from[0])};
    if (from[1] > -140 && to[1] < -140)
        return (SpRayHit){.fraction=(-140-from[1])/(to[1]-from[1])};
    if (from[2] >= 0 && to[2] < 0)
        return (SpRayHit){.fraction=from[2]/(from[2]-to[2])};
    return (SpRayHit){.fraction=1};
}

static int CheckThrow(void)
{
    dheader_t map = {.version=4};
    memcpy(&map.ident,"IBSP",4);
    static SpProjectile pool[SP_PROJECTILES];
    assert(SpCampaignActors(&map,sizeof(map),ThrowMap));
    SpSetLineTrace(ThrowLine);
    mission = SpMissionStart("maps/demo",NULL);
    assert(mission && !mission->stop);
    mission->projectiles = pool;
    mission->definition = Explosive;
    mission->throwProfile = Profile;
    mission->line = ThrowLine;
    int ok = SpAdvance(mission->world->host,SP_TICK_MS,SpMissionTick,NULL,NULL);
    /* The last accepted throw must reach the floor at the wall. */
    const SpProjectile *shot = &pool[4];
    assert(shot->index && !pool[5].index && shot->velocity[1] == 0);
    float x = shot->origin[0], z = shot->origin[2], vz = shot->velocity[2];
    const float dt = SP_TICK_MS*.001f;
    for (unsigned i = mission->world->host->state.tick; i < shot->until && x < 699.99f; ++i) {
        vz -= 800*dt;
        x += shot->velocity[0]*dt;
        z += vz*dt;
    }
    assert(fabsf(x-700) < .01f && fabsf(z) < .01f);
    SpMissionFinish();
    return !ok;
}

static int HasAlias(const char *name) { return !strcmp(name,"test_voice"); }
static SpRayHit Cast(SpWorld *world, const float *from, const float *to, SpId ignore)
{
    if (ignore.slot == 5) {
        assert(ignore.generation && from[2] > 0);
        if (to[2] > 0) return (SpRayHit){.fraction=1};
        return (SpRayHit){.fraction=from[2]/(from[2]-to[2]),.normal={0,0,1}};
    }
    assert(from[2] == 80 && to[2] == 0 && ignore.slot == 0);
    assert((from[0] == 10) == !ignore.generation);
    return (SpRayHit){.surface=world->host->entities[2].pose.id,.fraction=.25f,
                      .normal={0,0,1},.surfaceType=18};
}
static SpRayHit Masked(SpWorld *w, const float *a, const float *b, SpId ignore, int mask)
{
    assert(a[2] == 80 && b[2] == 0 && ignore.slot == 0);
    assert((a[0] == 10) == !ignore.generation);
    assert(mask == 0x00801803 || mask == 0x00802831);
    return (SpRayHit){.fraction=mask == 0x00801803 ? .75f : 1};
}
static int Contact(const SpBody *b, const SpPose *pose, const float *point)
{
    assert(b->brush == 1);
    return point[0] == pose->origin[0];
}

static int GrenadeSweep(const SpBody *b, const SpPose *pose, const float *from, const float *to)
{
    assert(b->brush == 3 && from[0] == -20 && to[0] == 20);
    return 1;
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
        mission->flight[0].from[0] = -20;
        mission->flight[0].damage = 63;
        assert(!strcmp(SpRead(mission->world->records+2,"aimassist"),"1"));
    }
    if (h->state.tick == 6) {
        mission->projectiles[0].index = 0;
        SpEntity *refill = h->entities+h->count-1;
        assert(!refill->visible && refill->pose.origin[0] == 50);
        assert(SpPickupName(mission->world,refill->pose.id));
        assert(SpTakePickup(mission->world,refill->pose.id));
        assert(!SpPickupName(mission->world,refill->pose.id));
        assert(!SpTakePickup(mission->world,refill->pose.id));
        assert(SpEmit(h,refill->pose.id,"item_taken"));
        SpInventory *inv = &mission->inventory;
        assert(inv->slots[0] == 2 && inv->slots[1] == 3 && inv->selected == 2);
        inv->items[2].clip = 2;
        inv->items[2].reserve = 7;
        SpId launcher = h->entities[h->count-2].pose.id;
        assert(SpMissionTakePrimary(launcher,4) && inv->selected == 4);
        assert(inv->items[4].clip == 1 && inv->items[4].reserve == 3);
        assert(!SpMissionTakePrimary(launcher,4) && !inv->items[2].owned);
        assert(!strcmp(mission->display.menu,"invert_axis1"));
        strcpy(mission->display.reply,"try_invert");
        mission->display.inverted = 1;
        assert(lift->damageable == -1 && !SpHurtBy(mission->world,lift->id,5,h->entities[0].pose.id));
        assert(!strcmp(SpRead(mission->world->records+2,"aimassist"),"0"));
    }
    return SpWorldTick(mission->world, h->state.tick != 3, Contact) && SpMissionTick(h);
}

static int fires, clouds;

static void ObserveLoop(const char *name, const float *at, const float *forward, const float *up)
{
    if (!strcmp(name,"fx/fire.efx")) {
        assert(at[0] == 3 && at[1] == 4 && at[2] == 0);
        assert(forward && forward[1] == -1 && up && up[1] == 0 && up[2] == 1);
        ++fires;
    } else {
        assert(!strcmp(name,"fx/smoke.efx") && at[0] == 40 && !forward && !up);
        ++clouds;
    }
}

static int CheckLoops(void)
{
    const float nearPoint[] = {1,1,0}, edge[] = {0,0,0};
    SpLoopEffects(0,124,nearPoint,ObserveLoop);
    SpLoopEffects(124,125,edge,ObserveLoop);
    assert(!fires && !clouds);
    SpLoopEffects(125,200,nearPoint,ObserveLoop);
    assert(!fires && clouds == 1);
    SpLoopEffects(200,250,nearPoint,ObserveLoop);
    assert(fires == 1 && clouds == 1);
    /* A sparse frame or first draw after restoring a checkpoint catches
       up once. Repeating that frame must not emit anything else. */
    SpLoopEffects(0,1100,nearPoint,ObserveLoop);
    SpLoopEffects(1100,1100,nearPoint,ObserveLoop);
    assert(fires == 2 && clouds == 2 && !SpEffectCount());
    assert(SpAdvance(mission->world->host,8*SP_TICK_MS,SpMissionTick,NULL,NULL));
    SpLoopEffects(1100,1250,nearPoint,ObserveLoop);
    assert(fires == 2 && clouds == 3);
    SpMissionFinish();
    return 0;
}

static void Glow(const char *name, float value)
{
    printf("Glow %s %.6g\n",name,value);
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1],"throw")) return CheckThrow();
    SpSetMaskedLine(Masked);
    SpSetLineTrace(Cast);
    SpSetAliasLookup(HasAlias);
    mission = SpMissionStart("maps/demo",Contact);
    assert(mission && !mission->stop);
    if (argc == 2 && !strcmp(argv[1],"glow")) {
        SpApplyGlow(Glow);
        SpMissionFinish();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"loops")) return CheckLoops();
    if (argc == 2 && !strcmp(argv[1],"failure")) {
        SpHost *host = mission->world->host;
        if (SpAdvance(host,SP_TICK_MS,SpMissionTick,NULL,NULL) || !mission->stop ||
            SpMissionTick(host))
            return 1;
        SpMissionFinish();
        return 0;
    }
    assert(mission->display.sunOverride && mission->display.sunColor[2] == 3.7f);
    float kick[3] = {0};
    assert(SpShockView(&mission->display,1,kick) > 0 && kick[0] < -10 && kick[1] > 0);
    float reset[3] = {0};
    assert(!SpShockView(&mission->display,10,reset) && !reset[0]);
    assert(SpShockSensitivity(&mission->display) == .5f);
    float start[3], end[3];
    unsigned cursor = 0;
    assert(SpEffectCount() == 2);
    assert(!strcmp(SpNextEffect(&cursor,start,end),"fx/test.efx"));
    assert(start[0] == 3 && start[2] == 5 && end[2] == 1);
    assert(!strcmp(SpNextEffect(&cursor,start,end),"fx/test.efx"));
    assert(start[0] == 8 && start[2] == 10 && end[1] == -1 && !end[2]);
    assert(!SpNextEffect(&cursor,start,end) && cursor == 2);
    assert(mission->display.tracerCount == 3);
    assert(mission->display.tracers[1].from[0] == 12 && mission->display.tracers[1].to[0] == 500);
    const SpTracer *tr = mission->display.tracers;
    assert(tr[1].to[1] == 0 && tr[1].to[2] == 40);
    assert(tr[2].to[1] != 0 || tr[2].to[2] != 40);
    assert(SpTracerSegment(tr,0,start,end) && !start[0] && end[0] > 159 && end[0] < 161);
    assert(SpTracerSegment(tr,1,start,end) && start[0] == 225 && end[0] == 300);
    assert(!SpTracerSegment(tr,2,start,end));
    const SpObjective *obj = mission->display.objectives+2;
    assert(mission->display.current == 2 && obj->additional && !obj[-1].additional);
    assert(!strcmp(obj->state,"current") && !obj->positioned);
    assert(!strcmp(obj[1].state,"active"));
    assert(!strcmp(obj[2].state,"current") && obj[2].additional);
    assert(!obj[1].positioned && obj[1].markers == 2 && obj[1].points[1][2] == 6);
    assert(obj[2].positioned && obj[2].location[2] == 9 && !obj[2].markers);
    assert(obj[3].additional);
    assert(obj->ringUntil == 20);
    assert(!strcmp(obj->notice,"SECOND") && !*obj->noticeArgument);
    assert(obj->markers == 2 && obj->points[1][2] == 6);
    assert(!strcmp(obj->text,"LEFT") && !strcmp(obj->argument,"7") && !mission->display.hintUntil);
    assert(mission->display.rumbles[0].loop && !mission->display.rumbles[1].def);
    float near[3] = {0}, half[3] = {0}, edge[3] = {0}, late[3] = {0};
    float looping[3] = {0};
    SpShake(&mission->display,13,(float[]){0,0,0},looping);
    assert(looping[0] > 3 && looping[0] < 4);
    static SpPresentation quakes;
    memcpy(quakes.quakes,mission->display.quakes,sizeof(quakes.quakes));
    SpShake(&quakes,1,(float[]){0,0,0},near);
    SpShake(&quakes,1,(float[]){100,0,0},half);
    SpShake(&quakes,1,(float[]){200,0,0},edge);
    SpShake(&quakes,10,(float[]){0,0,0},late);
    assert(near[0] > 3 && near[0] < 3.2f);
    for (int i = 0; i < 3; ++i)
        assert(half[i]*2 == near[i] && !edge[i] && !late[i]);
    assert(mission->display.sounds[0].master && !strcmp(mission->display.sounds[0].notify,"spoken"));
    for (unsigned i = 1; i <= 64; ++i) {
        const SpSound *cue = mission->display.sounds+i;
        assert(cue->source.generation && !cue->master && !strcmp(cue->notify,"finished"));
    }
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
    mission->propTag = MovingTag;
    mission->throwProfile = Profile;
    mission->throwTo = ScriptThrow;
    mission->projectileContact = Contact;
    mission->grenadeSweep = GrenadeSweep;
    SpHost *h = mission->world->host;
    assert(SpAdvance(h, 6 * SP_TICK_MS, Step, NULL, NULL));
    assert(!mission->display.rumbles[0].def);
    assert(!mission->display.shock && SpShockSensitivity(&mission->display) == 1);
    assert(!mission->display.sunOverride && !mission->display.sunColor[2]);
    assert(!mission->stop);
    assert(flying[0].index == 1 && flying[0].until == 86 && flying[0].origin[2] == 56);
    assert(flying[0].velocity[0] == -60 && !flying[0].velocity[1] && flying[0].velocity[2] == 40);
    assert(flying[1].index == 1 && flying[1].until == 66 && flying[1].origin[2] == 80);
    assert(flying[1].velocity[0] > 0 && flying[1].velocity[2] > 0);
    assert(flying[2].index == 1 && flying[2].owner.slot == 5);
    assert(flying[3].index == 1 && flying[3].owner.slot == 5);
    assert(h->entities[0].pose.origin[0] == 60);
    assert(mission->world->blockedButtons == (SP_BLOCK_STAND|SP_CAMERA_CUT|0x240));
    assert(!*mission->display.music && mission->display.musicSerial == 2 && mission->display.musicFadeMs == 750);
    assert(mission->world->bodies[2].solid == 0);
    SpBody *gun = NULL;
    SpId swapped = {0};
    for (unsigned i = 1; i < h->count; ++i) {
        const char *name = SpRead(mission->world->records+i,"classname");
        if (h->entities[i].visible && name && !strcmp(name,"weapon_dummy"))
            gun = mission->world->bodies+i;
        if (h->entities[i].visible && name && !strcmp(name,"weapon_rifle"))
            swapped = h->entities[i].pose.id;
    }
    assert(gun);
    assert(swapped.generation && SpMissionTakePrimary(swapped,4));
    assert(mission->inventory.selected == 2 && mission->inventory.slots[1] == 3);
    assert(mission->inventory.items[2].clip == 2 && mission->inventory.items[2].reserve == 7);
    assert(gun->move.gravity == 800 && gun->move.duration > 1);
    assert(gun->move.to[2] > .99f && gun->move.to[2] < 1.01f && gun->move.to[0] > 0 && gun->move.to[1] < 0);
    assert(mission->display.inverted && !*mission->display.menu && mission->display.blur == 2.5f);
    SpControlLabel(SP_KEY_FORWARD,"R");
    SpControlLabel(SP_KEY_RELOAD,"W");
    assert(SpAdvance(h,SP_TICK_MS,Step,NULL,NULL));
    assert(!strcmp(mission->display.hint,"TEST_HINT"));
    const SpHud *prompt = mission->display.hud;
    assert(!strcmp(prompt->label,"TEST_LABEL") && !strcmp(prompt->text,"W"));
    assert(prompt->boundKey == SP_KEY_FORWARD+1);
    char line[64];
    const unsigned char *keys = mission->display.hintKeys;
    assert(!strcmp(SpHintText(line,sizeof(line),"&&2 + &&1 + &&2",keys),"W + R + W"));
    SpControlLabel(SP_KEY_FORWARD,"UP");
    assert(!strcmp(SpHintText(line,sizeof(line),"&&1 &&3 &&4",keys),"UP MWHEELDOWN &&4"));
    assert(!strcmp(SpHintText(line,2,"&&1",keys),"&&1"));
    assert(!strcmp(SpHintText(line,sizeof(line),"Use &&1",NULL),"Use E"));
    SpControlLabel(SP_KEY_USE,"MOUSE4");
    assert(!strcmp(SpHintText(line,sizeof(line),"Use &&1",NULL),"Use MOUSE4"));
    assert(mission->stop && !strcmp(mission->stop, "function reached"));
    SpMissionFinish();
}
