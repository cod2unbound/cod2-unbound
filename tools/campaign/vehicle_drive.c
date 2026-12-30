/* Drivable tanks use the local command, independent hull and sight angles,
   and timing from the vehicle and turret definitions. */
#include "turret.h"
#include <math.h>
#include <string.h>

extern void AngleVectors(const float *, float *, float *, float *);

static int Ground(Fleet *f, Vehicle *v, const float at[3], float *z)
{
    /* The two startinside markers sit above the terrain. Settle the
       initial pose once, then apply the normal drop limit at every step. */
    float drop = v->grounded ? 32 : 256;
    float high[3] = {at[0],at[1],at[2]+48}, low[3] = {at[0],at[1],at[2]-drop-1};
    SpRayHit hit = f->line(f->world,high,low,v->id);
    if (!(hit.fraction > 0 && hit.fraction < 1 && hit.normal[2] >= .6f)) return 0;
    *z = high[2]-(49+drop)*hit.fraction;
    return *z-at[2] <= 32 && at[2]-*z <= drop;
}

static int Traverse(Fleet *f, Vehicle *v, SpPose *old, SpPose *next)
{
    if (!f->line) return 1;
    float heights[4];
    for (int i = 0; i < 4; ++i) {
        float offset[3] = {i < 2 ? 72 : -72, i&1 ? 46 : -46, 0};
        float a[3], b[3];
        LocalPoint(next,offset,b);
        if (!Ground(f,v,b,&heights[i])) return 0;
        if (!old) continue;
        LocalPoint(old,offset,a);
        a[2] += 36;
        b[2] = heights[i]+36;
        if (f->line(f->world,a,b,v->id).fraction < 1) return 0;
    }
    next->origin[2] = (heights[0]+heights[1]+heights[2]+heights[3])*.25f;
    float pitch = atan2f(heights[2]+heights[3]-heights[0]-heights[1],288)*(float)(180/M_PI);
    float roll = atan2f(heights[1]+heights[3]-heights[0]-heights[2],184)*(float)(180/M_PI);
    next->angles[0] = old ? TurnToward(old->angles[0],pitch,4) : pitch;
    next->angles[2] = old ? TurnToward(old->angles[2],roll,4) : roll;
    return 1;
}

/* The route owns position and yaw. Sample a level footprint at road
   height so the slope at spawn cannot bias the next set of contacts.
   Missing wheel support leaves the last attitude intact. */
void VehicleRouteSlope(Fleet *f, Vehicle *v, SpPose *pose)
{
    if (!f->line || (strcmp(v->def->kind,"tank") && strcmp(v->def->kind,"4_wheel")))
        return;
    SpPose road = VehicleBody(f,v->id);
    road.angles[0] = road.angles[2] = 0;
    if (!Traverse(f,v,NULL,&road)) return;
    pose->angles[0] = TurnToward(pose->angles[0],road.angles[0],4);
    pose->angles[2] = TurnToward(pose->angles[2],road.angles[2],4);
}

/* Script speed is a magnitude, like the speed of a player or mover.
   Keep the signed velocity for travel, gears and track scrolling. */
float VehicleScriptSpeed(const Vehicle *v)
{
    return fabsf(v->speed)*INCHES_PER_MPH;
}

int Drive(Fleet *f, Vehicle *v)
{
    SpHost *h = f->world->host;
    if (v->wreck || !SpResolve(h,v->id) || !SpResolve(h,v->owner) || v->owner.slot ||
        h->entities[0].parent.generation != v->id.generation || !f->input.active) return 1;
    if (*v->def->weapon && strcmp(v->def->weapon,"-") && !GunAdd(f,v->id)) return 0;
    if (!strcmp(v->def->kind,"tank") && !v->tracked) {
        v->running = 0;
        SpPose *pose = &h->entities[v->id.slot].pose;
        SpPose next = *pose;
        float goal = v->def->maximum*(f->input.forward/127.f);
        if (goal < 0) goal *= .5f;
        v->speed = Approach(v->speed,goal,v->def->acceleration*STEP_SECONDS);
        float turn = -v->def->turn*(f->input.right/127.f);
        next.angles[1] = remainderf(next.angles[1]+turn*STEP_SECONDS,360);
        float forward[3];
        AngleVectors(next.angles,forward,NULL,NULL);
        float distance = v->speed*STEP_SECONDS*INCHES_PER_MPH;
        for (int j = 0; j < 3; ++j) next.origin[j] += distance*forward[j];
        if ((distance || turn || !v->grounded) && !Traverse(f,v,pose,&next)) {
            if (!v->blocked && !SpEmit(h,v->id,"path_blocked")) return 0;
            v->blocked = 1;
            v->speed = 0;
        } else {
            v->blocked = 0;
            v->grounded = 1;
            if (f->contacts && !f->contacts(f->world,v->id,v->hull,pose->origin,next.origin)) return 0;
            *pose = next;
            v->distance += distance;
        }
    }
    return 1;
}
