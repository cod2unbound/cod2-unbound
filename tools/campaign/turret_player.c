/* Input belongs to the local player. The VM owns reservations and
   receives the same trigger and shot events as a scripted gunner. */
#include "turret.h"
#include <math.h>
#include <string.h>

extern void AngleVectors(const float *, float *, float *, float *);

static int Near(Fleet *f, SpId id, float *best)
{
    SpHost *h = f->world->host;
    SpEntity *e = SpResolve(h,id);
    if (!e || !e->visible) return 0;
    float dist = NavDistance2(h->entities[0].pose.origin,e->pose.origin);
    if (dist >= *best) return 0;
    float target[3];
    LocalPoint(&e->pose,(float[3]){0,0,20},target);
    if (f->line && f->line(f->world,h->state.eye,target,id).fraction < 1) return 0;
    *best = dist;
    return 1;
}

int TryUse(Fleet *f)
{
    SpHost *h = f->world->host;
    SpId player = h->entities[0].pose.id;
    Gun *gun = MannedBy(f,player);
    if (gun) return GunRelease(f,gun);
    Vehicle *v = FleetFind(f,h->entities[0].parent);
    if (v) {
        if (v->owner.generation == player.generation) VehicleUse(f,v,player,0);
        else LeaveRide(f,player,1);
        return 1;
    }
    if (h->entities[0].parent.generation) return 1;
    /* A use volume has already claimed this press in SpCheckTriggers.
       Boarding its objective as well would let the player drive it away. */
    for (unsigned i = 0; i < h->pending; ++i) {
        const SpCommand *event = &h->queue[i];
        if (strcmp(event->name,"trigger")) continue;
        SpBody *body = SpBodyFor(f->world,event->source);
        if (body && body->trigger == SP_USE) return 1;
    }
    float best = 96*96;
    for (unsigned i = 0; i < f->gunCount; ++i) {
        Gun *g = f->guns[f->gunSlots[i]];
        if (GunCanUse(f,g,player) && Near(f,g->id,&best)) gun = g;
    }
    if (gun) return GunUse(f,gun,player);
    best = 170*170;
    for (unsigned i = 0; i < f->count; ++i) {
        Vehicle *candidate = f->bySlot[f->slots[i]];
        if (candidate->wreck || SpResolve(h,candidate->owner)) continue;
        const char *usable = SpRead(f->world->records+candidate->id.slot,"vehicleusable");
        if (usable && !strcmp(usable,"0")) continue;
        if (Near(f,candidate->id,&best)) v = candidate;
    }
    if (v) VehicleUse(f,v,player,0);
    return 1;
}

/* Return the closest live body intersecting the shot before the map.
   Test allies too. A friendly body absorbs the line of fire. */
static SpId Intersect(Fleet *f, Gun *g, const float *from, const float *dir, float *range)
{
    SpId target = {0};
    SpHost *h = f->world->host;
    for (unsigned i = 1; i < h->count; ++i) {
        SpBody *b = f->world->bodies+i;
        SpEntity *e = h->entities+i;
        if (!e->visible || b->dead || b->damageable < 0 || !SpResolve(h,b->id) ||
            b->id.generation == g->id.generation || e->parent.generation == g->id.generation) continue;
        Vehicle *v = FleetFind(f,b->id);
        if (!v && !b->damageable && (!f->squad || !ActorFor(f->squad,b->id))) continue;
        float center[3], near = 0, far = *range;
        SpPose body = VehicleBody(f,b->id);
        LocalPoint(&body,(float[3]){0,0,36},center);
        for (int j = 0; j < 3; ++j) {
            float radius = j == 2 ? 36 : v ? 64 : 15;
            float d = center[j]-from[j];
            if (fabsf(dir[j]) < 1e-6f) {
                if (fabsf(d) > radius) far = -1;
                continue;
            }
            float a = (d-radius)/dir[j], z = (d+radius)/dir[j];
            near = fmaxf(near,fminf(a,z));
            far = fminf(far,fmaxf(a,z));
        }
        if (near <= far && near < *range) {
            *range = near;
            target = b->id;
        }
    }
    return target;
}

int PlayerGun(Fleet *f, Gun *g)
{
    SpHost *h = f->world->host;
    SpPose *base = &h->entities[g->id.slot].pose, *player = &h->entities[0].pose;
    Vehicle *v = FleetFind(f,g->id);
    if (v) memcpy(g->base,base->angles,sizeof(g->base));
    float goal[3] = {f->input.pitch,f->input.yaw,0}, dir[3];
    AngleVectors(goal,dir,NULL,NULL);
    GunAim(g,(float[3]){0},dir);
    memcpy(player->angles,g->angles,sizeof(g->angles));
    memcpy(h->state.viewAngles,g->angles,sizeof(g->angles));
    h->state.player.yaw = g->angles[1]*(float)(M_PI/180);
    if (!v) memcpy(base->angles,g->angles,sizeof(g->angles));
    SpPose barrel = *base;
    memcpy(barrel.angles,g->angles,sizeof(g->angles));
    float muzzle[3];
    GunMuzzle(f,g,muzzle);
    const float *sight = VehicleTag(f,g->id,v ? "tag_turret" : "tag_aim");
    LocalPoint(v ? base : &barrel,sight ? sight : (float[3]){0,0,16},h->state.eye);
    if (v) h->state.eye[2] += 18;
    g->firing = 0;
    if (!f->input.attack || h->state.tick < g->next) return 1;
    return GunForward(f,g,muzzle);
}

/* Untargeted scripted shots follow the barrel, just like local fire. */
int GunForward(Fleet *f, Gun *g, const float *muzzle)
{
    float dir[3], aim[3];
    AngleVectors(g->angles,dir,NULL,NULL);
    float range = g->def.range;
    g->target = Intersect(f,g,muzzle,dir,&range);
    for (int j = 0; j < 3; ++j) aim[j] = muzzle[j]+range*dir[j];
    if (f->line) {
        SpRayHit hit = f->line(f->world,muzzle,aim,g->id);
        if (hit.fraction < 1) {
            g->target = (SpId){0};
            for (int j = 0; j < 3; ++j) aim[j] = muzzle[j]+fmaxf(0,range*hit.fraction-.1f)*dir[j];
        }
    }
    int ok = GunShot(f,g,muzzle,aim);
    g->target = (SpId){0};
    return ok;
}
