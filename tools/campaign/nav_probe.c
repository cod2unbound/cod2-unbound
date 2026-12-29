#include "probe.h"
#include "actor.h"
#include "actor_vm.h"

int NavProbe(SpWorld *w, const void *bsp, size_t bytes, const char *mode)
{
    const dheader_t *map = bsp;
    if (!NavHeader(bsp, bytes))
        return 2;
    Nav g;
    size_t size = map->lumps[38].filelen;
    const unsigned char *data = size ? (const unsigned char *)bsp + map->lumps[38].fileofs : NULL;
    if (!strncmp(mode, "script:", 7))
        return SpActorSweep(mode+7, data, size, NavCollision);
    const char *error = NavLoad(&g, w, data, size);
    if (error) {
        fprintf(stderr, "navigation: %s\n", error);
        return 2;
    }
    unsigned cover = 0, restricted = 0;
    for (unsigned i = 0; i < g.count; ++i) {
        cover += g.nodes[i].cover;
        restricted += g.nodes[i].teams != NAV_BOTH;
    }
    if (!NavCollision(&g))
        return 2;
    if (!strcmp(mode, "fight") || !strcmp(mode, "log"))
        return ActorBenchmark(&g, 100, !strcmp(mode, "log") ? stderr : NULL);
    printf("{\"nodes\":%u,\"links\":%u,\"cover\":%u,\"restricted\":%u,\"pairs\":%zu,",
           g.count, g.edges, cover, restricted, g.pairBytes);
    unsigned blocked = 0;
    printf("\"mismatches\":[");
    for (unsigned i = 0; i < g.count; i++) {
        NavNode *n = g.nodes+i;
        for (unsigned j = 0; j < n->count; j++) {
            NavLink *e = g.links+n->first+j;
            if (e->collision)
                printf("%s[%u,%u,%d]", blocked++ ? "," : "", i, e->to, e->collision);
        }
    }
    unsigned routes = 0;
    NavAgent agent = {{0}, NAV_AXIS, NAV_ANY, -1};
    for (unsigned i = 0; i < g.count; ++i) {
        NavNode *from = g.nodes+i;
        for (unsigned j = 0; j < from->count; j++) {
            NavLink *link = g.links+from->first+j;
            if (link->collision || !NavAllowed(&g, link->to, agent))
                continue;
            double cost;
            int first = NavNext(&g, i, link->to, agent, &cost);
            if (first < 0 || !NavOpen(&g, i, first, agent) || cost > link->cost ||
                first != NavNext(&g, i, link->to, agent, NULL))
                return 2;
            routes++;
            break;
        }
    }
    printf("],\"blocked\":%u,\"routes\":%u}\n", blocked, routes);
    return 0;
}
