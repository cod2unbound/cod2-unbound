/* Prefer the map's inline collision model. Some vehicles have none.
   Sweep a conservative hull there, expanded by the moving box. */
#include "probe.h"
#include "nav.h"
#include "collision.h"
#include "vehicle.h"

extern clipMap_t cm;
extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                  const float *, clipHandle_t, int, const float *, const float *);

static int Fits(SpWorld *w, const float *at, const float *mins, const float *maxs, int mask)
{
    trace_t hit = {.fraction=1};
    SpTrace(w,&hit,at,at,mins,maxs,mask);
    return !hit.startsolid && !hit.allsolid;
}

/* G_TryPushingEntity probes the four corners at each height when a
   mover nudges a character into uneven ground. For a 15-unit radius
   the only four-unit steps below half the radius are 0 and 4. */
static int PushDestination(SpWorld *w, float *to, const float *mins, const float *maxs, int mask)
{
    if (Fits(w,to,mins,maxs,mask)) return 1;
    static const int heights[] = {0,-4,4};
    for (int i = 0; i < 3; ++i)
        for (int x = -4; x <= 4; x += 8)
            for (int y = -4; y <= 4; y += 8) {
                vec3_t at = {to[0]+x,to[1]+y,to[2]+heights[i]};
                if (!Fits(w,at,mins,maxs,mask)) continue;
                memcpy(to,at,sizeof(at));
                return 1;
            }
    return 0;
}

/* Return zero for a miss, one for displacement, or -1 for a crush.
   Never move a character on the strength of the coarse bounds alone. */
int VehiclePush(SpWorld *w, unsigned hull, const SpPose *old, const SpPose *next,
                SpPose *body, int height)
{
    if (!hull || hull >= (unsigned)cm.numSubModels) return 0;
    float *p = body->origin;
    const vec3_t mins = {-15,-15,0}, maxs = {15,15,height};
    trace_t hit = {.fraction=1};
    CM_TransformedBoxTrace(&hit,p,p,mins,maxs,hull,-1,next->origin,next->angles);
    if (!hit.startsolid && !hit.allsolid) return 0;

    float x = p[0]-old->origin[0], y = p[1]-old->origin[1];
    float turn = remainderf(next->angles[1]-old->angles[1],360);
    float angle = turn*(M_PI/180), c = cosf(angle), s = sinf(angle);
    vec3_t to = {next->origin[0]+c*x-s*y,next->origin[1]+s*x+c*y,
                 p[2]+next->origin[2]-old->origin[2]};
    int mask = body->id.slot ? NAV_SOLDIER_MASK : NAV_PLAYER_MASK;
    if (!PushDestination(w,to,mins,maxs,mask)) return -1;
    if (!body->id.slot) {
        SpClock *state = &w->host->state;
        for (int i = 0; i < 3; ++i) state->eye[i] += to[i]-p[i];
        state->viewAngles[1] += turn;
        state->player.yaw += angle;
    }
    memcpy(p,to,sizeof(to));
    body->angles[1] += turn;
    return 1;
}

/* A moving tank can become a solid wreck around the player. A single
   walking step is too short to get out, so an allsolid result would
   trap the player forever. Allow ground checks and steps away from
   the hull centre only while already embedded. Keep point traces,
   incoming sweeps and the results of all other colliders intact. */
static int LeavingWreck(const SpPose *pose, const float *from, const float *to,
                        const float *mins, const float *maxs, int mask)
{
    const int playerClip = 0x10000;
    if (!(mask & playerClip) || maxs[0] <= mins[0] || maxs[1] <= mins[1]) return 0;
    return (from[0]-pose->origin[0])*(to[0]-from[0]) +
           (from[1]-pose->origin[1])*(to[1]-from[1]) >= 0;
}

int VehicleClip(SpWorld *w, SpId id, SpId ignore, trace_t *hit, const float *from,
                const float *to, const float *mins, const float *maxs, int mask)
{
    SpVehicleView view;
    if (ignore.generation == id.generation || !(mask & 1)) return 0;
    /* A mounted gunner can be behind the vehicle's collision brush.
       Never block the gunner's own ray, or give a moving vehicle the
       estimated solid box used for wrecks. */
    int incoming = ignore.slot && id.generation == w->host->entities[0].parent.generation &&
                   !mins[0] && !mins[1] && !mins[2] && !maxs[0] && !maxs[1] && !maxs[2] &&
                   SpPlayerAtGun(w);
    SpBody *body = SpBodyFor(w,id);
    if (!body) return 0;
    SpPose chassis;
    SpPose *pose = &w->host->entities[id.slot].pose;
    if (!body->dead && !incoming) {
        /* Suspension probes and weapon rays are point traces. A seated
           player's view should not affect a soldier's walking sweep. */
        if (!body->solid || !(body->contents & mask) || !(mask & 0x30000) ||
            maxs[0] <= mins[0] || maxs[1] <= mins[1] ||
            ((mask & 0x10000) && SpResolve(w->host,w->host->entities[0].parent))) return 0;
        view = (SpVehicleView){.hull=SpVehicleHull(w,id,NULL)};
        if (!view.hull || view.hull >= (unsigned)cm.numSubModels) return 0;
        /* Road height requires a scene trace. Reject distant sweeps
           in the horizontal plane before sampling the road. */
        if (cm.cmodels) {
            cmodel_t *m = cm.cmodels+view.hull;
            float radius = 0;
            for (int i = 0; i < 3; ++i)
                radius += fmaxf(fabsf(m->mins[i]),fabsf(m->maxs[i]));
            for (int i = 0; i < 2; ++i)
                if (fmaxf(from[i],to[i])+maxs[i]+1 < pose->origin[i]-radius ||
                    fminf(from[i],to[i])+mins[i]-1 > pose->origin[i]+radius) return 0;
        }
        SpVehicleHull(w,id,&chassis);
        pose = &chassis;
    } else {
        if (!SpVehicleViewFor(w,id,&view) || (!view.wreck && !incoming)) return 0;
        if (incoming && !view.wreck && SpVehicleHull(w,id,&chassis))
            pose = &chassis;
    }
    float old = hit->fraction;
    if (view.hull && view.hull < (unsigned)cm.numSubModels) {
        trace_t next = *hit;
        /* A dedicated script_vehicle_collmap can consist entirely of
           clip brushes outside the world bullet mask. Query just that
           inline model, as for vehicle contact volumes. */
        CM_TransformedBoxTrace(&next,from,to,mins,maxs,view.hull,view.wreck ? mask : -1,
                               pose->origin,pose->angles);
        if (view.wreck && next.allsolid && LeavingWreck(pose,from,to,mins,maxs,mask)) return 0;
        *hit = next;
        return hit->fraction < old;
    }
    if (!view.wreck) return 0;
    const float lower[3] = {-70,-70,0}, upper[3] = {70,70,70};
    float start = -INFINITY, end = INFINITY;
    int side = -1;
    for (int j = 0; j < 3; ++j) {
        float a = lower[j]+pose->origin[j]-maxs[j]-from[j];
        float b = upper[j]+pose->origin[j]-mins[j]-from[j];
        float d = to[j]-from[j];
        if (!d) {
            if (a > 0 || b < 0) return 0;
            continue;
        }
        float enter = fminf(a/d,b/d);
        if (enter > start) {
            start = enter;
            side = j;
        }
        end = fminf(end,fmaxf(a/d,b/d));
    }
    if (start > end || end <= 0 || start >= old) return 0;
    if (start < 0) {
        if (end >= 1 && LeavingWreck(pose,from,to,mins,maxs,mask)) return 0;
        hit->startsolid = 1;
        hit->allsolid |= end >= 1;
        if (end < 1) return 0;
    }
    hit->fraction = fmaxf(0,start);
    hit->contents = 1;
    memset(hit->normal,0,sizeof(hit->normal));
    if (side >= 0) hit->normal[side] = to[side] > from[side] ? -1 : 1;
    return 1;
}
