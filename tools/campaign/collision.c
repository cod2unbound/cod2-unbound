#include "probe.h"
#include "collision.h"
#include "vehicle.h"

extern clipMap_t cm;
#ifdef CAMPAIGN_WINDOW
extern void CM_PointTraceStaticModels(trace_t *, const float *, const float *, int);
#endif
extern int CM_BoxTrace(trace_t *, const float *, const float *, const float *, const float *,
                       clipHandle_t, int);
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

static int Contact(const SpBody *b, const SpPose *pose, const float *point,
                   const float *mins, const float *maxs)
{
    trace_t hit = {0};
    if (!b->brush || b->brush >= (unsigned)cm.numSubModels)
        return 0;
    hit.fraction = 1;
    CM_TransformedBoxTrace(&hit, point, point, mins, maxs, b->brush, -1,
                           pose->origin, pose->angles);
    return hit.startsolid || hit.allsolid;
}

int SpContactBrush(const SpBody *b, const SpPose *pose, const float *point)
{
    return Contact(b,pose,point,(vec3_t){-15,-15,0},(vec3_t){15,15,72});
}

/* Use the native Player_GetUseList range, view preference and solid
   trace for trigger_use. Linked brushes move and turn with their parent. */
float SpUseScore(SpWorld *w, const SpBody *b, const SpPose *pose)
{
    extern void AnglesToAxis(const float *,vec3_t *);
    if (b->brush >= (unsigned)cm.numSubModels) return INFINITY;
    const SpClock *s = &w->host->state;
    vec3_t axis[3], center, delta;
    memcpy(center,pose->origin,sizeof(center));
    float height = 0;
    if (b->brush) {
        const cmodel_t *model = cm.cmodels+b->brush;
        AnglesToAxis(pose->angles,axis);
        for (int k = 0; k < 3; ++k) {
            for (int j = 0; j < 3; ++j)
                center[j] += axis[k][j]*(model->mins[k]+model->maxs[k])*.5f;
            height += fabsf(axis[k][2])*(model->maxs[k]-model->mins[k])*.5f;
        }
    } else {
        /* Scripted handoff. Estimate the centre from the standing hull. */
        height = 36;
        center[2] += height;
    }
    for (int j = 0; j < 3; ++j) delta[j] = center[j]-s->eye[j];
    float distance = (float)hypot(hypot(delta[0],delta[1]),delta[2]);
    if (distance > 128) return INFINITY;
    if (fabsf(delta[2]) > 96+height) return INFINITY;
    if (SpLineMask(w,s->eye,center,w->host->entities[0].pose.id,0x11).fraction < 1)
        return INFINITY;
    AnglesToAxis(s->viewAngles,axis);
    float dot = 0;
    for (int k = 0; k < 3; ++k) dot += axis[0][k]*delta[k];
    return distance-128*(1+(distance > 0 ? dot/distance : 0));
}

int SpLookAtBrush(const SpBody *b, const SpPose *pose, const SpClock *clock)
{
    extern void AngleVectors(const float *,float *,float *,float *);
    vec3_t end, forward, point = {0};
    AngleVectors(clock->viewAngles,forward,NULL,NULL);
    if (!b->brush && b->trigger == SP_USE) {
        float dot = 0, distance2 = 0;
        for (int j = 0; j < 3; ++j) {
            end[j] = pose->origin[j]+(j == 2 ? 40 : 0);
            float d = end[j]-clock->eye[j];
            dot += d*forward[j];
            distance2 += d*d;
        }
        if (dot <= 0 || 2*dot*dot < distance2) return 0;
        trace_t wall = {0};
        CM_BoxTrace(&wall,clock->eye,end,point,point,0,0x02802001);
#ifdef CAMPAIGN_WINDOW
        CM_PointTraceStaticModels(&wall,clock->eye,end,0x02802001);
#endif
        return !wall.startsolid && wall.fraction == 1;
    }
    if (!b->brush || b->brush >= (unsigned)cm.numSubModels) return 0;
    for (int j = 0; j < 3; ++j) end[j] = clock->eye[j]+forward[j]*8192;
    trace_t hit = {.fraction=1};
    CM_TransformedBoxTrace(&hit,clock->eye,end,point,point,b->brush,-1,pose->origin,pose->angles);
    if (hit.startsolid) return 1;
    if (hit.fraction >= 1) return 0;
    trace_t wall = {0};
    CM_BoxTrace(&wall,clock->eye,end,point,point,0,0x02802001);
    return !wall.startsolid && hit.fraction <= wall.fraction;
}

int SpContactProjectile(const SpBody *b, const SpPose *pose, const float *point)
{
    return Contact(b,pose,point,(vec3_t){-1,-1,-1},(vec3_t){1,1,1});
}

/* G_GrenadeTouchTriggerDamage tests the segment, not the bounce hull. */
int SpGrenadeSweep(const SpBody *b, const SpPose *pose, const float *from, const float *to)
{
    if (!b->brush || b->brush >= (unsigned)cm.numSubModels) return 0;
    trace_t hit = {.fraction=1};
    const vec3_t point = {0};
    CM_TransformedBoxTrace(&hit,from,to,point,point,b->brush,-1,pose->origin,pose->angles);
    return hit.startsolid || hit.fraction < 1;
}

extern void AnglesToAxis(const float *, vec3_t *);

static void DeckTrace(trace_t *hit, const SpBody *b, const SpPose *pose,
                      const float *from, const float *to, const float *mins)
{
    vec3_t axis[3];
    AnglesToAxis(pose->angles, axis);
    float start = -b->deckZ, drop = 0;
    for (int j = 0; j < 3; ++j) {
        start += (from[j] - pose->origin[j] + (j == 2 ? mins[2] : 0)) * axis[2][j];
        drop += (from[j] - to[j]) * axis[2][j];
    }
    if (drop <= 0 || start < -.125f || start >= hit->fraction * drop) return;
    float fraction = fmaxf(0, start / drop);
    for (int i = 0; i < 2; ++i) {
        float local = 0;
        for (int j = 0; j < 3; ++j)
            local += (from[j] + (to[j]-from[j])*fraction - pose->origin[j]) * axis[i][j];
        if (local < b->deckMin[i]-15 || local > b->deckMax[i]+15) return;
    }
    hit->fraction = fraction;
    memcpy(hit->normal, axis[2], sizeof(vec3_t));
    hit->contents = 1;
    hit->surfaceFlags = 21 << 20;
}

/* Preserve the world fraction while clipping against each live brush. */
static SpId TraceObjects(SpWorld *w, trace_t *hit, const float *from, const float *to,
                  const float *mins, const float *maxs, int mask, SpId ignore)
{
    SpId surface = {0};
#ifdef CAMPAIGN_WINDOW
    /* Only the window loads the static XModels. As in SV_Trace, shorten
       the world ray before clipping it against moving objects. Keep
       movement, terrain samples and swept projectiles on their hulls. */
    if (hit->fraction > 0 && (mask & (0x1000 | 0x2000)) &&
        !mins[0] && !mins[1] && !mins[2] && !maxs[0] && !maxs[1] && !maxs[2])
        CM_PointTraceStaticModels(hit,from,to,mask);
#endif
    for (unsigned j = 0; j < w->traceCount; ++j) {
        unsigned i = w->traceSlots[j];
        SpBody *b = &w->bodies[i];
        if (b->solid && (b->dead || (!b->brush && (mask & 0x30000))) &&
            VehicleClip(w,b->id,ignore,hit,from,to,mins,maxs,mask)) surface = b->id;
        if (!b->deck && (!b->solid || !b->brush || b->brush >= (unsigned)cm.numSubModels))
            continue;
        SpEntity *e = SpResolve(w->host, b->id);
        if (!e || (ignore.slot == i && ignore.generation == b->id.generation))
            continue;
        float old = hit->fraction;
        if (b->deck) {
            if (mask & 1) DeckTrace(hit, b, &e->pose, from, to, mins);
        } else {
            CM_TransformedBoxTrace(hit, from, to, mins, maxs, b->brush, mask,
                                   e->pose.origin, e->pose.angles);
        }
        if (hit->fraction < old)
            surface = b->id;
    }
    return surface;
}

#ifdef CAMPAIGN_WINDOW
int SpDriveSight(SpWorld *w, const float *from, const float *to, SpId me)
{
    const int sight = 0x00801803;
    const vec3_t point = {0};
    trace_t hit = {0};
    CM_BoxTrace(&hit,from,to,point,point,0,sight);
    /* A nosight_noclip volume in a rendered room can screen actors from
       AI without hiding them from the camera. Recheck the whole segment
       against solid, shot and movement clips. Keep the original sight
       mask for props, moving brushes and vehicles. */
    if (hit.material && !strcmp(hit.material,"nosight_noclip")) {
        hit = (trace_t){0};
        CM_BoxTrace(&hit,from,to,point,point,0,0x00832803);
    }
    if (hit.startsolid || hit.fraction < 1) return 0;
    TraceObjects(w,&hit,from,to,point,point,sight,me);
    return !hit.startsolid && hit.fraction == 1;
}
#endif

SpId SpTrace(SpWorld *w, trace_t *hit, const float *from, const float *to,
             const float *mins, const float *maxs, int mask)
{
    CM_BoxTrace(hit,from,to,mins,maxs,0,mask);
    return TraceObjects(w,hit,from,to,mins,maxs,mask,(SpId){0});
}

SpRayHit SpLine(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    return SpLineMask(w,from,to,ignore,0x2806831);
}

SpRayHit SpLineMask(SpWorld *w, const float *from, const float *to, SpId ignore, int mask)
{
    trace_t hit = {0};
    const vec3_t point = {0};
    SpRayHit ray = {0};
    CM_BoxTrace(&hit,from,to,point,point,0,mask);
    ray.surface = TraceObjects(w,&hit,from,to,point,point,mask,ignore);
    SpId parent = w->host->entities[0].parent;
    if (mask == 0x2806831 && ignore.slot && parent.generation &&
        VehicleClip(w,parent,ignore,&hit,from,to,point,point,mask))
        ray.surface = parent;
    ray.fraction = hit.startsolid ? 0 : hit.fraction;
    if (!hit.startsolid && hit.fraction < 1)
        ray.surfaceType = ((unsigned)hit.surfaceFlags>>20)&31;
    memcpy(ray.normal,hit.normal,sizeof(ray.normal));
    return ray;
}
