#include "host.h"
#include <stdlib.h>
#include <string.h>

const SpField spClockFields[] = {
    SP_FIELD(SpClock, tick, "u32"), SP_FIELD(SpClock, seed, "u32"),
    SP_FIELD(SpClock, sequence, "u32"), SP_FIELD(SpClock, nextGeneration, "u32"),
    SP_FIELD(SpClock, remainder, "u32"), SP_FIELD(SpClock, paused, "bool"),
    SP_FIELD(SpClock, player.feet, "vec3"), SP_FIELD(SpClock, player.yaw, "f32"),
    SP_FIELD(SpClock, eye, "vec3"), SP_FIELD(SpClock, viewAngles, "vec3"),
    SP_FIELD(SpClock, velocity, "vec3"), SP_FIELD(SpClock, grounded, "bool"), {0}
};
const SpField spEntityFields[] = {
    SP_FIELD(SpEntity, pose.id, "slot+generation"), SP_FIELD(SpEntity, pose.model, "u32"),
    SP_FIELD(SpEntity, pose.origin, "vec3"), SP_FIELD(SpEntity, pose.angles, "vec3"),
    SP_FIELD(SpEntity, parent, "slot+generation"), SP_FIELD(SpEntity, relative, "vec3"),
    SP_FIELD(SpEntity, visible, "bool"), {0}
};
const SpField spCommandFields[] = {
    SP_FIELD(SpCommand, sequence, "u32"), SP_FIELD(SpCommand, source, "slot+generation"),
    SP_FIELD(SpCommand, name, "string48"), SP_FIELD(SpCommand, attacker, "slot+generation"),
    SP_FIELD(SpCommand, amount, "i32"), SP_FIELD(SpCommand, melee, "bool"),
    SP_FIELD(SpCommand, blast, "bool"),
    SP_FIELD(SpCommand, weapon, "weapon-id"), SP_FIELD(SpCommand, location, "i32"),
    SP_FIELD(SpCommand, direction, "vec3"), SP_FIELD(SpCommand, point, "vec3"), {0}
};

struct SpBlock {
    struct SpBlock *previous;
    max_align_t data[];
};

void *SpAlloc(SpHost *h, size_t n)
{
    if (n > SIZE_MAX - sizeof(struct SpBlock))
        return NULL;
    struct SpBlock *b = calloc(1, sizeof(*b) + (n ? n : 1));
    if (!b)
        return NULL;
    b->previous = h->blocks;
    h->blocks = b;
    return b->data;
}

void SpEnd(SpHost *h)
{
    uint32_t generation = h->state.nextGeneration;
    while (h->blocks) {
        struct SpBlock *b = h->blocks;
        h->blocks = b->previous;
        free(b);
    }
    memset(h, 0, sizeof(*h));
    h->state.nextGeneration = generation;
}

int SpBegin(SpHost *h, unsigned capacity, uint32_t seed)
{
    SpEnd(h);
    if (!capacity || capacity > 65535)
        return 0;
    h->entities = SpAlloc(h, capacity * sizeof(*h->entities));
    if (!h->entities)
        return 0;
    h->capacity = capacity;
    h->state.seed = seed;
    return 1;
}

SpEntity *SpSpawn(SpHost *h)
{
    unsigned slot = h->firstFree;
    if (slot == h->capacity || h->state.nextGeneration == UINT32_MAX)
        return NULL;
    SpEntity *e = &h->entities[slot];
    e->pose.id = (SpId){slot, ++h->state.nextGeneration};
    if (slot >= h->count)
        h->count = slot + 1;
    do {
        ++h->firstFree;
    } while (h->firstFree < h->count && h->entities[h->firstFree].pose.id.generation);
    return e;
}

SpEntity *SpResolve(SpHost *h, SpId id)
{
    if (!id.generation || id.slot >= h->count)
        return NULL;
    SpEntity *e = &h->entities[id.slot];
    return e->pose.id.generation == id.generation ? e : NULL;
}

int SpLink(SpHost *h, SpId child, SpId parent)
{
    SpEntity *e = SpResolve(h, child), *base = SpResolve(h, parent);
    if (!e || (!base && parent.generation))
        return 0;
    for (SpEntity *p = base; p; p = SpResolve(h, p->parent))
        if (p == e)
            return 0;
    e->parent = parent;
    for (int j = 0; j < 3; j++)
        e->relative[j] = base ? e->pose.origin[j] - base->pose.origin[j] : 0;
    return 1;
}

void SpSyncLinks(SpHost *h)
{
    /* Resolve from the root regardless of slot order. SpLink rejects cycles. */
    for (unsigned i = 0; i < h->count; i++) {
        SpEntity *e = &h->entities[i];
        if (!e->parent.generation)
            continue;
        float offset[3] = {0};
        SpEntity *root = e;
        while (root->parent.generation) {
            SpEntity *next = SpResolve(h, root->parent);
            if (!next) {
                root->parent = (SpId){0};
                break;
            }
            for (int j = 0; j < 3; j++)
                offset[j] += root->relative[j];
            root = next;
        }
        for (int j = 0; j < 3; j++)
            e->pose.origin[j] = root->pose.origin[j] + offset[j];
    }
}

int SpRemove(SpHost *h, SpId id)
{
    SpEntity *e = SpResolve(h, id);
    if (!e)
        return 0;
    memset(e, 0, sizeof(*e));
    if (id.slot < h->firstFree)
        h->firstFree = id.slot;
    return 1;
}

int SpEmit(SpHost *h, SpId source, const char *name)
{
    if (h->pending == SP_COMMANDS || strlen(name) >= sizeof(h->queue[0].name) ||
        !SpResolve(h, source) || h->state.sequence == UINT32_MAX)
        return 0;
    SpCommand *c = &h->queue[h->pending++];
    *c = (SpCommand){.source = source, .sequence = ++h->state.sequence};
    strcpy(c->name, name);
    return 1;
}

/* The caller owns this frame, including after a map change. */
SpFrame *SpFreeze(SpHost *h)
{
    unsigned visible = 0;
    for (unsigned i = 0; i < h->count; i++)
        visible += !!h->entities[i].visible;
    SpFrame *f = calloc(1, sizeof(*f) + visible * sizeof(SpPose));
    if (!f)
        return NULL;
    f->state = h->state;
    f->commands = h->pending;
    memcpy(f->events, h->queue, h->pending * sizeof(*h->queue));
    h->pending = 0;
    for (unsigned i = 0; i < h->count; i++)
        if (h->entities[i].visible)
            f->poses[f->count++] = h->entities[i].pose;
    return f;
}

int SpAdvance(SpHost *h, unsigned elapsed, SpStep step, SpPresent present, void *ctx)
{
    if (!h->entities)
        return 0;
    if (h->state.paused)
        return 1;
    uint64_t remaining = (uint64_t)h->state.remainder + elapsed;
    while (remaining >= SP_TICK_MS) {
        remaining -= SP_TICK_MS;
        h->state.remainder = 0;
        if (h->state.tick == UINT32_MAX)
            return 0;
        h->state.tick++;
        if (step && !step(h))
            return 0;
        SpSyncLinks(h);
        SpFrame *f = SpFreeze(h);
        if (!f)
            return 0;
        if (present)
            present(f, ctx);
        free(f);
        if (h->state.paused)
            return 1;
    }
    h->state.remainder = (uint32_t)remaining;
    return 1;
}
