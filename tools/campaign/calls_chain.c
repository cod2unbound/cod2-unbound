#include "actor.h"
#include <float.h>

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
