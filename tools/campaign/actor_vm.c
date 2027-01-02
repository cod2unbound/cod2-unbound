#include "probe.h"
#include "mission.h"
#include "actor.h"
#include "combat.h"
#include "turret.h"
#include "actor_vm.h"
#include <strings.h>

extern void AngleVectors(const float *, float *, float *, float *);
extern unsigned Scr_GetNumParam(void);
extern int Scr_GetInt(unsigned), Scr_GetType(unsigned), Scr_GetPointerType(unsigned);
extern float Scr_GetFloat(unsigned);
extern const char *Scr_GetString(unsigned);
extern scr_entref_t Scr_GetEntityRef(unsigned);
extern void Scr_GetVector(unsigned, float *), Scr_AddVector(const float *);
extern void Scr_AddInt(int), Scr_AddBool(int), Scr_AddFloat(float), Scr_AddString(const char *);
extern void Scr_MakeArray(void), Scr_AddArray(void), Scr_AddEntityNum(int, int);

typedef struct {
    SpId id;
    int team, remaining;
} Spawner;
const SpField actorSpawnerFields[] = {
    SP_FIELD(Spawner, id, "slot+generation"), SP_FIELD(Spawner, team, "mask"),
    SP_FIELD(Spawner, remaining, "i32"), {0}
};

static struct {
    const unsigned char *data;
    size_t bytes;
    int (*collision)(Nav *);
    Nav graph;
    SpSquad squad;
    Spawner *spawn;
    int scripted, protectSquad;
    unsigned serial, pending;
    SpCommand deferred[SP_COMMANDS];
} vm;

/* Installed while the BSP is resident. NavLoad copies the graph into
   the level arena before the client releases the original map. */
Nav *SpCampaignGraph(void) { return &vm.graph; }
void SpProtectTestSquad(void) { vm.protectSquad = 1; }

int SpCampaignActors(const void *bsp, size_t bytes, int (*collision)(Nav *))
{
    if (!bsp || !collision || vm.collision || !NavHeader(bsp, bytes)) return 0;
    const dheader_t *map = bsp;
    vm.bytes = map->lumps[38].filelen;
    vm.data = vm.bytes ? (const unsigned char *)bsp + map->lumps[38].fileofs : NULL;
    vm.collision = collision;
    vm.scripted = 1;
    return 1;
}

int SpActorSweep(const char *script, const unsigned char *data, size_t bytes, int (*collision)(Nav *))
{
    if (!collision || vm.collision)
        return 2;
    vm.data = data;
    vm.bytes = bytes;
    vm.collision = collision;
    return SpMissionSweep(script);
}

static SpHost *Host(void) { return vm.graph.world->host; }
static SpEntity *Entity(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum >= Host()->count || !Host()->entities[ref.entnum].pose.id.generation)
        Failure("actor-entity", ref.entnum);
    return Host()->entities+ref.entnum;
}
static SpSoldier *Soldier(scr_entref_t ref)
{
    SpSoldier *a = ActorFor(&vm.squad, Entity(ref)->pose.id);
    if (!a || a->passive)
        Failure("soldier", ref.entnum);
    return a;
}
static void ForgetLink(SpSoldier *a)
{
    a->anchor = a->next = a->agent.avoid = -1;
    a->hopRise = a->hopStep = 0;
}

void ActorVMRelocated(SpId id)
{
    if (!vm.squad.nav) return;
    SpSoldier *a = ActorFor(&vm.squad,id);
    if (a) ForgetLink(a);
}

static int NodeIndex(SpId id)
{
    for (unsigned i = 0; i < vm.graph.count; i++)
        if (vm.graph.nodes[i].id.generation == id.generation)
            return (int)i;
    return -1;
}
static int NodeArg(void)
{
    int node = NodeIndex(Entity(Scr_GetEntityRef(0))->pose.id);
    if (node < 0)
        Failure("path-node", 0);
    return node;
}
static int Team(const char *name)
{
    if (!strcasecmp(name, "axis")) return NAV_AXIS;
    if (!strcasecmp(name, "allies")) return NAV_ALLY;
    if (!strcasecmp(name, "neutral")) return ACT_NEUTRAL;
    Stop("actor team");
}
static int Stance(const char *name)
{
    if (!strcasecmp(name, "stand")) return NAV_STAND;
    if (!strcasecmp(name, "crouch")) return NAV_CROUCH;
    if (!strcasecmp(name, "prone")) return NAV_PRONE;
    Stop("actor stance");
}
static void PushId(SpId id)
{
    if (SpResolve(Host(), id))
        Scr_AddEntityNum(id.slot, 0);
}

static const char *const fields[] = {
    "type", "team", "node", "covernode", "enemy", "goalradius", "maxsightdistsqrd",
    "pacifist", "ignoreme", "radius", "height", "health", "count", "animscript", "lookforward", "threatbias",
    NULL
};
static const char *const unsupported[] = {
    "baseaccuracy", "accuracy", "grenadeawareness", "pathenemyfightdist",
    "pathenemylookahead", "keepclaimednodeingoal", "allowdeath",
    "lastenemysightpos", "currentgoal", "grenadeweapon", "grenadeammo", "weapon",
    "accuracystationarymod", "combattime", "damageweapon", "damagelocation", "damagedir",
    "damageyaw", "favoriteenemy", "followmode", "goalheight", "grenade", "holdfire",
    "ignoresightpos", "keepclaimednode", "lastenemysighttime", "lastshoottime", "movemode",
    "secondaryweapon", "suppressed", "suppressedtime", NULL
};
void ActorVMBind(void)
{
    if (!vm.collision) return;
    for (unsigned i = 0; fields[i]; i++)
        MissionField("actor", fields[i]);
    MissionField("int","followmin");
    MissionField("int","followmax");
    if (vm.scripted) return;
    for (unsigned i = 0; unsupported[i]; i++)
        MissionField("actor", unsupported[i]);
}

static int GoalListener(SpId id)
{
    /* Match VM_Notify's owner -> notify list -> name lookup without
       allocating a script object or a string for an unwatched actor. */
    extern unsigned FindEntityId(int,int), FindObject(unsigned);
    extern unsigned FindVariable(unsigned,unsigned), SL_FindString(const char *);
    unsigned owner = FindEntityId(id.slot,0), name = SL_FindString("goal");
    unsigned list = owner ? FindVariable(owner,0x1fffe) : 0;
    return list && name && FindVariable(FindObject(list),name);
}

/* Preserve an unobserved node arrival until its first listener. A late
   delivery cannot start a second arrival animation or weapon action. */
int ActorVMGoal(SpId id)
{
    SpSoldier *a = vm.squad.nav ? ActorFor(&vm.squad,id) : NULL;
    if (!a || a->order != ACT_NODE || !a->arrived) return 1;
    int first = !a->pendingGoal;
    a->pendingGoal = !GoalListener(id);
    if (ActorProtected(&vm.squad,a) && (first || !a->pendingGoal))
        fprintf(stderr,"Squad arrival %u slot %u node %d listener %d\n",
                Host()->state.tick,id.slot,a->goal,!a->pendingGoal);
    return first;
}

static float Stride(const char *name)
{
    const SpClip *clip = MissionNamedClip(name);
    if (clip->frames <= 0) return 0;
    float travel = hypotf(clip->finish[0]-clip->start[0],clip->finish[1]-clip->start[1]);
    return travel * clip->rate / clip->frames * SP_TICK_MS / 1000;
}

void ActorVMReady(SpWorld *w)
{
    if (!vm.collision)
        return;
    const char *error = NavLoad(&vm.graph, w, vm.data, vm.bytes);
    if (error)
        Failure(error, 0);
    vm.graph.groundMarks = vm.scripted;
    if (!vm.collision(&vm.graph) || !ActorInit(&vm.squad, &vm.graph, 1024, 1, NULL))
        Failure("actor-world", 0);
    vm.squad.scripted = vm.scripted;
    vm.squad.protectSquad = vm.protectSquad;
    if (vm.scripted) {
        vm.squad.followStep = Stride("combatrun_forward_1");
        vm.squad.walkStep = Stride("stand_walk_combat_loop_01");
    }
    vm.squad.goalListener = GoalListener;
    vm.squad.visibility = SpVisibility;
    VehicleSquad(&vm.squad);
    if (getenv("COD2_CAMPAIGN_TRACE")) vm.squad.log = stderr;
    vm.spawn = SpAlloc(Host(), Host()->capacity*sizeof(Spawner));
    if (!vm.spawn || !ActorAdd(&vm.squad, Host()->entities[0].pose.id, NAV_ALLY, 1))
        Failure("actor-storage", 0);
    for (unsigned i = 1; i < Host()->count; i++) {
        const char *cls = SpRead(w->records+i, "classname");
        if (!cls || strncmp(cls, "actor_", 6))
            continue;
        int team = !strncmp(cls, "actor_axis_", 11) ? NAV_AXIS :
                   !strncmp(cls, "actor_ally_", 11) ? NAV_ALLY : 0;
        if (!team)
            Failure("actor-class", i);
        const char *flags = SpRead(w->records+i, "spawnflags");
        const char *count = SpRead(w->records+i, "count");
        SpId id = Host()->entities[i].pose.id;
        if (flags && (strtoul(flags, NULL, 10) & 1))
            vm.spawn[i] = (Spawner){id, team, count ? atoi(count) : 1};
        else if (!ActorAdd(&vm.squad, id, team, 0))
            Failure("actor-capacity", i);
    }
}

static int AdvanceSquad(void)
{
    if (!vm.collision)
        return 1;
    SpHost *h = Host();
    vm.squad.inVolume = MissionInVolume;
    vm.squad.idleOrigin = MissionIdleOrigin;
    vm.squad.settleActor = MissionLive()->settleActor;
    if (h->pending+vm.pending > SP_COMMANDS)
        return 0;
    memmove(h->queue+vm.pending, h->queue, h->pending*sizeof(SpCommand));
    memcpy(h->queue, vm.deferred, vm.pending*sizeof(SpCommand));
    h->pending += vm.pending;
    vm.pending = 0;
    /* The player is driven by Pmove. Its resolved posture can differ
       from input under a low ceiling or while recovering from prone. */
    SpSoldier *player = ActorFor(&vm.squad,h->entities[0].pose.id);
    int stance = vm.graph.world->playerStance;
    if (player) player->stance = stance == 1 ? NAV_PRONE : stance == 2 ? NAV_CROUCH : NAV_STAND;
    if (!vm.scripted) return ActorTick(&vm.squad);
    /* Preserve temporary script restrictions across the decision. Never
       route a live soldier through the benchmark's fixed-damage shortcut. */
    vm.squad.engage = MissionEngage;
    vm.squad.lostSight = MissionLostSight;
    int flags[1024][2];
    for (unsigned i = 0; i < vm.squad.count; ++i) {
        SpSoldier *a = vm.squad.soldiers+i;
        SpEntity *e = SpResolve(h,a->agent.who);
        flags[i][0] = a->passive;
        flags[i][1] = a->pacifist;
        int armed = e && !a->passive && !a->pacifist && MissionArmed(a->agent.who);
        const char *hold = e ? SpRead(vm.graph.world->records+a->agent.who.slot,"holdfire") : NULL;
        a->pacifist = !armed || (hold && atoi(hold));
        if (MissionAnimating(a->agent.who)) {
            ForgetLink(a);
            a->passive = 1;
        }
        int follows = player && player != a && player->friendlyChain.generation &&
                      player->agent.team == a->agent.team;
        if (a->order == ACT_AUTO && !armed && !follows) {
            /* Clearing the preference must release the last reservation
               even though the actor will skip Think during this tick. */
            if (a->cover >= 0) ActorOrder(&vm.squad,a,ACT_AUTO,-1,NULL,(SpId){0});
            a->passive = 1;
        }
        if (e && e->parent.generation) a->passive = 1;
    }
    int ok = ActorTick(&vm.squad);
    for (unsigned i = 0; i < vm.squad.count; ++i) {
        vm.squad.soldiers[i].passive = flags[i][0];
        vm.squad.soldiers[i].pacifist = flags[i][1];
    }
    return ok;
}

/* ActorTick handles brush contacts, including animated poses. Radius
   triggers instead compare each soldier's step at both ends. */
int ActorVMTick(void)
{
    if (!vm.collision) return 1;
    SpWorld *w = vm.graph.world;
    SpHost *h = w->host;
    vec3_t before[1024];
    unsigned count = vm.squad.count;
    for (unsigned j = 0; j < count; ++j) {
        SpId id = vm.squad.soldiers[j].agent.who;
        memcpy(before[j],h->entities[id.slot].pose.origin,sizeof(vec3_t));
    }
    if (!AdvanceSquad()) return 0;
    for (unsigned i = 1; i < h->count; ++i) {
        SpBody *b = w->bodies+i;
        if ((b->trigger != SP_TOUCH && b->trigger != SP_ONCE) ||
            b->dead || b->fired || b->brush || !SpResolve(h,b->id)) continue;
        const char *value = SpRead(w->records+i,"spawnflags");
        int flags = value ? atoi(value) : 0;
        if (!(flags & 7)) continue;
        for (unsigned j = 0; j < count && !b->fired; ++j) {
            SpSoldier *a = vm.squad.soldiers+j;
            SpId id = a->agent.who;
            int team = a->agent.team == NAV_AXIS ? 1 : a->agent.team == NAV_ALLY ? 2 : 4;
            if (!(flags & team) || !id.slot || !SpResolve(h,id) || w->bodies[id.slot].dead) continue;
            const float *after = h->entities[id.slot].pose.origin;
            if (!memcmp(before[j],after,sizeof(vec3_t)) || !MissionInVolume(b->id,after) ||
                MissionInVolume(b->id,before[j])) continue;
            if (!SpEmit(h,b->id,"trigger")) return 0;
            h->queue[h->pending-1].attacker = id;
            b->fired = b->trigger == SP_ONCE;
        }
    }
    return 1;
}

int SpCompassAlly(SpId id)
{
    if (!vm.squad.nav) return 0;
    SpSoldier *a = ActorFor(&vm.squad,id);
    if (!a || a->agent.team != NAV_ALLY || vm.graph.world->bodies[id.slot].dead) return 0;
    extern unsigned FindEntityId(int,int);
    extern VariableUnion *GetVariableValueAddress(unsigned);
    extern int GetVarType(unsigned);
    unsigned field = MissionScriptVariable(FindEntityId(id.slot,0),"drawoncompass");
    if (field && GetVarType(field) == 6) return GetVariableValueAddress(field)->intValue != 0;
    const char *draw = SpRead(vm.graph.world->records+id.slot,"drawoncompass");
    return !draw || atoi(draw) != 0;
}

int SpActorAiming(SpId id)
{
    SpSoldier *a = ActorFor(&vm.squad,id);
    if (!a || a->passive || a->pacifist || !a->target.generation || !MissionArmed(id)) return 0;
    SpBody *target = SpBodyFor(vm.graph.world,a->target);
    return target && !target->dead && !vm.graph.world->bodies[id.slot].dead;
}

int SpActorPosture(SpId id, float *windowTime)
{
    *windowTime = -1;
    SpSoldier *a = ActorFor(&vm.squad,id);
    if (!a) return NAV_STAND;
    if (!a->hopStep) return a->stance;
    const NavLink *edge = NavEdge(&vm.graph,a->anchor,a->next);
    if (edge && edge->ledge) {
        *windowTime = (float)a->hopStep/NavArcSteps(edge);
        return edge->ledge;
    }
    if (edge && edge->window) {
        *windowTime = (float)a->hopStep/NAV_WINDOW_STEPS;
        return NAV_WINDOW;
    }
    if (edge && edge->drop) {
        *windowTime = (float)a->hopStep/NAV_DROP_STEPS;
        return NAV_DROP;
    }
    if (edge && edge->ladder && vm.graph.nodes[a->next].pos[2] < vm.graph.nodes[a->anchor].pos[2]) {
        if (a->hopStep <= NAV_MOUNT_STEPS) {
            *windowTime = (float)a->hopStep/NAV_MOUNT_STEPS;
            return NAV_MOUNT;
        }
        float cycles = (a->hopStep-NAV_MOUNT_STEPS)*SP_TICK_MS*.001f*30/20;
        *windowTime = cycles-floorf(cycles);
        return NAV_DESCEND;
    }
    return edge && edge->ladder ? NAV_CLIMB : NAV_AIR;
}

/* Clip the same segment against live character bounds after tracing map
   brushes. Endpoints inside a hull and parallel rays need no division. */
void SpTraceSoldiers(SpRayHit *hit, const float *from, const float *to, SpId ignore)
{
    if (!vm.collision) return;
    for (unsigned i = 0; i < vm.squad.count; i++) {
        const SpSoldier *a = vm.squad.soldiers+i;
        SpId id = a->agent.who;
        if (a->noclip || id.generation == ignore.generation) continue;
        SpBody *b = SpBodyFor(vm.graph.world,id);
        if (!b || b->dead || !(b->contents & 0x02000000)) continue;
        const float *p = Host()->entities[id.slot].pose.origin;
        float height = a->stance == NAV_PRONE ? 30 : a->stance == NAV_CROUCH ? 50 : 72;
        float low[] = {p[0]-15,p[1]-15,p[2]}, high[] = {p[0]+15,p[1]+15,p[2]+height};
        float enter = 0, leave = hit->fraction, side = 0;
        int axis = 0;
        for (int j = 0; j < 3; j++) {
            float d = to[j]-from[j];
            if (!d) {
                if (from[j] < low[j] || from[j] > high[j]) leave = -1;
                continue;
            }
            float near = ((d > 0 ? low[j] : high[j])-from[j])/d;
            float far = ((d > 0 ? high[j] : low[j])-from[j])/d;
            if (near > enter) {
                enter = near;
                axis = j;
                side = d > 0 ? -1 : 1;
            }
            leave = fminf(leave,far);
        }
        if (enter > leave || enter >= hit->fraction) continue;
        *hit = (SpRayHit){.fraction=enter,.surface=id,.surfaceType=7};
        hit->normal[axis] = side;
    }
}

int ActorVMPending(void)
{
    if (!vm.collision)
        return 0;
    for (unsigned i = 0; i < vm.squad.count; i++) {
        SpSoldier *a = vm.squad.soldiers+i;
        SpBody *b = SpBodyFor(vm.graph.world, a->agent.who);
        if (b && !b->dead && ((!a->arrived && a->order >= ACT_NODE) ||
            (a->pendingGoal && GoalListener(a->agent.who))))
            return 1;
    }
    return vm.pending != 0;
}

static int PendingDeath(SpId id, const SpCommand *events, unsigned count)
{
    for (unsigned i = 0; i < count; ++i)
        if (events[i].source.generation == id.generation && !strcmp(events[i].name,"death"))
            return 1;
    return 0;
}

int ActorVMCanFreeCorpse(SpId id)
{
    if (!vm.collision || !ActorFor(&vm.squad,id)) return 0;
    SpBody *body = SpBodyFor(vm.graph.world,id);
    return body && body->dead && !PendingDeath(id,vm.deferred,vm.pending) &&
           !PendingDeath(id,Host()->queue,Host()->pending);
}

/* A late damage callback can still receive the dead attacker next tick. */
int ActorVMHasDeferredReference(SpId id)
{
    for (unsigned i = 0; i < vm.pending; ++i)
        if (vm.deferred[i].source.generation == id.generation ||
            vm.deferred[i].attacker.generation == id.generation) return 1;
    return 0;
}

static Spawner *Source(SpId id)
{
    Spawner *p = vm.spawn+id.slot;
    return p->id.generation == id.generation ? p : NULL;
}

static void Number(float *value, int set)
{
    if (set) {
        float v = Scr_GetFloat(0);
        if (!(v >= 0 && v <= 1e12f))
            Failure("actor-number", 0);
        *value = v;
    } else
        Scr_AddFloat(*value);
}

static void Defer(SpId id, unsigned first)
{
    /* A VM setter can run after this tick's notification pass.
       Keep its events until the next pass, before frame freeze
       can consume them without waking the script. */
    SpHost *h = Host();
    unsigned count = h->pending-first;
    if (vm.pending+count > SP_COMMANDS) Failure("actor-events", id.slot);
    memcpy(vm.deferred+vm.pending, h->queue+first, count*sizeof(SpCommand));
    vm.pending += count;
    h->pending = first;
}

void ActorVMImpact(SpId id, SpId shooter, int amount, int weapon, const float *from, const float *point)
{
    if (!vm.collision) return;
    SpBody *b = SpBodyFor(vm.graph.world,id);
    if (!b || b->dead || b->damageable < 0) return;
    SpSoldier *a = ActorFor(&vm.squad,id);
    if (ActorProtected(&vm.squad,a)) return;
    if (!a && !b->damageable && b->trigger != SP_DAMAGE) return;
    unsigned protection = !a && vm.squad.vehicleProtection ? vm.squad.vehicleProtection(id) : 0;
    if (protection) {
        SpMission *m = MissionLive();
        if (protection & CombatImpact(m && m->definition ? m->definition(weapon) : NULL,0)) return;
    }
    unsigned first = Host()->pending;
    if (a ? !ActorDamageBy(&vm.squad,a,amount,shooter) : !SpHurtBy(vm.graph.world,id,amount,shooter))
        Failure("shot-damage",id.slot);
    SpCommand *event = Host()->queue+first;
    memcpy(event->point,point,sizeof(event->point));
    float length = sqrtf(NavDistance2(point,from));
    if (length)
        for (int j = 0; j < 3; ++j) event->direction[j] = (point[j]-from[j])/length;
    Defer(id,first);
}

static void Damage(SpSoldier *a, int damage)
{
    unsigned first = Host()->pending;
    if (!ActorDamage(&vm.squad,a,damage)) Failure("actor-damage",a->agent.who.slot);
    Defer(a->agent.who,first);
}

int ActorVMField(SpId id, const char *name, int set)
{
    if (!vm.collision)
        return 0;
    if (!strcmp(name,"followmin") || !strcmp(name,"followmax")) {
        /* Writes use the regular integer entity field, including save
           and restore. Supply the actor defaults on a missing read. */
        SpSoldier *a = !set && vm.squad.nav ? ActorFor(&vm.squad,id) : NULL;
        if (!a || !id.slot) return 0;
        Scr_AddInt(CallsFollowLimit(&vm.squad,a,!strcmp(name,"followmax")));
        return 1;
    }
    unsigned i = 0;
    while (fields[i] && strcmp(fields[i], name)) i++;
    if (!fields[i]) {
        if (vm.scripted) return 0;
        unsigned j = 0;
        while (unsupported[j] && strcmp(unsupported[j], name)) j++;
        if (!unsupported[j]) return 0;
    }
    SpSoldier *a = ActorFor(&vm.squad, id);
    Spawner *sp = Source(id);
    int index = NodeIndex(id);
    SpBody *body = SpBodyFor(vm.graph.world, id);
    if (index >= 0) {
        if (!strcmp(name, "radius")) Number(&body->radius, set);
        else if (!strcmp(name, "height")) Number(&body->height, set);
        else if (!set && !strcmp(name, "type")) Scr_AddString(vm.graph.nodes[index].type);
        else if (!set && !strcmp(name, "animscript")) {
            const char *v = SpRead(vm.graph.world->records+id.slot, name);
            if (v) Scr_AddString(v);
        } else if (!strcmp(name, "type") || !strcmp(name, "animscript"))
            Stop("field node read-only");
        else return 0;
        return 1;
    }
    if (!sp && !a)
        return 0;
    if (!strcmp(name, "team")) {
        int *team = sp ? &sp->team : &a->agent.team;
        if (set) *team = Team(Scr_GetString(0));
        else Scr_AddString(*team == ACT_NEUTRAL ? "neutral" : *team == NAV_ALLY ? "allies" : "axis");
    } else if (sp && !strcmp(name, "count")) {
        if (set) sp->remaining = Scr_GetInt(0);
        else Scr_AddInt(sp->remaining);
    } else if (!a)
        return 0;
    else if (!strcmp(name, "lookforward")) {
        if (set) Stop("field lookforward read-only");
        vec3_t forward;
        AngleVectors(Host()->entities[id.slot].pose.angles,forward,NULL,NULL);
        Scr_AddVector(forward);
    } else if (!strcmp(name, "health")) {
        if (!set) Scr_AddInt(body->health);
        else {
            int hp = Scr_GetInt(0);
            /* A shield thread can write its last health sample after the
               death event has been queued. Only a spawn creates a new life. */
            if (body->dead) return 1;
            if (hp < 0) Failure("actor-health", id.slot);
            if (hp < body->health) {
                Damage(a, body->health-hp);
            } else body->health = hp;
        }
    } else if (!strcmp(name,"threatbias")) {
        if (set) a->threatBias = Scr_GetInt(0);
        else Scr_AddInt(a->threatBias);
    } else if (a->passive && strcmp(name,"ignoreme"))
        return 0;
    else if (!strcmp(name, "goalradius")) Number(&a->radius, set);
    else if (!strcmp(name, "maxsightdistsqrd")) Number(&a->sight2, set);
    else if (!strcmp(name, "pacifist") || !strcmp(name, "ignoreme")) {
        int *flag = !strcmp(name, "pacifist") ? &a->pacifist : &a->ignoreMe;
        if (set) *flag = !!Scr_GetInt(0);
        else Scr_AddBool(*flag);
    } else if (!set && !strcmp(name, "enemy"))
        PushId(a->target);
    else if (!set && (!strcmp(name, "node") || !strcmp(name, "covernode"))) {
        int n = !strcmp(name, "node") ? a->anchor : a->cover;
        if (n >= 0) PushId(vm.graph.nodes[n].id);
    } else if (!fields[i] || !strcmp(name, "node") || !strcmp(name, "covernode") || !strcmp(name, "enemy")) {
        static char stop[96];
        snprintf(stop, sizeof(stop), "field actor.%s", name);
        Stop(stop);
    } else return 0;
    return 1;
}

static void AllNodes(void)
{
    Scr_MakeArray();
    for (unsigned i = 0; i < vm.graph.count; ++i) {
        SpId id = vm.graph.nodes[i].id;
        if (SpResolve(Host(), id)) {
            PushId(id);
            Scr_AddArray();
        }
    }
}

static void List(int spawners, int team)
{
    int trace = !spawners && team == NAV_ALLY && vm.squad.protectSquad;
    unsigned count = 0;
    if (trace) fprintf(stderr,"Squad %u slots",Host()->state.tick);
    Scr_MakeArray();
    for (unsigned i = 1; i < Host()->count; ++i) {
        SpId id = Host()->entities[i].pose.id;
        if (!id.generation) continue;
        if (spawners) {
            Spawner *p = Source(id);
            if (!p || !(p->team & team)) continue;
        } else {
            SpSoldier *a = ActorFor(&vm.squad, id);
            if (!a || !(a->agent.team & team) || SpBodyFor(vm.graph.world, id)->dead) continue;
        }
        PushId(id);
        Scr_AddArray();
        if (trace) fprintf(stderr," %u",i);
        ++count;
    }
    if (trace) fprintf(stderr," living %u\n",count);
}
static void AllAI(void)
{
    int teams = 0;
    for (unsigned i = 0; i < Scr_GetNumParam(); i++)
        teams |= Team(Scr_GetString(i));
    List(0, teams ? teams : ACT_ALL_TEAMS);
}
static void AllSpawners(void)
{
    if (Scr_GetNumParam()) Stop("function getspawnerarray");
    List(1, ACT_ALL_TEAMS);
}
static void TeamSpawners(void) { List(1, Team(Scr_GetString(0))); }
/* A gun can finish aiming after its target was removed. The VM keeps
   a pointer to the deleted object, which has no live entity reference. */
static SpSoldier *ActorArgument(void)
{
    if (Scr_GetType(0) != 1 || Scr_GetPointerType(0) != 0x15) return NULL;
    return ActorFor(&vm.squad, Entity(Scr_GetEntityRef(0))->pose.id);
}
static void IsAI(void)
{
    SpSoldier *a = ActorArgument();
    Scr_AddBool(a && !a->passive);
}
static void IsSentient(void)
{
    Scr_AddBool(ActorArgument() != NULL);
}

static void SpawnTeam(scr_entref_t ref)
{
    Spawner *p = Source(Entity(ref)->pose.id);
    if (!p) Failure("spawner", ref.entnum);
    p->team = Team(Scr_GetString(0));
}
static void DoSpawn(scr_entref_t ref)
{
    SpEntity *from = Entity(ref);
    Spawner *p = Source(from->pose.id);
    if (!p) Failure("spawner", ref.entnum);
    if (Scr_GetNumParam()) Stop("method dospawn");
    if (!p->remaining) return;
    SpEntity *e = SpSpawn(Host());
    if (!e) Failure("spawn-limit", ref.entnum);
    SpId id = e->pose.id;
    e->pose = from->pose;
    e->pose.id = id;
    SpRecord *source = vm.graph.world->records+ref.entnum;
    SpRecord *r = vm.graph.world->records+id.slot;
    r->fields = SpAlloc(Host(), source->count*sizeof(SpPair));
    if (!r->fields) Failure("spawn-fields", ref.entnum);
    /* Map targets name the spawner. Copying that identity would let a
       wave route its next spawn request to an already living soldier. */
    r->count = 0;
    for (unsigned i = 0; i < source->count; ++i)
        if (strcasecmp(source->fields[i].key,"targetname"))
            r->fields[r->count++] = source->fields[i];
    if (!ActorAdd(&vm.squad, id, p->team, 0))
        Failure("spawn-actor", ref.entnum);
    if (p->remaining > 0) p->remaining--;
    if (vm.scripted)
        MissionDressSpawn(ref.entnum, id, p->team == ACT_NEUTRAL ? "neutral" : p->team == NAV_ALLY ? "allies" : "axis");
    PushId(id);
}

static void Danger(int arc)
{
    const char *name = Scr_GetString(0);
    float duration = Scr_GetFloat(1), pos[3];
    Scr_GetVector(2, pos);
    int teams = 0;
    for (unsigned i = arc ? 8 : 5; i < Scr_GetNumParam(); i++)
        teams |= Team(Scr_GetString(i));
    char key[64];
    if (!*name) {
        snprintf(key, sizeof(key), "#%u", ++vm.serial);
        name = key;
    }
    if (duration != -1 && !(duration > 0 && duration < 1e7f))
        Failure("badplace-duration", 1);
    unsigned ticks = duration == -1 ? UINT32_MAX-Host()->state.tick : (unsigned)ceilf(duration*20);
    if (!teams) teams = NAV_BOTH;
    if (arc) {
        float forward[3];
        Scr_GetVector(5, forward);
        if (!NavArc(&vm.graph, name, pos, Scr_GetFloat(3), Scr_GetFloat(4), teams, ticks,
                    forward, Scr_GetFloat(6), Scr_GetFloat(7)))
            Stop("function badplace_arc");
    } else if (!NavBadPlace(&vm.graph, name, pos, Scr_GetFloat(3), Scr_GetFloat(4), teams, ticks))
        Failure("badplace-cylinder", 0);
}
static void SetPlayerIgnoreRadiusDamage(void)
{
    if (Scr_GetNumParam() != 1) Stop("function setplayerignoreradiusdamage-arguments");
    vm.graph.world->playerIgnoresRadiusDamage = !!Scr_GetInt(0);
}

/* Scripted explosions use a linear falloff to the closest point of the
   standing, crouched or prone hull. Solid cover blocks the blast. */
static void RadiusDamage(void)
{
    if (Scr_GetNumParam() != 4) Stop("function radiusdamage-arguments");
    float origin[3];
    Scr_GetVector(0,origin);
    float radius = Scr_GetFloat(1), inner = Scr_GetFloat(2), outer = Scr_GetFloat(3);
    /* A mortar can play its impact effects without a damage volume. */
    if (radius == 0 && inner == 0 && outer == 0) return;
    if (!(radius > 0 && radius <= 1e6f && inner >= 0 && inner < 2147483648.f &&
          outer >= 0 && outer < 2147483648.f)) Failure("blast-range",0);
    unsigned first = Host()->pending;
    if (!CombatBlast(&vm.squad,origin,radius,inner,outer,(SpId){0},0))
        Failure("blast-damage",0);
    Defer((SpId){0},first);
}

int SpWeaponTrace(SpRayHit *hit, const float *from, const float *to, SpId ignore, int rifle)
{
    return vm.collision && vm.scripted ? CombatTrace(&vm.squad,hit,from,to,ignore,MissionLive(),rifle) : 0;
}

void SpGunNoise(SpId source, const float *origin)
{
    if (!vm.collision) return;
    SpSoldier *a = ActorFor(&vm.squad,source);
    if (a) ActorHear(&vm.squad,a->agent.team,origin,640);
}

/* Only a fired round can suppress a soldier. Keep this out of weapon
   traces, which are also used for aim and visibility queries. */
void SpBulletPass(SpId source, const float *from, const float *to, float fraction)
{
    if (!vm.collision || !source.generation || !(fraction > 0)) return;
    SpSoldier *shooter = ActorFor(&vm.squad,source);
    float length2 = NavDistance2(from,to);
    if (!shooter || !(length2 > 0)) return;
    for (unsigned i = 0; i < vm.squad.count; ++i) {
        SpSoldier *a = vm.squad.soldiers+i;
        SpId id = a->agent.who;
        if (!id.slot || a->noclip || a->agent.team == shooter->agent.team ||
            a->agent.team == ACT_NEUTRAL) continue;
        SpBody *b = SpBodyFor(vm.graph.world,id);
        if (!b || b->dead) continue;
        float body[3], point[3], dot = 0;
        memcpy(body,Host()->entities[id.slot].pose.origin,sizeof(body));
        body[2] += a->stance == NAV_PRONE ? 15 : a->stance == NAV_CROUCH ? 25 : 36;
        for (int j = 0; j < 3; ++j) dot += (body[j]-from[j])*(to[j]-from[j]);
        /* A shot stopped before it passed the soldier does not count. */
        if (dot <= 0 || dot >= length2*fraction) continue;
        for (int j = 0; j < 3; ++j) point[j] = from[j]+(dot/length2)*(to[j]-from[j]);
        if (NavDistance2(point,body) <= 64*64) MissionNearMiss(id,point,body);
    }
}

int SpWeaponHit(SpId id, SpId shooter, int weapon, const WeaponDef *gun, int part, int melee,
                const float *from, const float *to, float fraction)
{
    return CombatHit(&vm.squad,id,shooter,weapon,gun,part,melee,from,to,fraction);
}

int SpWeaponBlast(const SpProjectile *g, const WeaponDef *gun)
{
    MissionBurstSight(gun->szProjExplosionEffect,g->origin);
    unsigned kind = gun->weapType == WEAPTYPE_PROJECTILE ? SP_HIT_SPLASH : SP_HIT_GRENADE;
    return CombatBlastExcept(&vm.squad,g->origin,gun->iExplosionRadius,gun->iExplosionInnerDamage,
                             gun->iExplosionOuterDamage,g->owner,g->index,(SpId){0},kind);
}

/* An aim cache needs identity across slot reuse, without owning the
   target or keeping a pair of dead enemies alive through their fields. */
static void CampaignGeneration(scr_entref_t ref)
{
    Scr_AddInt((int)Entity(ref)->pose.id.generation);
}

static void CampaignPause(scr_entref_t ref)
{
    float delay = Scr_GetFloat(0);
    if (!(delay >= 0 && delay < 3600)) Failure("combat-delay",ref.entnum);
    SpSoldier *a = Soldier(ref);
    a->fireAt = Host()->state.tick + (unsigned)ceilf(delay*1000/SP_TICK_MS);
    if (getenv("COD2_CAMPAIGN_COMBAT"))
        fprintf(stderr,"Recovery %u %u -> %u requested %.4f ready %u\n",
                Host()->state.tick,ref.entnum,a->target.slot,delay,a->fireAt);
    if (getenv("COD2_CAMPAIGN_COMBAT") && Scr_GetNumParam() == 7)
        fprintf(stderr,"Acquire %u %u -> %u type %s accuracy %.5f base %.5f factor %.5f bolt %.5f delay %.5f\n",
                Host()->state.tick,ref.entnum,a->target.slot,Scr_GetString(1),Scr_GetFloat(2),
                Scr_GetFloat(3),Scr_GetFloat(4),Scr_GetFloat(5),Scr_GetType(6) ? Scr_GetFloat(6) : 0);
}

static void ShotOrigin(SpSoldier *a, float *from)
{
    ActorShotOrigin(&vm.squad,a,from);
    from[2] += a->stance == NAV_STAND ? 57 : a->stance == NAV_CROUCH ? 37 : 16;
}

/* A dropped gun or an incomplete attachment can lack tag_flash.
   Keep the same fallback for suppression and script shot tests. */
static void MuzzleOrigin(scr_entref_t ref, vec3_t from)
{
    SpMission *m = MissionLive();
    SpCastMember *actor = m->actors[ref.entnum];
    /* As in gettagorigin, the model can supply a joint before the
       animation system has created a cast member. */
    const char *model = SpRead(m->world->records+ref.entnum,"model");
    vec3_t pose[4];
    if (CallsTag(Entity(ref),actor,model,"tag_flash",pose))
        memcpy(from,pose[3],sizeof(vec3_t));
    else
        ShotOrigin(Soldier(ref),from);
}

static void CampaignMuzzle(scr_entref_t ref)
{
    vec3_t from;
    MuzzleOrigin(ref,from);
    Scr_AddVector(from);
}

static int FiringLine(SpSoldier *a, float *from, float *to)
{
    SpSoldier *b = ActorFor(&vm.squad,a->target);
    if (!b || !ActorVisible(&vm.squad,a,b)) return 0;
    ShotOrigin(a,from);
    ActorShotOrigin(&vm.squad,b,to);
    to[2] += b->stance == NAV_STAND ? 47 : b->stance == NAV_CROUCH ? 32 : 14;
    return ActorSafe(&vm.squad,a,from,to);
}

static const WeaponDef *WeaponFor(SpMission *m, unsigned slot, const char *key, int *index)
{
    const char *name = SpRead(m->world->records+slot,key);
    *index = name ? SpWeaponIndex(&m->inventory,name) : 0;
    return *index && m->definition ? m->definition(*index) : NULL;
}

/* Most allies are named by the spawn script. Reading a label must
   not allocate an entity, intern a string or advance the name list. */
const char *SpSoldierIdentity(SpId id, const char **role)
{
    if (!vm.squad.nav) return NULL;
    SpSoldier *a = ActorFor(&vm.squad,id);
    if (!a || a->agent.team != NAV_ALLY || vm.graph.world->bodies[id.slot].dead) return NULL;
    const SpRecord *record = vm.graph.world->records+id.slot;
    const char *name = SpRead(record,"lookatname");
    if (name && *name) {
        *role = SpRead(record,"lookatrole");
        return name;
    }
    name = SpRead(record,"name");
    if (!name || !*name) return NULL;
    int index;
    const WeaponDef *gun = WeaponFor(MissionLive(),id.slot,"weapon",&index);
    *role = gun ? gun->szOverlayName : NULL;
    return name;
}

static void CampaignShot(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    SpMission *m = MissionLive();
    vec3_t from, end;
    int index;
    const WeaponDef *gun = WeaponFor(m,ref.entnum,"weapon",&index);
    if (!gun || !m->line || !FiringLine(a,from,end)) {
        Scr_AddBool(0);
        return;
    }
    float distance = sqrtf(NavDistance2(from,end));
    float curve = CombatAccuracy(gun,distance,!a->target.slot);
    float scale = Scr_GetFloat(0);
    float chance = curve*scale;
    vm.squad.seed = vm.squad.seed*1664525u+1013904223u;
    int miss = (vm.squad.seed >> 8)*(1.f/16777216) >= chance;
    if (miss)
        CombatMiss(from,end,ActorFor(&vm.squad,a->target)->stance,vm.squad.seed & 1);
    SpRayHit ray = m->line(m->world,from,end,a->agent.who);
    int part = SpWeaponTrace(&ray,from,end,a->agent.who,gun->bRifleBullet);
    /* At point-blank range even the offset segment can start inside
       the intended target. A scripted miss can still hit a bystander. */
    if (miss && ray.surface.generation == a->target.generation) part = 0;
    if (part) {
        SpSoldier *other = ActorFor(&vm.squad,ray.surface);
        if (!other || other->agent.team == a->agent.team || other->agent.team == ACT_NEUTRAL) {
            Scr_AddBool(0);
            return;
        }
        if (!SpWeaponHit(ray.surface,a->agent.who,index,gun,part,0,from,end,ray.fraction))
            Failure("combat-hit",ref.entnum);
    }
    if (gun->szFireSound && *gun->szFireSound) MissionSound(ref,gun->szFireSound,NULL);
    SpBulletPass(a->agent.who,from,end,ray.fraction);
    ++vm.squad.shots;
    SpGunNoise(a->agent.who,from);
    if (getenv("COD2_CAMPAIGN_COMBAT"))
        fprintf(stderr,"Aim %u %u -> %u %s range %.2f curve %.5f scale %.5f miss %d\n",
                Host()->state.tick,ref.entnum,a->target.slot,gun->szInternalName,distance,curve,scale,miss);
    fprintf(stderr,"Burst %u %u -> %u %s chance %.3f hit %d\n",Host()->state.tick,
            ref.entnum,a->target.slot,gun->szInternalName,chance,part);
    Scr_AddBool(1);
}

static unsigned ObjectField(unsigned owner, const char *name, int type)
{
    extern int GetVarType(unsigned);
    extern unsigned FindObject(unsigned);
    unsigned field = MissionScriptVariable(owner,name);
    if (!field || GetVarType(field) != 1) return 0;
    unsigned object = FindObject(field);
    return GetVarType(object) == type ? object : 0;
}

/* combat_utility::TryGrenadePosProc checks the current squad array.
   Flankers and group moves can change it after the initial assignment. */
static int ThrowClear(SpMission *m, SpSoldier *a, const float *point, float blast)
{
    extern unsigned FindEntityId(int,int), GetArraySize(unsigned), FindArrayVariable(unsigned,int);
    extern unsigned FindObject(unsigned), Scr_GetEntityIdRef(unsigned);
    extern int GetVarType(unsigned);
    unsigned squad = ObjectField(FindEntityId(a->agent.who.slot,0),"squad",19);
    unsigned members = ObjectField(squad,"members",22);
    if (members) {
        unsigned count = GetArraySize(members);
        for (unsigned i = 0; i < count; ++i) {
            unsigned entry = FindArrayVariable(members,i);
            if (!entry || GetVarType(entry) != 1) continue;
            unsigned object = FindObject(entry);
            if (GetVarType(object) != 21) continue;
            unsigned slot = Scr_GetEntityIdRef(object);
            if (slot >= Host()->count) continue;
            SpPose *pose = &Host()->entities[slot].pose;
            SpBody *body = SpBodyFor(m->world,pose->id);
            if (body && !body->dead && body->health > 0 &&
                NavDistance2(point,pose->origin) < 200*200) return 0;
        }
        return 1;
    }

    /* Keep the conservative team check until a squad has been assigned. */
    float radius = fmaxf(200,blast);
    for (unsigned i = 0; i < vm.squad.count; ++i) {
        SpSoldier *b = vm.squad.soldiers+i;
        SpBody *body = SpBodyFor(m->world,b->agent.who);
        if (!body || body->dead || b->agent.team != a->agent.team) continue;
        vec3_t feet;
        ActorShotOrigin(&vm.squad,b,feet);
        if (NavDistance2(point,feet) <= radius*radius) return 0;
    }
    return 1;
}

/* The minimum-energy search already visits every permitted arrival
   tick. After it fails, combat_utility::TryGrenadeThrow traces toward
   the target and down from the contact point before trying again. */
static int PlanCombatThrow(SpMission *m, SpSoldier *a, SpCastMember *shot,
                           int index, float blast, const float *from, const float *point)
{
    if (!ThrowClear(m,a,point,blast)) return 0;
    if (CallsPlanThrow(m,shot,m->line,index,from,point,"min energy")) return 1;
    SpRayHit wall = m->line(m->world,from,point,(SpId){0});
    vec3_t top, bottom;
    for (int j = 0; j < 3; ++j)
        top[j] = bottom[j] = from[j]+wall.fraction*(point[j]-from[j]);
    top[2] += 15;
    bottom[2] -= 500;
    SpRayHit floor = m->line(m->world,top,bottom,(SpId){0});
    bottom[2] = top[2]+floor.fraction*(bottom[2]-top[2]);
    return ThrowClear(m,a,bottom,blast) &&
           CallsPlanThrow(m,shot,m->line,index,from,bottom,"min energy");
}

/* Keep the planned destination in the VM across the animation. Check
   the arc again from the hand at release, without borrowing storage
   from a throw that a mission script may have queued in the meantime. */
static int CombatGrenade(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    SpMission *m = MissionLive();
    int index, release = Scr_GetInt(2);
    const WeaponDef *gun = WeaponFor(m,ref.entnum,"grenadeweapon",&index);
    SpProjectile *g = SpFreeProjectile(m->projectiles);
    if (!gun || gun->iExplosionRadius <= 0 || !m->line || !m->throwProfile ||
        !MissionArmed(a->agent.who) || !g) return 0;
    if (!release && (!SpResolve(Host(),a->target) || Host()->entities[a->target.slot].parent.generation))
        return 0;
    vec3_t from, point;
    Scr_GetVector(0,point);
    ActorShotOrigin(&vm.squad,a,from);
    from[2] += Scr_GetFloat(1);
    SpCastMember shot = {.id=a->agent.who};
    if (!PlanCombatThrow(m,a,&shot,index,gun->iExplosionRadius,from,point)) return 0;
    if (release) {
        if (!CallsRelease(m,&shot)) return 0;
        g->owner = a->agent.who;
    }
    if (getenv("COD2_CAMPAIGN_COMBAT"))
        fprintf(stderr,"%s %u %u -> %u %s\n",release ? "Grenade" : "Windup",Host()->state.tick,
                ref.entnum,release ? (unsigned)Scr_GetInt(3) : a->target.slot,gun->szInternalName);
    return 1;
}

static void CampaignThrow(scr_entref_t ref)
{
    Scr_AddBool(CombatGrenade(ref));
}

static void Arc(void) { Danger(1); }
static void DangerCylinder(void) { Danger(0); }
static void Forget(void) { NavForget(&vm.graph, Scr_GetString(0)); }

static void TraceOrder(SpSoldier *a, int node)
{
    extern scrVmPub_t scrVmPub;
    unsigned living = 0;
    for (unsigned i = 0; i < vm.squad.count; ++i) {
        SpSoldier *other = vm.squad.soldiers+i;
        if (!ActorProtected(&vm.squad,other)) continue;
        SpBody *body = SpBodyFor(vm.graph.world,other->agent.who);
        if (body && !body->dead) ++living;
    }
    MissionLocation(scrVmPub.function_frame->fs.pos);
    fprintf(stderr,"Squad order %u slot %u node %d living %u\n",
            Host()->state.tick,a->agent.who.slot,node,living);
}

static void Goal(scr_entref_t ref, int order)
{
    SpSoldier *a = Soldier(ref);
    float v[3];
    SpId id = {0};
    int n = -1;
    if (order == ACT_NODE || order == ACT_COVER) n = NodeArg();
    if (order == ACT_POSITION) Scr_GetVector(0, v);
    if (order == ACT_FOLLOW) id = Entity(Scr_GetEntityRef(0))->pose.id;
    /* A damage callback can still issue an order before the queued death
       notification ends its thread. The actor has released its claims.
       Validate the arguments above but never give the body a new goal. */
    SpBody *body = SpBodyFor(vm.graph.world,a->agent.who);
    if (body && body->dead) {
        if (order == ACT_COVER) Scr_AddBool(0);
        return;
    }
    int ok = ActorOrder(&vm.squad, a, order, n, order == ACT_POSITION ? v : NULL, id);
    if (ok && order == ACT_POSITION && MissionAnimating(a->agent.who)) {
        /* A script can end its idle thread and order the actor to the
           next mark. Finish this cycle, including notes and its normal
           end notification, without reserving the actor for another. */
        SpCastMember *member = MissionLive()->actors[ref.entnum];
        member->motion.loop = 0;
    }
    if (ok && order == ACT_NODE && ActorProtected(&vm.squad,a)) TraceOrder(a,n);
    if (getenv("COD2_CAMPAIGN_TRACE") || (order != ACT_NODE && ActorProtected(&vm.squad,a)))
        fprintf(stderr,"Order %u %u %d %d %.1f %.1f %.1f\n",Host()->state.tick,ref.entnum,order,n,a->position[0],a->position[1],a->position[2]);
    if (order == ACT_COVER) Scr_AddBool(ok);
    else if (!ok) {
        if (n >= 0) {
            NavNode *p = vm.graph.nodes+n;
            fprintf(stderr,"Rejected goal %d for %u disabled=%d team=%d/%d stance=%d/%d owner=%u.%u avoid=%d live=%d dead=%d\n",
                    n,ref.entnum,p->disabled,a->agent.team,p->teams,a->agent.stances,p->stance,
                    p->owner.slot,p->owner.generation,a->agent.avoid,!!SpResolve(Host(),p->id),
                    vm.graph.world->bodies[ref.entnum].dead);
        }
        Failure("actor-goal", ref.entnum);
    }
}
void ActorVMChainTouch(SpId target)
{
    if (!vm.squad.nav) return;
    SpSoldier *player = ActorFor(&vm.squad,Host()->entities[0].pose.id);
    for (SpBody *b = SpBodyFor(vm.graph.world,target); player && b;
         b = SpBodyFor(vm.graph.world,b->nextTarget)) {
        if (NodeIndex(b->id) < 0) continue;
        player->friendlyChain = b->id;
        break;
    }
}

static void FriendlyChain(scr_entref_t ref)
{
    SpSoldier *player = ActorFor(&vm.squad, Entity(ref)->pose.id);
    if (!player || ref.entnum != 0)
        Failure("friendly-chain-player", ref.entnum);
    player->friendlyChain = Scr_GetNumParam() && Scr_GetType(0)
        ? vm.graph.nodes[NodeArg()].id : (SpId){0};
}
static void GoalNode(scr_entref_t ref) { Goal(ref, ACT_NODE); }
static void GoalPosition(scr_entref_t ref) { Goal(ref, ACT_POSITION); }
static void GoalEntity(scr_entref_t ref) { Goal(ref, ACT_FOLLOW); }
static void UseCover(scr_entref_t ref) { Goal(ref, ACT_COVER); }
static void NearNode(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    Scr_AddBool(NavDistance2(Entity(ref)->pose.origin, vm.graph.nodes[NodeArg()].pos) <= a->radius*a->radius);
}
static void GoalVolume(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    a->volume = Scr_GetType(0) ? Entity(Scr_GetEntityRef(0))->pose.id : (SpId){0};
    a->arrived = a->pendingGoal = 0;
}
static void InGoal(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    float point[3];
    if (Scr_GetNumParam()) Scr_GetVector(0, point);
    else memcpy(point, Entity(ref)->pose.origin, sizeof(point));
    SpEntity *e = SpResolve(Host(), a->follow);
    int mark = a->order == ACT_FOLLOW ? NodeIndex(a->friendlyChain) : -1;
    const float *to = a->order == ACT_POSITION ? a->position :
                      mark >= 0 ? vm.graph.nodes[mark].pos : e ? e->pose.origin :
                      a->goal >= 0 ? vm.graph.nodes[a->goal].pos : NULL;
    float radius = mark >= 0 ? CallsFollowRadius(&vm.squad,a) : a->radius;
    Scr_AddBool(to && NavDistance2(point, to) <= radius*radius &&
                (!a->volume.generation || MissionInVolume(a->volume,point)));
}
static void BestCover(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    enum CoverChoice mode = COVER_ANY;
    int current = -1;
    if (Scr_GetNumParam()) {
        if (Scr_GetNumParam() != 2) Stop("method findbestcovernode");
        const char *request = Scr_GetString(0);
        if (!strcmp(request,"prefer")) mode = COVER_PREFER;
        else if (!strcmp(request,"better")) mode = COVER_BETTER;
        else if (!strcmp(request,"ignore")) mode = COVER_IGNORE;
        else Stop("method findbestcovernode");
        current = NodeIndex(Entity(Scr_GetEntityRef(1))->pose.id);
        if (current < 0) Failure("path-node",1);
    }
    SpEntity *enemy = SpResolve(Host(), a->target);
    float eye[3];
    if (enemy) {
        memcpy(eye, enemy->pose.origin, sizeof(eye));
        eye[2] += 60;
    }
    int n = ActorChooseCover(&vm.squad,a,enemy ? eye : NULL,mode,current);
    if (n >= 0) PushId(vm.graph.nodes[n].id);
}
static void TraverseMode(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    const char *mode = Scr_GetString(0);
    if (strcmp(mode,"noclip") && strcmp(mode,"gravity"))
        Failure("traverse-mode",ref.entnum);
    a->noclip = !strcmp(mode,"noclip");
    /* An authored crossing may finish on the other side of a wall. */
    ForgetLink(a);
}
static void Allowed(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    int stances = 0;
    for (unsigned i = 0; i < Scr_GetNumParam(); i++)
        stances |= Stance(Scr_GetString(i));
    a->agent.stances = stances ? stances : NAV_ANY;
    a->stance = NavStance(a->agent.stances);
}
static void CanStance(scr_entref_t ref)
{
    Scr_AddBool(Soldier(ref)->agent.stances & Stance(Scr_GetString(0)));
}
static void GetStance(scr_entref_t ref)
{
    SpSoldier *a = ActorFor(&vm.squad, Entity(ref)->pose.id);
    if (!a) Stop("method getstance");
    int stance = a->stance;
    Scr_AddString(stance == NAV_STAND ? "stand" : stance == NAV_CROUCH ? "crouch" : "prone");
}
static void See(scr_entref_t ref)
{
    SpSoldier *b = ActorFor(&vm.squad, Entity(Scr_GetEntityRef(0))->pose.id);
    if (!b || Scr_GetNumParam() != 1) Stop("method cansee");
    Scr_AddBool(ActorVisible(&vm.squad, Soldier(ref), b));
}
static void Shoot(scr_entref_t ref)
{
    vec3_t point, origin, offset;
    if (Scr_GetNumParam() != 2) Stop("method canshoot");
    Scr_GetVector(0, point);
    Scr_GetVector(1, offset);
    /* utility.gsc passes eye minus muzzle for the eye-height probe. */
    MuzzleOrigin(ref,origin);
    for (int i = 0; i < 3; i++)
        origin[i] += offset[i];
    Scr_AddBool(ActorSafe(&vm.squad, Soldier(ref), origin, point));
}
static void ClearEnemy(scr_entref_t ref) { Soldier(ref)->target = (SpId){0}; }
static void Origin(scr_entref_t ref) { Scr_AddVector(Entity(ref)->pose.origin); }
static void PathState(scr_entref_t ref, int disabled)
{
    SpId id = Entity(ref)->pose.id;
    int n = NodeIndex(id);
    if (n < 0 && vm.graph.blockBrush && vm.graph.blockBrush(vm.graph.context, id, disabled))
        return;
    if (n < 0 && vm.scripted) {
        MissionPaths(ref, disabled);
        return;
    }
    if (n < 0)
        Stop(disabled ? "method disconnectpaths" : "method connectpaths");
    vm.graph.nodes[n].disabled = disabled;
}
static void Disconnect(scr_entref_t ref) { PathState(ref, 1); }
static void Connect(scr_entref_t ref) { PathState(ref, 0); }

static void DoDamage(scr_entref_t ref)
{
    SpId id = Entity(ref)->pose.id;
    SpSoldier *a = ActorFor(&vm.squad,id);
    if (Scr_GetNumParam() != 2) Stop("method dodamage");
    float amount = Scr_GetFloat(0), point[3];
    Scr_GetVector(1, point);
    /* Breakout repeats the kill with the player's remaining health,
       which can already be zero after the previous mortar. */
    SpBody *body = SpBodyFor(vm.graph.world,id);
    if (!body || body->dead || body->damageable < 0 || (!a && !body->damageable)) return;
    if (!(amount >= 0 && amount < 2147483648.f)) Stop("method dodamage");
    /* A near miss can take a fraction of the remaining health. Apply
       the same integer conversion even at the last hit point. */
    if ((int)amount == 0) return;
    if (a) {
        Damage(a, (int)amount);
        return;
    }
    unsigned first = Host()->pending;
    if (!SpHurt(vm.graph.world,id,(int)amount)) Failure("prop-damage",id.slot);
    Defer(id,first);
}
static void GetEye(scr_entref_t ref)
{
    SpEntity *e = Entity(ref);
    SpSoldier *a = ActorFor(&vm.squad, e->pose.id);
    if (!a) Stop("method geteye");
    float eye[3];
    memcpy(eye, e->pose.origin, sizeof(eye));
    eye[2] += a->stance == NAV_STAND ? 60 : a->stance == NAV_CROUCH ? 38 : 20;
    Scr_AddVector(eye);
}
static void MayMove(scr_entref_t ref)
{
    float point[3];
    Scr_GetVector(0, point);
    SpSoldier *a = Soldier(ref);
    Scr_AddBool(!vm.graph.trace(vm.graph.context, Entity(ref)->pose.origin, point, a->stance));
}
static void ClosestEnemy(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    float nearest = INFINITY;
    for (unsigned i = 0; i < vm.squad.count; i++) {
        SpSoldier *b = vm.squad.soldiers+i;
        SpBody *body = SpBodyFor(vm.graph.world, b->agent.who);
        if (!body || body->dead || b->ignoreMe || a->agent.team == ACT_NEUTRAL ||
            b->agent.team == ACT_NEUTRAL || a->agent.team == b->agent.team)
            continue;
        float *p = Host()->entities[b->agent.who.slot].pose.origin;
        nearest = fminf(nearest, NavDistance2(Entity(ref)->pose.origin, p));
    }
    if (isfinite(nearest)) Scr_AddFloat(nearest);
}

static void MotionAngle(scr_entref_t ref)
{
    SpSoldier *a = Soldier(ref);
    const SpPose *pose = &Entity(ref)->pose;
    const float *dest = NULL;
    if (!a->arrived) {
        if (a->next >= 0) dest = vm.graph.nodes[a->next].pos;
        else if (a->order == ACT_POSITION) dest = a->position;
        else if (a->order == ACT_FOLLOW) {
            SpEntity *leader = SpResolve(Host(),a->follow);
            int mark = NodeIndex(a->friendlyChain);
            if (mark >= 0) dest = vm.graph.nodes[mark].pos;
            else if (leader) dest = leader->pose.origin;
        } else if (a->goal >= 0) dest = vm.graph.nodes[a->goal].pos;
    }
    float dx = dest ? dest[0]-pose->origin[0] : 0;
    float dy = dest ? dest[1]-pose->origin[1] : 0;
    Scr_AddFloat(dx || dy ? remainderf(atan2f(dy,dx)*(180/M_PI)-pose->angles[1],360) : 0);
}

#define ACTOR_STOP(group, name) static void Missing_##name(scr_entref_t ref) { Stop("method " #name); }
#include "actor_calls.inc"
#undef ACTOR_STOP

BuiltinFunction ActorVMFunction(const char *name)
{
    if (!vm.collision) return NULL;
    static const struct { const char *name; void (*call)(void); } registry[] = {
        {"radiusdamage", RadiusDamage},
        {"setplayerignoreradiusdamage", SetPlayerIgnoreRadiusDamage},
        {"getallnodes", AllNodes}, {"getaiarray", AllAI}, {"getspawnerarray", AllSpawners},
        {"getspawnerteamarray", TeamSpawners}, {"isai", IsAI}, {"issentient", IsSentient},
        {"badplace_arc", Arc}, {"badplace_cylinder", DangerCylinder}, {"badplace_delete", Forget}, {0}
    };
    for (unsigned i = 0; registry[i].name; i++)
        if (!strcmp(name, registry[i].name))
            return (BuiltinFunction)registry[i].call;
    return NULL;
}

BuiltinMethod ActorVMMethod(const char *name)
{
    if (!vm.collision) return NULL;
    static const struct { const char *name; void (*call)(scr_entref_t); } registry[] = {
        {"setspawnerteam", SpawnTeam}, {"dospawn", DoSpawn},
        /* The forced variant uses the same template and count. We do
           not yet reject ordinary spawns on visibility or occupancy. */
        {"stalingradspawn", DoSpawn}, {"setgoalvolume", GoalVolume},
        {"setfriendlychain", FriendlyChain},
        {"setgoalnode", GoalNode}, {"setgoalpos", GoalPosition}, {"setgoalentity", GoalEntity},
        {"usecovernode", UseCover}, {"findbestcovernode", BestCover},
        {"traversemode", TraverseMode},
        {"nearnode", NearNode}, {"isingoal", InGoal}, {"allowedstances", Allowed},
        {"isstanceallowed", CanStance}, {"getstance", GetStance}, {"cansee", See},
        {"campaigngeneration", CampaignGeneration},
        {"campaignpause", CampaignPause}, {"campaignshot", CampaignShot}, {"campaignthrow", CampaignThrow},
        {"campaignmuzzle", CampaignMuzzle},
        {"canshoot", Shoot}, {"clearenemy", ClearEnemy}, {"getorigin", Origin},
        {"disconnectpaths", Disconnect}, {"connectpaths", Connect},
        {"dodamage", DoDamage}, {"geteye", GetEye}, {"maymovetopoint", MayMove},
        {"getclosestenemysqdist", ClosestEnemy}, {"getmotionangle", MotionAngle},
#define ACTOR_STOP(group, name) {#name, Missing_##name},
#include "actor_calls.inc"
#undef ACTOR_STOP
        {0}
    };
    for (unsigned i = 0; registry[i].name; i++)
        if (!strcmp(name, registry[i].name))
            return (BuiltinMethod)registry[i].call;
    return NULL;
}

#include "save_actor.inc"
