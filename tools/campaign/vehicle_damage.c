/* Observe the shared world's damage stream. It owns health and the sole
   death notification, including damage received outside the script VM. */
#include "vehicle_internal.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int VehicleHealth(Fleet *f, Vehicle *v)
{
    SpWorld *w = f->world;
    SpBody *b = SpBodyFor(w,v->id);
    const char *initial = SpRead(w->records+v->id.slot,"script_startinghealth");
    if (!b) return 0;
    if (initial) {
        char *end;
        long value = strtol(initial,&end,10);
        if (end == initial || *end || value < 1 || value > INT_MAX) return 0;
        b->health = (int)value;
    }
    if (!b->health) b->health = 1000;
    v->fullHealth = b->health;
    b->damageable = 1;
    const char *model = SpRead(w->records+v->id.slot,"model");
    /* Keep the display model on the vehicle. Only the collision adapter
       consumes the optional hull, so the renderer still sees the model. */
    for (unsigned i = 1; model && i < w->host->count; ++i) {
        const SpRecord *r = w->records+i;
        const char *cls = SpRead(r,"classname"), *key = SpRead(r,"targetname");
        const char *brush = SpRead(r,"model");
        if (!cls || strcmp(cls,"script_vehicle_collmap") || !key || strcasecmp(key,model) ||
            !brush || *brush != '*') continue;
        char *end;
        unsigned long num = strtoul(brush+1,&end,10);
        if (!num || num > 65535 || *end) continue;
        v->hull = (unsigned)num;
        b->contents = 0x00800000;
        b->solid = 1;
        SpIndexCollider(w,v->id.slot);
        break;
    }
    return 1;
}

/* Test the actual move, including a final partial step at a stop.
   Neither a linked passenger nor a non-clipping actor is a pedestrian. */
int VehicleTouch(Fleet *f, Vehicle *v, const SpPose *old, SpVehiclePush push)
{
    SpWorld *w = f->world;
    SpHost *h = w->host;
    SpPose next = VehicleBody(f,v->id);
    float dx = next.origin[0]-old->origin[0], dy = next.origin[1]-old->origin[1];
    if (!dx && !dy && next.origin[2] == old->origin[2] && next.angles[1] == old->angles[1]) return 1;
    float distance = hypotf(dx,dy);
    float full = v->def->collisionSpeed*INCHES_PER_MPH*STEP_SECONDS;
    float damage = full > 0 ? v->def->collisionDamage*fminf(1,distance/full) : 0;
    unsigned count = f->squad ? f->squad->count : 0;
    for (unsigned i = 0; i <= count; ++i) {
        SpSoldier *a = i ? f->squad->soldiers+i-1 : NULL;
        SpId id = a ? a->agent.who : h->entities[0].pose.id;
        SpBody *b = SpBodyFor(w,id);
        if (!b || b->dead || (a && (!id.slot || a->noclip || !(b->contents & 0x02000000)))) continue;
        SpEntity *e = h->entities+id.slot;
        if (SpResolve(h,e->parent)) continue;
        int stance = a ? a->stance : w->playerStance == 1 ? NAV_PRONE :
                     w->playerStance == 2 ? NAV_CROUCH : NAV_STAND;
        int height = stance == NAV_PRONE ? 30 : stance == NAV_CROUCH ? 50 : a ? 72 : 70;
        float x = e->pose.origin[0]-old->origin[0], y = e->pose.origin[1]-old->origin[1];
        int touched = push(w,v->hull,old,&next,&e->pose,height);
        if (!touched || b->damageable < 0 || (a && ActorProtected(f->squad,a))) continue;
        /* Side contact still moves the body. Frontal hits scale with
           closing speed and the angle from the vehicle's path. */
        float length = distance*hypotf(x,y);
        float dot = length > 0 ? (dx*x+dy*y)/length : 0;
        int frontal = dot > .8f && damage > 0;
        int amount = 0;
        if (touched < 0 || (frontal && stance == NAV_PRONE)) {
            /* The mission shield restores a large health reserve after
               pain. Taking that exact reserve skips the script entirely. */
            if (a && f->scriptNumber && f->scriptNumber(id,"magic_bullet_shield") > 0)
                continue;
            amount = b->health;
        } else if (frontal)
            amount = (int)(damage*(5*fminf(dot,1)-4));
        if (amount <= 0) continue;
        if (a ? !ActorDamageBy(f->squad,a,amount,v->id) : !SpHurtBy(w,id,amount,v->id)) return 0;
    }
    return 1;
}

static int RunningGear(Fleet *f, Vehicle *v, const float hit[3])
{
    SpPose body = VehicleBody(f,v->id);
    const SpPose *pose = &body;
    const char *model = SpRead(f->world->records+v->id.slot,"model");
    float best = 30*30;
    unsigned wheel = 0, index = 0;
    for (unsigned i = 0; model && i < f->tagCount && index < 32; ++i) {
        const char *name = f->tags[i].value;
        if (strcasecmp(f->tags[i].key,model) || !strstr(name,"wheel")) continue;
        float center[3], d = 0;
        LocalPoint(pose,f->poses[i][3],center);
        for (int j = 0; j < 3; ++j) d += (hit[j]-center[j])*(hit[j]-center[j]);
        if (d < best) {
            best = d;
            wheel = 1u << index;
        }
        ++index;
    }
    if (!wheel || (v->wheels & wheel)) return 1;
    v->wheels |= wheel;
    v->tracked = !strcmp(v->def->kind,"tank");
    v->speed *= v->tracked ? 0 : .5f;
    return SpEmit(f->world->host,v->id,v->tracked ? "track_disabled" : "wheel_disabled");
}

static void Wreck(Fleet *f, Vehicle *v, SpBody *b)
{
    SpWorld *w = f->world;
    SpHost *h = w->host;
    h->entities[v->id.slot].pose = VehicleBody(f,v->id);
    v->wreck = 1;
    v->speed = 0;
    v->running = 0;
    SpIndexCollider(w,v->id.slot);
    b->deck = 0;
    b->solid = 1;
    b->damageable = -1;
    b->move.duration = b->turn.duration = 0;
    for (unsigned i = 0; i < f->riderCount; ++i) {
        Rider *r = f->riders[f->riderSlots[i]];
        if (r->parent.generation != v->id.generation || !SpResolve(h,r->id)) continue;
        if (!LeaveRide(f,r->id,1)) LeaveRide(f,r->id,0);
    }
    v->owner = (SpId){0};
    v->burnTick = h->state.tick+200;
}

int DamageStep(Fleet *f, Vehicle *v)
{
    SpWorld *w = f->world;
    SpHost *h = w->host;
    SpBody *b = SpBodyFor(w,v->id);
    if (!b) return 1;
    if (v->wreck) {
        if (h->state.tick >= v->burnTick) v->burning = 0;
        return 1;
    }
    for (unsigned i = 0; i < h->pending; ++i) {
        const SpCommand *c = &h->queue[i];
        if (c->source.generation != v->id.generation || strcmp(c->name,"damage")) continue;
        if ((c->direction[0] || c->direction[1] || c->direction[2]) && !RunningGear(f,v,c->point))
            return 0;
    }
    if (!v->burning && (b->dead || b->health <= v->fullHealth/4)) {
        if (!SpEmit(h,v->id,"burning")) return 0;
        v->burning = 1;
        v->burnTick = h->state.tick+20;
    }
    if (!b->dead && v->burning && h->state.tick >= v->burnTick && b->damageable >= 0) {
        if (!SpHurt(w,v->id,1+v->fullHealth/20)) return 0;
        v->burnTick = h->state.tick+20;
    }
    if (b->dead) Wreck(f,v,b);
    return 1;
}
