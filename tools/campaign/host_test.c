#include "host.h"
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static int tick(SpHost *h)
{
    h->state.player.feet[0] += 2;
    return SpEmit(h, h->entities[0].pose.id, "step");
}

static void record(const SpFrame *f, void *ctx)
{
    unsigned *n = ctx;
    assert(f->state.tick == ++*n && f->commands == 1 && f->count == 1);
    assert(f->events[0].sequence == *n && !strcmp(f->events[0].name, "step"));
    assert(f->state.player.feet[0] == 2 * *n);
}

int main(void)
{
    SpHost h = {0};
    for (int pass = 0; pass < 2; ++pass) {
        unsigned n = 0;
        assert(SpBegin(&h, 2, 17));
        SpEntity *e = SpSpawn(&h);
        e->visible = 1;
        e->pose.origin[0] = 45;
        SpId first = e->pose.id;
        assert(SpSpawn(&h) && !SpSpawn(&h));
        assert(SpAdvance(&h, 19, tick, record, &n) && !n);
        h.state.paused = 1;
        assert(SpAdvance(&h, 700, tick, record, &n) && !n);
        h.state.paused = 0;
        assert(SpAdvance(&h, pass ? 31 : 131, tick, record, &n));
        if (pass)
            assert(SpAdvance(&h, 100, tick, record, &n));
        assert(n == 3 && !h.state.remainder);
        SpFrame *frame = SpFreeze(&h);
        assert(frame && !frame->commands && SpRemove(&h, first));
        assert(!SpRemove(&h, first));
        e = SpSpawn(&h);
        assert(e->pose.id.slot == first.slot && !SpResolve(&h, first));
        SpId second = e->pose.id;
        assert(SpBegin(&h, 1, 23) && SpSpawn(&h));
        assert(!SpResolve(&h, second) && !SpResolve(&h, first));
        assert(!h.state.tick && !h.state.player.feet[0] && h.state.seed == 23);
        assert(frame->poses[0].origin[0] == 45 && frame->poses[0].id.generation == first.generation);
        free(frame);
    }
    assert(SpBegin(&h, 3, 5));
    SpEntity *child = SpSpawn(&h), *base = SpSpawn(&h), *root = SpSpawn(&h);
    child->pose.origin[0] = 4;
    assert(SpLink(&h, child->pose.id, base->pose.id));
    assert(SpLink(&h, base->pose.id, root->pose.id));
    assert(!SpLink(&h, root->pose.id, child->pose.id));
    root->pose.origin[0] = 15;
    SpSyncLinks(&h);
    assert(child->pose.origin[0] == 19);
    assert(SpRemove(&h, base->pose.id));
    base = SpSpawn(&h);
    base->pose.origin[0] = 100;
    SpSyncLinks(&h);
    assert(child->pose.origin[0] == 19 && !child->parent.generation);
    assert(SpLink(&h, child->pose.id, base->pose.id));
    base->pose.origin[0] += 2;
    SpSyncLinks(&h);
    assert(child->pose.origin[0] == 21);
    SpEnd(&h);
    assert(!h.blocks && !SpAdvance(&h, 50, tick, NULL, NULL));
}
