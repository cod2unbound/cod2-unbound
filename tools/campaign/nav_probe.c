#include "probe.h"
#include "nav.h"

int NavProbe(SpWorld *w, const void *bsp, size_t bytes, const char *mode)
{
    const dheader_t *map = bsp;
    if (!NavHeader(bsp, bytes))
        return 2;
    Nav g;
    size_t size = map->lumps[38].filelen;
    const unsigned char *data = size ? (const unsigned char *)bsp + map->lumps[38].fileofs : NULL;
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
    printf("{\"nodes\":%u,\"links\":%u,\"cover\":%u,\"restricted\":%u,\"pairs\":%zu}\n",
           g.count, g.edges, cover, restricted, g.pairBytes);
    return 0;
}
