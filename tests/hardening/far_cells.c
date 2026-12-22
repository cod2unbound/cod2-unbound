/* A map whose cells lie one behind the other, more of them than the renderer's
 * list of visible cells holds. Production r_dpvs.c (whole file) walks from the
 * first cell: what does not fit is left out, never written behind the list. */
/* The preprocessed file brings its own system headers. */
#include "far_cells_source.h"

#define NULL ((void *)0)
#define dpvsG (*(struct DpvsGlobals *)(void *)&dpvsGlob)

unsigned char dpvsGlob[224] __attribute__((aligned(16)));

enum { ROOM = 1024 };
static vec3_t corners[4] = { { 0, 0, 0 }, { 0, 1, 0 }, { 0, 1, 1 }, { 0, 0, 1 } };

static GfxCell *Row(int count)
{
    GfxCell *cells = calloc(count, sizeof(*cells));
    int i;

    for (i = 0; i + 1 < count; ++i) {
        GfxPortal *portal = calloc(1, sizeof(*portal));

        portal->cell = &cells[i + 1];
        portal->vertices = corners;
        portal->vertexCount = 4;
        portal->plane.coeffs[3] = -1;
        cells[i].portals = portal;
        cells[i].portalCount = 1;
    }
    return cells;
}

static int Walk(int count, int expected)
{
    GfxCell *cells = Row(count);
    const GfxCell **list = malloc(ROOM * sizeof(*list));
    vec3_t scratch[256];
    int found, i;

    dpvsG.eyeW = 1;
    found = R_GetFurtherCellList_r_impl(cells, NULL, NULL, 0, scratch, list, 0);
    if (found != expected) {
        printf("FAIL far_cells: %i cells: %i found, not %i\n", count, found, expected);
        return 1;
    }
    for (i = 0; i < found; ++i)
        if (list[i] != &cells[i + 1]) {
            printf("FAIL far_cells: %i cells: wrong cell at %i\n", count, i);
            return 1;
        }
    /* The list as the renderer keeps it, on its stack. */
    R_VisitPortalsForCell_impl(cells, NULL, NULL, NULL, 0, DPVS_DONT_CLIP_CHILDREN);
    return 0;
}

int main(void)
{
    return Walk(58, 57) || Walk(ROOM + 1, ROOM) || Walk(ROOM + 2, ROOM) || Walk(3000, ROOM);
}
