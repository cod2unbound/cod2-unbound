/* Keep seats in model space. SpSyncLinks consumes world-space deltas, so
   refresh those deltas after every change of the parent orientation. */
#include "vehicle_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern void AnglesToAxis(const float *, float (*)[3]);
extern void AxisToAngles(float (*)[3],float *);
extern void MatrixMultiply43(const float (*)[3],const float (*)[3],float (*)[3]);
extern void MatrixInverseOrthogonal43(const float (*)[3],float (*)[3]);

const SpField riderFields[] = {
    SP_FIELD(Rider,id,"slot+generation"), SP_FIELD(Rider,parent,"slot+generation"),
    SP_FIELD(Rider,local,"vec3"), SP_FIELD(Rider,angle,"vec3"), SP_FIELD(Rider,yaw,"f32"),
    SP_FIELD(Rider,absolute,"bool"), SP_FIELD(Rider,tag,"string128"), {0}
};

static const float (*BindTag(Fleet *f, SpId id, const char *tag))[3]
{
    if (!SpResolve(f->world->host,id) || !tag || !*tag) return NULL;
    const char *model = SpRead(f->world->records+id.slot,"model");
    for (unsigned i = 0; model && i < f->tagCount; ++i)
        if (!strcasecmp(f->tags[i].key,model) && !strcasecmp(f->tags[i].value,tag))
            return f->poses[i];
    return NULL;
}

const float *VehicleTag(Fleet *f, SpId id, const char *tag)
{
    const float (*pose)[3] = BindTag(f,id,tag);
    return pose ? pose[3] : NULL;
}

/* A short suspension transient belongs to the body and its passengers.
   The chassis keeps following its route without integrating visual offsets. */
void VehicleJolt(Vehicle *v, const SpPose *pose, unsigned tick, const float *point, float strength)
{
    float axes[3][3], forward = 0, left = 0;
    AnglesToAxis(pose->angles,axes);
    for (int i = 0; i < 3; ++i) {
        float offset = point[i]-pose->origin[i];
        forward += offset*axes[0][i];
        left += offset*axes[1][i];
    }
    v->joltTick = tick;
    v->impulse[0] = -strength;
    v->impulse[1] = strength*fminf(1,fmaxf(-1,forward/72));
    v->impulse[2] = -strength*fminf(1,fmaxf(-1,left/46));
}

/* An amphibious vehicle rides a submerged vehicle ramp where present.
   In deep water its wake marks the waterline. Above the beach, tall
   vertical barriers must not become roads under raised route markers. */
SpRayHit VehicleGroundTrace(Fleet *f, const Vehicle *v, const float *from, const float *to)
{
    if (!v->wakeHeight || !f->masked) return f->line(f->world,from,to,v->id);
    SpRayHit floor = f->masked(f->world,from,to,v->id,1);
    SpRayHit water = f->masked(f->world,from,to,v->id,0x20);
    if (water.fraction <= 0 || water.fraction >= floor.fraction) return floor;
    SpRayHit ramp = f->masked(f->world,from,to,v->id,0x200);
    if (ramp.fraction >= water.fraction && ramp.fraction < floor.fraction) floor = ramp;
    water.fraction += v->wakeHeight/(from[2]-to[2]);
    if (water.fraction < floor.fraction) floor = water;
    return floor;
}

float VehicleRoadAt(Fleet *f, const Vehicle *v, const float *p)
{
    float high[] = {p[0],p[1],p[2]+32}, low[] = {p[0],p[1],p[2]-1024};
    SpRayHit hit = VehicleGroundTrace(f,v,high,low);
    /* Below a one-sided hillside the downward ray can miss the road
       altogether. Check above the marker before looking for a valley. */
    if ((!hit.fraction || hit.fraction == 1) && !strcmp(v->def->kind,"tank")) {
        /* A Libya route dips more than 128 units under the slope.
           Keep the nearer surface first when roads overlap. */
        float bottom[] = {p[0],p[1],p[2]+31};
        for (int rise = 128; rise <= 256; rise += 128) {
            float top[] = {p[0],p[1],p[2]+rise};
            SpRayHit road = f->line(f->world,top,bottom,v->id);
            if (road.fraction > 0 && road.fraction < 1 && road.normal[2] > .6f)
                return rise-(top[2]-bottom[2])*road.fraction;
            if (road.fraction < 1) break;
            bottom[2] = top[2]-1;
        }
    }
    /* Some desert routes cross deep valleys. Extend only a clear
       trace, never a solid start or a steep first contact. */
    if (hit.fraction == 1) {
        low[2] = p[2]-4096;
        hit = VehicleGroundTrace(f,v,high,low);
    }
    /* A scripted landing can cross a steeper bank than a drivable
       wheeled vehicle. Keep its contact instead of jumping to the node. */
    return hit.fraction > 0 && hit.fraction < 1 && hit.normal[2] > (v->wakeHeight ? 0 : .6f) ?
           32-(high[2]-low[2])*hit.fraction : 0;
}

float VehicleRoadOffset(Fleet *f, const Vehicle *v)
{
    return VehicleRoadAt(f,v,f->world->host->entities[v->id.slot].pose.origin);
}

static float Road(Fleet *f, const Vehicle *v)
{
    if (!v || v->grounded || v->parkedBelowNode || v->wreck || !f->line) return 0;
    if (v->wakeHeight || v->owner.generation) return 0;
    if (strcmp(v->def->kind,"tank") && (!v->distance || strcmp(v->def->kind,"4_wheel"))) return 0;
    return VehicleRoadOffset(f,v);
}

/* Suspension bounce is cosmetic. Apply the road height to physical
   queries while retaining the route position for script notifications. */
SpPose VehicleBody(Fleet *f, SpId id)
{
    SpPose body = f->world->host->entities[id.slot].pose;
    body.origin[2] += Road(f,FleetFind(f,id));
    return body;
}

void VehicleSuspension(Fleet *f, const Vehicle *v, float *offset)
{
    unsigned tick = f->world->host->state.tick;
    unsigned elapsed = tick-v->joltTick;
    float t = elapsed*STEP_SECONDS;
    float response = elapsed < 24 ? 1.5f*expf(-5*t)*sinf(15*t) : 0;
    for (int i = 0; i < 3; ++i) offset[i] = v->impulse[i]*response;
    /* Ground routes use raised markers. Keep the route coordinates for
       script waits but lower the body and every seat by the same amount.
       Player driving resolves the wheel contacts separately. */
    offset[0] += Road(f,v);
}

void LocalPoint(const SpPose *base, const float local[3], float out[3])
{
    float axes[3][3];
    AnglesToAxis(base->angles,axes);
    for (int j = 0; j < 3; ++j)
        out[j] = base->origin[j] + axes[0][j]*local[0] + axes[1][j]*local[1] + axes[2][j]*local[2];
}

/* A sound or effect anchor follows a tag without taking its seat. */
static int IsAnchor(Fleet *f, SpId id)
{
    const char *cls = SpRead(f->world->records+id.slot,"classname");
    return cls && !strcmp(cls,"script_origin");
}

static int Occupied(Fleet *f, SpId base, SpId who, const char *tag)
{
    /* A turret or barrel can carry several independently animated
       crew members and props. Only seat tags reserve a place. */
    if (!tag || IsAnchor(f,who) || (strncasecmp(tag,"tag_guy",7) && strcasecmp(tag,"tag_player") &&
                 strcasecmp(tag,"tag_playerride") && strcasecmp(tag,"tag_mgguy"))) return 0;
    for (unsigned i = 0; i < f->riderCount; ++i) {
        Rider *r = f->riders[f->riderSlots[i]];
        SpEntity *e = SpResolve(f->world->host,r->id);
        if (e && r->id.generation != who.generation && !IsAnchor(f,r->id) && e->parent.generation == base.generation &&
            r->parent.generation == base.generation && !strcasecmp(tag,r->tag)) {
            if (getenv("COD2_CAMPAIGN_TRACE"))
                fprintf(stderr,"vehicle %u tag %s used by %u and %u (%s, %s)\n",base.slot,tag,
                        r->id.slot,who.slot,SpRead(f->world->records+r->id.slot,"classname"),
                        SpRead(f->world->records+who.slot,"classname"));
            return 1;
        }
    }
    return 0;
}

/* A linked brush is rigid in the animated joint's frame. Keep the
   authored bind transform when there is no pose provider. */
static int BrushJoint(Fleet *f, const Rider *r, const SpEntity *base, float out[4][3])
{
    if (!f->mission || !*r->tag || !f->world->bodies[r->id.slot].brush ||
        FleetFind(f,r->parent)) return 0;
    const float (*bind)[3] = BindTag(f,r->parent,r->tag);
    if (!bind) return 0;
    float parent[4][3], joint[4][3];
    AnglesToAxis(base->pose.angles,parent);
    memcpy(parent[3],base->pose.origin,sizeof(parent[3]));
    SpCastMember *a = f->mission->actors[r->parent.slot];
    if (!a || a->id.generation != r->parent.generation || !a->motion.animation ||
        !f->mission->propTag || !f->mission->propTag(a,r->tag,joint))
        memcpy(joint,bind,sizeof(joint));
    MatrixMultiply43(joint,parent,out);
    return 1;
}

/* A driving animation can turn a side bench into a forward-facing
   seat. Keep the bind position for clips without a seat track. */
static void SeatPoint(Fleet *f, const Rider *r, const SpPose *base, float origin[3])
{
    const float *point = r->local;
    float joint[4][3];
    if (!r->id.slot && *r->tag && f->mission && f->mission->propTag &&
        f->mission->actors && PassengerSeat(f)) {
        const SpCastMember *a = f->mission->actors[r->parent.slot];
        if (a && a->id.generation == r->parent.generation && a->body && a->motion.animation &&
            f->mission->propTag(a,r->tag,joint))
            point = joint[3];
    }
    LocalPoint(base,point,origin);
}

int Ride(Fleet *f, SpId who, SpId base, const char *tag, int snap, int absolute)
{
    SpHost *h = f->world->host;
    SpEntity *rider = SpResolve(h,who), *parent = SpResolve(h,base);
    if (!rider || !parent || (tag && strlen(tag) >= sizeof(((Rider *)0)->tag)) ||
        Occupied(f,base,who,tag)) return 0;
    const float *point = VehicleTag(f,base,tag);
    if (snap && tag && *tag && !point) return 0;
    Rider *r = f->riders[who.slot];
    if (!r) {
        r = SpAlloc(h,sizeof(*r));
        if (!r) return 0;
        f->riders[who.slot] = r;
        f->riderSlots[f->riderCount++] = who.slot;
    }
    if (!SpLink(h,who,base)) return 0;
    *r = (Rider){.id=who,.parent=base,.absolute=absolute,.yaw=parent->pose.angles[1],.turnFraction=1};
    if (tag) strcpy(r->tag,tag);
    float joint[4][3];
    if (BrushJoint(f,r,parent,joint)) {
        float child[4][3], inverse[4][3], local[4][3];
        AnglesToAxis(rider->pose.angles,child);
        memcpy(child[3],rider->pose.origin,sizeof(child[3]));
        MatrixInverseOrthogonal43(joint,inverse);
        MatrixMultiply43(child,inverse,local);
        memcpy(r->local,local[3],sizeof(r->local));
        AxisToAngles(local,r->angle);
        return 1;
    }
    float axes[3][3];
    AnglesToAxis(parent->pose.angles,axes);
    for (int j = 0; j < 3; ++j) {
        r->angle[j] = rider->pose.angles[j]-parent->pose.angles[j];
        if (snap) r->local[j] = point ? point[j] : 0;
        else for (int k = 0; k < 3; ++k)
            r->local[j] += rider->relative[k]*axes[j][k];
    }
    SeatPoint(f,r,&parent->pose,rider->pose.origin);
    return SpLink(h,who,base);
}

int LeaveRide(Fleet *f, SpId who, int place)
{
    SpHost *h = f->world->host;
    SpEntity *e = SpResolve(h,who);
    if (!e) return 0;
    SpId base = e->parent;
    SpEntity *parent = SpResolve(h,base);
    Vehicle *v = FleetFind(f,base);
    if (parent && place) {
        const float *out = VehicleTag(f,base,"tag_detach");
        float point[3];
        LocalPoint(&parent->pose,out ? out : (float[3]){0,-100,0},point);
        if (f->line && f->line(f->world,e->pose.origin,point,base).fraction < 1) return 0;
        memcpy(e->pose.origin,point,sizeof(point));
    }
    if (v && v->owner.generation == who.generation) v->owner = (SpId){0};
    if (f->riders[who.slot]) *f->riders[who.slot] = (Rider){0};
    return SpLink(h,who,(SpId){0});
}

/* Delta links let the rider look and fire independently. A camera
   cut, a controlled vehicle or a turret has its own input instead. */
int PassengerSeat(Fleet *f)
{
    const Rider *r = f->riders ? f->riders[0] : NULL;
    if (!r || r->absolute || !r->id.generation) return 0;
    SpHost *h = f->world->host;
    const SpEntity *e = SpResolve(h,r->id);
    if (!e || e->parent.generation != r->parent.generation || !SpResolve(h,r->parent)) return 0;
    const Vehicle *v = FleetFind(f,r->parent);
    return v && v->owner.generation != r->id.generation;
}

static void Camera(Fleet *f, SpEntity *e, SpEntity *base, Rider *r)
{
    SpHost *h = f->world->host;
    Vehicle *v = FleetFind(f,base->pose.id);
    float *a = e->pose.angles;
    float yaw = base->pose.angles[1];
    if (r->absolute && f->mission && f->mission->camera && *r->tag) {
        extern void MatrixMultiply(const float (*)[3],const float (*)[3],float (*)[3]);
        SpCastMember *actor = f->mission->actors[r->parent.slot];
        float local[4][3], parent[3][3], world[3][3];
        if (actor && actor->id.generation == r->parent.generation &&
            f->mission->camera(actor,r->tag,local)) {
            LocalPoint(&base->pose,local[3],e->pose.origin);
            for (int j = 0; j < 3; ++j) e->relative[j] = e->pose.origin[j]-base->pose.origin[j];
            AnglesToAxis(base->pose.angles,parent);
            MatrixMultiply(local,parent,world);
            AxisToAngles(world,a);
        } else memcpy(a,base->pose.angles,sizeof(e->pose.angles));
    } else if (r->absolute) memcpy(a,base->pose.angles,sizeof(e->pose.angles));
    else {
        float limit = v && v->owner.generation == e->pose.id.generation ? 180 : 100;
        float offset = remainderf(a[1]-r->yaw,360);
        if (r->turnFraction != 1) {
            /* Blend the shortest yaw rotation with identity, then
               measure the new look direction against the seat. */
            float half = remainderf(yaw-r->yaw,360)*(float)(M_PI/360);
            float t = r->turnFraction;
            float turn = atan2f(t*sinf(half),1+t*(cosf(half)-1))*(float)(360/M_PI);
            offset = remainderf(a[1]-yaw+turn,360);
        }
        a[1] = yaw + fminf(limit,fmaxf(-limit,offset));
        a[0] = fminf(65,fmaxf(-65,remainderf(a[0],360)));
    }
    /* The amphibious gunner turns with the deck. Carry the requested
       heading too, even when the barrel is still catching up. */
    if (v && v->wakeHeight && v->owner.generation == e->pose.id.generation && f->input.active)
        f->input.yaw += remainderf(yaw-r->yaw,360);
    r->yaw = yaw;
    float height = PassengerSeat(f) ? h->state.eye[2]-h->state.player.feet[2] : 60;
    memcpy(h->state.player.feet,e->pose.origin,sizeof(h->state.player.feet));
    memcpy(h->state.viewAngles,a,sizeof(h->state.viewAngles));
    memcpy(h->state.eye,e->pose.origin,sizeof(h->state.eye));
    h->state.eye[2] += height > 0 ? height : 60;
    h->state.player.yaw = a[1]*(float)(M_PI/180);
}

/* A short, unobstructed look may display the script's vehicle name.
   The mission's own timed messages always have priority. */
/* Keep the transient hint for replay of existing journals. The HUD
   translates both parts from the vehicle under the camera sight. */
static void LookHint(Fleet *f)
{
    SpHost *h = f->world->host;
    if (!f->mission || h->entities[0].parent.generation ||
        f->mission->display.hintUntil > h->state.tick) return;
    float axes[3][3], best = 1200;
    AnglesToAxis(h->state.viewAngles,axes);
    Vehicle *seen = NULL;
    for (unsigned i = 0; i < f->count; ++i) {
        Vehicle *v = f->bySlot[f->slots[i]];
        SpEntity *e = SpResolve(h,v->id);
        if (!*v->label || !e || !e->visible || f->world->bodies[v->id.slot].dead) continue;
        float center[3], dot = 0, length = 0;
        LocalPoint(&e->pose,(float[3]){0,0,45},center);
        for (int j = 0; j < 3; ++j) {
            float delta = center[j]-h->state.eye[j];
            dot += delta*axes[0][j];
            length += delta*delta;
        }
        if (dot <= 0 || dot >= best || length-dot*dot > 40*40) continue;
        if (f->line && f->line(f->world,h->state.eye,center,v->id).fraction < 1) continue;
        seen = v;
        best = dot;
    }
    if (!seen) return;
    SpPresentation *ui = &f->mission->display;
    snprintf(ui->hint,sizeof(ui->hint),"%s",seen->label);
    memset(ui->hintKeys,0,sizeof(ui->hintKeys));
    ui->hintStyle = 0;
    ui->hintUntil = h->state.tick+1;
}

void RidersStep(Fleet *f)
{
    SpHost *h = f->world->host;
    for (unsigned i = 0; i < f->riderCount; ++i) {
        Rider *r = f->riders[f->riderSlots[i]];
        SpEntity *e = SpResolve(h,r->id), *base = SpResolve(h,r->parent);
        if (!e || !base || e->parent.generation != r->parent.generation) {
            Vehicle *v = FleetFind(f,r->parent);
            if (v && v->owner.generation == r->id.generation) v->owner = (SpId){0};
            *r = (Rider){0};
            continue;
        }
        float joint[4][3];
        if (BrushJoint(f,r,base,joint)) {
            float local[4][3], world[4][3];
            AnglesToAxis(r->angle,local);
            memcpy(local[3],r->local,sizeof(local[3]));
            MatrixMultiply43(local,joint,world);
            AxisToAngles(world,e->pose.angles);
            for (int j = 0; j < 3; ++j) e->relative[j] = world[3][j]-base->pose.origin[j];
            continue;
        }
        SpPose seat = base->pose;
        Vehicle *v = FleetFind(f,r->parent);
        if (v) {
            float offset[3];
            VehicleSuspension(f,v,offset);
            seat.origin[2] += offset[0];
            seat.angles[0] += offset[1];
            seat.angles[2] += offset[2];
        }
        SeatPoint(f,r,&seat,e->pose.origin);
        for (int j = 0; j < 3; ++j) {
            e->relative[j] = e->pose.origin[j]-base->pose.origin[j];
            if (r->id.slot) e->pose.angles[j] = seat.angles[j]+r->angle[j];
        }
        if (!r->id.slot) Camera(f,e,base,r);
    }
    SpSyncLinks(h);
    LookHint(f);
}

int RideInit(Fleet *f)
{
    SpHost *h = f->world->host;
    f->riders = SpAlloc(h,h->capacity*sizeof(*f->riders));
    f->riderSlots = SpAlloc(h,h->capacity*sizeof(*f->riderSlots));
    if (!f->riders || !f->riderSlots) return 0;
    SpId base = f->world->vehicle;
    if (!base.generation) return 1;
    const char *tag = VehicleTag(f,base,"tag_player") ? "tag_player" : "";
    return Ride(f,h->entities[0].pose.id,base,tag,1,0);
}

int VehicleUse(Fleet *f, Vehicle *v, SpId who, int forced)
{
    SpHost *h = f->world->host;
    SpEntity *rider = SpResolve(h,who);
    SpBody *b = SpBodyFor(f->world,v->id);
    if (!rider || !b || b->dead) return 0;
    if (v->owner.generation == who.generation && rider->parent.generation == v->id.generation) {
        if (!LeaveRide(f,who,1)) return 0;
        return SpEmit(h,v->id,"player exited vehicle");
    }
    const char *usable = SpRead(f->world->records+v->id.slot,"vehicleusable");
    if ((!forced && usable && !strcmp(usable,"0")) || SpResolve(h,v->owner)) return 0;
    const char *tag = VehicleTag(f,v->id,"tag_player") ? "tag_player" : "";
    Vehicle *previous = FleetFind(f,rider->parent);
    if (!Ride(f,who,v->id,tag,1,0)) return 0;
    if (previous && previous->owner.generation == who.generation) previous->owner = (SpId){0};
    v->owner = who;
    return SpEmit(h,v->id,"trigger");
}
