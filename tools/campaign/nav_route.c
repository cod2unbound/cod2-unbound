#include "nav.h"
#include <float.h>
#include <math.h>
#include <string.h>

const SpField navNodeFields[] = {
    SP_FIELD(NavNode, owner, "slot+generation"), SP_FIELD(NavNode, disabled, "bool"), {0}
};
const SpField navLinkFields[] = {
    SP_FIELD(NavLink, blocked, "bool"), SP_FIELD(NavLink, stances, "mask"),
    SP_FIELD(NavLink, wallHop, "bool"), SP_FIELD(NavLink, clearance, "i32"), {0}
};
const SpField navDangerFields[] = {
    SP_FIELD(NavDanger, name, "string64"), SP_FIELD(NavDanger, pos, "vec3"),
    SP_FIELD(NavDanger, radius, "f32"), SP_FIELD(NavDanger, height, "f32"),
    SP_FIELD(NavDanger, planes, "vec2[2]"),
    SP_FIELD(NavDanger, teams, "mask"), SP_FIELD(NavDanger, expires, "tick"), {0}
};

float NavDistance2(const float *a, const float *b)
{
    float x = a[0]-b[0], y = a[1]-b[1], z = a[2]-b[2];
    return x*x + y*y + z*z;
}

int NavStance(int mask)
{
    return mask & NAV_STAND ? NAV_STAND : mask & NAV_CROUCH ? NAV_CROUCH : mask & NAV_PRONE;
}

static int Same(SpId a, SpId b)
{
    return a.slot == b.slot && a.generation == b.generation;
}

int NavAdmits(const Nav *g, unsigned i, NavAgent a)
{
    if (i >= g->count || i == (unsigned)a.avoid)
        return 0;
    NavNode *n = g->nodes+i;
    int permitted = a.team == NAV_NEUTRAL ? n->teams == NAV_BOTH : (n->teams & a.team) != 0;
    return !n->disabled && permitted && (n->stance & a.stances) &&
           SpResolve(g->world->host, n->id);
}

int NavAllowed(const Nav *g, unsigned i, NavAgent a)
{
    if (!NavAdmits(g,i,a)) return 0;
    SpId owner = g->nodes[i].owner;
    return Same(owner,a.who) || !SpResolve(g->world->host,owner);
}

void NavRelease(Nav *g, SpId who)
{
    for (unsigned i = 0; i < g->count; i++)
        if (Same(g->nodes[i].owner, who))
            g->nodes[i].owner = (SpId){0};
}

int NavClaim(Nav *g, unsigned i, NavAgent a)
{
    if (!NavAllowed(g, i, a) || !g->nodes[i].cover || !SpResolve(g->world->host, a.who))
        return 0;
    NavRelease(g, a.who);
    g->nodes[i].owner = a.who;
    return 1;
}

int NavForget(Nav *g, const char *name)
{
    for (unsigned i = 0; i < g->dangerCount; i++)
        if (!strcmp(g->dangers[i].name, name)) {
            g->dangers[i] = g->dangers[--g->dangerCount];
            return 1;
        }
    return 0;
}

int NavBadPlace(Nav *g, const char *name, const float *pos, float radius, float height,
                int teams, unsigned ticks)
{
    unsigned now = g->world->host->state.tick;
    if (!name || !*name || strlen(name) >= sizeof(g->dangers[0].name) || !ticks ||
        ticks > UINT32_MAX-now || !(radius > 0 && radius <= 1e6f && height > 0 && height <= 1e6f) ||
        !(teams & NAV_BOTH) || !isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2]))
        return 0;
    NavForget(g, name);
    for (unsigned i = g->dangerCount; i; i--)
        if (g->dangers[i-1].expires <= now)
            g->dangers[i-1] = g->dangers[--g->dangerCount];
    if (g->dangerCount == sizeof(g->dangers)/sizeof(*g->dangers))
        return 0;
    NavDanger *d = &g->dangers[g->dangerCount++];
    *d = (NavDanger){0};
    strcpy(d->name, name);
    memcpy(d->pos, pos, sizeof(d->pos));
    d->radius = radius;
    d->height = height;
    d->teams = teams;
    d->expires = now+ticks;
    return 1;
}

int NavArc(Nav *g, const char *name, const float *pos, float radius, float height, int teams,
           unsigned ticks, const float *forward, float left, float right)
{
    if (!isfinite(forward[0]) || !isfinite(forward[1]) || (!forward[0] && !forward[1]) ||
        !(left >= 0 && right >= 0 && left+right > 0 && left+right <= 180) ||
        !NavBadPlace(g, name, pos, radius, height, teams, ticks))
        return 0;
    NavDanger *d = g->dangers+g->dangerCount-1;
    float yaw = atan2f(forward[1], forward[0]);
    float l = yaw+left*(float)(M_PI/180), r = yaw-right*(float)(M_PI/180);
    d->planes[0][0] = sinf(l);
    d->planes[0][1] = -cosf(l);
    d->planes[1][0] = -sinf(r);
    d->planes[1][1] = cosf(r);
    return 1;
}

/* Intersect the height slab first, then the remaining segment with the
   disk. A soldier already inside can retreat in an outward direction. */
static int Crosses(const NavDanger *d, const float *a, const float *b)
{
    float x = a[0]-d->pos[0], y = a[1]-d->pos[1], z = a[2]-d->pos[2];
    float dx = b[0]-a[0], dy = b[1]-a[1], dz = b[2]-a[2];
    float lo = 0, hi = 1, r2 = d->radius*d->radius;
    if (dz) {
        float p = -z/dz, q = (d->height-z)/dz;
        lo = fmaxf(lo, fminf(p, q));
        hi = fminf(hi, fmaxf(p, q));
        if (hi < lo)
            return 0;
    } else if (z < 0 || z > d->height)
        return 0;
    for (unsigned i = 0; i < 2; i++) {
        const float *normal = d->planes[i];
        float offset = x*normal[0]+y*normal[1], slope = dx*normal[0]+dy*normal[1];
        if (slope > 0) lo = fmaxf(lo, -offset/slope);
        else if (slope < 0) hi = fminf(hi, -offset/slope);
        else if (offset < 0) return 0;
        if (hi < lo) return 0;
    }
    float dot = x*dx+y*dy, len = dx*dx+dy*dy;
    if (lo == 0 && x*x+y*y <= r2 && dot >= 0 && (len || hi < 1))
        return 0;
    float t = len ? fminf(hi, fmaxf(lo, -dot/len)) : lo;
    x += t*dx;
    y += t*dy;
    return x*x+y*y <= r2;
}

int NavSafeSegment(const Nav *g, const float *from, const float *to, int team)
{
    for (unsigned k = 0; k < g->dangerCount; ++k) {
        const NavDanger *d = g->dangers+k;
        if ((team & d->teams) && d->expires > g->world->host->state.tick &&
            Crosses(d, from, to))
            return 0;
    }
    return 1;
}

static int Pass(const Nav *g, unsigned from, const NavLink *e, NavAgent a)
{
    int player = g->playerPaths && (a.stances & NAV_PLAYER);
    int collision = player ? e->playerCollision : e->collision;
    int stances = player ? e->playerStances : e->stances;
    if (e->blocked || collision || (stances && !(stances & a.stances)) ||
        !NavAllowed(g,e->to,a) || !NavSafeSegment(g,g->nodes[from].pos,g->nodes[e->to].pos,a.team))
        return 0;
    /* Only the detour search requests live sweeps. Several consecutive
       nodes can be inside one car, even when the first detour is clear. */
    if ((a.stances & NAV_WALK) && g->trace && !e->ladder && !e->clearance) {
        const NavNode *dest = g->nodes+e->to;
        int stance = NavStance((stances ? stances : dest->stance) & a.stances);
        if (g->trace(g->context,g->nodes[from].pos,dest->pos,stance | NAV_WALK) == NAV_HIT_VEHICLE)
            return 0;
    }
    return 1;
}

const NavLink *NavEdge(const Nav *g, unsigned from, unsigned to)
{
    if (from >= g->count)
        return 0;
    NavNode *n = g->nodes+from;
    for (unsigned j = 0; j < n->count; ++j) {
        NavLink *e = g->links+n->first+j;
        if (e->to == to)
            return e;
    }
    return NULL;
}

int NavOpen(const Nav *g, unsigned from, unsigned to, NavAgent a)
{
    const NavLink *e = NavEdge(g,from,to);
    return e && Pass(g,from,e,a);
}

int NavNearest(const Nav *g, const float *p, NavAgent a)
{
    int best = -1;
    float cost = FLT_MAX;
    for (unsigned i = 0; i < g->count; i++) {
        float d = NavDistance2(p, g->nodes[i].pos);
        int linkedTwin = d == cost && best >= 0 && !g->nodes[best].count &&
            g->nodes[i].count && !NavDistance2(g->nodes[best].pos,g->nodes[i].pos);
        if ((d < cost || linkedTwin) && NavAllowed(g, i, a)) {
            cost = d;
            best = (int)i;
        }
    }
    return best;
}

/* One indexed heap per map, reused across soldiers. No heuristic assumes
   the serialized costs match the entity origins. Equal costs settle in
   node order, independent of the order of the links in each row. */
typedef struct NavSearch {
    double cost;
    int at, first, second, heap;
} Search;

static int Before(Search *s, int i, int j)
{
    return s[i].cost < s[j].cost || (s[i].cost == s[j].cost && i < j);
}

static void Place(Search *s, int at, int node)
{
    s[at].heap = node;
    s[node].at = at;
}

int NavNext(Nav *g, unsigned start, unsigned goal, NavAgent a, double *cost)
{
    return NavNextWithin(g,start,goal,a,0,cost);
}

static int Route(Nav *g, unsigned start, unsigned goal, NavAgent a, float radius,
                 int finishStance, int occupied, const float *follow, double *cost, int *turn)
{
    if (start >= g->count || !NavAllowed(g, goal, a))
        return -1;
    if (!g->search)
        g->search = SpAlloc(g->world->host, g->count*sizeof(Search));
    Search *s = g->search;
    if (!s)
        return -1;
    for (unsigned i = 0; i < g->count; ++i)
        s[i] = (Search){.cost = DBL_MAX, .at = -1};
    int count = 1, nearby = -1;
    Place(s, 0, start);
    s[start].first = start;
    s[start].second = -1;
    s[start].cost = 0;
    while (count) {
        int u = s[0].heap, last = s[--count].heap;
        if (u == (int)goal) {
            if (cost)
                *cost = s[u].cost;
            if (turn) *turn = s[u].second;
            return s[u].first;
        }
        /* Preserve the route to the precise mark whenever it exists.
           Otherwise the first settled point in its area is cheapest. */
        if (radius > 0 && nearby < 0 && u != (int)start) {
            const float *from = g->nodes[u].pos, *to = g->nodes[goal].pos;
            float d = NavDistance2(from,to);
            if (!finishStance && d <= radius*radius)
                nearby = u;
            /* An isolated mark still requires a clear walk from the
               last waypoint. Getting near it does not finish the order. */
            if (finishStance && d < radius*radius && g->trace &&
                NavSafeSegment(g,from,to,a.team) && !g->trace(g->context,from,to,finishStance))
                nearby = u;
        }
        int k = 0;
        while (2*k+1 < count) {
            int child = 2*k+1;
            if (child+1 < count && Before(s, s[child+1].heap, s[child].heap))
                child++;
            if (!Before(s, s[child].heap, last))
                break;
            Place(s, k, s[child].heap);
            k = child;
        }
        if (count)
            Place(s, k, last);
        NavNode *n = g->nodes+u;
        for (unsigned j = 0; j < n->count; ++j) {
            NavLink *e = g->links+n->first+j;
            int v = e->to;
            double alt = s[u].cost+e->cost;
            if (v == occupied || alt >= s[v].cost || !Pass(g, u, e, a))
                continue;
            s[v].cost = alt;
            s[v].first = u == (int)start ? v : s[u].first;
            s[v].second = u != (int)start && s[u].first == u ? v : s[u].second;
            int at = s[v].at < 0 ? count++ : s[v].at;
            while (at && Before(s, v, s[(at-1)/2].heap)) {
                Place(s, at, s[(at-1)/2].heap);
                at = (at-1)/2;
            }
            Place(s, at, v);
        }
    }
    /* A moving target may leave the reachable part of the graph. Use
       the search we just exhausted to approach it, without crossing
       a blocked link or treating a partial route as arrival. */
    if (follow) {
        float best = NavDistance2(g->nodes[start].pos,follow);
        for (unsigned i = 0; i < g->count; ++i) {
            if (s[i].cost == DBL_MAX) continue;
            float d = NavDistance2(g->nodes[i].pos,follow);
            if (d < best) {
                best = d;
                nearby = i;
            }
        }
    }
    if (nearby >= 0) {
        if (cost) *cost = s[nearby].cost;
        if (turn) *turn = s[nearby].second;
        return s[nearby].first;
    }
    return -1;
}

int NavNextWithin(Nav *g, unsigned start, unsigned goal, NavAgent a, float radius, double *cost)
{
    return Route(g,start,goal,a,radius,0,-1,NULL,cost,NULL);
}

/* Return the turn after the first step from this same search. A moving
   target can still be approached via the nearest reachable node. */
int NavWalkPlan(Nav *g, unsigned start, unsigned goal, NavAgent a, float radius,
                const float *target, int *turn)
{
    if (turn) *turn = -1;
    return Route(g,start,goal,a,radius,0,-1,target,NULL,turn);
}

int NavDetour(Nav *g, unsigned start, unsigned goal, NavAgent a, int occupied)
{
    return Route(g,start,goal,a,0,0,occupied,NULL,NULL,NULL);
}

int NavNextToMark(Nav *g, unsigned start, unsigned goal, NavAgent a, int stance)
{
    return Route(g,start,goal,a,NAV_APPROACH,stance,-1,NULL,NULL,NULL);
}

/* Evaluate exactly the same samples during planning and movement. A
   declared wall hop can only cross on a fully swept, clear arc. */
void NavHopPoint(const float *a, const float *b, int rise, int step, int steps, int wallHop, float *out)
{
    float t = (float)step/steps;
    /* Rise before crossing the near lip, then clear the far lip
       before dropping. Keep the same vertical arc and sweep every step. */
    float travel = wallHop ? t*t*(3-2*t) : t;
    for (int i = 0; i < 3; ++i) out[i] = a[i] + (b[i]-a[i])*travel;
    out[2] += 4*t*(1-t)*rise;
}

/* The mount covers about 73 inches. The following loop drops about
   48 inches in 20 frames at 30 Hz, or 3.6 inches per simulation tick. */
int NavClimbSteps(const float *a, const float *b)
{
    if (b[2] >= a[2]) return NAV_CLIMB_STEPS;
    float remaining = fmaxf(0,a[2]-b[2]-73);
    return NAV_MOUNT_STEPS+(int)ceilf(remaining/3.6f);
}

void NavClimbPoint(const float *a, const float *b, int step, float *out)
{
    if (b[2] < a[2]) {
        int steps = NavClimbSteps(a,b);
        float lip = fminf(1,step/8.f);
        for (int j = 0; j < 2; j++) out[j] = a[j]+(b[j]-a[j])*lip;
        float mounted = fmaxf(b[2],a[2]-73);
        if (step <= NAV_MOUNT_STEPS)
            out[2] = a[2]+(mounted-a[2])*fmaxf(0,(step-8)/(float)(NAV_MOUNT_STEPS-8));
        else
            out[2] = mounted+(b[2]-mounted)*(step-NAV_MOUNT_STEPS)/(steps-NAV_MOUNT_STEPS);
        return;
    }
    /* Climb the face before crossing the lip. A straight line cuts
       through both the rungs and the floor at the top. */
    int crest = NAV_CLIMB_STEPS-8;
    float t = fmaxf(0,(step-crest)/8.f);
    for (int j = 0; j < 2; j++) out[j] = a[j]+(b[j]-a[j])*t;
    out[2] = a[2]+(b[2]-a[2])*fminf(1,step/(float)crest);
}

int NavWalkStep(const float *p, const float *to, float *next)
{
    float d = sqrtf(NavDistance2(p, to));
    if (d == 0) return 0;
    float scale = fminf(1, NAV_WALK_UNITS/d);
    for (int k = 0; k < 3; k++)
        next[k] = p[k]+(to[k]-p[k])*scale;
    return 1;
}

/* A single chord through a flight of stairs can hit a riser near
   the landing. Recheck the same link with the grounded walking hull,
   including the last partial step. Bound work on malformed links. */
static int SweepSteps(Nav *g, const float *from, const float *to, int stance)
{
    float p[3], next[3];
    memcpy(p,from,sizeof(p));
    for (int i = 0; i < 256; ++i) {
        if (!NavWalkStep(p,to,next)) return 1;
        if (g->trace(g->context,p,next,stance)) return 0;
        if (NavDistance2(next,to) <= .01f) return 1;
        memcpy(p,next,sizeof(p));
    }
    return 0;
}

int NavWalkClear(Nav *g, const float *from, const float *to, int stance)
{
    return SweepSteps(g,from,to,stance|NAV_STEP);
}

/* A hinged door may still catch a shoulder at the edge of a scripted
   starting mark. Test one lateral step and the complete walk out.
   Recompute the step at departure so moving brushes need no new state. */
int NavDoorStep(Nav *g, const NavNode *from, const NavNode *to, int stance, float *side)
{
    const float *p = from->pos, *q = to->pos;
    if (!g->groundMarks || !g->trace || !from->type || strcmp(from->type,"Scripted") ||
        g->trace(g->context,p,q,stance) != 2) return 0;
    float dx = q[0]-p[0], dy = q[1]-p[1], length = hypotf(dx,dy);
    if (length < NAV_WALK_UNITS) return 0;
    for (int sign = 1; sign >= -1; sign -= 2) {
        float scale = sign*NAV_WALK_UNITS/length;
        side[0] = p[0]-scale*dy;
        side[1] = p[1]+scale*dx;
        side[2] = p[2];
        if (!g->trace(g->context,p,side,stance|NAV_STEP) &&
            NavWalkClear(g,side,q,stance)) return 1;
    }
    return 0;
}

static void CheckHull(Nav *g, const NavNode *from, NavLink *e, int hull)
{
    NavNode *to = g->nodes+e->to;
    e->clearance = e->stances = 0;
    e->collision = g->trace(g->context,from->pos,to->pos,hull|NavStance(to->stance));
    if (g->groundMarks && e->ladder) {
        float a[3], b[3];
        memcpy(a,from->pos,sizeof(a));
        e->stances = NAV_STAND|NAV_CROUCH;
        int steps = NavClimbSteps(from->pos,to->pos);
        for (int step = 1; step <= steps; ++step) {
            NavClimbPoint(from->pos,to->pos,step,b);
            e->collision = g->trace(g->context,a,b,hull|NAV_CLIMB|NAV_AIR|NAV_CROUCH);
            if (e->collision) break;
            memcpy(a,b,sizeof(a));
        }
        return;
    }
    if (!g->groundMarks) return;
    int ledge = !hull && e->ledge;
    if (!e->collision && !e->window && !e->drop && !ledge) {
        /* Leaving a climb or walking up to its upper landing, a long
           sweep can float above the lip while grounded steps hit it.
           Only a steep descent needs the additional floor test, which
           can miss beneath elevated path marks. */
        int support = from->pos[2] - to->pos[2] > 18 ? NAV_STEP : 0;
        int leaving = from->type && (!strcmp(from->type,"Negotiation End") ||
                                     !strcmp(from->type,"Negotiation Begin"));
        int uphill = to->pos[2] - from->pos[2] > 18 && to->type &&
                     !strcmp(to->type,"Negotiation End");
        if (!hull && !e->wallHop && (leaving || uphill) &&
            !SweepSteps(g,from->pos,to->pos,support|NavStance(to->stance)))
            e->collision = 1;
        return;
    }
    if (e->wallHop || e->window || e->drop || ledge) {
        int steps = NavArcSteps(e);
        int airHull = hull|NavArcHull(e);
        e->collision = 1;
        for (int rise = 4; rise <= 64; rise += 4) {
            float a[3], b[3];
            memcpy(a,from->pos,sizeof(a));
            int k = 1;
            for (; k <= steps; k++) {
                NavHopPoint(from->pos,to->pos,rise,k,steps,e->wallHop,b);
                if (g->trace(g->context,a,b,airHull)) break;
                memcpy(a,b,sizeof(a));
            }
            if (k > steps) {
                e->collision = 0;
                e->clearance = rise;
                e->stances = NAV_STAND|NAV_CROUCH;
                return;
            }
        }
        return;
    }
    /* Equal-height marks can span uneven ground. A shorter sweep can
       follow that ground, but only if the link takes more than one step. */
    if (NavDistance2(from->pos,to->pos) > NAV_WALK_UNITS*NAV_WALK_UNITS &&
        NavWalkClear(g,from->pos,to->pos,hull|NavStance(to->stance))) {
        e->collision = 0;
        return;
    }
    if ((to->stance & NAV_CROUCH) && !g->trace(g->context,from->pos,to->pos,hull|NAV_CROUCH)) {
        e->stances = NAV_CROUCH;
        e->collision = 0;
    }
    float side[3];
    if (!hull && e->collision == 2 && NavDoorStep(g,from,to,NavStance(to->stance),side))
        e->collision = 0;
}

enum { PLAYER_UNCHECKED = 255 };

void NavCheckLink(Nav *g, const NavNode *from, NavLink *e)
{
    CheckHull(g,from,e,0);
    if (g->playerPaths) {
        e->playerCollision = PLAYER_UNCHECKED;
        g->playerDirty = 1;
    }
}

/* Moving brushes invalidate both hulls during simulation. Recheck the
   driver's hull only during input, with the presentation trace stamps.
   Replay consumes recorded commands and never runs the driver. */
void NavCheckPlayerLinks(Nav *g)
{
    if (g->playerPaths && !g->playerDirty) return;
    for (unsigned i = 0; i < g->count; ++i) {
        const NavNode *from = g->nodes+i;
        for (unsigned j = 0; j < from->count; ++j) {
            NavLink *e = g->links+from->first+j;
            if (g->playerPaths && e->playerCollision != PLAYER_UNCHECKED) continue;
            NavLink player = *e;
            CheckHull(g,from,&player,NAV_PLAYER);
            e->playerCollision = player.collision;
            e->playerStances = player.stances;
        }
    }
    g->playerPaths = 1;
    g->playerDirty = 0;
}

/* Retest each affected link once. A single enclosing box would also
   sweep all the paths between two distant doors. */
static int Intersects(const float *a, const float *b, const NavBounds *boxes, unsigned count,
                      float side)
{
    float lo[3], hi[3];
    for (int k = 0; k < 3; ++k) {
        float margin = k < 2 ? side : 0;
        lo[k] = fminf(a[k],b[k])-margin;
        hi[k] = fmaxf(a[k],b[k])+margin;
    }
    for (unsigned i = 0; i < count; ++i) {
        int k = 0;
        while (k < 3 && hi[k] >= boxes[i].lo[k] && lo[k] <= boxes[i].hi[k]) ++k;
        if (k == 3) return 1;
    }
    return 0;
}

void NavCheckNear(Nav *g, const NavBounds *boxes, unsigned count)
{
    if (boxes && !count) return;
    for (unsigned i = 0; i < g->count; i++) {
        NavNode *from = g->nodes+i;
        /* A moving brush may touch the sidestep but miss the straight link. */
        float side = g->groundMarks && from->type && !strcmp(from->type,"Scripted") ?
                     NAV_WALK_UNITS : 0;
        for (unsigned j = 0; j < from->count; j++) {
            NavLink *e = g->links+from->first+j;
            if (!boxes || Intersects(from->pos,g->nodes[e->to].pos,boxes,count,side))
                NavCheckLink(g,from,e);
        }
    }
}

/* Keep script blocks independent so clearing a door cannot override a collision result. */
void NavCheckLinks(Nav *g)
{
    NavCheckNear(g,NULL,0);
}
