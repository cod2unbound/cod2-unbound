/* Animation scripts plan now, then release on the actual fire note. */
#include "probe.h"
#include "mission.h"

extern void Scr_GetVector(unsigned,float *), Scr_AddVector(const float *), Scr_AddUndefined(void);
extern const char *Scr_GetString(unsigned);
extern void AnglesToAxis(const float *,vec3_t *);

static int Clear(SpMission *m, SpLineTrace trace, SpId who, const float *from,
                 const float *velocity, float gravity, unsigned steps)
{
    float p[3], v[3], next[3], dt = SP_TICK_MS*.001f;
    memcpy(p,from,sizeof(p));
    memcpy(v,velocity,sizeof(v));
    for (unsigned k = 0; k < steps; ++k) {
        v[2] -= gravity*dt;
        for (int j = 0; j < 3; ++j) next[j] = p[j]+v[j]*dt;
        if (trace(m->world,p,next,who).fraction < 1) return k+1 == steps;
        memcpy(p,next,sizeof(p));
    }
    return 1;
}

int CallsPlanThrow(SpMission *m, SpCastMember *a, SpLineTrace trace, int index,
                   const float *start, const float *end, const char *method)
{
    int fast = !strcmp(method,"min time"), high = !strcmp(method,"max time");
    int unlimited = !strcmp(method,"infinite energy");
    if (!fast && !high && !unlimited && strcmp(method,"min energy")) Stop("method throw-mode");
    float speed, fuse;
    int gravity;
    a->grenade = 0;
    if (!trace || !index || !m->throwProfile || !m->throwProfile(index,&speed,&fuse,&gravity) ||
        !(speed > 0 && fuse > 0 && fuse < 3600 && gravity > 0)) Stop("method grenade-profile");
    const float dt = SP_TICK_MS*.001f;
    float best = INFINITY;
    /* Solve the discrete integrator at each possible landing tick. Keep
       the lowest energy, shortest or longest unobstructed trajectory. */
    unsigned limit = (unsigned)fminf(200,ceilf(fuse/dt));
    for (unsigned k = 1; k < limit; ++k) {
        unsigned steps = high ? limit-k : k;
        float t = dt*steps, v[3], energy = 0;
        for (int j = 0; j < 3; ++j) v[j] = (end[j]-start[j])/t;
        v[2] += .5f*gravity*(t+dt);
        for (int j = 0; j < 3; ++j) energy += v[j]*v[j];
        if (!(energy < best) || (!unlimited && energy > speed*speed) ||
            !Clear(m,trace,a->id,start,v,gravity,steps)) continue;
        best = energy;
        a->grenade = index;
        memcpy(a->release,start,sizeof(a->release));
        memcpy(a->velocity,v,sizeof(v));
        if (fast || high) break;
    }
    return a->grenade != 0;
}

void CallsCheckThrow(SpMission *m, SpCastMember *a, SpLineTrace trace)
{
    const SpRecord *r = m->world->records+a->id.slot;
    const char *name = SpRead(r,"grenadeweapon");
    int index = name ? SpWeaponIndex(&m->inventory,name) : 0;
    const char *method = Scr_GetString(1);
    SpPose *pose = &m->world->host->entities[a->id.slot].pose;
    vec3_t local, axis[3], end, start;
    Scr_GetVector(0,local);
    Scr_GetVector(2,end);
    AnglesToAxis((vec3_t){0,pose->angles[1],0},axis);
    memcpy(start,pose->origin,sizeof(start));
    for (int j = 0; j < 3; ++j)
        for (int k = 0; k < 3; ++k)
            start[j] += local[k]*axis[k][j];
    if (CallsPlanThrow(m,a,trace,index,start,end,method)) Scr_AddVector(a->velocity);
    else Scr_AddUndefined();
}

static int Launch(SpMission *m, SpCastMember *a, float seconds)
{
    float speed, fuse;
    int gravity;
    if (!a->grenade || !m->projectiles || !m->throwProfile ||
        !m->throwProfile(a->grenade,&speed,&fuse,&gravity) || !(fuse > 0 && fuse < 3600)) return 0;
    if (seconds > 0) fuse = seconds;
    unsigned ticks = (unsigned)ceilf(fuse/(SP_TICK_MS*.001f));
    if (ticks > UINT32_MAX-m->world->host->state.tick) return 0;
    for (unsigned i = 0; i < SP_PROJECTILES; ++i) {
        SpProjectile *g = m->projectiles+i;
        if (g->index || g->id.generation) continue;
        g->index = a->grenade;
        g->until = m->world->host->state.tick+ticks;
        memcpy(g->origin,a->release,sizeof(g->origin));
        memcpy(g->velocity,a->velocity,sizeof(g->velocity));
        printf("release %u %u %s\n",m->world->host->state.tick,a->id.slot,m->inventory.items[g->index].name);
        a->grenade = 0;
        return 1;
    }
    return 0;
}

int CallsRelease(SpMission *m, SpCastMember *a)
{
    return Launch(m,a,0);
}

static SpMission *grenadeMission;
extern float Scr_GetFloat(unsigned);
extern unsigned Scr_GetNumParam(void);

/* Manual throws supply initial velocity, not a target. Preserve any
   simultaneous animation throw awaiting its release note. */
static void Manual(scr_entref_t ref)
{
    SpWorld *w = grenadeMission->world;
    SpHost *h = w->host;
    if (ref.classnum || ref.entnum >= h->count || !h->entities[ref.entnum].pose.id.generation)
        Failure("manual-grenade-source",ref.entnum);
    SpRecord *r = w->records+ref.entnum;
    const char *gun = SpRead(r,"grenadeweapon");
    SpCastMember shot = {.id=h->entities[ref.entnum].pose.id};
    shot.grenade = gun ? SpWeaponIndex(&grenadeMission->inventory,gun) : 0;
    Scr_GetVector(0,shot.release);
    Scr_GetVector(1,shot.velocity);
    float fuse = Scr_GetNumParam() > 2 ? Scr_GetFloat(2) : 0;
    if (!(fuse >= 0 && fuse <= 72000)) Failure("manual-grenade-fuse",ref.entnum);
    for (int j = 0; j < 3; ++j)
        if (!isfinite(shot.release[j]) || !isfinite(shot.velocity[j]))
            Failure("manual-grenade-vector",ref.entnum);
    if (!Launch(grenadeMission,&shot,fuse)) Stop("method magicgrenademanual-unavailable");
}

BuiltinMethod CallsManualGrenade(SpMission *m)
{
    grenadeMission = m;
    return (BuiltinMethod)Manual;
}
