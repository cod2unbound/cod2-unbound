/* Exercise consecutive sparse draws with overlapping source ranges. */
#include "../../src/web/vertex_remap.h"
#include <assert.h>

static WebVertexRemap map;
static uint16_t packed[UINT16_MAX + 1];

static void check(const uint16_t *src, unsigned count, unsigned distinct)
{
    assert(Web_PackIndices(&map, src, count, packed) == distinct);
    unsigned next = 0;
    for (unsigned i = 0; i < count; ++i) {
        assert(packed[i] <= next);
        if (packed[i] == next)
            ++next;
        assert(map.source[packed[i]] == src[i]);
    }
    assert(next == distinct);
}

int main(void)
{
    check((uint16_t[]){120, 47181, 900, 47181, 120, 900}, 6, 3);
    /* Slot zero previously held 120. It must now contain 900. */
    check((uint16_t[]){900, 120, 47181, 0, 0, 0}, 6, 4);
    check((uint16_t[]){0, 65432, 0}, 3, 2);

    static uint16_t full[UINT16_MAX + 1];
    for (unsigned i = 0; i <= UINT16_MAX; ++i)
        full[i] = UINT16_MAX - i;
    check(full, UINT16_MAX + 1u, UINT16_MAX + 1u);
    check((uint16_t[]){5, UINT16_MAX, 5, 5, 8, 8}, 6, 3);
    return 0;
}
