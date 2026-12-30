#include "probe.h"
#include "combat.h"

/* Intersect regions in the actor's own frame. Keep this independent of
   rendering: replay, a skipped draw and live input must hit the same body.
   Coordinates below are provisional standing dimensions in world units. */
typedef struct { int part; float depth, left, right, bottom, top; } Region;
static const Region regions[] = {
    {HITLOC_HEAD,6,-6,6,59,72}, {HITLOC_NECK,4,-4,4,56,59},
    {HITLOC_TORSO_UPR,8,-9,9,42,56}, {HITLOC_TORSO_LWR,7,-9,9,32,42},
    {HITLOC_R_ARM_UPR,5,-15,-9,44,56}, {HITLOC_L_ARM_UPR,5,9,15,44,56},
    {HITLOC_R_ARM_LWR,5,-15,-9,35,44}, {HITLOC_L_ARM_LWR,5,9,15,35,44},
    {HITLOC_R_HAND,4,-14,-9,30,35}, {HITLOC_L_HAND,4,9,14,30,35},
    {HITLOC_R_LEG_UPR,6,-9,0,17,32}, {HITLOC_L_LEG_UPR,6,0,9,17,32},
    {HITLOC_R_LEG_LWR,5,-9,-1,5,17}, {HITLOC_L_LEG_LWR,5,1,9,5,17},
    {HITLOC_R_FOOT,8,-9,-1,0,5}, {HITLOC_L_FOOT,8,1,9,0,5}
};

static int Clip(float p, float d, float low, float high, float *enter, float *leave)
{
    if (!d) return p >= low && p <= high;
    float a = (low-p)/d, b = (high-p)/d;
    *enter = fmaxf(*enter,fminf(a,b));
    *leave = fminf(*leave,fmaxf(a,b));
    return *enter <= *leave;
}

int CombatTrace(SpSquad *s, SpRayHit *hit, const float *from, const float *to, SpId ignore,
                SpMission *live, int rifle)
{
    SpWorld *w = s->nav->world;
    int part = 0;
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *a = s->soldiers+i;
        SpId id = a->agent.who;
        SpBody *b = SpBodyFor(w,id);
        if (!b || b->dead || a->noclip || id.generation == ignore.generation) continue;
        SpPose *pose = &w->host->entities[id.slot].pose;
        if (id.slot && live && live->tracePose) {
            SpCastMember *member = live->actors[id.slot];
            if (!w->host->entities[id.slot].visible) continue;
            if (member && member->id.generation == id.generation && member->body) {
                int group = live->tracePose(pose,member,rifle,from,to,&hit->fraction);
                if (group) {
                    hit->surface = id;
                    part = group;
                }
                continue;
            }
        }
        float angle = pose->angles[1]*(float)(M_PI/180), c = cosf(angle), sn = sinf(angle);
        float ray[2][3];
        for (int j = 0; j < 2; j++) {
            const float *v = j ? to : from;
            float x = v[0]-pose->origin[0], y = v[1]-pose->origin[1], z = v[2]-pose->origin[2];
            float forward = x*c+y*sn;
            ray[j][1] = y*c-x*sn;
            ray[j][0] = a->stance == NAV_PRONE ? z-14 : forward;
            ray[j][2] = a->stance == NAV_PRONE ? forward+36 :
                        a->stance == NAV_CROUCH ? z*(72.f/50) : z;
        }
        for (int j = 0; j < 3; j++) ray[1][j] -= ray[0][j];
        for (unsigned j = 0; j < sizeof(regions)/sizeof(*regions); ++j) {
            const Region *r = regions+j;
            float enter = 0, leave = hit->fraction;
            if (Clip(ray[0][0],ray[1][0],-r->depth,r->depth,&enter,&leave) &&
                Clip(ray[0][1],ray[1][1],r->left,r->right,&enter,&leave) &&
                Clip(ray[0][2],ray[1][2],r->bottom,r->top,&enter,&leave) && enter < hit->fraction) {
                *hit = (SpRayHit){.surface=id,.fraction=enter};
                part = r->part;
            }
        }
    }
    return part;
}

void CombatMiss(const float *from, float *end, int stance, int right)
{
    /* A weapon can turn independently of the model. Offset perpendicular
       to the firing line, allowing for the length of a prone body. */
    float x = end[0]-from[0], y = end[1]-from[1];
    float length = sqrtf(x*x+y*y);
    float side = (right ? 1 : -1)*(stance == NAV_PRONE ? 48 : 32);
    if (length > 0) {
        end[0] -= (y/length)*side;
        end[1] += (x/length)*side;
    } else end[0] += side;
}

float CombatAccuracy(const WeaponDef *gun, float distance, int player)
{
    const vec2_t *points = gun->accuracyGraphKnots[player];
    int count = gun->accuracyGraphKnotCount[player];
    if (!points || count <= 0) return 0;
    float x = distance/8192.f;
    if (x <= points[0][0]) return points[0][1];
    for (int i = 1; i < count; ++i) {
        float width = points[i][0]-points[i-1][0];
        if (x > points[i][0] || width <= 0) continue;
        float t = (x-points[i-1][0])/width;
        return points[i-1][1]+t*(points[i][1]-points[i-1][1]);
    }
    return points[count-1][1];
}

/* The Hardened health script treats rifle hits specially. Use the same
   definition flag as the bullet trace, including for automatic weapons. */
const char *CombatDamageCause(const SpCommand *event, const WeaponDef *gun)
{
    if (event->blast) return event->weapon ? "MOD_GRENADE_SPLASH" : "MOD_EXPLOSIVE";
    if (!event->attacker.generation) return "MOD_UNKNOWN";
    if (event->melee) return "MOD_MELEE";
    return gun && !gun->bRifleBullet ? "MOD_PISTOL_BULLET" : "MOD_RIFLE_BULLET";
}

int CombatDamage(const WeaponDef *gun, float distance, int part, int melee, int player)
{
    if (melee) return gun->iMeleeDamage;
    int special = player && gun->playerDamage > 0;
    float close = special ? gun->playerDamage : gun->damage;
    float far = special ? gun->minPlayerDamage : gun->minDamage;
    float span = gun->fMinDamageRange-gun->fMaxDamageRange;
    float f = span > 0 ? fminf(1,fmaxf(0,(distance-gun->fMaxDamageRange)/span)) : 0;
    float scale = part > 0 && part < HITLOC_NUM ? gun->locationDamageMultipliers[part] : 1;
    float amount = (close+(far-close)*f)*scale;
    return amount > 0 && amount < 2147483648.f ? (int)amount : 0;
}

unsigned CombatImpact(const WeaponDef *gun, int melee)
{
    if (!gun || melee) return SP_HIT_BULLET;
    if (gun->weapType == WEAPTYPE_PROJECTILE) return SP_HIT_PROJECTILE;
    if (gun->weapType == WEAPTYPE_GRENADE) return SP_HIT_GRENADE;
    return gun->armorPiercing ? SP_HIT_PIERCING : SP_HIT_BULLET;
}

int CombatHit(SpSquad *s, SpId id, SpId shooter, int weapon, const WeaponDef *gun, int part, int melee,
                const float *from, const float *to, float fraction)
{
    SpWorld *world = s->nav->world;
    SpHost *host = world->host;
    /* A hit without a body region is a vehicle, prop or damage trigger.
       Use the same range curve, with no anatomical multiplier. */
    SpSoldier *a = part ? ActorFor(s,id) : NULL;
    SpBody *b = SpBodyFor(world,id);
    if ((part && !a) || !b || b->dead || b->damageable < 0) return 1;
    if (ActorProtected(s,a)) return 1;
    if (!a && s->vehicleProtection && (s->vehicleProtection(id) & CombatImpact(gun,melee))) return 1;
    float length = sqrtf(NavDistance2(from,to));
    int amount = CombatDamage(gun,length*fraction,part,melee,!id.slot);
    if (!amount) return 1;
    unsigned first = host->pending;
    if (a ? !ActorDamageBy(s,a,amount,shooter) : !SpHurtBy(world,id,amount,shooter))
        return 0;
    SpCommand *event = host->queue+first;
    event->weapon = weapon;
    event->location = part;
    event->melee = melee;
    for (int j = 0; j < 3; j++) {
        float d = to[j]-from[j];
        event->point[j] = from[j]+d*fraction;
        event->direction[j] = length ? d/length : 0;
    }
    if (a) fprintf(stderr,"Hit %u %u -> %u %s location %d distance %.1f damage %d health %d\n",
            host->state.tick,shooter.slot,id.slot,gun->szInternalName,part,length*fraction,amount,b->health);
    return 1;
}

int CombatBlast(SpSquad *s, const float *origin, float radius, float inner, float outer,
                SpId source, int weapon)
{
    return CombatBlastExcept(s,origin,radius,inner,outer,source,weapon,(SpId){0},SP_HIT_GRENADE);
}

/* A missile's direct victim has already taken its impact damage. */
int CombatBlastExcept(SpSquad *s, const float *origin, float radius, float inner, float outer,
                      SpId source, int weapon, SpId direct, unsigned kind)
{
    Nav *g = s->nav;
    SpHost *h = g->world->host;
    if (!(radius > 0) || !(inner > 0 || outer > 0)) return 1;
    /* RadiusDamage has neither an attacker nor a weapon. A script can
       address a vehicle by centring a blast on its exact script origin,
       even when the suspension has moved the chassis away from it. */
    int scripted = !source.generation && !weapon;
    for (unsigned i = 0; i < h->count; ++i) {
        if (!i && g->world->playerIgnoresRadiusDamage) continue;
        SpBody *b = g->world->bodies+i;
        if (direct.generation && b->id.generation == direct.generation) continue;
        if (b->dead || b->damageable < 0 || !SpResolve(h,b->id)) continue;
        SpSoldier *a = ActorFor(s,b->id);
        if (!scripted && ActorProtected(s,a)) continue;
        if (!a && !b->damageable && b->trigger != SP_DAMAGE) continue;
        if (!a && !scripted && s->vehicleProtection && (s->vehicleProtection(b->id) & kind)) continue;
        const float *p = h->entities[i].pose.origin;
        float point[3];
        memcpy(point,p,sizeof(point));
        if (a) {
            float feet[3];
            if (h->entities[i].parent.generation) {
                ActorShotOrigin(s,a,feet);
                p = feet;
            }
            float height = a->stance == NAV_PRONE ? 30 : a->stance == NAV_CROUCH ? 50 : 72;
            for (int j = 0; j < 2; j++)
                point[j] = fminf(p[j]+15,fmaxf(p[j]-15,origin[j]));
            point[2] = fminf(p[2]+height,fmaxf(p[2],origin[2]));
        } else if (s->vehicleCenter && !(scripted && NavDistance2(p,origin) == 0)) {
            s->vehicleCenter(b->id,point);
        }
        float distance = sqrtf(NavDistance2(point,origin));
        if (distance > radius || (distance > 0 && g->trace && g->trace(g->context,origin,point,0)))
            continue;
        float amount = inner+(outer-inner)*(distance/radius);
        if (!(amount >= 1 && amount < 2147483648.f)) continue;
        unsigned first = h->pending;
        if (a ? !ActorDamageBy(s,a,(int)amount,source) : !SpHurtBy(g->world,b->id,(int)amount,source))
            return 0;
        SpCommand *event = h->queue+first;
        event->blast = 1;
        event->weapon = weapon;
        memcpy(event->point,point,sizeof(point));
        for (int j = 0; j < 3; j++)
            event->direction[j] = distance > 0 ? (point[j]-origin[j])/distance : 0;
    }
    return 1;
}
