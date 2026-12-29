/* Private registration in the actor VM. The squad owns every soldier.
   References in render state and orders use the host's slot and generation. */
#include "save_state.h"

static void (*captureObstacles)(SpBuffer *, const Nav *);

int SpBindActorSave(const unsigned char *paths, size_t bytes, int (*collision)(Nav *),
                    void (*capture)(SpBuffer *, const Nav *))
{
    if (!collision || !capture || vm.collision)
        return 0;
    vm.data = paths;
    vm.bytes = bytes;
    vm.collision = collision;
    captureObstacles = capture;
    return 1;
}

static int SaveSoldiers(SpBuffer *out, const void *object, const SpField *field)
{
    const SpSquad *s = object;
    if (strcmp(field->type, "soldier[]") || s->count > s->capacity)
        return 0;
    SpNumber(out, s->count);
    for (unsigned i = 0; i < s->count; ++i)
        SpFields(out, s->soldiers+i, soldierFields, NULL);
    return 1;
}

void SpCaptureActors(SpBuffer *out)
{
    SpNumber(out, captureObstacles != NULL);
    if (!captureObstacles)
        return;
    const Nav *g = &vm.graph;
    const SpSquad *s = &vm.squad;
    if (!vm.spawn || !g->world || s->nav != g || vm.pending > SP_COMMANDS ||
        g->dangerCount > sizeof(g->dangers)/sizeof(g->dangers[0])) {
        out->failed = 1;
        return;
    }
    SpFields(out, s, squadFields, SaveSoldiers);
    SpNumber(out, s->decisions);
    SpNumber(out, s->shots);
    SpNumber(out, s->moves);
    SpNumber(out, s->deaths);
    SpNumber(out, s->digest);
    SpNumber(out, s->digest >> 32);
    SpNumber(out, vm.serial);
    SpNumber(out, vm.pending);
    for (unsigned i = 0; i < vm.pending; ++i)
        SpFields(out, vm.deferred+i, spCommandFields, NULL);
    for (unsigned i = 0; i < Host()->count; ++i)
        if (vm.spawn[i].id.generation)
            SpFields(out, vm.spawn+i, actorSpawnerFields, NULL);
    SpNumber(out, UINT32_MAX);

    /* Node geometry and adjacency come from the verified BSP. Save only
       the bindings, claims, dynamic restrictions, hazards and brush state. */
    SpNumber(out, g->count);
    for (unsigned i = 0; i < g->count; ++i) {
        SpNumber(out, g->nodes[i].id.slot);
        SpNumber(out, g->nodes[i].id.generation);
        SpFields(out, g->nodes+i, navNodeFields, NULL);
    }
    SpNumber(out, g->edges);
    for (unsigned i = 0; i < g->edges; ++i) {
        SpFields(out, g->links+i, navLinkFields, NULL);
        SpNumber(out, g->links[i].collision);
    }
    SpNumber(out, g->dangerCount);
    for (unsigned i = 0; i < g->dangerCount; ++i)
        SpFields(out, g->dangers+i, navDangerFields, NULL);
    captureObstacles(out, g);
}
