/* One reservation spans the walk to the gun and the time on it.
   Fire decisions use the muzzle and the current, limited orientation. */
#include "probe.h"
#include "turret.h"
#include "combat.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern void AngleVectors(const float *, float *, float *, float *);

const SpField gunFields[] = {
    SP_FIELD(Gun,id,"slot+generation"), SP_FIELD(Gun,owner,"slot+generation"),
    SP_FIELD(Gun,target,"slot+generation"), SP_FIELD(Gun,angles,"vec3"),
    SP_FIELD(Gun,base,"vec3"), SP_FIELD(Gun,offset,"vec3"), SP_FIELD(Gun,seat,"vec3"),
    SP_FIELD(Gun,mounted,"bool"), SP_FIELD(Gun,disabled,"bool"), SP_FIELD(Gun,health,"i32"),
    SP_FIELD(Gun,firing,"bool"), SP_FIELD(Gun,aimPoint,"bool"), SP_FIELD(Gun,aligned,"bool"),
    SP_FIELD(Gun,fireOrder,"i32"), SP_FIELD(Gun,requested,"bool"), SP_FIELD(Gun,next,"u32"),
    SP_FIELD(Gun,burst,"u32"), SP_FIELD(Gun,pause,"u32"),
    SP_FIELD(Gun,burstEnd,"u32"), SP_FIELD(Gun,pauseEnd,"u32"), {0}
};

static float Number(const SpRecord *r, const char *name, float fallback, float limit)
{
    const char *text = SpRead(r,name);
    if (!text) return fallback;
    char *end;
    float value = strtof(text,&end);
    return end != text && !*end && value >= 0 && value <= limit ? value : fallback;
}

static float Spread(Fleet *f, const Gun *g, int player)
{
    const SpRecord *r = f->world->records+g->id.slot;
    const char *field = player ? "playerspread" : "aispread";
    float spread = f->scriptSpread ? f->scriptSpread(g->id,field) : -1;
    if (spread < 0) spread = Number(r,field,-1,player ? 90 : 180);
    if (spread < 0) {
        SpMission *m = f->mission;
        int index = m && m->definition ? SpWeaponIndex(&m->inventory,g->def.name) : 0;
        const WeaponDef *gun = index ? m->definition(index) : NULL;
        if (gun) spread = player ? gun->playerSpread : gun->aiSpread;
    }
    return spread > 0 && (player ? spread < 90 : spread <= 180) ? spread : 0;
}

float GunPlayerSpread(Fleet *f, const Gun *g)
{
    return Spread(f,g,1);
}

Gun *GunFor(Fleet *f, SpId id)
{
    if (!SpResolve(f->world->host,id)) return NULL;
    Gun *g = f->guns[id.slot];
    return g && g->id.generation == id.generation ? g : NULL;
}

Gun *GunAdd(Fleet *f, SpId id)
{
    SpEntity *e = SpResolve(f->world->host,id);
    if (!e) return NULL;
    const SpRecord *r = f->world->records+id.slot;
    const char *type = SpRead(r,"classname"), *weapon = SpRead(r,"weaponinfo");
    Vehicle *v = FleetFind(f,id);
    if (v) weapon = v->def->weapon;
    else if (!type || strcmp(type,"misc_turret")) return NULL;
    Gun *g = f->guns[id.slot];
    if (!g) {
        g = SpAlloc(f->world->host,sizeof(*g));
        if (!g) return NULL;
        f->guns[id.slot] = g;
        f->gunSlots[f->gunCount++] = id.slot;
    }
    if (g->id.generation == id.generation) return g;
    *g = (Gun){.id=id};
    if (!v && SpRead(r,"model")) e->visible = 1;
    memcpy(g->base,e->pose.angles,sizeof(g->base));
    memcpy(g->angles,g->base,sizeof(g->angles));
    g->def = (GunDef){.left=45,.right=45,.up=40,.down=40,.rate=90,.range=4096,
                      .cooldown=2,.damage=20,.playerDamage=10};
    for (unsigned i = 0; weapon && i < f->gunDefs; ++i)
        if (!strcasecmp(weapon,f->weapons[i].name)) g->def = f->weapons[i];
    if (v) {
        g->def.left = v->def->left;
        g->def.right = v->def->right;
        g->def.up = v->def->up;
        g->def.down = v->def->down;
        g->def.rate = v->def->traverse;
    }
    g->def.left = Number(r,"leftarc",g->def.left,180);
    g->def.right = Number(r,"rightarc",g->def.right,180);
    g->def.up = Number(r,"toparc",g->def.up,90);
    g->def.down = Number(r,"bottomarc",g->def.down,90);
    g->def.range = Number(r,"maxrange",g->def.range,100000);
    if (!g->def.range) g->def.range = 4096;
    float burst = Number(r,"script_burst_min",.4f,60);
    float pause = Number(r,"script_delay_min",.3f,60);
    g->burst = (unsigned)fmaxf(1,ceilf(burst/STEP_SECONDS));
    g->pause = (unsigned)fmaxf(1,ceilf(pause/STEP_SECONDS));
    return g;
}

int GunsInit(Fleet *f, const GunDef *defs, unsigned count)
{
    SpHost *h = f->world->host;
    f->guns = SpAlloc(h,h->capacity*sizeof(*f->guns));
    f->gunSlots = SpAlloc(h,h->capacity*sizeof(*f->gunSlots));
    f->weapons = defs;
    f->gunDefs = count;
    if (!f->guns || !f->gunSlots) return 0;
    for (unsigned i = 1; i < h->count; ++i) {
        const char *cls = SpRead(f->world->records+i,"classname");
        if (cls && !strcmp(cls,"misc_turret") && !GunAdd(f,h->entities[i].pose.id)) return 0;
    }
    return 1;
}

Gun *MannedBy(Fleet *f, SpId id)
{
    if (!SpResolve(f->world->host,id)) return NULL;
    for (unsigned i = 0; i < f->gunCount; ++i) {
        Gun *g = f->guns[f->gunSlots[i]];
        if (g->owner.generation == id.generation && SpResolve(f->world->host,g->id)) return g;
    }
    return NULL;
}

static SpSoldier *Soldier(Fleet *f, SpId id)
{
    return f->squad ? ActorFor(f->squad,id) : NULL;
}

static int Fit(Fleet *f, Gun *g)
{
    SpBody *b = SpBodyFor(f->world,g->owner);
    SpSoldier *a = Soldier(f,g->owner);
    if (!b || b->dead || b->health < g->health ||
        (g->mounted && a && a->painUntil > f->world->host->state.tick)) return 0;
    if (!g->mounted && a && (a->order != ACT_POSITION ||
        memcmp(a->position,g->seat,sizeof(g->seat)))) return 0;
    if (g->mounted && a && g->owner.slot && a->order != ACT_HOLD) return 0;
    return !g->mounted || f->world->host->entities[g->owner.slot].parent.generation == g->id.generation;
}

int GunRelease(Fleet *f, Gun *g)
{
    SpHost *h = f->world->host;
    SpSoldier *a = Soldier(f,g->owner);
    SpEntity *e = SpResolve(h,g->owner);
    if (e && e->parent.generation == g->id.generation) LeaveRide(f,g->owner,0);
    if (a && g->owner.slot && ((g->mounted && a->order == ACT_HOLD) ||
        (!g->mounted && a->order == ACT_POSITION && !memcmp(a->position,g->seat,sizeof(g->seat)))))
        ActorOrder(f->squad,a,ACT_AUTO,-1,NULL,(SpId){0});
    g->owner = (SpId){0};
    g->mounted = g->firing = g->requested = g->fireOrder = 0;
    g->target = (SpId){0};
    g->aimPoint = 0;
    g->burstEnd = g->pauseEnd = 0;
    return !e || SpEmit(h,e->pose.id,"turret_deactivate");
}

int GunCanUse(Fleet *f, Gun *g, SpId id)
{
    SpBody *b = SpBodyFor(f->world,id);
    if (!g || !b || b->dead || (!id.slot && g->disabled) || !SpResolve(f->world->host,g->id) ||
        f->world->bodies[g->id.slot].dead || FleetFind(f,g->id)) return 0;
    if (g->owner.generation && !Fit(f,g) && !GunRelease(f,g)) return 0;
    if (g->owner.generation || MannedBy(f,id)) return 0;
    SpSoldier *a = Soldier(f,id);
    return !id.slot || (a && !a->passive);
}

static int Mount(Fleet *f, Gun *g)
{
    SpHost *h = f->world->host;
    SpEntity *e = SpResolve(h,g->owner);
    if (!e) return 0;
    SpSoldier *a = Soldier(f,g->owner);
    if (a && g->owner.slot && !ActorOrder(f->squad,a,ACT_HOLD,-1,NULL,(SpId){0})) return 0;
    memcpy(e->pose.origin,g->seat,sizeof(g->seat));
    memcpy(e->pose.angles,g->angles,sizeof(g->angles));
    if (!SpLink(h,g->owner,g->id)) return 0;
    g->mounted = 1;
    return SpEmit(h,g->owner,"turret_active") && SpEmit(h,g->id,"trigger");
}

int GunUse(Fleet *f, Gun *g, SpId id)
{
    if (g && id.generation && g->owner.generation == id.generation && Fit(f,g)) return 1;
    if (!GunCanUse(f,g,id)) return 0;
    SpHost *h = f->world->host;
    SpPose *pose = &h->entities[g->id.slot].pose;
    const float *point = VehicleTag(f,g->id,"tag_player");
    LocalPoint(pose,point ? point : (float[3]){-36,0,0},g->seat);
    g->seat[2] = h->entities[id.slot].pose.origin[2];
    g->health = f->world->bodies[id.slot].health;
    g->owner = id;
    if (!id.slot) return Mount(f,g);
    SpSoldier *a = Soldier(f,id);
    if (ActorOrder(f->squad,a,ACT_POSITION,-1,g->seat,(SpId){0})) return 1;
    g->owner = (SpId){0};
    return 0;
}

int GunAim(Gun *g, const float *from, const float *to)
{
    float dx = to[0]-from[0], dy = to[1]-from[1], dz = to[2]-from[2];
    float yaw = atan2f(dy,dx)*(float)(180/M_PI);
    float pitch = -atan2f(dz,hypotf(dx,dy))*(float)(180/M_PI);
    float y = remainderf(yaw-g->base[1],360), p = remainderf(pitch-g->base[0],360);
    float step = g->def.rate*STEP_SECONDS;
    g->angles[1] = TurnToward(g->angles[1],g->base[1]+fminf(g->def.left,fmaxf(-g->def.right,y)),step);
    g->angles[0] = TurnToward(g->angles[0],g->base[0]+fminf(g->def.down,fmaxf(-g->def.up,p)),step);
    return fabsf(remainderf(g->angles[1]-yaw,360)) < .1f &&
           fabsf(remainderf(g->angles[0]-pitch,360)) < .1f &&
           NavDistance2(from,to) <= g->def.range*g->def.range;
}

/* The turret turns around its ring. Elevation changes the length of
   barrel beyond the trunnion, without swinging the hull or the sight. */
void GunMuzzle(Fleet *f, Gun *g, float *out)
{
    SpPose base = VehicleBody(f,g->id);
    const float *flash = VehicleTag(f,g->id,"tag_flash");
    const float *ring = VehicleTag(f,g->id,"tag_turret");
    const float *barrel = VehicleTag(f,g->id,"tag_barrel");
    if (!flash || !ring || !barrel || !FleetFind(f,g->id)) {
        memcpy(base.angles,g->angles,sizeof(g->angles));
        LocalPoint(&base,flash ? flash : (float[3]){0,0,12},out);
        return;
    }
    SpPose pivot = base, gun = base;
    LocalPoint(&base,ring,pivot.origin);
    pivot.angles[1] = g->angles[1];
    float arm[3], tip[3];
    for (int j = 0; j < 3; ++j) {
        arm[j] = barrel[j]-ring[j];
        tip[j] = flash[j]-barrel[j];
    }
    LocalPoint(&pivot,arm,gun.origin);
    memcpy(gun.angles,g->angles,sizeof(g->angles));
    LocalPoint(&gun,tip,out);
}

static int DamageHit(Fleet *f, Gun *g, SpId id, SpId source, const float *from, const float *to)
{
    SpHost *h = f->world->host;
    SpBody *target = SpBodyFor(f->world,id);
    if (!target || target->dead || target->damageable < 0) return 1;
    int damage = id.slot ? g->def.damage : g->def.playerDamage;
    if (damage <= 0) return 1;
    SpSoldier *victim = Soldier(f,id);
    if (victim) {
        if (ActorProtected(f->squad,victim)) return 1;
        unsigned first = h->pending;
        if (!ActorDamageBy(f->squad,victim,damage,source)) return 0;
        SpCommand *hit = h->queue+first;
        memcpy(hit->point,to,sizeof(hit->point));
        float length = sqrtf(NavDistance2(from,to));
        if (length > 0) for (int j = 0; j < 3; ++j) hit->direction[j] = (to[j]-from[j])/length;
        return 1;
    }
    if (!target->damageable) return 1;
    Vehicle *struck = FleetFind(f,id);
    if (struck && struck->def->protection) {
        SpMission *m = f->mission;
        int index = m && m->definition ? SpWeaponIndex(&m->inventory,g->def.name) : 0;
        if (struck->def->protection & CombatImpact(index ? m->definition(index) : NULL,0)) return 1;
    }
    unsigned first = h->pending;
    if (!SpHurtBy(f->world,id,damage,source)) return 0;
    SpCommand *hit = h->queue+first;
    memcpy(hit->point,to,sizeof(hit->point));
    float length = sqrtf(NavDistance2(from,to));
    if (length > 0) for (int j = 0; j < 3; ++j) hit->direction[j] = (to[j]-from[j])/length;
    /* Guns run after the vehicle pass. Consume a wheel impact before
       this frame's events are published and the damage point is lost. */
    return !struck || DamageStep(f,struck);
}
int GunShot(Fleet *f, Gun *g, const float *from, const float *to)
{
    SpHost *h = f->world->host;
    Vehicle *v = FleetFind(f,g->id);
    /* Use the operator for friendly-fire checks. A vehicle shell is
       attributed to the firing vehicle by damage listeners. */
    SpId shooter = v && v->owner.generation ? v->owner : g->owner;
    SpId attacker = v || !shooter.generation ? g->id : shooter;
    SpSoldier *a = Soldier(f,shooter);
    if (a && !ActorSafe(f->squad,a,from,to)) return 1;
    /* A script can deliberately aim beside a soldier to get splash
       damage. The tracked entity gives the bearing, not the victim. */
    SpMission *m = f->mission;
    int index = v && f->line && m && m->definition && Soldier(f,g->target) ?
                SpWeaponIndex(&m->inventory,g->def.name) : 0;
    const WeaponDef *gun = index ? m->definition(index) : NULL;
    int shell = gun && gun->iProjectileSpeed > 0 && gun->iExplosionRadius > 0;
    if (!shell && f->line) {
        SpRayHit hit = f->line(f->world,from,to,g->id);
        if (hit.fraction < 1 && hit.surface.generation != g->target.generation) return 1;
        if (hit.fraction < 1 && !hit.surface.generation) return 1;
    }
    if (!SpEmit(h,g->id,"turret_fire")) return 0;
    SpCommand *c = &h->queue[h->pending-1];
    memcpy(c->point,from,sizeof(c->point));
    for (int j = 0; j < 3; ++j) c->direction[j] = to[j]-from[j];
    g->next = h->state.tick+g->def.cooldown;
    g->firing = 1;
    if (!shell) return DamageHit(f,g,g->target,attacker,from,to);

    float distance = sqrtf(NavDistance2(from,to));
    if (!(distance > 0)) return 1;
    float end[3], point[3];
    for (int j = 0; j < 3; ++j)
        end[j] = from[j]+(to[j]-from[j])*(g->def.range/distance);
    SpRayHit hit = f->line(f->world,from,end,g->id);
    CombatTrace(f->squad,&hit,from,end,attacker,m,0);
    if (hit.fraction >= 1) return 1;
    for (int j = 0; j < 3; ++j)
        point[j] = from[j]+hit.fraction*(end[j]-from[j]);
    if (getenv("COD2_CAMPAIGN_TRACE"))
        fprintf(stderr,"Shell %u %u aimed %u hit %u at %.1f %.1f %.1f\n",h->state.tick,
                g->id.slot,g->target.slot,hit.surface.generation ? hit.surface.slot : UINT32_MAX,
                point[0],point[1],point[2]);
    if (hit.surface.generation && !DamageHit(f,g,hit.surface,attacker,from,point)) return 0;
    return CombatBlastExcept(f->squad,point,gun->iExplosionRadius,gun->iExplosionInnerDamage,
                             gun->iExplosionOuterDamage,attacker,index,hit.surface,SP_HIT_SPLASH);
}

void GunRequest(Fleet *f, Gun *g)
{
    /* Some crews call FireTurret from their turret_fire listener.
       Publishing this very shot can re-enter that listener. Do not
       turn it into a new order for the next target after reload. */
    if (g->firing && g->next == f->world->host->state.tick+g->def.cooldown) return;
    g->requested = 1;
}

static int Think(Fleet *f, Gun *g)
{
    SpHost *h = f->world->host;
    SpEntity *e = SpResolve(h,g->id);
    g->firing = 0;
    if (!e || f->world->bodies[g->id.slot].dead ||
        (g->owner.generation && !Fit(f,g))) return GunRelease(f,g);
    SpSoldier *a = Soldier(f,g->owner);
    if (g->owner.generation && !g->mounted) {
        if (a && a->painUntil > h->state.tick) return 1;
        float *origin = h->entities[g->owner.slot].pose.origin;
        if (NavDistance2(origin,g->seat) > 25*25) return 1;
        if (f->line && f->line(f->world,origin,g->seat,g->id).fraction < 1) return 1;
        if (!Mount(f,g)) return 0;
    }
    Vehicle *vehicle = FleetFind(f,g->id);
    if (vehicle && f->input.active && vehicle->owner.generation && !vehicle->owner.slot &&
        SpResolve(h,vehicle->owner)) return PlayerGun(f,g);
    if (g->mounted && !g->owner.slot && f->input.active) return PlayerGun(f,g);
    if (a && g->owner.slot && !g->target.generation && !g->aimPoint) g->target = a->target;
    SpEntity *enemy = SpResolve(h,g->target);
    if (enemy && f->world->bodies[g->target.slot].dead) {
        enemy = NULL;
        g->target = (SpId){0};
    }
    if (!enemy && !g->aimPoint) {
        if (!vehicle && !g->owner.generation && !g->requested)
            CallsGunRest(f,g,0);
        if (!g->requested || h->state.tick < g->next) return 1;
        float muzzle[3];
        GunMuzzle(f,g,muzzle);
        g->requested = 0;
        return GunForward(f,g,muzzle);
    }
    if (e->parent.generation || FleetFind(f,g->id))
        memcpy(g->base,e->pose.angles,sizeof(g->base));
    float pivot[3], muzzle[3], aim[3];
    const float *tag = VehicleTag(f,g->id,vehicle ? "tag_turret" : "tag_pivot");
    SpPose body = VehicleBody(f,g->id);
    LocalPoint(&body,tag ? tag : (float[3]){0,0,12},pivot);
    memcpy(aim,g->offset,sizeof(aim));
    if (enemy) {
        SpPose target = VehicleBody(f,g->target);
        for (int j = 0; j < 3; ++j) aim[j] += target.origin[j];
    }
    int aligned = GunAim(g,pivot,aim);
    if (aligned && !g->aligned && !SpEmit(h,g->id,"turret_on_target")) return 0;
    g->aligned = aligned;
    if (!FleetFind(f,g->id)) memcpy(e->pose.angles,g->angles,sizeof(g->angles));
    GunMuzzle(f,g,muzzle);
    unsigned tick = h->state.tick;
    /* A pilot can fire during a pass even when the target is beyond
       the mount's traverse. The shot must follow the actual barrel. */
    const SpRecord *record = f->world->records+g->id.slot;
    const char *mode = SpRead(record,"mode");
    if (g->requested && mode && !strcasecmp(mode,"auto_nonai") && tick >= g->next) {
        g->requested = 0;
        return GunDirected(f,g,muzzle,Spread(f,g,0));
    }
    if (!aligned || tick < g->next || tick < g->pauseEnd) return 1;
    /* A manual gun can track its mark before the crew gets the signal
       to fire. Mounting it alone must not start a burst. */
    int automatic = g->mounted && g->owner.slot && (!mode || strcasecmp(mode,"manual_ai"));
    if (!g->requested && (g->fireOrder < 0 || (!g->fireOrder && !automatic))) return 1;
    if (!g->burstEnd) g->burstEnd = tick+g->burst;
    if (tick >= g->burstEnd) {
        g->burstEnd = 0;
        g->pauseEnd = tick+g->pause;
        return 1;
    }
    g->requested = 0;
    /* Coordinates and moving script anchors both direct suppressive
       fire. Resolve the first hull along the barrel and keep tracking
       the marker for the next burst. */
    const char *kind = enemy ? SpRead(f->world->records+g->target.slot,"classname") : NULL;
    if (g->aimPoint || (kind && !strcmp(kind,"script_origin")))
        return GunDirected(f,g,muzzle,Spread(f,g,0));
    return GunShot(f,g,muzzle,aim);
}

int GunsStep(Fleet *f)
{
    for (unsigned i = 0; i < f->gunCount; ++i)
        if (!Think(f,f->guns[f->gunSlots[i]])) return 0;
    return 1;
}
