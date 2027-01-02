/* Map-owned routes. Speeds are in mph, positions in world inches. */
#include "vehicle_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const SpField vehicleFields[] = {
    SP_FIELD(Vehicle,id,"slot+generation"), SP_FIELD(Vehicle,node,"slot+generation"),
    SP_FIELD(Vehicle,waitNode,"slot+generation"), SP_FIELD(Vehicle,junction,"slot+generation"),
    SP_FIELD(Vehicle,detour,"slot+generation"), SP_FIELD(Vehicle,speed,"f32"),
    SP_FIELD(Vehicle,cruise,"f32"), SP_FIELD(Vehicle,override,"f32"),
    SP_FIELD(Vehicle,rate,"f32"), SP_FIELD(Vehicle,waitSpeed,"f32"),
    SP_FIELD(Vehicle,look,"f32"), SP_FIELD(Vehicle,distance,"f32"),
    SP_FIELD(Vehicle,hull,"u32"), SP_FIELD(Vehicle,wheels,"u32"), SP_FIELD(Vehicle,tracked,"bool"),
    SP_FIELD(Vehicle,wreck,"bool"), SP_FIELD(Vehicle,burning,"bool"),
    SP_FIELD(Vehicle,burnTick,"u32"), SP_FIELD(Vehicle,fullHealth,"i32"),
    SP_FIELD(Vehicle,owner,"slot+generation"), SP_FIELD(Vehicle,label,"string160"),
    SP_FIELD(Vehicle,running,"bool"), SP_FIELD(Vehicle,blocked,"bool"),
    SP_FIELD(Vehicle,parkedBelowNode,"bool"),
    SP_FIELD(Vehicle,grounded,"bool"), SP_FIELD(Vehicle,compass,"bool"),
    SP_FIELD(Vehicle,silent,"bool"), SP_FIELD(Vehicle,joltTick,"u32"),
    SP_FIELD(Vehicle,impulse,"vec3"), {0}
};

static int Parameter(const SpRecord *r, const char *key, float *value)
{
    const char *s = SpRead(r,key);
    if (!s) return 1;
    char *end;
    *value = strtof(s,&end);
    return end != s && !*end && *value >= 0 && *value <= 10000;
}

Waypoint *FleetPoint(Fleet *f, SpId id)
{
    if (!SpResolve(f->world->host,id)) return NULL;
    Waypoint *p = f->points[id.slot];
    return p && p->id.generation == id.generation ? p : NULL;
}

/* Retain the joined field in existing journal fingerprints. The script
   supplies two distinct strings and either may itself contain spaces. */
void VehicleSetLabel(Vehicle *v, const char *name, const char *role)
{
    snprintf(v->label,sizeof(v->label),"%s %s",name,role);
    size_t n = strlen(name);
    v->nameLength = n < sizeof(v->label)-1 ? (unsigned)n : 0;
}

const char *VehicleRole(const Vehicle *v)
{
    if (!v->nameLength || v->nameLength >= sizeof(v->label)-1 ||
        v->label[v->nameLength] != ' ') return NULL;
    return v->label+v->nameLength+1;
}

Vehicle *FleetFind(Fleet *f, SpId id)
{
    if (!SpResolve(f->world->host,id)) return NULL;
    Vehicle *v = f->bySlot[id.slot];
    return v && v->id.generation == id.generation ? v : NULL;
}

Vehicle *FleetAdd(Fleet *f, SpId id)
{
    SpHost *h = f->world->host;
    if (!SpResolve(h,id)) return NULL;
    const SpRecord *r = f->world->records+id.slot;
    const char *type = SpRead(r,"vehicletype"), *cls = SpRead(r,"classname");
    if (!cls || strcmp(cls,"script_vehicle")) return NULL;
    Vehicle *v = f->bySlot[id.slot];
    if (!v) {
        v = SpAlloc(h,sizeof(*v));
        if (!v) return NULL;
        f->bySlot[id.slot] = v;
        f->slots[f->count++] = id.slot;
    }
    if (v->id.generation == id.generation) return v;
    static const VehicleDef fallback = {.maximum=15, .acceleration=10, .turn=90};
    const VehicleDef *def = &fallback;
    for (unsigned j = 0; type && j < f->numDefs; ++j)
        if (!strcasecmp(type,f->defs[j].name)) def = f->defs+j;
    *v = (Vehicle){.id=id, .def=def, .cruise=def->maximum, .rate=def->acceleration,
                   .override=-1, .waitSpeed=-1, .look=1};
    return Parameter(r,"speed",&v->cruise) && VehicleHealth(f,v) ? v : NULL;
}

int FleetInit(Fleet *f, SpWorld *w, SpLineTrace line, const VehicleDef *defs, unsigned count)
{
    SpHost *h = w->host;
    *f = (Fleet){.world=w, .line=line, .defs=defs, .numDefs=count};
    f->points = SpAlloc(h,h->capacity*sizeof(*f->points));
    f->bySlot = SpAlloc(h,h->capacity*sizeof(*f->bySlot));
    f->slots = SpAlloc(h,h->capacity*sizeof(*f->slots));
    if (!f->points || !f->bySlot || !f->slots) return 0;
    for (unsigned i = 1; i < h->count; ++i) {
        const SpRecord *r = w->records+i;
        const char *cls = SpRead(r,"classname");
        if (!cls) continue;
        SpPose *pose = &h->entities[i].pose;
        if (!strcmp(cls,"script_vehicle")) {
            if (!FleetAdd(f,pose->id)) return 0;
            continue;
        }
        int rotate = !strcmp(cls,"info_vehicle_node_rotate");
        if (!rotate && strcmp(cls,"info_vehicle_node")) continue;
        const char *origin = SpRead(r,"origin"), *name = SpRead(r,"targetname");
        float xyz[3];
        char extra;
        if (!origin || !name || !*name ||
            sscanf(origin,"%f %f %f %c",xyz,xyz+1,xyz+2,&extra) != 3) return 0;
        for (int j = 0; j < 3; ++j)
            if (!(fabsf(xyz[j]) <= 1e7f && isfinite(pose->angles[j]))) return 0;
        Waypoint *p = SpAlloc(h,sizeof(*p));
        if (!p) return 0;
        *p = (Waypoint){.id=pose->id, .speed=-1, .look=-1, .rotate=rotate};
        if (!Parameter(r,"speed",&p->speed) || !Parameter(r,"lookahead",&p->look)) return 0;
        f->points[i] = p;
        ++f->nodes;
    }
    /* The world's name chain also includes actors and script origins.
       A dangling or non-route destination is an explicit terminal. */
    for (unsigned i = 1; i < h->count; ++i) {
        Waypoint *p = f->points[i];
        if (!p || !SpRead(w->records+i,"target")) continue;
        for (SpId id = w->bodies[i].target; id.generation; id = w->bodies[id.slot].nextTarget) {
            Waypoint *next = FleetPoint(f,id);
            if (!next) continue;
            if (p->next.generation || id.slot == i) return 0;
            p->next = id;
            next->previous = p->id;
            ++next->incoming;
        }
        if (!p->next.generation) ++f->unresolved;
    }
    return 1;
}

/* At path attachment a walkable truck can still be tilted at its
   editor transform. Settle the chassis before getTagOrigin places the
   player. Keep the tag deck as a fallback for vehicles without a hull
   or a full set of ground contacts. */
static void SettleDeck(Fleet *f, Vehicle *v, SpPose *pose)
{
    SpBody *body = SpBodyFor(f->world,v->id);
    if (!body || !body->deck || !body->solid || !v->hull || !f->masked ||
        v->distance || v->owner.generation || strcmp(v->def->kind,"4_wheel")) return;
    static const char *const tags[] = {
        "tag_wheel_front_left", "tag_wheel_front_right", "tag_wheel_back_left", "tag_wheel_back_right"
    };
    float wheel[4][3];
    for (int i = 0; i < 4; ++i) {
        const float *tag = VehicleTag(f,v->id,tags[i]);
        if (!tag) return;
        float *p = wheel[i];
        LocalPoint(pose,tag,p);
        float high[] = {p[0],p[1],p[2]+64}, low[] = {p[0],p[1],p[2]-256};
        SpRayHit hit = f->masked(f->world,high,low,v->id,0x211);
        if (!(hit.fraction > 0 && hit.fraction < 1)) return;
        p[2] = high[2]-320*hit.fraction;
    }

    /* Fit the road slopes to the two lines between axle and side
       midpoints. The front left contact anchors the plane. */
    float along[3], side[3];
    for (int j = 0; j < 3; ++j) {
        along[j] = (wheel[0][j]-wheel[2][j]) + (wheel[1][j]-wheel[3][j]);
        side[j] = (wheel[0][j]-wheel[1][j]) + (wheel[2][j]-wheel[3][j]);
    }
    float area = along[0]*side[1]-along[1]*side[0];
    if (fabsf(area) < .001f) return;
    float dx = (along[2]*side[1]-along[1]*side[2])/area;
    float dy = (along[0]*side[2]-along[2]*side[0])/area;
    float height = wheel[0][2], travel = v->def->suspensionTravel;
    for (int i = 1; i < 4; ++i) {
        float z = wheel[i][2]+dx*(wheel[0][0]-wheel[i][0])+dy*(wheel[0][1]-wheel[i][1]);
        height = fmaxf(height,z-travel);
    }
    height += dx*(pose->origin[0]-wheel[0][0])+dy*(pose->origin[1]-wheel[0][1]);
    if (!isfinite(height)) return;
    float yaw = pose->angles[1]*(float)(M_PI/180);
    float forward = dx*cosf(yaw)+dy*sinf(yaw), left = dy*cosf(yaw)-dx*sinf(yaw);
    float pitch = -atanf(forward)*(float)(180/M_PI);
    /* Keep both float rounding points. Single-precision hypot and atan2
       can each disagree across hosts on the roll inherited by riders. */
    float run = (float)hypot(1,forward);
    float roll = (float)atan2(left,run)*(float)(180/M_PI);
    pose->origin[2] = height;
    pose->angles[0] = fmaxf(-60,fminf(60,pitch));
    pose->angles[2] = fmaxf(-60,fminf(60,roll));
    /* The collision brush includes the floor, below the seat tag. */
    body->deck = 0;
}

int RouteAttach(Fleet *f, Vehicle *v, SpId id)
{
    Waypoint *p = FleetPoint(f,id);
    if (!v || !p) return 0;
    /* The path script copies the first node into the vehicle origin.
       A parked tracked vehicle needs one physical origin for its tags,
       damage, seats and eventual wreck, even under a raised waypoint. */
    SpPose *pose = &f->world->host->entities[v->id.slot].pose;
    const SpPose *node = &f->world->host->entities[id.slot].pose;
    v->parkedBelowNode = 0;
    /* Incoming trucks start at path height. Landing craft use the
       waterline even when their first marker is above the hull. */
    if (!v->wakeHeight && pose->origin[2] < node->origin[2])
        SettleDeck(f,v,pose);
    if (!v->distance && !v->owner.generation && !v->grounded && f->line &&
        !strcmp(v->def->kind,"tank") && !memcmp(pose->origin,node->origin,sizeof(pose->origin))) {
        float offset = VehicleRoadOffset(f,v);
        if (offset < 0) {
            pose->origin[2] += offset;
            v->parkedBelowNode = 1;
        }
    }
    /* A crew can board at spawn height below the first marker.
       Starting the convoy must not spend any of its travel climbing
       that gap. Keep the parked height until startpath. */
    const char *ride = SpRead(f->world->records+v->id.slot,"script_vehicleride");
    if (ride && atoi(ride) && !v->distance && !v->owner.generation && !v->wakeHeight &&
        (!strcmp(v->def->kind,"tank") || !strcmp(v->def->kind,"4_wheel")) &&
        pose->origin[0] == node->origin[0] && pose->origin[1] == node->origin[1] &&
        pose->origin[2] < node->origin[2])
        v->parkedBelowNode = 1;
    v->node = id;
    v->waitNode = v->junction = v->detour = (SpId){0};
    v->speed = 0;
    v->running = v->blocked = 0;
    if (p->speed >= 0) v->cruise = p->speed;
    if (p->look >= 0) v->look = p->look;
    return 1;
}

float Approach(float value, float goal, float amount)
{
    return value < goal ? fminf(value+amount,goal) : fmaxf(value-amount,goal);
}

float TurnToward(float value, float goal, float amount)
{
    return value + Approach(0,remainderf(goal-value,360),amount);
}

static int Arrive(Fleet *f, Vehicle *v, Waypoint *p)
{
    SpHost *h = f->world->host;
    if (p->speed >= 0) v->cruise = p->speed;
    if (p->look >= 0) v->look = p->look;
    if (p->id.generation == v->waitNode.generation) {
        v->waitNode = (SpId){0};
        if (!SpEmit(h,v->id,"reached_wait_node")) return 0;
    }
    v->node = p->next;
    if (p->id.generation == v->junction.generation) {
        v->node = v->detour;
        v->junction = v->detour = (SpId){0};
    }
    if (v->node.generation) return 1;
    v->speed = 0;
    v->running = 0;
    return SpEmit(h,v->id,"reached_end_node");
}

/* A straight chord between road markers can clip a narrow post.
   Spend only the tangential part of this step, and only if both that
   motion and the onward line to the exact marker are clear. */
static float Slide(Fleet *f, Vehicle *v, const float *from, float *to,
                   const float *goal, const SpRayHit *hit)
{
    if (strcmp(v->def->kind,"4_wheel") || hit->surface.generation ||
        hit->fraction <= 0 || hit->normal[2] != 0) return 0;
    float x = hit->normal[1], y = -hit->normal[0];
    float along = (to[0]-from[0])*x+(to[1]-from[1])*y;
    float a[] = {from[0],from[1],from[2]+32};
    float b[] = {a[0]+x*along,a[1]+y*along,a[2]};
    float c[] = {goal[0],goal[1],goal[2]+32};
    if ((a[0] == b[0] && a[1] == b[1]) ||
        f->line(f->world,a,b,v->id).fraction < 1 ||
        f->line(f->world,b,c,v->id).fraction < 1) return 0;
    to[0] = b[0];
    to[1] = b[1];
    to[2] = from[2];
    return hypotf(b[0]-a[0],b[1]-a[1]);
}

static int Blocked(Fleet *f, Vehicle *v, const float *from, const float *to, SpRayHit *hit)
{
    /* Flight paths enter from beyond the playable map. A road chassis
       trace stops at the sky boundary. Hidden runner carriers also use
       the plane class to follow their scripted points through terrain. */
    if (!f->line || !strcmp(v->def->kind,"plane")) return 0;
    float a[3] = {from[0],from[1],from[2]+32}, b[3] = {to[0],to[1],to[2]+32};
    *hit = f->line(f->world,a,b,v->id);
    if (hit->fraction >= 1) return 0;
    if (strcmp(v->def->kind,"tank")) return 1;
    /* Keep route timing on the authored segment. Only retry a buried
       chassis on continuous ground, and still sweep for obstructions. */
    float start = VehicleRoadAt(f,v,from), end = VehicleRoadAt(f,v,to);
    if (fmaxf(start,end) < 31 || start <= 0 || end <= 0) return 1;
    a[2] += start;
    b[2] += end;
    if (fabsf(b[2]-a[2]) > hypotf(b[0]-a[0],b[1]-a[1])+1) return 1;
    return f->line(f->world,a,b,v->id).fraction < 1;
}

/* A road marker can be a bend's control point beyond the edge
   of the street. Where the incoming chord hits a wall, try the middle
   of a quadratic turn. Stops, junctions and waited positions stay exact. */
static void RoundTurn(Fleet *f, Vehicle *v, const Waypoint *p, float *goal)
{
    if (!f->line || p->incoming != 1 || p->speed == 0 ||
        p->id.generation == v->waitNode.generation || p->id.generation == v->junction.generation ||
        strcmp(v->def->kind,"4_wheel") || !FleetPoint(f,p->previous) || !FleetPoint(f,p->next)) return;
    SpEntity *e = f->world->host->entities;
    const float *prev = e[p->previous.slot].pose.origin, *next = e[p->next.slot].pose.origin;
    float a[] = {prev[0],prev[1],prev[2]+32}, b[] = {goal[0],goal[1],goal[2]+32};
    SpRayHit wall = f->line(f->world,a,b,v->id);
    if (wall.fraction <= 0 || wall.fraction >= 1 || wall.surface.generation || wall.normal[2] != 0) return;
    float c[] = {next[0],next[1],next[2]+32};
    /* For an ordinary waypoint, keep a narrow post on just one leg
       eligible for the shorter slide to the exact marker. */
    if (!p->rotate && f->line(f->world,c,b,v->id).fraction >= 1) return;
    float in = hypotf(a[0]-b[0],a[1]-b[1]), out = hypotf(c[0]-b[0],c[1]-b[1]);
    float lead = fminf(v->cruise*INCHES_PER_MPH*v->look,.5f*fminf(in,out));
    if (!(lead > 0)) return;
    for (int j = 0; j < 2; ++j)
        b[j] += .25f*lead*((a[j]-b[j])/in+(c[j]-b[j])/out);
    if (f->line(f->world,a,b,v->id).fraction < 1 || f->line(f->world,b,c,v->id).fraction < 1) {
        /* At a tight corner the short turn can still be inside the
           wall. Test the midpoint using the full adjacent segments. */
        for (int j = 0; j < 2; ++j) b[j] = .25f*(a[j]+2*goal[j]+c[j]);
        if (f->line(f->world,a,b,v->id).fraction < 1 || f->line(f->world,b,c,v->id).fraction < 1) return;
    }
    goal[0] = b[0];
    goal[1] = b[1];
}

/* Only the route integrator needs the height of the authored marker.
   Publish the hull itself for script origins, tags, sound and damage,
   including the tick on which a script replaces it with a wreck. */
void VehiclePlace(Fleet *f, Vehicle *v)
{
    if (!v || !v->wakeHeight || v->wreck || !f->line) return;
    SpPose *pose = &f->world->host->entities[v->id.slot].pose;
    v->routeHeight = pose->origin[2];
    pose->origin[2] += VehicleRoadOffset(f,v);
}

int RouteStep(Fleet *f, Vehicle *v)
{
    SpHost *h = f->world->host;
    SpEntity *e = SpResolve(h,v->id);
    if (!e || v->wreck) return 1;
    float course[3], *o = e->pose.origin;
    int floating = v->wakeHeight && f->line;
    if (floating) {
        /* A ramp can move or disappear underneath a stationary hull. */
        memcpy(course,o,sizeof(course));
        course[2] = v->routeHeight;
        o[2] = course[2]+VehicleRoadAt(f,v,course);
        o = course;
    }
    if (!v->running || v->tracked) return 1;
    float goal = v->override >= 0 ? v->override : v->cruise;
    /* A slower waypoint is a speed to reach at the marker. Starting
       to brake only after crossing can carry a vehicle through the
       next wait node at several times the requested speed. Bound the
       approach by v^2 = end^2 + 2*a*d, in mph and seconds. */
    Waypoint *marker = FleetPoint(f,v->node);
    if (v->override < 0 && v->rate > 0 && marker && marker->speed > 0 && marker->speed < goal) {
        const float *to = h->entities[marker->id.slot].pose.origin;
        const float *from = o;
        float length = hypotf(hypotf(to[0]-from[0],to[1]-from[1]),to[2]-from[2]);
        /* Reserve this tick's travel at the new speed before braking
           over the remaining distance. Never drop below the marker. */
        float step = v->rate*STEP_SECONDS;
        float limit = sqrtf(marker->speed*marker->speed + 2*v->rate*length/INCHES_PER_MPH + step*step)-step;
        goal = fminf(goal,fmaxf(marker->speed,limit));
    }
    if (v->wheels) goal *= .5f;
    float old = v->speed;
    v->speed = v->rate ? Approach(old,goal,v->rate*STEP_SECONDS) : goal;
    float budget = v->speed*STEP_SECONDS*INCHES_PER_MPH;
    /* Preserve unused distance through short links. A coincident cycle
       cannot consume an unlimited number of nodes or events in a tick. */
    for (unsigned k = 0; v->running; ++k) {
        Waypoint *p = FleetPoint(f,v->node);
        if (!p || k > f->nodes) {
            v->running = 0;
            v->speed = 0;
            return SpEmit(h,v->id,"path_blocked");
        }
        SpPose waypoint = h->entities[p->id.slot].pose;
        RoundTurn(f,v,p,waypoint.origin);
        const SpPose *dest = &waypoint;
        float delta[3], to[3];
        /* Start the authored route at this waypoint. Suspension then
           follows the road, without charging for a vertical journey. */
        if (v->parkedBelowNode) {
            if (o[0] == dest->origin[0] && o[1] == dest->origin[1])
                o[2] = dest->origin[2];
            v->parkedBelowNode = 0;
        }
        for (int j = 0; j < 3; ++j) delta[j] = dest->origin[j]-o[j];
        float horizontal = hypotf(delta[0],delta[1]), length = hypotf(horizontal,delta[2]);
        if (!isfinite(length)) return 0;
        if (length > 0) {
            if (budget <= 0) break;
            float travel = fminf(budget,length);
            for (int j = 0; j < 3; ++j)
                to[j] = travel == length ? dest->origin[j] : o[j]+delta[j]*(travel/length);
            SpRayHit hit;
            int slide = Blocked(f,v,o,to,&hit);
            if (slide) {
                travel = Slide(f,v,o,to,dest->origin,&hit);
                if (!travel) {
                    v->speed = 0;
                    if (!v->blocked && !SpEmit(h,v->id,"path_blocked")) return 0;
                    v->blocked = 1;
                    break;
                }
                delta[0] = to[0]-o[0];
                delta[1] = to[1]-o[1];
            }
            v->blocked = 0;
            float turn = v->def->turn ? v->def->turn : 360;
            float step = turn*STEP_SECONDS*(travel/(v->speed*STEP_SECONDS*INCHES_PER_MPH));
            /* Lead into the outgoing bearing over the node's lookahead
               interval, while still crossing the exact notification point. */
            /* Round the double result to float once. Host atan2f routines
               can disagree by one ULP on a moving passenger's bearing. */
            float yaw = (float)atan2((double)delta[1],(double)delta[0])*(float)(180/M_PI);
            float lead = v->speed*INCHES_PER_MPH*v->look;
            SpId outgoing = p->id.generation == v->junction.generation ? v->detour : p->next;
            if (horizontal > 0 && length < lead && FleetPoint(f,outgoing)) {
                const float *next = h->entities[outgoing.slot].pose.origin;
                float dx = next[0]-dest->origin[0], dy = next[1]-dest->origin[1];
                if (dx || dy) {
                    float bearing = (float)atan2((double)dy,(double)dx)*(float)(180/M_PI);
                    yaw += remainderf(bearing-yaw,360)*.5f*(1-length/lead);
                }
            }
            float *a = e->pose.angles;
            if (p->rotate) {
                for (int j = 0; j < 3; ++j) a[j] = TurnToward(a[j],dest->angles[j],step);
            } else if (horizontal > 0) {
                a[1] = TurnToward(a[1],yaw,step);
            }
            float hull[3], *end = to;
            if (floating) {
                memcpy(hull,to,sizeof(hull));
                hull[2] += VehicleRoadAt(f,v,to);
                end = hull;
            }
            if (f->contacts && !f->contacts(f->world,v->id,v->hull,e->pose.origin,end)) return 0;
            memcpy(e->pose.origin,end,sizeof(to));
            if (floating) {
                memcpy(course,to,sizeof(course));
                v->routeHeight = course[2];
            }
            v->distance += travel;
            if (!p->rotate && horizontal > 0) VehicleRouteSlope(f,v,&e->pose);
            budget -= travel;
            if (slide || travel < length) break;
        }
        if (!Arrive(f,v,p)) return 0;
        if (v->cruise == 0 && v->override < 0) {
            v->speed = 0;
            break;
        }
    }
    if (v->waitSpeed >= 0 && (old-v->waitSpeed)*(v->speed-v->waitSpeed) <= 0) {
        v->waitSpeed = -1;
        if (!SpEmit(h,v->id,"reached_wait_speed")) return 0;
    }
    return 1;
}
