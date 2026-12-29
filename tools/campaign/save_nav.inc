#ifndef CAMPAIGN_WINDOW
/* Keep private brush ownership and the dirty bit in the collision module. */
#include "save_state.h"

void SpCaptureObstacles(SpBuffer *out, const Nav *g)
{
    static const SpField fields[] = {
        SP_FIELD(Brush, id, "slot+generation"), SP_FIELD(Brush, origin, "vec3"),
        SP_FIELD(Brush, angles, "vec3"), SP_FIELD(Brush, solid, "bool"),
        SP_FIELD(Brush, closed, "bool"), SP_FIELD(Brush, brush, "u32"), {0}
    };
    const Obstacles *list = g->context;
    SpNumber(out, list->dirty);
    SpNumber(out, list->count);
    for (unsigned i = 0; i < list->count; ++i)
        SpFields(out, list->items+i, fields, NULL);
}
#endif
