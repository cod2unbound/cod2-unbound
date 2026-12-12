#ifndef COD2_WEB_VERTEX_REMAP_H
#define COD2_WEB_VERTEX_REMAP_H

#include <stdint.h>

typedef struct {
    uint16_t packed[UINT16_MAX + 1];
    uint16_t source[UINT16_MAX + 1];
} WebVertexRemap;

/* Keep the triangle stream in order. Only entries below 'used' belong
 * to this draw. Checking the reverse mapping lets us reuse the scratch
 * space without clearing 64K slots before every draw. */
static inline unsigned Web_PackIndices(WebVertexRemap *map, const uint16_t *indices,
                                       unsigned count, uint16_t *out)
{
    unsigned used = 0;
    for (unsigned i = 0; i < count; ++i) {
        uint16_t src = indices[i];
        unsigned dst = map->packed[src];
        if (dst >= used || map->source[dst] != src) {
            dst = used++;
            map->source[dst] = src;
            map->packed[src] = dst;
        }
        out[i] = dst;
    }
    return used;
}

#endif
