#include "probe.h"
#include "turret.h"
#include <strings.h>

/* A portable gun is set level during deployment. Its scripted override
   lives in the saved entity record. Restore the authored mount angle
   without disturbing a gunner's aim or the vehicle carrying a gun. */
void CallsGunRest(Fleet *f, Gun *g, int restore)
{
    SpRecord *r = f->world->records+g->id.slot;
    SpEntity *e = SpResolve(f->world->host,g->id);
    if (!e) return;
    for (unsigned i = 0; i < r->count; ++i) {
        SpPair *field = r->fields+i;
        if (!field->value || strcasecmp(field->key,"defaultdroppitch")) continue;
        char *end;
        float offset = strtof(field->value,&end);
        if (end == field->value || *end || !isfinite(offset)) return;
        if (restore) {
            field->value = NULL;
            offset = 0;
        }
        if (!g->owner.generation && !g->target.generation && !g->aimPoint && !FleetFind(f,g->id))
            e->pose.angles[0] = g->angles[0] = g->base[0]+fmaxf(-g->def.up,fminf(g->def.down,offset));
        return;
    }
}
