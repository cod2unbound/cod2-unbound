/* A human-input probe. Read the mission's compass and the audited graph,
   feed ordinary controls to Pmove, and observe script-owned progress. */
#include "probe.h"
#include "actor_vm.h"
#include "calls_sound.h"
#include "collision.h"
#include "player.h"
#include "calls_flight.h"
#include "save_state.h"
#include "vehicle.h"

extern void BG_RegisterDvars(void);
extern int CallsLoadMantles(void);
typedef struct {
    SpMission *m;
    SpPlayer player;
    Nav *g;
    int first, node, from, goal;
    unsigned began, stuck, triggers, edges;
    int lastGoal, avoid, post;
    unsigned planTick, progressTick, duckUntil;
    int duck, recover;
    float planned[3], progress[3];
    float prompt[3], retreat[3];
    unsigned retreatUntil, detourTick, detours;
    SpId useTarget;
    unsigned viaCount, viaIndex;
    struct { unsigned slot, buttons; const float *point; } via[64];
    float distance, closest;
    const char *reason;
} Walker;

typedef struct {
    char name[48];
    float speed, fuse, parallel[23], perpendicular[23];
    int burst, damage;
} ThrowDef;
static ThrowDef definitions[SP_WEAPONS];
static unsigned throwCount;
static Walker *active;
static SpProjectile projectiles[SP_PROJECTILES];

static int LoadThrows(void)
{
    if (scanf("%u",&throwCount) != 1 || throwCount >= SP_WEAPONS) return 0;
    for (unsigned i = 0; i < throwCount; ++i) {
        ThrowDef *d = definitions+i;
        if (scanf("%47s%f%f%d%d",d->name,&d->speed,&d->fuse,&d->burst,&d->damage) != 5 ||
            !(d->speed > 0 && d->speed <= 100000 && d->fuse >= 0 && d->fuse < 3600)) return 0;
        for (int j = 0; j < 46; ++j) {
            float *v = j < 23 ? d->parallel+j : d->perpendicular+(j-23);
            if (scanf("%f",v) != 1 || !isfinite(*v) || fabsf(*v) > 4) return 0;
        }
    }
    return getchar() == '\n';
}

static const ThrowDef *Definition(int index)
{
    const char *name = active->m->inventory.items[index].name;
    for (unsigned i = 0; i < throwCount; ++i)
        if (!strcmp(definitions[i].name,name)) return definitions+i;
    return NULL;
}

static int Throw(int index, const float *from, const float *to, float fuse)
{
    const ThrowDef *d = Definition(index);
    return d && CallsLaunch(active->m,index,from,to,fuse,d->speed,d->fuse,active->player.ps.gravity);
}

static int ThrowProfile(int index, float *speed, float *fuse, int *gravity)
{
    const ThrowDef *d = Definition(index);
    if (!d) return 0;
    *speed = d->speed;
    *fuse = d->fuse;
    *gravity = active->player.ps.gravity;
    return 1;
}

static int Flights(SpHost *h)
{
    for (int i = 0; i < SP_PROJECTILES; ++i) {
        SpProjectile *g = projectiles+i;
        if (!g->index) continue;
        const ThrowDef *d = Definition(g->index);
        if (!d) return 0;
        if (h->state.tick >= g->until) {
            if (d->burst && !SpEmit(h,h->entities[0].pose.id,"grenade_exploded")) return 0;
            g->index = 0;
        } else {
            memcpy(active->m->flight[i].from,g->origin,sizeof(g->origin));
            active->m->flight[i].damage = d->damage;
            CallsAdvanceFlight(&active->player,g,i,d->parallel,d->perpendicular);
        }
    }
    return 1;
}

static int VisibleGoal(const SpObjective *o)
{
    return !strcmp(o->state,"active") || !strcmp(o->state,"current");
}

static int Objective(SpPresentation *ui)
{
    if (ui->current >= 0 && VisibleGoal(ui->objectives+ui->current)) return ui->current;
    for (int i = 0; i < SP_OBJECTIVES; ++i)
        if (VisibleGoal(ui->objectives+i)) return i;
    return -1;
}

static const float *Target(Walker *w, const SpObjective *o)
{
    SpHost *h = w->m->world->host;
    const float *p = h->entities[0].pose.origin;
    SpEntity *e = SpResolve(h,o->entity);
    const float *best = e ? e->pose.origin : o->positioned && !o->entity.generation ? o->location : NULL;
    /* The lead tank is updated every tick. The original waypoint stays
       on the compass after the formation has left it. */
    if (SpResolve(h,w->m->world->vehicle) && strstr(o->text,"FOLLOW_TANK") &&
        (o->markers & 1)) return o->points[0];
    for (int i = 0; i < 32; ++i)
        if ((o->markers & (1u<<i)) && (!best || NavDistance2(p,best) > NavDistance2(p,o->points[i])))
            best = o->points[i];
    return best;
}

static int Near(const float *a, const float *b, float radius)
{
    return hypotf(a[0]-b[0],a[1]-b[1]) < radius && fabsf(a[2]-b[2]) < 88;
}

/* Compass points need not be in the graph. Start from links the player
   can actually join, and select the reachable end nearest the marker.
   Use the audited edge costs for the route between those two nodes. */
static void Plan(Walker *w, NavAgent a, const float *p, const float *dest)
{
    Nav *g = w->g;
    int queue[8192], root[8192];
    unsigned tail = 0;
    w->node = w->from = w->goal = -1;
    if (g->count > 8192) return;
    w->planTick = g->world->host->state.tick;
    memcpy(w->planned,dest,sizeof(w->planned));
    for (unsigned i = 0; i < g->count; ++i) {
        const float *q = g->nodes[i].pos;
        root[i] = -1;
        if (NavDistance2(p,q) > 256*256 || fabsf(p[2]-q[2]) > 104 ||
            !NavAllowed(g,i,a) || !NavSafeSegment(g,p,q,a.team) ||
            (!Near(p,q,24) && g->trace(g->context,p,q,NAV_STAND))) continue;
        root[i] = i;
        queue[tail++] = i;
    }
    float best = 1e30f;
    for (unsigned k = 0; k < tail; ++k) {
        int i = queue[k];
        NavNode *n = g->nodes+i;
        float d = NavDistance2(n->pos,dest);
        if (d < best) {
            best = d;
            w->node = root[i];
            w->goal = i;
        }
        for (unsigned j = 0; j < n->count; ++j) {
            unsigned next = g->links[n->first+j].to;
            if (root[next] >= 0 || !NavOpen(g,i,next,a)) continue;
            root[next] = root[i];
            queue[tail++] = next;
        }
    }
}

/* Probe a short section of the route at player height, allowing a
   normal step. Let Pmove decide whether the requested posture works. */
static int Ahead(Walker *w, const float *p, float yaw, float low, float high)
{
    float angle = yaw*((float)M_PI/180);
    vec3_t to = {p[0]+32*cosf(angle),p[1]+32*sinf(angle),p[2]};
    vec3_t mins = {-15,-15,low}, maxs = {15,15,high};
    trace_t hit = {0};
    SpId id = SpTrace(w->m->world,&hit,p,to,mins,maxs,0x02810011);
    if (!hit.startsolid && !hit.allsolid && hit.fraction == 1) return 0;
    return id.generation ? 2 : 1;
}

static void Steer(Walker *w, const float *dest)
{
    SpHost *h = w->m->world->host;
    SpInput *in = &w->player.input;
    const float *p = h->entities[0].pose.origin;
    Nav *g = w->g;
    NavAgent a = {h->entities[0].pose.id,NAV_ALLY,NAV_ANY,-1};
    float d = sqrtf(NavDistance2(p,dest));
    if (getenv("COD2_CAMPAIGN_WALK") && h->state.tick%20 == 0)
        fprintf(stderr,"walk %u %.0f %.0f %.0f -> %.0f %.0f %.0f node %d goal %d stuck %u\n",
                h->state.tick,p[0],p[1],p[2],dest[0],dest[1],dest[2],w->node,w->goal,w->stuck);
    SpEntity *vehicle = SpResolve(h,w->m->world->vehicle);
    unsigned tick = h->state.tick;
    w->reason = vehicle ? "driving" : "approach";
    const float *to = dest;
    if (!vehicle && d > 64 && g->count && g->trace(g->context,p,dest,NAV_STAND)) {
        if (NavDistance2(p,w->progress) > 48*48) {
            memcpy(w->progress,p,sizeof(w->progress));
            w->progressTick = tick;
        }
        int stalled = tick-w->progressTick > 48;
        if (stalled) {
            w->avoid = w->node;
            w->progressTick = tick;
        }
        a.avoid = w->avoid;
        if (!w->planTick || stalled || NavDistance2(w->planned,dest) > 128*128 ||
            (w->node >= 0 && !NavAllowed(g,w->node,a)) ||
            (w->node < 0 && tick-w->planTick >= 20)) Plan(w,a,p,dest);
        for (int k = 0; k < 8 && w->node >= 0 && Near(p,g->nodes[w->node].pos,28); ++k) {
            if (w->node == w->goal) { w->node = -1; break; }
            int next = NavNext(g,w->node,w->goal,a,NULL);
            if (next < 0 || !NavOpen(g,w->node,next,a)) { w->node = -1; break; }
            w->from = w->node;
            w->node = next;
            ++w->edges;
        }
        if (w->node < 0) w->reason = "off-path";
        else {
            to = g->nodes[w->node].pos;
            w->reason = "following-path";
            const NavLink *edge = NavEdge(g,w->from,w->node);
            if (edge && edge->stances && !(edge->stances & NAV_STAND))
                in->buttons |= edge->stances & NAV_CROUCH ? 0x200 : 0x100;
            if (edge && edge->wallHop && h->state.grounded) in->buttons |= 0x400;
            if (edge && edge->ladder) in->pitch = to[2] > p[2] ? -55 : 55;
        }
    } else w->planTick = 0;
    float dx = to[0]-p[0], dy = to[1]-p[1];
    float angle = atan2f(dy,dx)*(180/M_PI);
    if (vehicle) {
        float turn = remainderf(angle-vehicle->pose.angles[1],360);
        in->right = turn < -5 ? 127 : turn > 5 ? -127 : 0;
    }
    in->yaw = angle;
    if (d < 80 && !vehicle && !SpResolve(h,h->entities[0].parent))
        in->use = h->state.tick%10 == 0;
    if (hypotf(dest[0]-p[0],dest[1]-p[1]) < 22 && fabsf(dest[2]-p[2]) < 80) {
        w->reason = "at-marker";
        return;
    }
    in->forward = vehicle && fabsf(remainderf(angle-vehicle->pose.angles[1],360)) > 40 ? 0 : 127;
    if (vehicle) {
        /* Back clear of the obstacle before turning the long hull. Try
           the other side on the next failed approach. */
        if (!w->detourTick && w->stuck >= 14) {
            w->detourTick = tick;
            ++w->detours;
        }
        if (w->detourTick) {
            unsigned age = tick-w->detourTick;
            if (age < 22) {
                in->forward = -127;
                in->right = 0;
            } else if (age < 22+24) {
                in->forward = 0;
                in->right = (w->detours&1) ? 127 : -127;
            } else if (age < 22+24+42) {
                in->forward = 127;
                in->right = 0;
            } else w->detourTick = 0;
        }
    }
    if (w->stuck >= 12 && !vehicle) {
        w->reason = "obstructed";
        in->right = (tick/16)%2 ? 90 : -90;
        if (w->recover && w->stuck%12 == 0 && !SpResolve(h,h->entities[0].parent) &&
            Ahead(w,p,angle,18,70)) {
            if (!Ahead(w,p,angle,18,50) || !Ahead(w,p,angle,18,30)) {
                w->duck = !Ahead(w,p,angle,18,50) ? 0x200 : 0x100;
                w->duckUntil = tick+40;
            } else if (h->state.grounded && !Ahead(w,p,angle,39,109)) {
                in->buttons |= 0x400;
            }
        }
    }
    if (tick < w->duckUntil && !(in->buttons & 0x400)) {
        in->buttons = (in->buttons & ~0x300) | w->duck;
        in->right = 0;
    }
}

/* A hold marker can be inside the starting bunker. Once there, look
   for an allied cover position on the perimeter, using the same audited
   graph and collision tests as the approach. Never synthesize a touch. */
static const float *Defend(Walker *w, const float *dest)
{
    const char *text = w->m->display.objectives[w->first].text;
    SpHost *h = w->m->world->host;
    const float *p = h->entities[0].pose.origin;
    if (!strstr(text,"_HOLD_") || SpResolve(h,w->m->world->vehicle)) return dest;
    if (w->post < 0 && Near(p,dest,48)) {
        NavAgent a = {h->entities[0].pose.id,NAV_ALLY,NAV_ANY,-1};
        float best = 768*768;
        for (unsigned i = 0; i < w->g->count; ++i) {
            NavNode *n = w->g->nodes+i;
            float d = NavDistance2(n->pos,dest);
            if (!n->cover || d < 256*256 || d >= best || !NavAllowed(w->g,i,a)) continue;
            best = d;
            w->post = i;
        }
        if (w->post >= 0) printf("walk-post %u %d\n",h->state.tick,w->post);
    }
    return w->post >= 0 ? w->g->nodes[w->post].pos : dest;
}

/* Look for a live planting prompt near the objective. Its brush can
   be offset from the compass and from the model's rotation pivot. */
static const float *ApproachUse(Walker *w, const float *dest)
{
    extern clipMap_t cm;
    extern void AnglesToAxis(const float *, vec3_t *);
    SpWorld *world = w->m->world;
    SpHost *h = world->host;
    const float *p = h->entities[0].pose.origin;
    if (h->state.tick < w->retreatUntil) return w->retreat;
    w->useTarget = (SpId){0};
    if (SpResolve(h,h->entities[0].parent) || NavDistance2(p,dest) > 512*512) return dest;
    float best = 384*384;
    for (unsigned i = 1; i < h->count; ++i) {
        SpBody *b = world->bodies+i;
        if (b->trigger != SP_USE || b->dead || b->fired || !SpResolve(h,b->id) ||
            !b->brush || b->brush >= (unsigned)cm.numSubModels) continue;
        const char *hint = SpRead(world->records+i,"hintstring");
        if (!hint || !strstr(hint,"PLANTEXPLOSIVES")) continue;
        SpPose *pose = &h->entities[i].pose;
        cmodel_t *m = cm.cmodels+b->brush;
        vec3_t axis[3], center;
        AnglesToAxis(pose->angles,axis);
        for (int j = 0; j < 3; ++j) {
            center[j] = pose->origin[j];
            for (int k = 0; k < 3; ++k)
                center[j] += axis[k][j]*(m->mins[k]+m->maxs[k])*.5f;
        }
        float d = NavDistance2(p,center);
        if (d >= best || NavDistance2(center,dest) > 384*384) continue;
        best = d;
        w->useTarget = b->id;
        memcpy(w->prompt,center,sizeof(center));
    }
    return w->useTarget.generation ? w->prompt : dest;
}

static void Plant(Walker *w)
{
    SpWorld *world = w->m->world;
    SpHost *h = world->host;
    SpBody *b = SpBodyFor(world,w->useTarget);
    const float *p = h->entities[0].pose.origin;
    if (!b || h->state.tick < w->retreatUntil) return;
    SpInput *in = &w->player.input;
    in->use = 0;
    if (!b->inside) {
        if (Near(p,w->prompt,28)) in->forward = 127;
        return;
    }
    in->forward = in->right = 0;
    in->use = !world->using;
}

static void Withdraw(Walker *w)
{
    SpHost *h = w->m->world->host;
    const float *p = h->entities[0].pose.origin;
    float dx = p[0]-w->prompt[0], dy = p[1]-w->prompt[1];
    float d = fmaxf(hypotf(dx,dy),1);
    w->retreat[0] = p[0]+216*dx/d;
    w->retreat[1] = p[1]+216*dy/d;
    w->retreat[2] = p[2];
    w->retreatUntil = h->state.tick+140;
    w->useTarget = (SpId){0};
}

/* Optional approach through named map slots. The target must belong to
   the audited graph. Only controls cross the boundary into the world. */
static int ApproachNodes(Walker *w)
{
    SpHost *h = w->m->world->host;
    const float *p = h->entities[0].pose.origin;
    while (w->viaIndex < w->viaCount) {
        const float *q = w->via[w->viaIndex].point;
        if (Near(p,q,14)) {
            printf("walk-via %u %u\n",h->state.tick,w->via[w->viaIndex].slot);
            ++w->viaIndex;
            continue;
        }
        SpInput *in = &w->player.input;
        if (!w->via[w->viaIndex].buttons && !Near(p,q,64)) {
            Steer(w,q);
            return 1;
        }
        in->yaw = atan2f(q[1]-p[1],q[0]-p[0])*(180/M_PI);
        in->buttons = w->via[w->viaIndex].buttons;
        in->forward = 127;
        w->reason = w->stuck >= 12 ? "obstructed" : "via-node";
        return 1;
    }
    return 0;
}

static int Move(SpHost *h)
{
    Walker *w = h->context;
    SpMission *m = w->m;
    SpInput *in = &w->player.input;
    in->pitch = 0;
    in->forward = in->right = in->buttons = in->use = 0;
    if (!CallsSoundStep(m)) return 0;
    SpPresentation *ui = &m->display;
    int index = Objective(ui);
    if (index >= 0 && index != w->lastGoal) {
        printf("walk-focus %u %d %s\n",h->state.tick,index,ui->objectives[index].text);
        w->lastGoal = index;
    }
    if (index >= 0 && w->first < 0) {
        w->first = index;
        w->began = h->state.tick;
        printf("walk-goal %u %d %s\n",w->began,index,ui->objectives[index].text);
    }
    const float *dest = w->first >= 0 ? Target(w,ui->objectives+w->first) : NULL;
    if (dest && w->closest == 1e9f)
        printf("walk-target %u %.1f %.1f %.1f\n",h->state.tick,dest[0],dest[1],dest[2]);
    if (m->inventory.frozen) w->reason = "controls-locked";
    else if (*ui->menu) w->reason = "menu";
    else if (dest) {
        w->closest = fminf(w->closest,sqrtf(NavDistance2(h->entities[0].pose.origin,dest)));
        if (!ApproachNodes(w)) {
            Steer(w,ApproachUse(w,Defend(w,dest)));
            if (w->useTarget.generation) Plant(w);
        }
        if (w->post >= 0 && !strcmp(w->reason,"at-marker")) w->reason = "at-cover";
    }
    else w->reason = index < 0 ? "no-objective" : "no-marker";
    m->inventory.buttons = in->buttons;
    m->inventory.use = in->use;
    SpVehicleInput(in->forward,in->right,in->buttons&1,in->use,in->pitch,in->yaw);
    float old[3];
    memcpy(old,h->entities[0].pose.origin,sizeof(old));
    if (!SpPlayerStep(&w->player) || !Flights(h)) return 0;
    for (unsigned i = 0; i < h->pending; ++i) {
        if (strcmp(h->queue[i].name,"trigger")) continue;
        SpBody *b = SpBodyFor(m->world,h->queue[i].source);
        if (b && b->trigger && b->trigger != SP_DAMAGE) {
            ++w->triggers;
            if (b->id.generation == w->useTarget.generation) Withdraw(w);
            const char *name = SpRead(m->world->records+b->id.slot,"targetname");
            printf("walk-trigger %u %u %s\n",h->state.tick,b->id.slot,name ? name : "-");
        }
    }
    if (!SpMissionTick(h)) return 0;
    float moved = sqrtf(NavDistance2(old,h->entities[0].pose.origin));
    w->distance += moved;
    w->stuck = in->forward && moved < .5f ? w->stuck+1 : 0;
    return 1;
}

int CallsWalk(const void *map, size_t length, const char *script)
{
    unsigned ticks;
    int recover = 0;
    char line[64];
    unsigned count = 0, slots[64], stances[64];
    if (!fgets(line,sizeof(line),stdin) || sscanf(line,"walk %u %d %u",&ticks,&recover,&count) < 1 ||
        !ticks || ticks > 72000 || count > 64) return 2;
    for (unsigned i = 0; i < count; ++i)
        if (!fgets(line,sizeof(line),stdin) || sscanf(line,"via %u %u",slots+i,stances+i) != 2 ||
            !slots[i] || slots[i] > 65535 || stances[i] > 2) return 2;
    if (!CallsLoadMantles() || !LoadThrows() || !SpCampaignActors(map,length,NavCollision)) return 2;
    if (!SpConfigureSave(1,NULL)) return 2;
    SpSetLineTrace(SpLine);
    SpSetMaskedLine(SpLineMask);
    Walker w = {.m=SpMissionStart(script),.first=-1,.post=-1,.avoid=-1,.lastGoal=-1,.node=-1,.goal=-1,.from=-1,.closest=1e9f};
    if (!w.m) return 2;
    w.recover = recover;
    w.g = SpCampaignGraph();
    w.viaCount = count;
    for (unsigned j = 0; j < count; ++j) {
        unsigned i = 0;
        while (i < w.g->count && w.g->nodes[i].id.slot != slots[j]) ++i;
        if (i == w.g->count) {
            fprintf(stderr,"Not a path node: %u\n",slots[j]);
            SpMissionFinish();
            return 2;
        }
        w.via[j].point = w.g->nodes[i].pos;
        w.via[j].slot = slots[j];
        w.via[j].buttons = stances[j] == 1 ? 0x200 : stances[j] == 2 ? 0x100 : 0;
    }
    SpHost *h = w.m->world->host;
    w.m->contact = SpContactBrush;
    w.m->projectileContact = SpContactProjectile;
    w.m->grenadeSweep = SpGrenadeSweep;
    w.m->projectiles = projectiles;
    w.m->throwTo = Throw;
    w.m->throwProfile = ThrowProfile;
    active = &w;
    BG_RegisterDvars();
    SpPlayerInit(&w.player,w.m->world);
    h->context = &w;
    w.reason = "not-started";
    while (!w.m->stop && h->state.tick < ticks) {
        if (!SpAdvance(h,SP_TICK_MS,Move,NULL,NULL)) return 2;
        if (w.first >= 0) {
            SpObjective *o = w.m->display.objectives+w.first;
            if (!strcmp(o->state,"done")) { w.reason = "completed"; break; }
            if (!*o->state) { w.reason = "removed"; break; }
        }
        if (SpMissionOutcome()) {
            w.reason = SpMissionOutcome() > 0 ? "mission-success" : "mission-failed";
            printf("walk-destination %s\n",SpMissionDestination());
            break;
        }
        if (w.m->display.transition) { w.reason = "transition"; break; }
        if (h->state.paused) { w.reason = "paused"; break; }
        if (w.m->world->bodies[0].dead) { w.reason = "dead"; break; }
    }
    const float *p = h->entities[0].pose.origin;
    if (!w.m->stop) {
        printf("walk-clearance %u %u %d %d %d %d\n",w.stuck,
               SpResolve(h,h->entities[0].parent) ? h->entities[0].parent.slot : 0,
               Ahead(&w,p,w.player.input.yaw,18,70),Ahead(&w,p,w.player.input.yaw,18,50),
               Ahead(&w,p,w.player.input.yaw,18,30),Ahead(&w,p,w.player.input.yaw,39,109));
    }
    printf("walk-end %u %s %.1f %u %u %.1f %.1f %.1f %.1f %d %d\n",h->state.tick,
           w.m->stop ? "stopped" : w.reason,w.distance,w.triggers,w.edges,
           w.closest == 1e9f ? -1 : w.closest,p[0],p[1],p[2],w.node,w.goal);
    SpMissionFinish();
    return 0;
}
