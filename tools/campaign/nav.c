#include "nav.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static unsigned Word(const unsigned char *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static uint32_t LongWord(const unsigned char *p)
{
    return Word(p) | (uint32_t)Word(p+2) << 16;
}

/* Check the original directory before the general loader can discard an
   invalid optional lump. Empty lumps have no meaningful offset. */
int NavHeader(const void *data, size_t bytes)
{
    const unsigned char *p = data;
    if (bytes < 320 || memcmp(p, "IBSP\4\0\0\0", 8))
        return 0;
    size_t size = LongWord(p+312), start = LongWord(p+316);
    if (!size)
        return 1;
    if (start < 320 || start > bytes || size > bytes-start)
        return 0;
    for (unsigned i = 0; i < 38; ++i) {
        size_t n = LongWord(p+8+8*i), at = LongWord(p+12+8*i);
        if (n && at < start+size && (at >= start || n > start-at))
            return 0;
    }
    return 1;
}

static const struct {
    const char *name, *type;
    int stance, cover;
} kinds[] = {
    {"pathnode", "Path", NAV_ANY, 0},
    {"cover_stand", "Cover Stand", NAV_STAND, 1},
    {"cover_crouch", "Cover Crouch", NAV_CROUCH, 1},
    {"cover_prone", "Cover Prone", NAV_PRONE, 1},
    {"cover_crouch_window", "Cover Crouch Window", NAV_CROUCH, 1},
    {"cover_right", "Cover Right", NAV_STAND|NAV_CROUCH, 1},
    {"cover_left", "Cover Left", NAV_STAND|NAV_CROUCH, 1},
    {"cover_wide_left", "Cover Left Wide", NAV_STAND|NAV_CROUCH, 1},
    {"cover_wide_right", "Cover Right Wide", NAV_STAND|NAV_CROUCH, 1},
    {"concealment_stand", "Concealment Stand", NAV_STAND, 1},
    {"concealment_crouch", "Concealment Crouch", NAV_CROUCH, 1},
    {"concealment_prone", "Concealment Prone", NAV_PRONE, 1},
    {"negotiation_begin", "Negotiation Begin", NAV_ANY, 0},
    {"negotiation_end", "Negotiation End", NAV_ANY, 0},
    {"scripted", "Scripted", NAV_ANY, 0}, {"turret", "Turret", NAV_ANY, 0},
    {"reacquire", "Reacquire", NAV_ANY, 0}, {"balcony", "Balcony", NAV_ANY, 0},
    {0}
};

static int Describe(NavNode *n, SpRecord *r, SpId id, const char *kind)
{
    unsigned k = 0;
    while (kinds[k].name && strcmp(kinds[k].name, kind))
        k++;
    if (!kinds[k].name)
        return 0;
    n->type = kinds[k].type;
    n->cover = kinds[k].cover;
    n->stance = kinds[k].stance;
    n->id = id;
    const char *team = SpRead(r, "script_team"), *flags = SpRead(r, "spawnflags");
    n->teams = !team ? NAV_BOTH : !strcasecmp(team,"axis") ? NAV_AXIS :
               !strcasecmp(team,"allies") || !strcasecmp(team,"ally") ? NAV_ALLY : 0;
    if (flags) {
        char *end;
        long f = strtol(flags, &end, 10);
        if (end == flags || *end || f < 0 || f > 65535)
            return 0;
        n->flags = (unsigned)f;
    }
    const char *s = SpRead(r, "origin");
    char extra;
    if (!s || sscanf(s, "%f %f %f %c", n->pos, n->pos+1, n->pos+2, &extra) != 3)
        return 0;
    for (unsigned i = 0; i < 3; i++)
        if (!isfinite(n->pos[i]) || fabsf(n->pos[i]) > 1000000)
            return 0;
    return n->teams != 0;
}

/* Version 8. Counted rows, then a packed table with n*(n-1) bits.
   Validate both cursors even though perception uses live traces. */
const char *NavLoad(Nav *out, SpWorld *w, const unsigned char *p, size_t len)
{
    Nav g = {.world = w};
    SpHost *h = w->host;
    *out = (Nav){0};
    if (len) {
        if (!p || len < 6 || len > (16u<<20) || LongWord(p) != 8)
            return "path header";
        g.count = Word(p+4);
        if (!g.count || g.count > 8192 || len-6 < 2*g.count)
            return "path count";
        g.nodes = SpAlloc(h, g.count * sizeof(*g.nodes));
        if (!g.nodes)
            return "node storage";
    }
    unsigned index = 0;
    for (unsigned i = 1; i < h->count; i++) {
        const char *cls = SpRead(w->records+i, "classname");
        if (!cls || strncmp(cls, "node_", 5))
            continue;
        if (index >= g.count || !Describe(g.nodes+index, w->records+i, h->entities[i].pose.id, cls+5))
            return "node record";
        index++;
    }
    if (index != g.count)
        return "missing node record";
    if (!len) {
        *out = g;
        return NULL;
    }
    const unsigned char *end = p+len;
    p += 6;
    const unsigned char *rows = p;
    for (unsigned i = 0; i < g.count; i++) {
        if (end-p < 2)
            return "missing link count";
        unsigned n = Word(p);
        p += 2;
        if (n >= g.count || end-p < 6*n || g.edges+n > (1u<<20))
            return "link count";
        g.nodes[i].first = g.edges;
        g.nodes[i].count = n;
        g.edges += n;
        p += 6*n;
    }
    g.links = SpAlloc(h, g.edges * sizeof(*g.links));
    unsigned *seen = SpAlloc(h, g.count * sizeof(*seen));
    if (!g.links || !seen)
        return "link storage";
    for (unsigned i = 0; i < g.count; i++) {
        NavNode *n = g.nodes+i;
        const SpRecord *source = w->records+n->id.slot;
        const char *script = SpRead(source,"animscript");
        const char *target = SpRead(source,"target");
        const char *key = "targetname";
        if (!target && script && !strcasecmp(script,"ladder_up")) {
            target = SpRead(source,"script_linkto");
            key = "script_linkname";
        }
        rows += 2;
        for (unsigned j = 0; j < n->count; j++, rows += 6) {
            NavLink *link = g.links+n->first+j;
            unsigned to = Word(rows);
            if (to >= g.count || to == i || seen[to] == i+1)
                return "link destination";
            seen[to] = i+1;
            link->to = to;
            if (script && target && *target &&
                !strcmp(n->type,"Negotiation Begin") && !strcmp(g.nodes[to].type,"Negotiation End")) {
                const char *name = SpRead(w->records+g.nodes[to].id.slot,key);
                if (name && !strcasecmp(name,target)) {
                    link->wallHop = !strcasecmp(script,"wall_hop") ||
                                    !strcasecmp(script,"jump_over_high_wall");
                    link->window = !strcasecmp(script,"window_2");
                    link->drop = !strcasecmp(script,"jump_down_56") && g.nodes[to].pos[2] < n->pos[2];
                    if (!strcasecmp(script,"crouch_jump_down_40") && g.nodes[to].pos[2] < n->pos[2])
                        link->ledge = NAV_CROUCH_JUMP;
                    if (!strcasecmp(script,"jump_down_96") && g.nodes[to].pos[2] < n->pos[2])
                        link->ledge = NAV_HIGH_DROP;
                    if (!strcasecmp(script,"step_down") && g.nodes[to].pos[2] < n->pos[2])
                        link->ledge = NAV_STEP_DOWN;
                    if (!strcasecmp(script,"step_up") && g.nodes[to].pos[2] > n->pos[2])
                        link->ledge = NAV_STEP_UP;
                    link->ladder = (!strcasecmp(script,"ladder_up") && g.nodes[to].pos[2] > n->pos[2]) ||
                                   (!strcasecmp(script,"ladder_down") && g.nodes[to].pos[2] < n->pos[2]);
                }
            }
            uint32_t bits = LongWord(rows+2);
            memcpy(&link->cost, &bits, sizeof(bits));
            if (!isfinite(link->cost) || link->cost <= 0)
                return "link cost";
        }
    }
    g.pairBytes = (g.count*(g.count-1)+7)/8;
    g.pairs = SpAlloc(h, g.pairBytes);
    if (!g.pairs)
        return "pair storage";
    size_t used = 0;
    while (p < end) {
        unsigned code = *p++;
        unsigned zeros = code < 128 ? code : 0;
        unsigned copy = code < 128 ? 1 : 255-code;
        if (!code || !copy || end-p < copy || zeros+copy > g.pairBytes-used)
            return "pair run";
        used += zeros;
        memcpy(g.pairs+used, p, copy);
        p += copy;
        used += copy;
    }
    if (used != g.pairBytes)
        return "short pair table";
    *out = g;
    return NULL;
}
