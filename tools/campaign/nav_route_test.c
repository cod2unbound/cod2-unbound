#include "nav.h"
#undef NDEBUG
#include <assert.h>

static int Door(void *context, const float *a, const float *b, int stance)
{
    if (*(int *)context == 2)
        return (stance & NAV_PLAYER) ? b[1] > 0 : b[1] < 0;
    return *(int *)context && b[1] > 0;
}

static int StairFlight(void *context, const float *a, const float *b, int stance)
{
    /* A straight sweep cuts into the upper steps. A closed gate also
       blocks the shorter grounded sweeps in both directions. */
    if (*(int *)context && (a[0] < 47) != (b[0] < 47)) return 2;
    return b[0]-a[0] > 8 || a[0]-b[0] > 8;
}

static void StairRoute(void)
{
    NavNode nodes[] = {{.pos={0,0,0}, .count=1, .stance=NAV_STAND},
                       {.pos={96,0,64}, .first=1, .count=1, .stance=NAV_STAND}};
    NavLink links[] = {{.to=1}, {.to=0}};
    int closed = 0;
    Nav g = {.count=2, .nodes=nodes, .links=links, .groundMarks=1, .playerPaths=1,
             .trace=StairFlight, .context=&closed};
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(!links[0].collision && !links[1].collision && !links[0].playerCollision);
    /* Two marks at the same height can span a rise in the ground.
       A solid gate on that rise must still block both directions. */
    nodes[1].pos[2] = nodes[0].pos[2];
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(!links[0].collision && !links[1].collision && !links[0].playerCollision);
    closed = 1;
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(links[0].collision && links[1].collision && links[1].playerCollision);
    nodes[1].pos[2] = 64;
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(links[0].collision && links[1].collision && links[1].playerCollision);
    closed = g.groundMarks = 0;
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(links[0].collision && links[1].collision);
}

static int Lip(void *context, const float *a, const float *b, int stance)
{
    /* A sweep between the marks clears the lip. The feet touch it
       only when the walker comes down on the near side. */
    if (*(int *)context == 2) return !!(stance & NAV_STEP);
    return *(int *)context && a[0] > 0 && a[0] < 16 && b[0] >= 16;
}

static void CheckLanding(Nav *g)
{
    NavCheckLink(g,g->nodes,g->links);
    NavCheckPlayerLinks(g);
}

static void Landing(void)
{
    NavNode nodes[] = {{.pos={0,0,64}, .count=1, .type="Negotiation End"},
                       {.pos={96,0,0}, .stance=NAV_STAND}};
    NavLink edge = {.to=1};
    int lip = 1;
    Nav g = {.count=2, .nodes=nodes, .links=&edge, .groundMarks=1, .playerPaths=1,
             .trace=Lip, .context=&lip};
    CheckLanding(&g);
    assert(edge.collision && !edge.playerCollision);
    nodes[0].type = "Negotiation Begin";
    CheckLanding(&g);
    assert(edge.collision && !edge.playerCollision);
    /* A short rise out of the landing can hide the same obstruction.
       The feet follow the ground between the authored heights. */
    nodes[0].type = "Negotiation End";
    nodes[0].pos[2] = 29;
    nodes[1].pos[2] = 46;
    CheckLanding(&g);
    assert(edge.collision && !edge.playerCollision);
    /* A path can also enter the upper landing from below without
       taking the climb. A clear chord can hide a blocked uphill step. */
    nodes[0].type = "Path";
    nodes[1].type = "Negotiation End";
    nodes[0].pos[2] = 26;
    CheckLanding(&g);
    assert(edge.collision && !edge.playerCollision);
    nodes[0].type = "Negotiation End";
    nodes[1].type = "Path";
    /* Elevated marks across a level traverse can lack a floor sample.
       The ordinary soldier sweeps still clear every stride. A steep
       descent must continue to require support along the way. */
    lip = 2;
    nodes[0].pos[2] = nodes[1].pos[2];
    CheckLanding(&g);
    assert(!edge.collision && !edge.playerCollision);
    nodes[0].pos[2] += 64;
    CheckLanding(&g);
    assert(edge.collision && !edge.playerCollision);
    lip = 0;
    CheckLanding(&g);
    assert(!edge.collision);
    lip = 1;
    g.groundMarks = 0;
    CheckLanding(&g);
    assert(!edge.collision);
}

static int Stairs(void *context, const float *from, const float *to, int stance)
{
    /* A sweep to the landing clips a riser. Short grounded sweeps
       follow each tread, unless a door blocks the middle step. */
    return NavDistance2(from,to) > 36.01f ||
           (*(int *)context && from[0] < 20 && to[0] >= 20);
}

static int Count(void *context, const float *from, const float *to, int stance)
{
    ++*(int *)context;
    return (stance & NAV_PLAYER) ? to[0] > 0 : from[0] < 0;
}

static void ChangedBrushes(void)
{
    /* Two doors at opposite ends of a corridor. The middle link is
       inside their combined bounds but touches neither door. */
    NavNode nodes[] = {
        {.pos={-100,0,0}, .count=1}, {.pos={-20,0,0}, .first=1, .count=1},
        {.pos={20,0,0}, .first=2, .count=1}, {.pos={100,0,0}}
    };
    NavLink links[] = {{.to=1}, {.to=2,.blocked=1}, {.to=3}};
    int calls = 0;
    Nav g = {.nodes=nodes, .links=links, .count=4, .edges=3,
             .trace=Count, .context=&calls};
    NavBounds boxes[] = {
        {{-80,-1,-1},{-60,1,1}}, {{-70,0,0},{-50,1,1}}, {{100,0,0},{101,1,1}}
    };
    /* Starting the driver after a restore must leave soldier links alone. */
    NavCheckPlayerLinks(&g);
    assert(calls == 3 && !links[0].collision && links[2].playerCollision);
    calls = 0;
    NavCheckNear(&g,boxes,3);
    /* A moving door must not spend any simulation queries on the
       driver's hull. Replay has no driver to repeat those traces. */
    assert(calls == 2);
    NavCheckPlayerLinks(&g);
    assert(calls == 4); /* Each affected link once per hull, even with overlapping bounds. */
    assert(links[0].collision && !links[0].playerCollision);
    assert(!links[1].collision && links[1].playerCollision && links[1].blocked);
    assert(!links[2].collision && links[2].playerCollision);
    NavCheckNear(&g,boxes,0);
    NavCheckPlayerLinks(&g);
    assert(calls == 4);
    /* A second door can move into just the sidestep at a scripted mark. */
    nodes[1].type = "Scripted";
    g.groundMarks = 1;
    NavBounds beside = {{-20,5,0},{-19,7,1}};
    NavCheckNear(&g,&beside,1);
    assert(calls == 6); /* The full sweep and the first grounded step both hit. */
    NavCheckPlayerLinks(&g);
    /* The player hits on the fourth step, just beyond the midpoint. */
    assert(calls == 11 && links[1].collision && links[1].playerCollision && links[1].blocked);
}

int main(void)
{
    StairRoute();
    Landing();
    ChangedBrushes();
    SpHost h = {0};
    SpWorld w = {.host = &h};
    assert(SpBegin(&h, 8, 1));
    NavNode nodes[] = {
        {.pos={0,0,0}, .count=3}, {.pos={40,40,0}, .first=3, .count=1, .cover=1},
        {.pos={40,-40,0}, .first=4, .count=1}, {.pos={80,0,0}, .first=5}
    };
    NavLink links[] = {{2,2}, {1,2}, {3,8}, {3,2}, {3,2}};
    int closed = 0;
    Nav g = {.world=&w, .count=4, .edges=5, .nodes=nodes, .links=links,
             .trace=Door, .context=&closed};
    for (int i = 0; i < 4; i++) {
        nodes[i].id = SpSpawn(&h)->pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    NavAgent a = {SpSpawn(&h)->pose.id, NAV_ALLY, NAV_ANY, -1};
    NavAgent b = {SpSpawn(&h)->pose.id, NAV_AXIS, NAV_ANY, -1};
    NavLink stairs = links[1];
    g.trace = Stairs;
    nodes[1].pos[2] = 32;
    NavCheckLink(&g,nodes,&stairs);
    assert(stairs.collision);
    g.groundMarks = 1;
    NavCheckLink(&g,nodes,&stairs);
    assert(!stairs.collision);
    closed = 1;
    NavCheckLink(&g,nodes,&stairs);
    assert(stairs.collision);
    g.groundMarks = closed = 0;
    nodes[1].pos[2] = 0;
    g.trace = Door;
    /* A named animation mark can share the origin of a path node.
       An isolated mark must not hide the connected route. */
    nodes[0].count = 0;
    nodes[0].pos[0] = nodes[0].pos[1] = 40;
    assert(NavNearest(&g,nodes[0].pos,a) == 1);
    nodes[1].disabled = 1;
    assert(NavNearest(&g,nodes[0].pos,a) == 0);
    nodes[1].disabled = 0;
    nodes[0].pos[0] = nodes[0].pos[1] = 0;
    nodes[0].count = 3;
    double cost;
    assert(NavNext(&g, 0, 3, a, &cost) == 1 && cost == 4);
    /* The same barrier can close one lane to the player and the other
       to the squad. Refresh both when its solidity changes. */
    g.playerPaths = 1;
    NavAgent player = a;
    player.stances |= NAV_PLAYER;
    closed = 2;
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(NavNext(&g,0,3,a,NULL) == 1 && NavNext(&g,0,3,player,NULL) == 2);
    assert(!NavOpen(&g,0,2,a) && !NavOpen(&g,0,1,player));
    closed = 0;
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(NavOpen(&g,0,2,a) && NavOpen(&g,0,1,player));
    links[2].blocked = links[3].blocked = links[4].blocked = 1;
    assert(NavNext(&g, 0, 3, a, NULL) < 0);
    assert(NavNextWithin(&g, 0, 3, a, 56, NULL) < 0);
    assert(NavNextWithin(&g, 0, 3, a, 57, &cost) == 1 && cost == 2);
    links[2].blocked = 0;
    assert(NavNextWithin(&g, 0, 3, a, 57, &cost) == 3 && cost == 8);
    links[3].blocked = links[4].blocked = 0;
    assert(NavNext(&g, 3, 0, a, NULL) < 0 && NavNext(&g, 4, 3, a, NULL) < 0);
    assert(NavNext(&g, 2, 2, a, &cost) == 2 && cost == 0);
    assert(NavClaim(&g, 1, a) && !NavClaim(&g, 1, b) && !NavClaim(&g, 2, a));
    assert(NavNext(&g, 0, 3, b, NULL) == 2);
    NavRelease(&g, a.who);
    assert(NavClaim(&g, 1, b));
    assert(SpRemove(&h, b.who) && SpSpawn(&h)->pose.id.slot == b.who.slot);
    assert(NavClaim(&g, 1, a));
    closed = 1;
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(!NavOpen(&g, 0, 1, a) && NavNext(&g, 0, 3, a, NULL) == 2);
    links[0].blocked = 1;
    assert(NavNext(&g, 0, 3, a, &cost) == 3 && cost == 8);
    closed = 0;
    NavCheckLinks(&g);
    NavCheckPlayerLinks(&g);
    assert(NavNext(&g, 0, 3, a, NULL) == 1);
    NavAgent neutral = a;
    neutral.team = NAV_NEUTRAL;
    assert(NavNext(&g, 0, 3, neutral, NULL) == 1);
    nodes[1].teams = NAV_ALLY;
    assert(NavNext(&g, 0, 3, neutral, NULL) == 3);
    nodes[1].teams = NAV_AXIS;
    assert(NavNext(&g, 0, 3, neutral, NULL) == 3);
    assert(NavNext(&g, 0, 3, a, NULL) == 3);
    nodes[1].teams = NAV_BOTH;
    nodes[1].stance = NAV_PRONE;
    a.stances = NAV_STAND;
    assert(NavNext(&g, 0, 3, a, NULL) == 3);
    a.stances = NAV_ANY;
    float center[] = {20,20,-10};
    assert(NavBadPlace(&g, "blast", center, 5, 20, NAV_ALLY, 2));
    assert(NavNext(&g, 0, 3, a, NULL) == 3);
    h.state.tick = 2;
    assert(NavNext(&g, 0, 3, a, NULL) == 1);
    assert(NavBadPlace(&g, "blast", center, 5, 20, NAV_AXIS, 10));
    assert(NavNext(&g, 0, 3, a, NULL) == 1 && NavForget(&g, "blast"));
    float base[] = {20,0,-10}, north[] = {0,1,0}, south[] = {0,-1,0};
    assert(NavArc(&g, "sector", base, 30, 20, NAV_ALLY, 2, north, 10, 10));
    assert(!NavOpen(&g, 0, 1, a));
    assert(NavArc(&g, "sector", base, 30, 20, NAV_ALLY, 2, south, 10, 10));
    assert(NavOpen(&g, 0, 1, a));
    assert(NavBadPlace(&g, "sector", base, 10, 20, NAV_ALLY, 2));
    assert(!NavOpen(&g, 0, 3, a));
    SpEnd(&h);
}
