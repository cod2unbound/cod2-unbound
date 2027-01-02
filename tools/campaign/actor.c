#include "actor.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

const SpField soldierFields[] = {
    SP_FIELD(SpSoldier, agent.who, "slot+generation"), SP_FIELD(SpSoldier, agent.team, "mask"),
    SP_FIELD(SpSoldier, agent.stances, "mask"), SP_FIELD(SpSoldier, agent.avoid, "node"),
    SP_FIELD(SpSoldier, target, "slot+generation"), SP_FIELD(SpSoldier, follow, "slot+generation"),
    SP_FIELD(SpSoldier, friendlyChain, "slot+generation"), SP_FIELD(SpSoldier, volume, "slot+generation"),
    SP_FIELD(SpSoldier, order, "order"), SP_FIELD(SpSoldier, goal, "node"),
    SP_FIELD(SpSoldier, cover, "node"), SP_FIELD(SpSoldier, anchor, "node"),
    SP_FIELD(SpSoldier, noclip, "bool"), SP_FIELD(SpSoldier, threatBias, "i32"),
    SP_FIELD(SpSoldier, hopStep, "i32"), SP_FIELD(SpSoldier, hopRise, "i32"),
    SP_FIELD(SpSoldier, next, "node"), SP_FIELD(SpSoldier, stance, "mask"),
    SP_FIELD(SpSoldier, passive, "bool"), SP_FIELD(SpSoldier, pacifist, "bool"),
    SP_FIELD(SpSoldier, ignoreMe, "bool"), SP_FIELD(SpSoldier, arrived, "bool"),
    SP_FIELD(SpSoldier, pendingGoal, "bool"),
    SP_FIELD(SpSoldier, position, "vec3"), SP_FIELD(SpSoldier, heard, "vec3"),
    SP_FIELD(SpSoldier, radius, "f32"), SP_FIELD(SpSoldier, sight2, "f32"),
    SP_FIELD(SpSoldier, listenUntil, "tick"), SP_FIELD(SpSoldier, painUntil, "tick"),
    SP_FIELD(SpSoldier, fireAt, "tick"), {0}
};
const SpField squadFields[] = {
    SP_FIELD(SpSquad, soldiers, "soldier[]"), SP_FIELD(SpSquad, seed, "u32"), {0}
};

static SpHost *Host(SpSquad *s) { return s->nav->world->host; }
static float *Pos(SpSquad *s, SpSoldier *a) { return Host(s)->entities[a->agent.who.slot].pose.origin; }
static int Alive(SpSquad *s, SpSoldier *a)
{
    SpBody *b = SpBodyFor(s->nav->world, a->agent.who);
    return b && !b->dead;
}

static void Log(SpSquad *s, SpSoldier *a, const char *action)
{
    char line[384];
    SpId id = a->agent.who;
    const float *p = Pos(s, a);
    int n = snprintf(line, sizeof(line), "%u %u.%u %s order=%d target=%u.%u goal=%d cover=%d "
                     "edge=%d/%d stance=%d xyz=%a,%a,%a hp=%d seed=%u\n",
                     Host(s)->state.tick, id.slot, id.generation, action, a->order,
                     a->target.slot, a->target.generation, a->goal, a->cover, a->anchor, a->next,
                     a->stance, p[0], p[1], p[2], s->nav->world->bodies[id.slot].health, s->seed);
    if (n < 0 || (size_t)n >= sizeof(line))
        return;
    if (s->log)
        fwrite(line, 1, n, s->log);
    for (int i = 0; i < n; i++)
        s->digest = (s->digest ^ (unsigned char)line[i]) * UINT64_C(1099511628211);
    s->decisions++;
}

int ActorInit(SpSquad *s, Nav *g, unsigned capacity, unsigned seed, FILE *log)
{
    if (!capacity || capacity > g->world->host->capacity)
        return 0;
    *s = (SpSquad){.nav=g, .capacity=capacity, .seed=seed, .log=log,
                   .digest=UINT64_C(14695981039346656037)};
    s->soldiers = SpAlloc(g->world->host, capacity*sizeof(SpSoldier));
    return s->soldiers != NULL;
}

SpSoldier *ActorFor(SpSquad *s, SpId id)
{
    if (!SpResolve(Host(s), id))
        return NULL;
    for (unsigned i = 0; i < s->count; i++)
        if (s->soldiers[i].agent.who.generation == id.generation)
            return s->soldiers+i;
    return NULL;
}

SpSoldier *ActorAdd(SpSquad *s, SpId id, int team, int passive)
{
    SpBody *body = SpBodyFor(s->nav->world, id);
    if (!body || body->dead || ActorFor(s, id) || s->count == s->capacity ||
        (team != NAV_AXIS && team != NAV_ALLY && team != ACT_NEUTRAL))
        return NULL;
    SpSoldier *a = &s->soldiers[s->count++];
    *a = (SpSoldier){.agent={id, team, NAV_ANY, -1}, .passive=passive,
                     .stance=NAV_STAND, .cover=-1, .goal=-1, .anchor=-1, .next=-1,
                     .sight2=900*900, .radius=24};
    body->contents = 0x02000000;
    if (body->health <= 0)
        body->health = 100;
    Log(s, a, "spawn");
    return a;
}

static void Release(SpSquad *s, SpSoldier *a)
{
    if (a->cover >= 0)
        NavRelease(s->nav, a->agent.who);
    a->cover = -1;
}

int ActorOrder(SpSquad *s, SpSoldier *a, int order, int node, const float *point, SpId follow)
{
    /* A detour around a crowded step belongs to the old route. Test a
       new scripted destination independently of that detour and the
       temporary stance. Actual entry and claims still use the agent. */
    NavAgent requested = a->agent;
    if (s->scripted) {
        requested.stances = NAV_ANY;
        requested.avoid = -1;
    }
    if (!Alive(s, a) || order < ACT_AUTO || order > ACT_COVER ||
        (order == ACT_FOLLOW && !SpResolve(Host(s), follow)) ||
        (order == ACT_POSITION && (!point || !isfinite(point[0]) || !isfinite(point[1]) ||
                                   !isfinite(point[2]))) ||
        (order == ACT_NODE && !NavAdmits(s->nav, node, requested)))
        return 0;
    /* setgoalnode is an order, while usecovernode requests an immediate
       reservation. Think retries a waiting order after the owner leaves. */
    if (order == ACT_NODE && !NavAllowed(s->nav,node,a->agent)) {
        if (!s->scripted) return 0;
        Release(s,a);
    } else if (order == ACT_COVER || (order == ACT_NODE && s->nav->nodes[node].cover)) {
        if (!NavClaim(s->nav, node, a->agent))
            return 0;
        a->cover = node;
    } else
        Release(s, a);
    a->agent.avoid = -1;
    a->order = order;
    a->follow = follow;
    if (a->agent.who.slot) a->friendlyChain = (SpId){0};
    a->volume = (SpId){0};
    a->goal = order == ACT_NODE || order == ACT_COVER ? node : -1;
    if (point)
        memcpy(a->position, point, sizeof(a->position));
    if (!a->hopStep) a->next = -1;
    a->arrived = a->pendingGoal = 0;
    Log(s, a, "order");
    return 1;
}

void ActorHear(SpSquad *s, int sourceTeam, const float *pos, float radius)
{
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *a = s->soldiers+i;
        if (a->passive || a->agent.team == sourceTeam || !Alive(s, a) ||
            NavDistance2(Pos(s, a), pos) > radius*radius)
            continue;
        memcpy(a->heard, pos, sizeof(a->heard));
        a->listenUntil = Host(s)->state.tick+40;
        Log(s, a, "heard");
    }
}

int ActorDamage(SpSquad *s, SpSoldier *a, int damage)
{
    return ActorDamageBy(s,a,damage,(SpId){0});
}

int ActorDamageBy(SpSquad *s, SpSoldier *a, int damage, SpId attacker)
{
    if (!SpHurtBy(s->nav->world, a->agent.who, damage, attacker))
        return 0;
    if (!Alive(s, a)) {
        Release(s, a);
        s->deaths++;
        Log(s, a, "death");
    } else {
        a->painUntil = Host(s)->state.tick+3;
        Log(s, a, "pain");
    }
    return 1;
}

static void Eye(const float *feet, int stance, float *eye)
{
    memcpy(eye, feet, 3*sizeof(float));
    eye[2] += stance == NAV_STAND ? 60 : stance == NAV_CROUCH ? 38 : 20;
}

/* Preserve the path marker for movement and script orders. Sight,
   muzzle height and friendly clearance use the same feet as the rig. */
void ActorShotOrigin(SpSquad *s, SpSoldier *a, float *feet)
{
    memcpy(feet,Pos(s,a),3*sizeof(float));
    if (s->settleActor && a->agent.who.slot)
        s->settleActor(a->agent.who,feet);
}

static void ActorEye(SpSquad *s, SpSoldier *a, float *eye)
{
    float feet[3];
    ActorShotOrigin(s,a,feet);
    Eye(feet,a->stance,eye);
}

int ActorVisible(SpSquad *s, SpSoldier *a, SpSoldier *b)
{
    if (!s->nav->trace || !Alive(s, a) || !Alive(s, b) ||
        NavDistance2(Pos(s, a), Pos(s, b)) > a->sight2)
        return 0;
    float eye[3], target[3];
    ActorEye(s,a,eye);
    ActorEye(s,b,target);
    if (s->nav->trace(s->nav->context, eye, target, NAV_SIGHT)) return 0;
    /* Match SightTracePassed for effects. Smoke screens acquisition
       and tracking, but it does not stop a projectile. */
    return !s->visibility || s->visibility(eye,target) >= .2f;
}

/* Clip the shot to the friend's vertical extent, then test the nearest
   horizontal point on that part of the ray. Include the local player. */
int ActorSafe(SpSquad *s, SpSoldier *a, const float *from, const float *to)
{
    if (!s->nav->trace || s->nav->trace(s->nav->context, from, to, 0))
        return 0;
    float x = to[0]-from[0], y = to[1]-from[1], z = to[2]-from[2];
    float length = x*x+y*y;
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *b = s->soldiers+i;
        if (a == b || b->agent.team != a->agent.team || !Alive(s, b))
            continue;
        float p[3];
        ActorShotOrigin(s,b,p);
        float lo = 0, hi = 1, bottom = p[2]-from[2], top = bottom+72;
        if (z) {
            lo = fmaxf(lo, fminf(bottom/z, top/z));
            hi = fminf(hi, fmaxf(bottom/z, top/z));
            if (lo > hi)
                continue;
        } else if (bottom > 0 || top < 0)
            continue;
        float dx = p[0]-from[0], dy = p[1]-from[1];
        float t = length ? fminf(hi, fmaxf(lo, (dx*x+dy*y)/length)) : lo;
        dx -= t*x;
        dy -= t*y;
        if (dx*dx+dy*dy <= 15*15)
            return 0;
    }
    return 1;
}

static SpSoldier *Acquire(SpSquad *s, SpSoldier *a)
{
    if (a->agent.team == ACT_NEUTRAL) return NULL;
    SpSoldier *target = NULL;
    float best = a->sight2;
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *b = s->soldiers+i;
        if (b->agent.team == ACT_NEUTRAL || b->agent.team == a->agent.team || b->ignoreMe || !Alive(s, b))
            continue;
        float d = NavDistance2(Pos(s, a), Pos(s, b));
        if (d > a->sight2) continue;
        if (target) {
            /* Equal biases retain nearest-first ordering and slot ties. */
            float diff = d-best;
            if (target->threatBias != b->threatBias)
                diff = (sqrtf(d)-sqrtf(best)) + ((float)target->threatBias-b->threatBias);
            if (diff > 0 || (!diff && target->agent.who.slot < b->agent.who.slot)) continue;
        }
        if (ActorVisible(s, a, b)) {
            target = b;
            best = d;
        }
    }
    SpId id = target ? target->agent.who : (SpId){0};
    if (id.generation != a->target.generation) {
        /* The adapter can still identify the old opponent here.
           A sight break invalidates aim even during shot recovery. */
        if (!target && s->lostSight)
            s->lostSight(a->agent.who,!a->pacifist && Host(s)->state.tick >= a->fireAt);
        a->target = id;
        Log(s, a, target ? "acquire" : "lost");
    }
    return target;
}

/* A level can give the player a chain of preferred cover marks. Only
   rank reachable, safe cover. A malformed target cycle ends at count. */
static int Preferred(SpSquad *s, SpId first, SpId candidate)
{
    for (unsigned i = 0; first.generation && i < s->nav->count; i++) {
        SpBody *mark = SpBodyFor(s->nav->world, first);
        if (!mark) break;
        if (first.slot == candidate.slot && first.generation == candidate.generation)
            return 1;
        first = mark->target;
    }
    return 0;
}

int ActorChooseCover(SpSquad *s, SpSoldier *a, const float *threat, enum CoverChoice mode, int current)
{
    Nav *g = s->nav;
    int start = NavNearest(g, Pos(s, a), a->agent);
    int best = -1;
    float limit = 320*320;
    SpSoldier *player = ActorFor(s, Host(s)->entities[0].pose.id);
    SpId chain = player && player->agent.team == a->agent.team ? player->friendlyChain : (SpId){0};
    int preferred = 0;
    if (start < 0 || !g->trace)
        return -1;
    for (unsigned i = 0; i < g->count; i++) {
        NavNode *n = g->nodes+i;
        float d = NavDistance2(n->pos, Pos(s, a));
        if (!n->cover || d >= 320*320 || !NavAllowed(g, i, a->agent))
            continue;
        int same = (int)i == current;
        if (same && mode == COVER_IGNORE) continue;
        int linked = same && mode == COVER_PREFER ? 2 : Preferred(s, chain, n->id);
        /* A tie is not an improvement over the existing position. */
        if (linked < preferred || (linked == preferred &&
            (d > limit || (d == limit && !(same && mode == COVER_BETTER))))) continue;
        float eye[3];
        Eye(n->pos, NavStance(n->stance & a->agent.stances), eye);
        if (threat && !g->trace(g->context, threat, eye, 0))
            continue;
        if (NavNext(g, start, i, a->agent, NULL) >= 0) {
            preferred = linked;
            limit = d;
            best = i;
        }
    }
    return mode == COVER_BETTER && best == current ? -1 : best;
}

int ActorCover(SpSquad *s, SpSoldier *a, const float *threat)
{
    return ActorChooseCover(s,a,threat,COVER_ANY,-1);
}

static const float *BodyOrigin(SpSquad *s, SpSoldier *a, float *idle)
{
    return s->idleOrigin && s->idleOrigin(a->agent.who,idle) ? idle : Pos(s,a);
}

/* An ignored player attached to a camera origin has no walking body.
   A player on foot, or riding in a seat, still takes up space. */
static int BlocksWalk(SpSquad *s, SpSoldier *b)
{
    SpId id = b->agent.who;
    if (b->noclip || !Alive(s,b) || !(s->nav->world->bodies[id.slot].contents & 0x02000000))
        return 0;
    if (!id.slot && b->ignoreMe) {
        SpId parent = Host(s)->entities[0].parent;
        if (SpResolve(Host(s),parent)) {
            const char *model = SpRead(s->nav->world->records+parent.slot,"model");
            if (model && !strcmp(model,"xmodel/tag_origin")) return 0;
        }
    }
    return 1;
}

/* A detour to optional cover must not take the squad back out of the
   area. Re-entering would make the same failed claim eligible again. */
static int OutsideArea(SpSquad *s, SpSoldier *a, const float *p)
{
    return a->order == ACT_NODE && a->goal >= 0 && a->cover >= 0 && a->cover != a->goal &&
           NavDistance2(p,s->nav->nodes[a->goal].pos) > a->radius*a->radius;
}

static int CanPush(SpSquad *s, SpSoldier *a)
{
    SpWorld *w = s->nav->world;
    const char *order = SpRead(w->records+a->agent.who.slot,"pushplayer");
    return w->pushPlayer && order && !strcmp(order,"1");
}

/* Only a committed walking step can ask the player to give ground.
   Route probes, sidesteps and animation samples must stay read-only. */
static int MakeRoom(SpSquad *s, SpSoldier *a, const float *step)
{
    SpWorld *w = s->nav->world;
    const float *p = Host(s)->entities[0].pose.origin;
    float dx = p[0]-step[0], dy = p[1]-step[1];
    float distance = sqrtf(dx*dx+dy*dy);
    if (distance < 30-NAV_WALK_UNITS || distance >= 30) return 0;
    /* Separate the two radii along the shortest vector, with a small
       allowance for rounding at large map coordinates. */
    float scale = (30.01f-distance)/distance;
    dx *= scale;
    dy *= scale;
    float to[] = {p[0]+dx,p[1]+dy,p[2]};
    /* The player trace includes brushes and vehicles. Walking bodies
       live here. Check the entire sweep, including a glancing pass. */
    for (unsigned i = 0; i < s->count; ++i) {
        SpSoldier *b = s->soldiers+i;
        if (b == a || !b->agent.who.slot || !BlocksWalk(s,b)) continue;
        float idle[3];
        const float *q = BodyOrigin(s,b,idle);
        if (fabsf(p[2]-q[2]) >= 72) continue;
        float x = q[0]-p[0], y = q[1]-p[1];
        float f = fmaxf(0,fminf(1,(x*dx+y*dy)/(dx*dx+dy*dy)));
        x -= f*dx;
        y -= f*dy;
        if (x*x+y*y < 30*30) return 0;
    }
    return w->pushPlayer(w->movement,to);
}

enum HullCheck { HULL_PROBE, HULL_APPROACH, HULL_STEP };
static int CheckHull(SpSquad *s, SpSoldier *a, const float *p, int stance, enum HullCheck mode)
{
    float *from = Pos(s, a);
    int player = 0;
    if (OutsideArea(s,a,p) || !s->nav->trace || !NavSafeSegment(s->nav, from, p, a->agent.team) ||
        s->nav->trace(s->nav->context, from, p, stance | NAV_WALK))
        return 0;
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *b = s->soldiers+i;
        if (a == b || !BlocksWalk(s,b))
            continue;
        float idle[3];
        const float *q = BodyOrigin(s,b,idle);
        float x = p[0]-q[0], y = p[1]-q[1];
        /* A pair of authored animation starts can be a fraction of
           a unit closer than the two nominal player hulls. Allow for
           rounding only while walking to a partner's precise mark. */
        float width = q == idle && a->order == ACT_POSITION &&
                      NavDistance2(p,a->position) <= NAV_WALK_UNITS*NAV_WALK_UNITS ? 29.5f : 30;
        if (fabsf(p[2]-q[2]) < 72 && x*x+y*y < width*width &&
            NavDistance2(p, q) <= NavDistance2(from, q)) {
            if (mode == HULL_PROBE || b->agent.who.slot || !CanPush(s,a)) return 0;
            player = 1;
        }
    }
    /* The final mark can be occupied by the player. Permit the
       approach, then test each actual step before moving either body. */
    return !player || mode == HULL_APPROACH || MakeRoom(s,a,p);
}

static int ClearHull(SpSquad *s, SpSoldier *a, const float *p, int stance)
{
    return CheckHull(s,a,p,stance,HULL_PROBE);
}

static int WalkClear(SpSquad *s, SpSoldier *a, const float *p)
{
    return a->noclip || CheckHull(s,a,p,a->stance,HULL_STEP);
}

static int Clear(SpSquad *s, SpSoldier *a, const float *p)
{
    return a->noclip || ClearHull(s,a,p,a->stance);
}

/* Two ranks can pin one another against a stair wall. Only a follower
   gives ground, and only to a live teammate immediately ahead. Let the
   back rank make room for the front rank on the next decision. */
static int GiveWay(SpSquad *s, SpSoldier *a, float *next, const float *to)
{
    if (!s->scripted || a->order != ACT_FOLLOW) return 0;
    float *p = Pos(s,a);
    if (!NavWalkStep(p,to,next)) return 0;
    float dx = next[0]-p[0], dy = next[1]-p[1];
    for (unsigned i = 0; i < s->count; ++i) {
        SpSoldier *b = s->soldiers+i;
        if (b == a || b->noclip || !b->agent.who.slot || b->agent.team != a->agent.team ||
            !Alive(s,b) || !(s->nav->world->bodies[b->agent.who.slot].contents & 0x02000000))
            continue;
        float idle[3];
        const float *q = BodyOrigin(s,b,idle);
        float x = next[0]-q[0], y = next[1]-q[1];
        if (fabsf(next[2]-q[2]) >= 72 || x*x+y*y >= 30*30 ||
            NavDistance2(next,q) > NavDistance2(p,q)) continue;
        next[2] = p[2];
        for (int side = 1; side >= -1; --side) {
            float scale = side ? .70710678f : 1;
            next[0] = p[0] - (dx + side*dy)*scale;
            next[1] = p[1] - (dy - side*dx)*scale;
            if (Clear(s,a,next)) return 1;
        }
        return 0;
    }
    return 0;
}

static float Stride(SpSquad *s, SpSoldier *a)
{
    float run = s->followStep;
    if (!s->scripted || a->stance != NAV_STAND || !(run > NAV_WALK_UNITS && run <= 12))
        return NAV_WALK_UNITS;
    if (a->order == ACT_FOLLOW && !a->follow.slot &&
        NavDistance2(Pos(s,a),Host(s)->entities[0].pose.origin) >= 192*192)
        return run;
    /* set_forcegoal suppresses sight to keep the actor on the path.
       For a point mark, walk when the requested arrival diameter is
       narrower than a running stride. Leave cover and area goals alone. */
    if (a->order != ACT_NODE || a->goal < 0 || a->volume.generation || a->target.generation ||
        a->sight2 > 1 || a->radius <= 0 || !(s->walkStep > 0 && s->walkStep < NAV_WALK_UNITS))
        return NAV_WALK_UNITS;
    NavNode *mark = s->nav->nodes+a->goal;
    if (mark->cover || s->nav->world->bodies[mark->id.slot].radius > 0) return NAV_WALK_UNITS;
    return a->radius*2 < run ? s->walkStep : run;
}

static int Walk(SpSquad *s, SpSoldier *a, const float *to)
{
    float *p = Pos(s, a), next[3];
    if (!NavWalkStep(p,to,next)) return 1;
    float stride = Stride(s,a);
    if (stride < NAV_WALK_UNITS) {
        float d = sqrtf(NavDistance2(p,to));
        if (d > stride)
            for (int k = 0; k < 3; ++k) next[k] = p[k]+(to[k]-p[k])*(stride/d);
    }
    if (!WalkClear(s, a, next)) {
        float dx = next[0]-p[0], dy = next[1]-p[1];
        if (dx == 0 && dy == 0)
            return 0;
        float forwardX = dx, forwardY = dy;
        /* After going around a squadmate, the soldier may be on
           the wrong side of a corner. At a wall, try the sidestep
           toward the walking link first. Both steps still need the
           full clearance check. Keep the usual side for traffic. */
        if (s->scripted && a->anchor >= 0 && a->next >= 0 && s->nav->trace) {
            const float *anchor = s->nav->nodes[a->anchor].pos;
            float left = dx*(anchor[1]-p[1]) - dy*(anchor[0]-p[0]);
            if (left < 0 && s->nav->trace(s->nav->context,p,next,a->stance)) {
                dx = -dx;
                dy = -dy;
            }
        }
        next[2] = p[2];
        next[0] = p[0]-dy;
        next[1] = p[1]+dx;
        if (!Clear(s, a, next)) {
            next[0] = p[0]+dy;
            next[1] = p[1]-dx;
            if (!Clear(s, a, next)) {
                /* Keep both diagonal approaches before giving way in a
                   crowded stairwell. Every candidate uses the same hull. */
                int clear = 0;
                if (s->scripted && a->anchor >= 0 && a->next >= 0) {
                    float x = forwardX*sqrtf(.5f), y = forwardY*sqrtf(.5f);
                    next[0] = p[0]+x-y;
                    next[1] = p[1]+y+x;
                    clear = Clear(s,a,next);
                    if (!clear) {
                        next[0] = p[0]+x+y;
                        next[1] = p[1]+y-x;
                        clear = Clear(s,a,next);
                    }
                }
                if (!clear) {
                    if (!GiveWay(s,a,next,to)) return 0;
                    Log(s,a,"yield");
                } else Log(s,a,"diagonal");
            } else Log(s,a,"sidestep");
        } else Log(s,a,"sidestep");
    } else if (stride > NAV_WALK_UNITS) {
        /* Finish a standing run stride in a second swept step. Never
           lengthen a sidestep or carry excess distance past a corner. */
        memcpy(p,next,sizeof(next));
        float d = sqrtf(NavDistance2(p,to));
        if (d > 0) {
            float scale = fminf(1,(stride-NAV_WALK_UNITS)/d);
            for (int k = 0; k < 3; ++k) next[k] = p[k]+(to[k]-p[k])*scale;
            if (!WalkClear(s,a,next)) memcpy(next,p,sizeof(next));
        }
    }
    memcpy(p, next, sizeof(next));
    s->moves++;
    return 1;
}

static int ScriptWalk(SpSquad *s, SpSoldier *a)
{
    return s->scripted && a->order == ACT_NODE &&
           s->goalListener && s->goalListener(a->agent.who);
}

static int Occupied(SpSquad *s, SpSoldier *a, int node)
{
    const float *p = s->nav->nodes[node].pos;
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *b = s->soldiers+i;
        if (b == a || !BlocksWalk(s,b))
            continue;
        float idle[3];
        const float *q = BodyOrigin(s,b,idle);
        float dx = p[0]-q[0], dy = p[1]-q[1];
        if (fabsf(p[2]-q[2]) >= 72 || dx*dx+dy*dy >= 30*30) continue;
        /* Opposing walkers can both turn back before they meet. Let
           a scripted walk approach a follower far enough for the
           ordinary hull tests and local sidesteps to take over. */
        if (b->order == ACT_FOLLOW && b->agent.team == a->agent.team &&
            !b->passive && !b->hopStep && !b->volume.generation && b->agent.who.slot &&
            a->anchor >= 0 && node != a->anchor && ScriptWalk(s,a)) {
            const NavLink *edge = NavEdge(s->nav,a->anchor,node);
            if (edge && !edge->ladder && !edge->clearance) continue;
        }
        return 1;
    }
    return 0;
}

static const char *Traverse(SpSquad *s, SpSoldier *a)
{
    Nav *g = s->nav;
    float next[3];
    const NavLink *edge = NavEdge(g,a->anchor,a->next);
    if (!edge) return "no-edge";
    int climb = edge->ladder;
    const float *from = g->nodes[a->anchor].pos, *to = g->nodes[a->next].pos;
    int steps = climb ? NavClimbSteps(from,to) : NavArcSteps(edge);
    if (climb) {
        NavClimbPoint(from,to,a->hopStep+1,next);
        float yaw = atan2f(to[1]-from[1],to[0]-from[0])*57.29578f;
        if (to[2] < from[2] && a->hopStep >= NAV_MOUNT_STEPS) yaw += 180;
        Host(s)->entities[a->agent.who.slot].pose.angles[1] = yaw;
    } else NavHopPoint(from,to,a->hopRise,a->hopStep+1,steps,edge->wallHop,next);
    int hull = climb ? NAV_CROUCH|NAV_AIR|NAV_CLIMB : NavArcHull(edge);
    if (!ClearHull(s,a,next,hull))
        return climb ? "blocked-ladder" : "blocked-hop";
    memcpy(Pos(s,a),next,sizeof(next));
    s->moves++;
    if (++a->hopStep == steps) {
        a->anchor = a->next;
        a->next = -1;
        a->hopStep = a->hopRise = 0;
    }
    if (climb) return to[2] < from[2] ? "ladder-down" : "ladder-up";
    if (edge->ledge == NAV_HIGH_DROP) return "high-drop";
    if (edge->ledge == NAV_CROUCH_JUMP) return "crouch-jump-down";
    if (edge->ledge) return edge->ledge == NAV_STEP_DOWN ? "step-down" : "step-up";
    return edge->window ? "window-climb" : edge->drop ? "jump-down" : "wall-hop";
}

/* A placement animation can leave the actor at a scripted mark beside
   the actual ladder. Approach the first rung with the climbing hull
   when the next authored edge leads up toward the assigned goal. */
static const char *MountLadder(SpSquad *s, SpSoldier *a, int goal)
{
    Nav *g = s->nav;
    float *p = Pos(s,a);
    if (!s->scripted || g->nodes[goal].pos[2] < p[2]+64) return NULL;
    for (unsigned i = 0; i < g->count; ++i) {
        NavNode *begin = g->nodes+i;
        float d2 = NavDistance2(begin->pos,p);
        if (d2 > 32*32) continue;
        for (unsigned j = 0; j < begin->count; j++) {
            const NavLink *link = g->links+begin->first+j;
            if (!link->ladder || !NavAllowed(g,i,a->agent) || !NavOpen(g,i,link->to,a->agent) ||
                NavNext(g,i,goal,a->agent,NULL) != (int)link->to) continue;
            if (d2 > .01f) {
                float next[3], step = fminf(1,6/sqrtf(d2));
                for (int k = 0; k < 3; k++) next[k] = p[k]+(begin->pos[k]-p[k])*step;
                if (!ClearHull(s,a,next,NAV_CLIMB|NAV_AIR|NAV_CROUCH)) return "blocked-mount";
                memcpy(p,next,sizeof(next));
                s->moves++;
                return "approach-ladder";
            }
            a->anchor = i;
            a->next = link->to;
            return Traverse(s,a);
        }
    }
    return NULL;
}

/* A teammate at a group mark can fill the middle of a passage even
   when neither endpoint is occupied. Probe one body width on both sides.
   Away from the destination in open ground a sidestep is enough. */
static int NarrowPassage(Nav *g, const float *p, int stance)
{
    float side[3];
    for (int axis = 0; axis < 2; axis++) {
        memcpy(side,p,sizeof(side));
        side[axis] -= 30;
        if (!g->trace(g->context,p,side,stance)) continue;
        side[axis] += 60;
        if (g->trace(g->context,p,side,stance)) return 1;
    }
    return 0;
}

/* Look for a complete alternative from the junction. Excluding just the
   next node can send a soldier back into the same occupied corridor.
   The temporary hulls belong only to this search. Keep the usual route
   when there is no other way, and still check every step on the ground. */
static int RegroupRoute(SpSquad *s, SpSoldier *a, int goal, int next)
{
    Nav *g = s->nav;
    if (!s->scripted || !g->trace || (a->order != ACT_NODE && a->order != ACT_POSITION) || next < 0)
        return next;
    /* JoinLink can be looking for an exit before reaching a junction
       occupied by the group itself. Let it test the alternate link
       from the soldier's actual position as well. */
    if (NavDistance2(Pos(s,a),g->nodes[a->anchor].pos) > .01f) {
        if (!Occupied(s,a,a->anchor)) return next;
    } else if (next == goal) return next;
    Nav plan;
    unsigned count = g->dangerCount;
    for (unsigned i = 0; i < s->count && count < sizeof(plan.dangers)/sizeof(*plan.dangers); ++i) {
        SpSoldier *b = s->soldiers+i;
        if (!b->arrived || b->order != ACT_NODE || b->goal < 0 || b->goal == goal ||
            b->noclip || b->passive || b->volume.generation || b->agent.team != a->agent.team ||
            b->radius <= a->radius || !Alive(s,b) ||
            !(g->world->bodies[b->agent.who.slot].contents & 0x02000000)) continue;
        NavNode *group = g->nodes+b->goal;
        if (g->world->bodies[group->id.slot].radius <= 0 ||
            (a->order == ACT_NODE && NavDistance2(group->pos,g->nodes[goal].pos) > b->radius*b->radius)) continue;
        float idle[3];
        const float *p = BodyOrigin(s,b,idle);
        /* Plan the last bend before the direct approach takes over.
           A sidestep there can lose sight of the mark and send the
           soldier back to the same junction on every attempt. */
        if (a->order == ACT_NODE && NavDistance2(p,g->nodes[goal].pos) > NAV_APPROACH*NAV_APPROACH &&
            !NarrowPassage(g,p,a->stance)) continue;
        if (count == g->dangerCount) plan = *g;
        plan.dangers[count++] = (NavDanger){.pos={p[0],p[1],p[2]-72},.radius=30,.height=144,
                                            .teams=a->agent.team,.expires=Host(s)->state.tick+1};
    }
    if (count == g->dangerCount) return next;
    plan.dangerCount = count;
    int other = NavNext(&plan,a->anchor,goal,a->agent,NULL);
    return other >= 0 && !Occupied(s,a,other) ? other : next;
}

static int NextLink(SpSquad *s, SpSoldier *a, int goal)
{
    Nav *g = s->nav;
    const float *follow = NULL;
    if (s->scripted && a->order == ACT_FOLLOW && !a->friendlyChain.generation && a->agent.avoid < 0) {
        SpEntity *target = SpResolve(Host(s),a->follow);
        if (target) follow = target->pose.origin;
    }
    float radius = s->scripted && a->order == ACT_NODE && goal == a->goal && !a->volume.generation &&
        g->world->bodies[g->nodes[goal].id.slot].radius > 0 ? a->radius : 0;
    const NavNode *mark = g->nodes+goal;
    if (s->scripted && a->order == ACT_NODE && !a->volume.generation && !radius &&
        !mark->count && (mark->flags & 1))
        return NavNextToMark(g,a->anchor,goal,a->agent,a->stance);
    int turn;
    int first = NavWalkPlan(g,a->anchor,goal,a->agent,radius,follow,&turn);
    int next = RegroupRoute(s,a,goal,first);
    /* A short way back to a junction can lead straight into the same
       parked vehicle. Check the exit as well as the approach before
       abandoning a detour. Keep the checks local to this decision. */
    if (!s->scripted || !g->trace || next < 0 || a->noclip) return next;
    NavAgent route = a->agent;
    route.stances |= NAV_WALK;
    if (NavOpen(g,a->anchor,next,route) &&
        (first != next || turn < 0 || NavOpen(g,next,turn,route))) return next;
    int other = NavWalkPlan(g,a->anchor,goal,route,radius,follow,NULL);
    if (other >= 0 && other != goal && Occupied(s,a,other))
        other = NavDetour(g,a->anchor,goal,route,other);
    return other >= 0 ? other : next;
}

/* An isolated mark or a crowd can cut off the start of the route.
   Check the floor along a longer join before walking toward the
   nearest linked node that offers a route to this order. */
static int LeaveMark(SpSquad *s, SpSoldier *a, int goal)
{
    Nav *g = s->nav;
    if (!s->scripted) return 0;
    const float *p = Pos(s,a);
    int best = -1;
    float distance = 0;
    for (unsigned i = 0; i < g->count; ++i) {
        const NavNode *n = g->nodes+i;
        if (!n->count || (int)i == a->anchor) continue;
        float d = NavDistance2(p,n->pos);
        if ((best >= 0 && d >= distance) || d > NAV_APPROACH*NAV_APPROACH ||
            !NavAllowed(g,i,a->agent) || !Clear(s,a,n->pos)) continue;
        if (d > NAV_WALK_UNITS*NAV_WALK_UNITS &&
            (!g->groundMarks || !NavWalkClear(g,p,n->pos,a->stance))) continue;
        int next = NavNext(g,i,goal,a->agent,NULL);
        if (next < 0 || next == a->anchor) continue;
        best = i;
        distance = d;
    }
    if (best < 0 || !Walk(s,a,g->nodes[best].pos)) return 0;
    a->anchor = best;
    return 1;
}

/* A spawn can crowd the starting node. A new order mid-link can also
   send a soldier back through the squad. Only join a nearby walking
   link when the anchor is occupied or the step back is blocked. */
static int JoinLink(SpSquad *s, SpSoldier *a, int goal)
{
    Nav *g = s->nav;
    if (!s->scripted || a->anchor == goal) return 0;
    const float *p = Pos(s,a), *from = g->nodes[a->anchor].pos;
    float step[3];
    if (!Occupied(s,a,a->anchor) &&
        (!NavWalkStep(p,from,step) || ClearHull(s,a,step,a->stance))) return 0;
    int next = NextLink(s,a,goal);
    if (next < 0 || Occupied(s,a,next)) return 0;
    const NavLink *edge = NavEdge(g,a->anchor,next);
    if (!edge || edge->clearance || edge->ladder) return 0;
    const float *to = g->nodes[next].pos;
    float dot = 0, length2 = NavDistance2(from,to);
    for (int k = 0; k < 3; k++) dot += (p[k]-from[k])*(to[k]-from[k]);
    float t = length2 > 0 ? fminf(1,fmaxf(0,dot/length2)) : 0;
    float closest[3];
    for (int k = 0; k < 3; k++) closest[k] = from[k]+t*(to[k]-from[k]);
    if (NavDistance2(p,closest) > 36*36) return 0;
    int stance = NavStance((edge->stances ? edge->stances : g->nodes[next].stance) & a->agent.stances);
    if (!ClearHull(s,a,g->nodes[next].pos,stance)) return 0;
    a->stance = stance;
    a->next = next;
    return 1;
}

/* A second occupied junction can otherwise make the search alternate
   between two neighbours indefinitely. Only round a walking corner when
   the whole shortcut is clear. Walk still checks each step for actors. */
static int RoundCorner(SpSquad *s, SpSoldier *a, int goal)
{
    if (!s->scripted || a->agent.avoid < 0) return 0;
    Nav *g = s->nav;
    int corner = a->next;
    const NavLink *in = NavEdge(g,a->anchor,corner);
    if (!in || in->ladder || in->clearance) return 0;
    int after = NavNext(g,corner,goal,a->agent,NULL);
    if (after < 0 || after == a->anchor || Occupied(s,a,after)) return 0;
    const NavLink *out = NavEdge(g,corner,after);
    if (!out || out->ladder || out->clearance) return 0;
    int stance = NavStance((out->stances ? out->stances : g->nodes[after].stance) & a->agent.stances);
    if (!ClearHull(s,a,g->nodes[after].pos,stance)) return 0;
    a->anchor = corner;
    a->next = after;
    return 1;
}

static const char *Advance(SpSquad *s, SpSoldier *a, const float *to, int goal)
{
    Nav *g = s->nav;
    if (a->noclip) {
        Walk(s,a,to);
        return "noclip";
    }
    /* Take a short final approach from a waypoint or a new position.
       A brief opening halfway around a corner can close after one
       step and send the soldier back to the same waypoint forever. */
    if (s->scripted && a->next < 0 && NavDistance2(Pos(s,a),to) < NAV_APPROACH*NAV_APPROACH &&
        CheckHull(s,a,to,a->stance,HULL_APPROACH) && Walk(s,a,to)) {
        a->anchor = a->next = -1;
        return "approach-mark";
    }
    if (goal < 0)
        goal = NavNearest(g, to, a->agent);
    if (goal < 0)
        return "no-goal-node";
    if (a->anchor < 0)
        a->anchor = NavNearest(g, Pos(s, a), a->agent);
    if (a->anchor < 0)
        return "no-start-node";
    if (goal != a->goal && a->order != ACT_NODE) {
        /* A moving leader can cross several node boundaries while a
           follower is on one link. Finish that link before replanning,
           unless the leader has doubled back to our starting node. */
        if (a->order != ACT_FOLLOW || goal == a->anchor)
            a->next = -1;
        a->goal = goal;
    }
    const char *climb = MountLadder(s,a,goal);
    if (climb) return climb;
    NavNode *from = g->nodes+a->anchor;
    if (a->agent.avoid >= 0 && !Occupied(s, a, a->agent.avoid))
        a->agent.avoid = -1;
    if (a->next >= 0 && a->next != goal && Occupied(s, a, a->next))
        a->agent.avoid = a->next;
    if (a->next >= 0 && !NavOpen(g, a->anchor, a->next, a->agent)) {
        Log(s, a, "replan");
        a->next = -1;
    }
    if (a->next < 0 && a->anchor != goal && !from->count && LeaveMark(s,a,goal))
        return "leave-mark";
    if (a->next < 0 && NavDistance2(Pos(s, a), from->pos) > .01f) {
        if (!JoinLink(s,a,goal)) {
            if (Walk(s,a,from->pos)) return "approach-anchor";
            if (a->order == ACT_NODE && a->anchor != goal && from->count &&
                Occupied(s,a,a->anchor) && LeaveMark(s,a,goal)) return "leave-crowd";
            return "blocked-anchor";
        }
    }
    if (a->anchor == goal)
        return Walk(s, a, to) ? "approach-goal" : "blocked-goal";
    if (a->next < 0) {
        a->next = NextLink(s,a,goal);
        if (a->next < 0)
            return "no-route";
    }
    if (a->next != goal && Occupied(s, a, a->next) && !RoundCorner(s,a,goal)) {
        /* Two occupied exits can alternate forever. At a junction,
           try a route around both before waiting for a place to open. */
        int next = -1;
        if (s->scripted && a->agent.avoid >= 0 && NavDistance2(Pos(s,a),from->pos) <= .01f)
            next = NavDetour(g,a->anchor,goal,a->agent,a->next);
        if (next < 0 || (next != goal && Occupied(s,a,next))) {
            a->agent.avoid = a->next;
            a->next = -1;
            return "occupied";
        }
        a->next = next;
    }
    NavNode *dest = g->nodes+a->next;
    const NavLink *edge = NavEdge(g,a->anchor,a->next);
    if (!edge) return "no-edge";
    if (edge->clearance || edge->ladder) {
        if (OutsideArea(s,a,dest->pos)) return "outside-area";
        a->hopRise = edge->clearance;
        return Traverse(s,a);
    }
    a->stance = NavStance((edge->stances ? edge->stances : dest->stance) & a->agent.stances);
    float side[3];
    if (s->scripted && NavDistance2(Pos(s,a),from->pos) <= .01f &&
        NavDoorStep(g,from,dest,a->stance,side)) {
        if (!Clear(s,a,side)) return "blocked-step";
        memcpy(Pos(s,a),side,sizeof(side));
        s->moves++;
        return "door-step";
    }
    if (!Walk(s, a, dest->pos))
        return "blocked-step";
    if (NavDistance2(Pos(s, a), dest->pos) <= .01f) {
        a->anchor = a->next;
        a->next = -1;
    }
    return "advance";
}

static int AtGoal(SpSquad *s, SpSoldier *a, const float *from, const float *to, float radius)
{
    return NavDistance2(from,to) <= radius*radius &&
           (!a->volume.generation || (s->inVolume && s->inVolume(a->volume,from)));
}

/* A regroup area can span the only doorway. Once a teammate with
   a tighter order runs out of room on a walking link, the waiting
   soldier can take one step without leaving the assigned area.
   A follower can also be standing on the destination itself. */
static void ClearPassage(SpSquad *s, SpSoldier *a, const float *to, float radius)
{
    int follower = a->order == ACT_FOLLOW;
    if (!s->scripted || !a->arrived || !a->agent.who.slot ||
        a->noclip || a->volume.generation || radius < NAV_WALK_UNITS ||
        (!follower && (a->order != ACT_NODE || s->nav->nodes[a->goal].cover)) ||
        !(s->nav->world->bodies[a->agent.who.slot].contents & 0x02000000)) return;
    float *p = Pos(s,a);
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *b = s->soldiers+i;
        /* A broad formation radius may stop the front rank halfway
           down a shared link. Let the following rank pass through. */
        int sameLink = follower && a->friendlyChain.generation &&
                       b->order == ACT_FOLLOW && b->friendlyChain.generation &&
                       b->anchor == a->anchor && b->next == a->next;
        if (b->arrived || b->passive || b->noclip || b->agent.team != a->agent.team ||
            b->next < 0 || b->anchor < 0 || b->hopStep || !Alive(s,b)) continue;
        if (!sameLink && (b->radius >= radius ||
            (b->order != ACT_NODE && !(follower && b->order == ACT_POSITION)))) continue;
        if (follower && !sameLink) {
            int onMark = b->next == b->goal && (b->order == ACT_POSITION ?
                NavDistance2(p,b->position) < 30*30 :
                b->goal == a->anchor && NavDistance2(p,s->nav->nodes[b->goal].pos) < 30*30);
            if (!onMark && !ScriptWalk(s,b)) continue;
        } else if (!follower && b->goal == a->goal) continue;
        const float *q = Pos(s,b);
        if (fabsf(q[0]-p[0]) > 30+NAV_WALK_UNITS || fabsf(q[1]-p[1]) > 30+NAV_WALK_UNITS)
            continue;
        float step[3];
        if (!NavWalkStep(q,s->nav->nodes[b->next].pos,step)) continue;
        float x = step[0]-p[0], y = step[1]-p[1];
        if (x*x+y*y >= 30*30 || fabsf(step[2]-p[2]) >= 72 ||
            NavDistance2(step,p) >= NavDistance2(q,p)) continue;
        const NavLink *edge = NavEdge(s->nav,b->anchor,b->next);
        if (!edge || edge->clearance || edge->ladder || !s->nav->trace) continue;
        /* A jamb can clip the sweep to the follower's centre. For a
           waiting script, check the actual footstep that would meet
           the follower. The sidestep still needs its own clear walk. */
        const float *end = (sameLink || (follower && ScriptWalk(s,b))) ? step : p;
        if (s->nav->trace(s->nav->context,q,end,b->stance)) continue;
        float dx = step[0]-q[0], dy = step[1]-q[1];
        float left[] = {q[0]-dy,q[1]+dx,q[2]}, right[] = {q[0]+dy,q[1]-dx,q[2]};
        if (!follower && (Clear(s,b,left) || Clear(s,b,right))) continue;
        const float delta[][2] = {{-dy,dx},{dy,-dx},{dx,dy}};
        for (unsigned j = 0; j < sizeof(delta)/sizeof(*delta); j++) {
            float dest[] = {p[0]+delta[j][0],p[1]+delta[j][1],p[2]};
            if (NavDistance2(dest,q) <= NavDistance2(p,q) || !AtGoal(s,a,dest,to,radius) ||
                !Clear(s,a,dest) || !NavWalkClear(s->nav,p,dest,a->stance)) continue;
            memcpy(p,dest,sizeof(dest));
            s->moves++;
            Log(s,a,"make-room");
            return;
        }
    }
}

/* A stand cover mark describes the exposed firing pose. While idle
   the soldier can hide below it and look out from the standing pose. */
static int StandCover(SpSquad *s, SpSoldier *a)
{
    if (!s->scripted || a->cover < 0 || !(a->agent.stances & NAV_CROUCH) ||
        !(a->agent.stances & NAV_STAND)) return 0;
    NavNode *n = s->nav->nodes+a->cover;
    /* A follower can wait low at a corner that permits both poses. */
    if (a->order == ACT_FOLLOW && (n->stance & NAV_STAND) && (n->stance & NAV_CROUCH)) return 1;
    return n->type && !strcmp(n->type,"Cover Stand");
}

static int Arrive(SpSquad *s, SpSoldier *a, int node)
{
    if (node >= 0)
        a->stance = NavStance(s->nav->nodes[node].stance & a->agent.stances);
    if (node >= 0 && node == a->cover && !a->target.generation && StandCover(s,a))
        a->stance = NAV_CROUCH;
    if (!a->arrived && a->order != ACT_AUTO) {
        /* A scripted mark includes its facing. Apply it once before
           goal wakes the script, leaving later animation turns alone. */
        if (node >= 0 && (a->order == ACT_NODE || a->order == ACT_FOLLOW)) {
            int facing = a->cover >= 0 ? a->cover : node;
            SpEntity *mark = SpResolve(Host(s),s->nav->nodes[facing].id);
            SpEntity *actor = SpResolve(Host(s),a->agent.who);
            if (mark && actor)
                memcpy(actor->pose.angles,mark->pose.angles,sizeof(actor->pose.angles));
        }
        if (!SpEmit(Host(s), a->agent.who, "goal")) return 0;
    } else if (a->arrived && a->pendingGoal && a->order == ACT_NODE &&
               s->goalListener && s->goalListener(a->agent.who)) {
        /* This order reached its mark before the script started waiting.
           AtGoal just checked the distance and volume again. */
        if (!SpEmit(Host(s), a->agent.who, "goal")) return 0;
    }
    a->arrived = 1;
    Log(s, a, "arrived");
    return 1;
}

/* The nearest node can be an isolated marker. Accept the same
   unobstructed final approach used by Advance in that case. */
int ActorCanReachMark(SpSquad *s, SpSoldier *a, int start, int goal)
{
    Nav *g = s->nav;
    if (NavNext(g,start,goal,a->agent,NULL) >= 0) return 1;
    const float *to = g->nodes[goal].pos;
    return g->groundMarks && g->trace && NavDistance2(Pos(s,a),to) < NAV_APPROACH*NAV_APPROACH &&
           Clear(s,a,to) && NavWalkClear(g,Pos(s,a),to,a->stance);
}

/* A squad sent to hold an area can spread out among its cover
   positions. Keep the assigned goal for script queries. A waiting
   path chain still gets its ordinary arrival at the perimeter. */
static int AreaCover(SpSquad *s, SpSoldier *a, int goal)
{
    Nav *g = s->nav;
    if (a->arrived || a->volume.generation ||
        NavDistance2(Pos(s,a),g->nodes[goal].pos) > a->radius*a->radius) return -1;
    unsigned j;
    for (j = 0; j < s->count; ++j) {
        SpSoldier *b = s->soldiers+j;
        if (b != a && b->order == ACT_NODE && b->goal == goal &&
            b->agent.team == a->agent.team && Alive(s,b)) break;
    }
    if (j == s->count) return -1;
    int start = NavNearest(g,Pos(s,a),a->agent), best = -1;
    if (start < 0) return -1;
    float distance = INFINITY;
    for (unsigned i = 0; i < g->count; ++i) {
        NavNode *n = g->nodes+i;
        if (!n->cover || NavDistance2(n->pos,g->nodes[goal].pos) > a->radius*a->radius ||
            !NavAllowed(g,i,a->agent)) continue;
        float d = NavDistance2(n->pos,Pos(s,a));
        if (d >= distance) continue;
        if (ActorCanReachMark(s,a,start,i)) {
            distance = d;
            best = i;
        }
    }
    if (best < 0 || !NavClaim(g,best,a->agent)) return -1;
    a->next = -1;
    memcpy(a->position,Pos(s,a),sizeof(a->position));
    return best;
}

/* A claimed mark can become unreachable as the squad moves. Sidesteps
   count as walking, so compare actual distance to the mark. The script
   only requires the squad to hold the area. */
static int StalledInArea(SpSquad *s, SpSoldier *a, unsigned tick)
{
    if (!tick || tick % (2000 / SP_TICK_MS)) return 0;
    const float *to = s->nav->nodes[a->cover].pos;
    float d = NavDistance2(Pos(s,a),to);
    if (d <= .01f) return 0;
    if (sqrtf(d)+1 >= sqrtf(NavDistance2(a->position,to))) return 1;
    memcpy(a->position,Pos(s,a),sizeof(a->position));
    return 0;
}

static int Think(SpSquad *s, SpSoldier *a)
{
    unsigned tick = Host(s)->state.tick;
    if (a->hopStep) {
        if (a->anchor < 0 || a->next < 0) return 0;
        Log(s,a,Traverse(s,a));
        return 1;
    }
    if (tick < a->painUntil) {
        Log(s, a, "flinch");
        return 1;
    }
    /* During a scripted ceasefire an automatic chain follower must
       stay with the squad instead of pursuing a visible opponent. */
    int hidden = a->arrived && a->stance == NAV_CROUCH && StandCover(s,a);
    if (hidden) a->stance = NAV_STAND;
    SpSoldier *enemy = s->scripted && a->pacifist && a->order == ACT_AUTO ? NULL : Acquire(s,a);
    if (hidden && !enemy) a->stance = NAV_CROUCH;
    float eye[3], target[3];
    if (enemy) {
        ActorEye(s,enemy,target);
        ActorEye(s,a,eye);
        /* Follow the opponent during the aim and recovery periods too.
           Only the combat adapter owns facing during these decisions. */
        if (s->engage && !a->pacifist && (target[0] != eye[0] || target[1] != eye[1]))
            Host(s)->entities[a->agent.who.slot].pose.angles[1] =
                atan2f(target[1]-eye[1],target[0]-eye[0])*57.29578f;
        if (!a->pacifist && tick >= a->fireAt) {
            if (s->engage) {
                if (ActorSafe(s,a,eye,target)) s->engage(a->agent.who);
                else Log(s,a,"hold-fire");
                if (!Alive(s,enemy)) enemy = NULL;
            } else if (ActorSafe(s, a, eye, target)) {
                s->seed = s->seed*1664525u+1013904223u;
                a->fireAt = tick+6+(s->seed >> 30);
                s->shots++;
                Log(s, a, "fire");
                ActorHear(s, a->agent.team, Pos(s, a), 640);
                if (!ActorDamage(s, enemy, 20))
                    return 0;
                if (!Alive(s, enemy))
                    enemy = NULL;
            } else
                Log(s, a, "hold-fire");
        }
    }
    const float *to = NULL;
    int node = -1;
    float radius = a->radius;
    switch (a->order) {
    case ACT_NODE:
    case ACT_COVER:
        node = a->goal;
        /* A group can share a scripted destination with a radius. Exact
           cover slots and marks without an arrival area still require
           the soldier to reach the point. */
        if (!s->scripted || a->order == ACT_COVER || node < 0 ||
            s->nav->world->bodies[s->nav->nodes[node].id.slot].radius <= 0)
            radius = .1f;
        else {
            radius = fmaxf(.1f,a->radius);
            if (!s->nav->nodes[node].cover) {
                if (a->cover >= 0 && (a->volume.generation ||
                    !s->nav->nodes[a->cover].cover || !NavAllowed(s->nav,a->cover,a->agent) ||
                    NavDistance2(s->nav->nodes[a->cover].pos,s->nav->nodes[node].pos) > radius*radius))
                    Release(s,a);
                if (a->cover >= 0 && StalledInArea(s,a,tick)) {
                    Log(s,a,"leave-cover");
                    Release(s,a);
                    a->anchor = a->next = a->agent.avoid = -1;
                } else if (a->cover < 0) {
                    a->cover = AreaCover(s,a,node);
                    /* Wake the waiting path script at the perimeter.
                       If it leaves the order in place, keep walking to
                       the reserved cover on the next tick. */
                    if (a->cover >= 0 && s->goalListener && s->goalListener(a->agent.who))
                        return Arrive(s,a,node);
                }
                if (a->cover >= 0) {
                    node = a->cover;
                    radius = .1f;
                }
            }
        }
        break;
    case ACT_POSITION:
        to = a->position;
        break;
    case ACT_FOLLOW: {
        radius = fmaxf(radius, 36);
        SpEntity *e = SpResolve(Host(s), a->follow);
        SpSoldier *leader = e ? ActorFor(s,a->follow) : NULL;
        if (leader && leader->agent.team == a->agent.team && leader->friendlyChain.generation)
            node = CallsFollowPoint(s,a,leader);
        if (a->cover >= 0 && node != a->cover) Release(s,a);
        SpId assignment = node >= 0 ? s->nav->nodes[node].id : (SpId){0};
        if (a->friendlyChain.generation != assignment.generation) {
            a->friendlyChain = assignment;
            a->arrived = 0;
        }
        if (node >= 0)
            radius = CallsFollowRadius(s,a);
        else if (e)
            to = e->pose.origin;
        else
            ActorOrder(s, a, ACT_HOLD, -1, NULL, (SpId){0});
        break;
    }
    case ACT_AUTO:
        if (!enemy && tick >= a->listenUntil) {
            /* The player's mark can change while a soldier is en route.
               Resolve one reachable destination and follow normal links. */
            int chain = CallsChainPoint(s,a);
            if (a->cover != chain) Release(s,a);
            if (chain >= 0) {
                node = chain;
                radius = a->radius;
                break;
            }
        }
        if (enemy && a->cover < 0 && (tick+a->agent.who.slot)%10 == 0) {
            int best = ActorCover(s, a, target);
            if (best >= 0 && NavClaim(s->nav, best, a->agent)) {
                a->cover = best;
                Log(s, a, "claim");
            }
        }
        if (a->cover >= 0) {
            node = a->cover;
            radius = .1f;
        } else if (enemy) {
            to = Pos(s, enemy);
            radius = 180;
        } else if (tick < a->listenUntil)
            to = a->heard;
        break;
    }
    if (node >= 0) {
        if (!NavAllowed(s->nav, node, a->agent)) {
            Release(s, a);
            Log(s, a, "unavailable");
            return 1;
        }
        if (s->nav->nodes[node].cover && a->cover != node) {
            if (!NavClaim(s->nav, node, a->agent)) {
                Log(s, a, "contested");
                return 1;
            }
            a->cover = node;
            Log(s, a, "reclaim");
        }
        to = s->nav->nodes[node].pos;
    }
    if (!to)
        Log(s, a, "hold");
    else if (AtGoal(s,a,Pos(s,a),to,radius)) {
        unsigned moves = s->moves;
        ClearPassage(s,a,to,radius);
        /* Announce arrival anywhere in the formation radius. Keep
           closing the last gap to cover if the direct step is free. */
        if (a->order == ACT_FOLLOW && node >= 0 && node == a->cover &&
            !a->target.generation && s->moves == moves && s->nav->trace) {
            float *p = Pos(s,a), step[3];
            if (NavWalkStep(p,to,step) && Clear(s,a,step) &&
                NavWalkClear(s->nav,p,step,a->stance)) {
                memcpy(p,step,sizeof(step));
                ++s->moves;
            }
        }
        return Arrive(s,a,node);
    } else {
        /* Taking cover inside the assigned area is still the same
           arrival. Do not send a second goal when the walk ends. */
        if (a->order != ACT_NODE || node == a->goal)
            a->arrived = a->pendingGoal = 0;
        const char *action = Advance(s, a, to, node);
        Log(s, a, action);
    }
    return 1;
}

/* Local trigger contents distinguish axis, allies and neutral actors.
   The map's team bits are in a different order from navigation masks.
   Test the final pose even for actors moved by an animation this tick. */
static int ActorContacts(SpSquad *s)
{
    int sampled = 0;
    SpWorld *w = s->nav->world;
    SpHost *h = w->host;
    for (unsigned i = 1; i < h->count; ++i) {
        SpBody *b = w->bodies+i;
        if ((b->trigger != SP_TOUCH && b->trigger != SP_ONCE) ||
            b->dead || b->fired || !b->brush || !SpResolve(h,b->id)) continue;
        const char *flags = SpRead(w->records+i,"spawnflags");
        int teams = flags ? atoi(flags) & 7 : 0;
        if (!teams) continue;
        for (unsigned j = 0; j < s->count; ++j) {
            SpSoldier *a = s->soldiers+j;
            int bit = a->agent.team == NAV_AXIS ? 1 : a->agent.team == NAV_ALLY ? 2 : 4;
            if (!(teams & bit) || !a->agent.who.slot || !Alive(s,a)) continue;
            if (!sampled) {
                if (!s->feet) s->feet = SpAlloc(h,s->capacity*sizeof(*s->feet));
                if (!s->feet) return 0;
                for (unsigned k = 0; k < s->count; ++k)
                    if (s->soldiers[k].agent.who.slot && Alive(s,s->soldiers+k))
                        ActorShotOrigin(s,s->soldiers+k,s->feet[k]);
                sampled = 1;
            }
            if (!s->inVolume(b->id,s->feet[j])) continue;
            if (!SpEmit(h,b->id,"trigger")) return 0;
            h->queue[h->pending-1].attacker = a->agent.who;
            if (b->trigger == SP_ONCE) {
                b->fired = 1;
                break;
            }
        }
    }
    return 1;
}

int ActorTick(SpSquad *s)
{
    if (s->nav->changed && s->nav->changed(s->nav->context))
        NavCheckLinks(s->nav);
    for (unsigned i = 0; i < s->count; i++) {
        SpSoldier *a = s->soldiers+i;
        if (!Alive(s, a))
            Release(s, a);
        else if (!a->passive) {
            if (!Think(s, a)) return 0;
        } else if (s->scripted && a->order == ACT_POSITION && !a->arrived && s->idleOrigin) {
            /* A script may restart the idle at every clip boundary. Test
               the body without walking or changing the clip. Its root
               and the next clip's start can round differently, so use
               the same tolerance as an exact node. */
            float idle[3], radius = fmaxf(.1f,a->radius);
            if (s->idleOrigin(a->agent.who,idle) && AtGoal(s,a,idle,a->position,radius) &&
                !Arrive(s,a,-1)) return 0;
        }
    }
    return (!s->inVolume || ActorContacts(s)) && (!s->log || !ferror(s->log));
}
