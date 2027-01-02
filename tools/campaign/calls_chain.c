#include "actor.h"
#include <float.h>
#include <stdlib.h>

/* NavLoad indexes nodes in entity order. Never reuse a slot from an
   earlier generation, even if a script replaced a member of the chain. */
static int FindMark(const Nav *g, SpId id)
{
    unsigned lo = 0, hi = g->count;
    while (lo < hi) {
        unsigned mid = lo+(hi-lo)/2;
        if (g->nodes[mid].id.slot < id.slot) lo = mid+1;
        else hi = mid;
    }
    if (lo == g->count || g->nodes[lo].id.slot != id.slot ||
        g->nodes[lo].id.generation != id.generation) return -1;
    return (int)lo;
}

/* Follow the player's progress down the named chain. Movement still
   goes through the normal route, hazard, collision and cover checks. */
int CallsChainPoint(SpSquad *s, SpSoldier *a)
{
    Nav *g = s->nav;
    SpHost *h = g->world->host;
    SpSoldier *player = ActorFor(s,h->entities[0].pose.id);
    if (!player || player == a || a->agent.team != player->agent.team ||
        !player->friendlyChain.generation) return -1;
    SpEntity *e = SpResolve(h,a->agent.who);
    if (!e) return -1;
    /* Stagger route searches across soldiers. A disabled or reassigned
       goal invalidates the cached route immediately. */
    if (s->scripted && a->goal >= 0 && (h->state.tick+a->agent.who.slot)%10 &&
        NavAllowed(g,a->goal,a->agent)) {
        SpId node = player->friendlyChain;
        for (unsigned j = 0; j < g->count && node.generation; ++j) {
            SpBody *mark = SpBodyFor(g->world,node);
            if (!mark) break;
            if (node.generation == g->nodes[a->goal].id.generation) return a->goal;
            node = mark->target;
            if (node.generation == player->friendlyChain.generation) break;
        }
    }
    int start = NavNearest(g,e->pose.origin,a->agent);
    if (start < 0) return -1;
    SpId first = player->friendlyChain, id = first;
    int best = -1;
    float distance = FLT_MAX;
    for (unsigned j = 0; j < g->count && id.generation; ++j) {
        SpBody *mark = SpBodyFor(g->world,id);
        if (!mark) break;
        int i = FindMark(g,id);
        if (i >= 0) {
            float d = NavDistance2(h->entities[0].pose.origin,g->nodes[i].pos);
            if (d < distance && NavAllowed(g,i,a->agent) &&
                NavNext(g,start,i,a->agent,NULL) >= 0) {
                best = i;
                distance = d;
            }
        }
        id = mark->target;
        if (id.generation == first.generation) break;
    }
    return best;
}

/* The world's target and nextTarget links already index the authored
   names. A chain can fork, so following target alone loses the rest
   of a row. Derive a list for each tree once, including its head. */
struct ChainMark {
    int parent, root, depth, next;
};

static struct ChainMark *IndexChain(SpSquad *s)
{
    Nav *g = s->nav;
    struct ChainMark *marks = SpAlloc(g->world->host,g->count*sizeof(*marks));
    if (!marks) return NULL;
    for (unsigned i = 0; i < g->count; ++i)
        marks[i] = (struct ChainMark){.parent=-1,.root=-1,.next=-1};
    for (unsigned i = 0; i < g->count; ++i) {
        if (g->nodes[i].flags & 2) continue;
        SpBody *from = SpBodyFor(g->world,g->nodes[i].id);
        for (SpBody *to = from ? SpBodyFor(g->world,from->target) : NULL;
             to; to = SpBodyFor(g->world,to->nextTarget)) {
            int j = FindMark(g,to->id);
            if (j < 0 || (g->nodes[j].flags & 2)) continue;
            /* Reject ambiguous predecessors and loops. */
            marks[j].parent = marks[j].parent == -1 ? (int)i : -2;
        }
    }
    for (unsigned i = 0; i < g->count; ++i) {
        if (marks[i].parent < 0 || marks[i].root != -1) continue;
        int j = i, depth = 0;
        while (marks[j].parent >= 0 && marks[j].root == -1) {
            marks[j].root = -2; /* on this walk */
            j = marks[j].parent;
            ++depth;
        }
        if (marks[j].root == -2 || marks[j].parent == -2) continue;
        if (marks[j].parent == -1) marks[j].root = j;
        int root = marks[j].root;
        depth += marks[j].depth;
        for (j = i; marks[j].root == -2; j = marks[j].parent) {
            marks[j].root = root;
            marks[j].depth = depth--;
            marks[j].next = marks[root].next;
            marks[root].next = j;
        }
    }
    return marks;
}

static int FreePosition(SpSquad *s, SpSoldier *a, int i)
{
    Nav *g = s->nav;
    if (!NavAllowed(g,i,a->agent)) return 0;
    for (unsigned j = 0; j < s->count; ++j) {
        SpSoldier *b = s->soldiers+j;
        if (b == a || b->agent.team != a->agent.team) continue;
        /* The radius of a formation mark can be smaller than a body.
           A follower cannot clear such a junction by sidestepping. */
        int passing = b->order == ACT_NODE && !b->arrived && !b->noclip && !b->passive &&
                      (b->next == i || b->anchor == i) && s->goalListener &&
                      NavDistance2(g->world->host->entities[b->agent.who.slot].pose.origin,
                                   g->nodes[i].pos) < 48*48 && s->goalListener(b->agent.who);
        if (!passing && (b->order != ACT_FOLLOW ||
            b->friendlyChain.generation != g->nodes[i].id.generation)) continue;
        SpBody *body = SpBodyFor(g->world,b->agent.who);
        if (body && !body->dead) return 0;
    }
    return 1;
}

static int Below(const struct ChainMark *marks, int i, int parent)
{
    if (parent < 0) return 0;
    for (; i >= 0; i = marks[i].parent)
        if (i == parent) return 1;
    return 0;
}

int CallsFollowLimit(SpSquad *s, SpSoldier *a, int upper)
{
    SpRecord *record = s->nav->world->records+a->agent.who.slot;
    const char *v = SpRead(record,upper ? "followmax" : "followmin");
    return v ? atoi(v) : upper ? -1 : -5;
}

float CallsFollowRadius(SpSquad *s, SpSoldier *a)
{
    SpBody *mark = SpBodyFor(s->nav->world,a->friendlyChain);
    float radius = mark && mark->radius > 0 ? mark->radius : a->radius;
    return radius < 4 ? 4 : radius;
}

/* followmin and followmax count links relative to the leader. While
   approaching a usable position, stagger route checks across the squad.
   A change of chain, range, owner or hazard takes effect immediately. */
int CallsFollowPoint(SpSquad *s, SpSoldier *a, SpSoldier *leader)
{
    Nav *g = s->nav;
    SpHost *h = g->world->host;
    int first = FindMark(g,leader->friendlyChain);
    if (first < 0 || !SpResolve(h,leader->friendlyChain)) return -1;
    int min = CallsFollowLimit(s,a,0), max = CallsFollowLimit(s,a,1);
    if (min > max) return -1;
    if (!s->chain) s->chain = IndexChain(s);
    struct ChainMark *marks = s->chain;
    if (!marks || marks[first].root < 0) return -1;
    const float *point = h->entities[leader->agent.who.slot].pose.origin;
    const float *feet = h->entities[a->agent.who.slot].pose.origin;
    int current = FindMark(g,a->friendlyChain);
    int root = marks[first].root, nearest = first;
    float distance = FLT_MAX;
    for (int j = root; j >= 0; j = marks[j].next) {
        if (!SpResolve(h,g->nodes[j].id)) continue;
        float d = NavDistance2(point,g->nodes[j].pos);
        if (d < distance) {
            distance = d;
            nearest = j;
        }
    }
    if (current >= 0 && marks[current].root == root && FreePosition(s,a,current)) {
        int offset = marks[current].depth-marks[nearest].depth;
        if (offset >= min && offset <= max &&
            (NavDistance2(feet,g->nodes[current].pos) <= 64*64 ||
             (h->state.tick+a->agent.who.slot)%10)) return current;
    }
    int best = -1, start = NavNearest(g,feet,a->agent);
    if (start < 0) return -1;
    int bestRank = 4;
    distance = FLT_MAX;
    for (int i = root; i >= 0; i = marks[i].next) {
        if (!FreePosition(s,a,i)) continue;
        int offset = marks[i].depth-marks[nearest].depth;
        int rank = offset < min || offset > max ? 3 :
                   Below(marks,i,current) ? 0 :
                   (current < 0 || Below(marks,nearest,i)) ? 1 : 2;
        float d = NavDistance2(rank == 3 ? point : feet,g->nodes[i].pos);
        if (rank > bestRank ||
            (rank == bestRank && (d > distance || (d == distance && i >= best))) ||
            !ActorCanReachMark(s,a,start,i)) continue;
        best = i;
        bestRank = rank;
        distance = d;
    }
    return best;
}
