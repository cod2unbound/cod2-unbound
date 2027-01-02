#include "actor.h"
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <string.h>

static int Trace(void *ctx, const float *from, const float *to, int stance)
{
    int wall = *(int *)ctx;
    if (wall == 20 && stance) return from[0] < 52 && to[1] != 0;
    if (wall == 19 && stance) return to[0] > 0 || (to[1] > 0 && to[1] < 7);
    if (wall == 17 && stance) return to[0] > 12 && to[0] <= 40;
    if (wall == 18 && stance) return to[0] > 12 && to[0] < 40;
    if (wall == 16 && stance) return to[0] < 52 && to[1] != 0;
    if (wall == 15 && stance) return from[0] < 30 && from[1] < -10 && to[0] == 195;
    if (wall == 14 && (stance & NAV_STEP)) return from[0] < 60 && to[0] >= 60;
    if (wall == 13 && stance && from[0] == 60 && from[1] == 24)
        return to[1] < 0 || to[1] > 48;
    if (wall == 11 || wall == 12)
        return from[0] < 12 && to[0] > 4 && (wall == 12 || to[1] > -4) ? 2 : 0;
    if (wall == 8 && stance) return to[1] != 0;
    if (wall == 9 && stance) return to[1] != 0 || to[0] < from[0];
    if (wall == 10 && stance)
        return to[1] > 5 || to[1] < -5 || (to[0] > 100 && to[0] < 109 && to[1] < 2);
    if (wall == 7 && stance) return to[0] >= 100 && to[0] < 130 && to[1] > 12;
    if (wall == 6 && stance) return to[0] < from[0] && from[1] > 0;
    if (wall == 5) return !!(NavRayMask(stance) & 0x28031640);
    stance &= ~NAV_SIGHT;
    if (wall == 4 && stance && to[0] == 180 && to[1] == 0)
        return from[1] < 2.75f;
    if (stance)
        return wall == 3 && to[0] > from[0] && from[1] == 0 && to[1] == 0;
    return wall == 1 || (wall == 2 && (to[2] < 45 || from[2] < 45));
}

static float transmission;
static float ThroughSmoke(const float *from, const float *to)
{
    assert(from[2] == 60 && to[2] == 60);
    return transmission;
}

static void UnexpectedShot(SpId id)
{
    (void)id;
    assert(0);
}

static void Settle(SpId id, float *feet)
{
    assert(id.slot);
    feet[2] = 0;
}

static uint64_t Run(FILE *log)
{
    SpHost h = {0};
    SpRecord records[12] = {0};
    SpWorld w;
    assert(SpBegin(&h, 12, 1));
    for (int i = 0; i < 9; i++)
        assert(SpSpawn(&h));
    assert(SpPrepare(&w, &h, records, ""));
    NavNode nodes[] = {
        {.pos={0,0,0}, .count=2}, {.pos={60,0,0}, .first=2, .count=1},
        {.pos={0,60,0}, .first=3, .count=1, .cover=1}, {.pos={120,0,0}, .first=4}
    };
    NavLink links[] = {{1,60}, {2,60}, {3,60}, {3,135}};
    int wall = 1;
    Nav g = {.world=&w, .count=4, .nodes=nodes, .links=links, .trace=Trace, .context=&wall};
    for (int i = 0; i < 4; i++) {
        nodes[i].id = h.entities[i+4].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = i == 2 ? NAV_CROUCH : NAV_ANY;
    }
    SpSquad squad, *s = &squad;
    assert(ActorInit(s, &g, 5, 23, log));
    SpSoldier *player = ActorAdd(s, h.entities[0].pose.id, NAV_ALLY, 1);
    SpSoldier *a = ActorAdd(s, h.entities[1].pose.id, NAV_ALLY, 0);
    SpSoldier *b = ActorAdd(s, h.entities[2].pose.id, NAV_AXIS, 1);
    SpSoldier *c = ActorAdd(s, h.entities[3].pose.id, NAV_AXIS, 1);
    assert(a && b && c && player);
    float *pos = h.entities[1].pose.origin, *friend = h.entities[0].pose.origin;
    friend[0] = 100;
    h.entities[2].pose.origin[0] = 200;
    h.entities[3].pose.origin[0] = 300;
    /* A crouched soldier on a raised marker is behind the low wall.
       A standing friend on another such marker still blocks the shot. */
    wall = 2;
    s->settleActor = Settle;
    h.entities[2].pose.origin[2] = 80;
    b->stance = NAV_CROUCH;
    assert(!ActorVisible(s,a,b) && !ActorVisible(s,b,a));
    b->stance = NAV_STAND;
    assert(ActorVisible(s,a,b));
    float line[] = {300,0,50};
    assert(!ActorSafe(s,c,line,(float[]){100,0,50}));
    assert(h.entities[2].pose.origin[2] == 80);
    h.entities[2].pose.origin[2] = 0;
    s->settleActor = NULL;
    /* A closed clip_nosight_metal door screens the player even though
       the point trace for a projectile alone would pass through it. */
    wall = 5;
    assert(!Trace(&wall,pos,friend,0) && !ActorVisible(s,b,player));
    wall = 1;
    assert(!ActorVisible(s, a, b) && ActorTick(s) && !a->target.generation);
    ActorHear(s, NAV_AXIS, nodes[3].pos, 50);
    assert(!a->listenUntil);
    ActorHear(s, NAV_AXIS, nodes[3].pos, 150);
    assert(a->listenUntil && ActorTick(s) && pos[0] == 6);
    wall = 0;
    assert(ActorOrder(s, a, ACT_HOLD, -1, NULL, (SpId){0}));
    s->visibility = ThroughSmoke;
    transmission = .19f;
    assert(!ActorVisible(s,a,b) && !Trace(&wall,pos,friend,0));
    assert(ActorTick(s) && !a->target.generation);
    transmission = .2f;
    assert(ActorVisible(s,a,b));
    s->visibility = NULL;
    assert(ActorTick(s) && a->target.slot == 2 && !s->shots && pos[0] == 6);
    /* A less attractive opponent remains visible. A preference must
       never extend the view range or bypass a blocked sight line. */
    b->threatBias = -200;
    assert(ActorTick(s) && a->target.slot == 3 && !s->shots);
    a->sight2 = 250*250;
    assert(ActorTick(s) && a->target.slot == 2 && !s->shots);
    a->sight2 = 900*900;
    b->threatBias = 0;
    assert(ActorTick(s) && a->target.slot == 2 && !s->shots);
    /* Turning during a cooldown must not let a shot slip through. */
    s->engage = UnexpectedShot;
    a->fireAt = h.state.tick+5;
    h.entities[2].pose.origin[1] = 194;
    assert(ActorTick(s) && h.entities[1].pose.angles[1] > 44.9f &&
           h.entities[1].pose.angles[1] < 45.1f && !s->shots);
    h.entities[2].pose.origin[1] = 0;
    s->engage = NULL;
    a->fireAt = 0;
    friend[1] = 80;
    assert(ActorTick(s) && s->shots == 1 && w.bodies[2].health == 80);
    wall = 2;
    float threat[] = {200,0,60};
    assert(ActorCover(s, a, threat) == 2);
    nodes[3].cover = 1;
    player->friendlyChain = nodes[1].id;
    w.bodies[nodes[1].id.slot].target = nodes[3].id;
    w.bodies[nodes[3].id.slot].target = nodes[1].id;
    assert(ActorCover(s, a, NULL) == 3);
    assert(ActorChooseCover(s,a,NULL,COVER_PREFER,2) == 2);
    assert(ActorChooseCover(s,a,NULL,COVER_IGNORE,3) == 2);
    assert(ActorChooseCover(s,a,NULL,COVER_BETTER,2) == 3);
    assert(ActorChooseCover(s,a,NULL,COVER_BETTER,3) == -1);
    assert(ActorChooseCover(s,a,threat,COVER_PREFER,3) == 2);
    assert(CallsChainPoint(s,a) == 3 && CallsChainPoint(s,b) < 0);
    friend[0] = 50;
    assert(CallsChainPoint(s,a) == 1);
    friend[0] = 100;
    nodes[3].disabled = 1;
    assert(CallsChainPoint(s,a) == 1);
    nodes[3].disabled = 0;
    assert(ActorCover(s, a, threat) == 2);
    player->friendlyChain.generation++;
    assert(CallsChainPoint(s,a) < 0);
    assert(ActorCover(s, a, NULL) == 2);
    player->friendlyChain = (SpId){0};
    nodes[3].cover = 0;
    assert(ActorOrder(s, a, ACT_COVER, 2, NULL, (SpId){0}));
    assert(!ActorOrder(s, b, ACT_COVER, 2, NULL, (SpId){0}));
    assert(ActorDamage(s, a, 15) && ActorTick(s) && pos[0] == 6);
    h.state.tick = 3;
    assert(ActorTick(s) && pos[0] == 0);
    for (unsigned i = 0; i < 11; i++)
        assert(ActorTick(s));
    assert(a->arrived && a->stance == NAV_CROUCH && pos[1] == 60);
    assert(ActorDamage(s, a, 85) && !ActorDamage(s, a, 1));
    assert(!strcmp(h.queue[h.pending-1].name, "death") && !nodes[2].owner.generation);
    assert(ActorOrder(s, b, ACT_NODE, 2, NULL, (SpId){0}));
    assert(!ActorOrder(s, c, ACT_NODE, 2, NULL, (SpId){0}));
    assert(ActorOrder(s, b, ACT_AUTO, -1, NULL, (SpId){0}) && !nodes[2].owner.generation);

    SpSoldier *d = ActorAdd(s, h.entities[8].pose.id, NAV_ALLY, 0);
    d->pacifist = 1;
    friend[0] = 120;
    friend[1] = 0;
    assert(ActorOrder(s, d, ACT_FOLLOW, -1, NULL, player->agent.who));
    assert(ActorTick(s) && d->next == 1);
    /* Crossing a nearest-node boundary must not send the follower
       back to the beginning of a link on each change of goal. */
    friend[0] = 85;
    assert(ActorTick(s) && d->goal == 1 && h.entities[8].pose.origin[0] == 12);
    friend[0] = 120;
    assert(ActorTick(s) && d->goal == 3 && h.entities[8].pose.origin[0] == 18);
    wall = 3;
    NavCheckLinks(&g);
    for (int i = 0; i < 3; ++i) assert(ActorTick(s));
    assert(h.entities[8].pose.origin[0] == 0);
    assert(ActorTick(s) && d->next == 2 && h.entities[8].pose.origin[1] == 6);
    wall = 0;
    NavCheckLinks(&g);
    for (int i = 0; i < 40; ++i)
        assert(ActorTick(s));
    assert(d->arrived && h.entities[8].pose.origin[0] > 70);
    assert(ActorOrder(s, d, ACT_POSITION, -1, nodes[0].pos, (SpId){0}));
    assert(ActorOrder(s, d, ACT_NODE, 3, NULL, (SpId){0}));
    /* A living teammate stands halfway along the direct route. */
    friend[0] = 60;
    h.entities[7].pose.angles[1] = 180;
    d->anchor = d->next = -1;
    memset(h.entities[8].pose.origin, 0, sizeof(pos[0])*3);
    int detour = 0;
    for (unsigned i = 0; i < 50; i++) {
        assert(ActorTick(s));
        float *p = h.entities[8].pose.origin;
        assert(NavDistance2(p, friend) >= 30*30);
        detour |= p[1] != 0;
    }
    assert(detour && h.entities[8].pose.origin[0] > 80);
    /* Without an intermediate waypoint the local detour must suffice. */
    links[0] = (NavLink){.to=3, .cost=120};
    nodes[0].count = 1;
    h.entities[7].pose.angles[1] = 180;
    d->anchor = d->next = -1;
    memset(h.entities[8].pose.origin, 0, sizeof(pos[0])*3);
    assert(ActorOrder(s, d, ACT_NODE, 3, NULL, (SpId){0}));
    for (unsigned i = 0; i < 50; i++) {
        assert(ActorTick(s));
        assert(NavDistance2(h.entities[8].pose.origin, friend) >= 30*30);
    }
    assert(d->arrived && h.entities[8].pose.angles[1] == 180);
    h.entities[8].pose.angles[1] = 90;
    assert(ActorTick(s) && h.entities[8].pose.angles[1] == 90);
    SpEnd(&h);
    return s->digest;
}

static int Obstacle(void *context, const float *from, const float *to, int stance)
{
    int ceiling = *(int *)context;
    if (ceiling == 4) return from[0] <= 68 && to[0] >= 2 && (from[2] < 8 || to[2] < 8);
    if (ceiling == 3) return !(stance & NAV_DROP);
    if (ceiling == 2) return (stance & NAV_ANY) == NAV_STAND;
    if ((stance & NAV_AIR) && ceiling) return 1;
    return from[0] <= 40 && to[0] >= 30 && (from[2] < 24 || to[2] < 24);
}

struct SpPlayer { float *origin; };
static int Push(struct SpPlayer *player, const float *to)
{
    memcpy(player->origin,to,3*sizeof(float));
    return 1;
}

static void PushOrder(int order, int extra)
{
    SpHost h = {0};
    SpRecord records[5] = {0};
    SpWorld w;
    assert(SpBegin(&h,5,1));
    for (int i = 0; i < 5; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    SpPair field = {"pushplayer",order ? "1" : "0"};
    if (order >= 0) records[1] = (SpRecord){&field,1};
    NavNode nodes[] = {{.count=1}, {.pos={120,0,0}}};
    for (int i = 0; i < 2; ++i) {
        nodes[i].id = h.entities[i+2].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    NavLink edge = {.to=1,.cost=120};
    int wall = extra == 3 ? 3 : 0;
    Nav nav = {.world=&w,.count=2,.nodes=nodes,.links=&edge,.trace=Trace,.context=&wall};
    SpSquad squad;
    assert(ActorInit(&squad,&nav,3,1,NULL));
    squad.scripted = 1;
    w.pushPlayer = Push;
    float *pushed = h.entities[0].pose.origin;
    struct SpPlayer player = {pushed};
    w.movement = &player;
    pushed[0] = 33;
    assert(ActorAdd(&squad,h.entities[0].pose.id,NAV_ALLY,1));
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    assert(a && ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    if (extra == 1 || extra == 2) {
        assert(ActorAdd(&squad,h.entities[4].pose.id,NAV_ALLY,1));
        h.entities[4].pose.origin[0] = extra == 1 ? 34 : 64;
    }
    assert(ActorTick(&squad));
    if (order > 0 && !extra) {
        assert(h.entities[1].pose.origin[0] == 6);
        assert(pushed[0] >= 36 && pushed[0] < 36.1f && pushed[1] == 0);
        /* An animation start beyond the last node may itself be
           occupied. Never move the player while probing that mark. */
        a->radius = 1;
        a->anchor = 1;
        h.entities[1].pose.origin[0] = 120;
        pushed[0] = 153;
        float mark[] = {138,0,0};
        assert(ActorOrder(&squad,a,ACT_POSITION,-1,mark,(SpId){0}));
        for (int i = 1; i <= 3; ++i) {
            assert(ActorTick(&squad) && h.entities[1].pose.origin[0] == 120+6*i);
            assert(pushed[0] >= 150+6*i && pushed[0] < 150.1f+6*i);
        }
        assert(ActorTick(&squad) && a->arrived);
    } else {
        assert(pushed[0] == 33 && pushed[1] == 0);
        if (!extra) assert(h.entities[1].pose.origin[1] == 6);
    }
    SpEnd(&h);
}

static void OrderedPace(void)
{
    SpHost h = {0};
    SpRecord records[4] = {0};
    SpWorld w;
    assert(SpBegin(&h,4,1));
    for (int i = 0; i < 4; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=1}, {.pos={120,0,0}}};
    for (int i = 0; i < 2; ++i) {
        nodes[i].id = h.entities[i+2].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    NavLink edge = {.to=1,.cost=120};
    int wall = 0;
    Nav nav = {.world=&w,.count=2,.nodes=nodes,.links=&edge,.trace=Trace,.context=&wall};
    SpSquad squad;
    assert(ActorInit(&squad,&nav,2,1,NULL));
    squad.scripted = 1;
    squad.walkStep = 2.5f;
    squad.followStep = 11;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    assert(a && ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    float *p = h.entities[1].pose.origin;
    a->sight2 = 1;
    a->radius = 4;
    assert(ActorTick(&squad) && p[0] == 2.5f);
    a->radius = 8;
    assert(ActorTick(&squad) && p[0] == 13.5f);
    a->sight2 = 900*900;
    assert(ActorTick(&squad) && p[0] == 19.5f);
    a->sight2 = 1;
    squad.walkStep = 0;
    assert(ActorTick(&squad) && p[0] == 25.5f);
    assert(!a->arrived);
    SpEnd(&h);
}

/* An armoured car parks over the short approach to a boarding mark.
   It can move off again without rebuilding the authored links. */
static int Parked(void *context, const float *from, const float *to, int stance)
{
    if (!*(int *)context || !(stance & NAV_WALK)) return 0;
    return fminf(from[0],to[0]) <= 148 && fmaxf(from[0],to[0]) >= 92 &&
           fminf(from[1],to[1]) <= 32 && fmaxf(from[1],to[1]) >= -32 ? NAV_HIT_VEHICLE : 0;
}

static void BoardingMark(void)
{
    SpHost h = {0};
    SpRecord records[9] = {0};
    SpWorld w;
    assert(SpBegin(&h,9,1));
    for (int i = 0; i < 9; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=4}, {.pos={120,0,0},.first=4,.count=1},
                       {.pos={0,90,0},.first=5,.count=1}, {.pos={240,90,0},.first=6,.count=1},
                       {.pos={240,0,0}}, {.pos={0,-60,0},.first=7,.count=1},
                       {.pos={125,20,0},.first=8,.count=1}};
    for (int i = 0; i < 7; ++i) {
        nodes[i].id = h.entities[i+2].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    NavLink links[] = {{1,120},{2,90},{5,60},{6,128},{4,120},{3,240},{4,90},{4,250},{4,119}};
    int parked = 1;
    Nav g = {.world=&w,.count=7,.nodes=nodes,.links=links,.trace=Parked,.context=&parked};
    SpSquad squad;
    assert(ActorInit(&squad,&g,2,1,NULL));
    squad.scripted = 1;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    float *p = h.entities[1].pose.origin;
    assert(a && ActorOrder(&squad,a,ACT_POSITION,-1,nodes[4].pos,(SpId){0}));
    /* A squadmate already waits at the other door. */
    memcpy(h.entities[0].pose.origin,nodes[5].pos,sizeof(nodes[5].pos));
    assert(ActorAdd(&squad,h.entities[0].pose.id,NAV_ALLY,1));
    a->radius = 0;
    for (int i = 0; i < 96 && !a->arrived; ++i) {
        assert(ActorTick(&squad));
        assert(!Parked(&parked,p,p,NAV_WALK));
    }
    assert(a->arrived && NavDistance2(p,nodes[4].pos) < .01f);
    /* The leader moves beyond the car. A follower must also take the
       open exit instead of walking up to the vehicle and sidestepping. */
    memcpy(h.entities[0].pose.origin,nodes[4].pos,sizeof(nodes[4].pos));
    a->anchor = -1;
    memset(p,0,sizeof(nodes[0].pos));
    assert(ActorOrder(&squad,a,ACT_FOLLOW,-1,NULL,h.entities[0].pose.id));
    assert(ActorTick(&squad) && p[0] == 0 && p[1] > 0);
    memcpy(h.entities[0].pose.origin,nodes[5].pos,sizeof(nodes[5].pos));
    /* At the first turn around the car the cheapest static path goes
       back to the blocked junction. The far side is still reachable. */
    NavLink bend[] = {{1,120},{2,90},{4,120},{0,90},{3,268},{4,210}};
    nodes[0].count = 2;
    nodes[1].first = 2;
    nodes[2].first = 3;
    nodes[2].count = 2;
    nodes[3].first = 5;
    nodes[3].pos[1] = 210;
    g.links = bend;
    nodes[5].count = nodes[6].count = 0;
    a->anchor = -1;
    memset(p,0,sizeof(nodes[0].pos));
    assert(NavNext(&g,2,4,a->agent,NULL) == 0);
    assert(ActorOrder(&squad,a,ACT_NODE,4,NULL,(SpId){0}));
    for (int i = 0; i < 110 && !a->arrived; ++i) {
        float before[] = {p[0],p[1],p[2]};
        assert(ActorTick(&squad));
        assert(!Parked(&parked,before,p,NAV_WALK));
    }
    assert(a->arrived && NavDistance2(p,nodes[4].pos) < .01f);
    parked = 0;
    a->anchor = -1;
    memset(p,0,sizeof(nodes[0].pos));
    assert(ActorOrder(&squad,a,ACT_POSITION,-1,nodes[4].pos,(SpId){0}));
    assert(ActorTick(&squad) && p[0] > 0 && p[1] == 0);
    SpEnd(&h);
}

static void FollowAcrossGap(void)
{
    SpHost h = {0};
    SpRecord records[5] = {0};
    SpWorld w;
    assert(SpBegin(&h,5,1));
    for (int i = 0; i < 5; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=1}, {.pos={60,0,0},.first=1,.count=1}, {.pos={360,0,0}}};
    for (int i = 0; i < 3; ++i) {
        nodes[i].id = h.entities[i+2].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    NavLink links[] = {{.to=1,.cost=60},{.to=2,.cost=300,.collision=1}};
    int wall = 0;
    Nav g = {.world=&w,.count=3,.nodes=nodes,.links=links,.trace=Trace,.context=&wall};
    SpSquad squad;
    assert(ActorInit(&squad,&g,2,1,NULL));
    squad.scripted = 1;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    h.entities[0].pose.origin[0] = 360;
    float *p = h.entities[1].pose.origin;
    /* A fixed order still requires the actual mark. A moving target
       beyond a blocked exit can be approached up to the lip. */
    assert(ActorOrder(&squad,a,ACT_NODE,2,NULL,(SpId){0}));
    assert(ActorTick(&squad) && p[0] == 0);
    assert(ActorOrder(&squad,a,ACT_FOLLOW,-1,NULL,h.entities[0].pose.id));
    for (int i = 0; i < 14; ++i) assert(ActorTick(&squad));
    assert(p[0] == 60 && !a->arrived && a->goal == 2);
    links[1].collision = 0;
    assert(ActorTick(&squad) && p[0] > 60);
    SpEnd(&h);
}

static void FollowingInTraffic(void)
{
    SpHost h = {0};
    SpRecord records[5] = {0};
    SpWorld w;
    assert(SpBegin(&h,5,1));
    for (int i = 0; i < 5; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=1}, {.pos={320,0,0}}};
    for (int i = 0; i < 2; ++i) {
        nodes[i].id = h.entities[i+3].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    int wall = 8;
    NavLink edge = {.to=1,.cost=320};
    Nav g = {.world=&w,.count=2,.nodes=nodes,.links=&edge,.trace=Trace,.context=&wall};
    SpSquad squad;
    assert(ActorInit(&squad,&g,3,1,NULL));
    squad.scripted = 1;
    squad.followStep = 11;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    assert(a && ActorAdd(&squad,h.entities[0].pose.id,NAV_ALLY,1));
    assert(ActorAdd(&squad,h.entities[2].pose.id,NAV_ALLY,1));
    h.entities[0].pose.origin[0] = 320;
    float *p = h.entities[1].pose.origin;
    float *other = h.entities[2].pose.origin;
    other[0] = 48;
    assert(ActorOrder(&squad,a,ACT_FOLLOW,-1,NULL,h.entities[0].pose.id));
    assert(ActorTick(&squad) && p[0] == 11);
    /* A stride cannot cut through a second, obstructed half-step. */
    assert(ActorTick(&squad) && p[0] == 17);
    wall = 9;
    assert(ActorTick(&squad) && p[0] == 17);
    wall = 8;
    assert(ActorTick(&squad) && p[0] == 11 && p[1] == 0);
    other[0] = 150;
    assert(ActorTick(&squad) && p[0] == 22);
    h.entities[0].pose.origin[0] = 185;
    assert(ActorTick(&squad) && p[0] == 28);
    SpEnd(&h);
}

static void CrowdedStart(void)
{
    SpHost h = {0};
    SpRecord records[5] = {0};
    SpWorld w;
    assert(SpBegin(&h,5,1));
    for (int i = 0; i < 5; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=1}, {.pos={240,0,0}}, {.pos={-1,0,0}}};
    for (int i = 0; i < 3; ++i) {
        nodes[i].id = h.entities[i+2].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    int wall = 0;
    NavLink edge = {.to=1,.cost=240};
    Nav g = {.world=&w,.count=3,.nodes=nodes,.links=&edge,.trace=Trace,.context=&wall};
    SpSquad squad;
    assert(ActorInit(&squad,&g,2,1,NULL));
    squad.scripted = 1;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    assert(a && ActorAdd(&squad,h.entities[0].pose.id,NAV_ALLY,1));
    h.entities[1].pose.origin[0] = 30;
    nodes[1].cover = 1;
    nodes[1].owner = h.entities[0].pose.id;
    a->agent.avoid = 1;
    assert(!ActorOrder(&squad,a,ACT_COVER,1,NULL,(SpId){0}));
    assert(a->agent.avoid == 1);
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(a->agent.avoid == -1 && a->goal == 1);
    assert(ActorTick(&squad) && !a->arrived && a->cover == -1);
    assert(nodes[1].owner.slot == 0 && h.entities[1].pose.origin[0] == 30);
    NavRelease(&g,h.entities[0].pose.id);
    a->agent.stances = NAV_STAND;
    nodes[1].stance = NAV_CROUCH;
    assert(!ActorOrder(&squad,a,ACT_COVER,1,NULL,(SpId){0}));
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(ActorTick(&squad) && !a->arrived && a->cover == -1 && !nodes[1].owner.generation);
    assert(h.entities[1].pose.origin[0] == 30);
    a->agent.stances = NAV_ANY;
    assert(ActorTick(&squad) && a->next == 1 && h.entities[1].pose.origin[0] == 36);
    assert(nodes[1].owner.slot == 1 && a->cover == 1);
    nodes[1].stance = NAV_ANY;
    assert(ActorOrder(&squad,a,ACT_AUTO,-1,NULL,(SpId){0}));
    squad.soldiers[1].friendlyChain = nodes[1].id;
    assert(ActorTick(&squad) && a->cover == 1 && h.entities[1].pose.origin[0] == 42);
    squad.soldiers[1].friendlyChain = (SpId){0};
    assert(ActorTick(&squad) && a->cover == -1 && h.entities[1].pose.origin[0] == 42);
    /* A new order drops the next node while the soldier is on the link.
       The player blocks the return step without standing on the anchor. */
    nodes[1].pos[0] = edge.cost = 360;
    h.entities[0].pose.origin[0] = 40;
    h.entities[1].pose.origin[0] = 72;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(ActorTick(&squad) && a->next == 1 && h.entities[1].pose.origin[0] == 78);
    wall = 3;
    h.entities[1].pose.origin[0] = 72;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(ActorTick(&squad) && a->next == -1 && h.entities[1].pose.origin[0] == 72);
    /* After sidestepping a squadmate, the return step can meet a
       wall even when both the anchor and the link are unoccupied. */
    wall = 6;
    h.entities[0].pose.origin[0] = -100;
    h.entities[1].pose.origin[1] = 18;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(ActorTick(&squad) && a->next == 1 && h.entities[1].pose.origin[0] > 72);
    /* A detour around a squadmate left the soldier beside a wall.
       The original link is clear on the other side of the corner. */
    wall = 7;
    h.entities[1].pose.origin[0] = 96;
    h.entities[1].pose.origin[1] = 60;
    for (int tick = 0; tick < 80 && !a->arrived; ++tick) {
        assert(ActorTick(&squad));
        float *p = h.entities[1].pose.origin;
        assert(!Trace(&wall,p,p,NAV_STAND));
    }
    assert(a->arrived);
    /* A narrow corner blocks both full sidesteps and the direct step.
       The diagonal still fits, at the same walking speed. */
    wall = 10;
    a->anchor = 0;
    h.entities[1].pose.origin[0] = 0;
    h.entities[1].pose.origin[1] = 0;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    for (int tick = 0; tick < 80 && !a->arrived; ++tick) {
        float *p = h.entities[1].pose.origin;
        float before[] = {p[0],p[1],p[2]};
        assert(ActorTick(&squad));
        assert(!Trace(&wall,before,p,NAV_STAND) && NavDistance2(before,p) <= 36.01f);
    }
    assert(a->arrived);
    /* A disconnected mark beside a walking node. The join must fit
       within one normal step and still respect the obstruction. */
    a->anchor = 2;
    float *p = h.entities[1].pose.origin;
    memcpy(p,nodes[2].pos,sizeof(nodes[2].pos));
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    wall = 3;
    assert(ActorTick(&squad) && a->anchor == 2 && p[0] == -1);
    wall = 0;
    nodes[0].pos[0] = 8;
    assert(ActorTick(&squad) && a->anchor == 2 && p[0] == -1);
    nodes[0].pos[0] = 0;
    assert(ActorTick(&squad) && a->anchor == 0 && !NavDistance2(p,nodes[0].pos));
    assert(ActorTick(&squad) && a->next == 1 && p[0] > 5.99f && p[0] < 6.01f);
    /* The nearest mark in a low passage has no outgoing links.
       Check the floor all the way to the linked path before setting
       off, then walk to it without snapping to either mark. */
    g.groundMarks = 1;
    nodes[0].pos[0] = 155;
    p[0] = 15;
    a->anchor = -1;
    a->stance = a->agent.stances = NAV_CROUCH;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    wall = 14;
    assert(ActorTick(&squad) && p[0] <= 15 && a->anchor == 2);
    wall = 0;
    float start = p[0];
    assert(ActorTick(&squad) && p[0] > start && p[0]-start <= NAV_WALK_UNITS);
    for (int tick = 0; tick < 80 && !a->arrived; ++tick) {
        float before = p[0];
        assert(ActorTick(&squad) && p[0] >= before && p[0]-before <= 6.01f);
    }
    assert(a->arrived);
    /* A second rank blocks the return to a junction in a narrow lane.
       The link out of that junction requires a hop. A different walking
       node on this side of the crowd also leads to the order. */
    NavLink exits[] = {edge,{.to=1,.cost=380,.clearance=12}};
    g.links = exits;
    nodes[2].first = nodes[2].count = 1;
    p[0] = 15;
    a->anchor = 2;
    h.entities[0].pose.origin[0] = -15;
    wall = 8;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(ActorTick(&squad) && a->anchor == 0 && p[0] > 15 && p[0] <= 21);
    for (int tick = 0; tick < 80 && !a->arrived; ++tick) assert(ActorTick(&squad));
    assert(a->arrived);
    h.entities[0].pose.origin[0] = -100;
    nodes[2].first = nodes[2].count = 0;
    g.links = &edge;
    wall = 0;
    g.groundMarks = 0;
    nodes[0].pos[0] = 0;
    a->agent.stances = NAV_ANY;
    a->stance = NAV_STAND;
    /* An isolated scripted goal beyond the last linked node needs
       a walk to that node first. A blocked final sweep is not a route. */
    memcpy(p,nodes[0].pos,sizeof(nodes[0].pos));
    nodes[2].pos[0] = 426;
    a->anchor = 0;
    a->radius = 0;
    assert(ActorOrder(&squad,a,ACT_NODE,2,NULL,(SpId){0}));
    assert(ActorTick(&squad) && a->next < 0 && !p[0]);
    nodes[2].flags = 1;
    wall = 3;
    assert(ActorTick(&squad) && a->next < 0 && !p[0]);
    wall = 0;
    assert(ActorTick(&squad) && a->next == 1 && p[0] > 5.99f && !a->arrived);
    for (int tick = 0; tick < 90 && !a->arrived; ++tick) {
        float before = p[0];
        assert(ActorTick(&squad) && p[0]-before <= 6.01f);
        if (p[0] < nodes[2].pos[0]) assert(!a->arrived);
    }
    assert(a->arrived && p[0] == nodes[2].pos[0]);
    /* A door opened beside a scripted mark. One shoulder
       catches its edge unless the soldier steps sideways first. */
    nodes[0].type = "Scripted";
    g.groundMarks = g.playerPaths = 1;
    wall = 11;
    NavCheckLink(&g,nodes,&edge);
    NavCheckPlayerLinks(&g);
    assert(!edge.collision && edge.playerCollision == 2);
    memcpy(p,nodes[0].pos,sizeof(nodes[0].pos));
    a->anchor = 0;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(ActorTick(&squad));
    assert(p[0] == 0 && p[1] < -5.99f && p[1] > -6.01f);
    for (int tick = 0; tick < 80 && !a->arrived; ++tick) {
        float before[] = {p[0],p[1],p[2]};
        assert(ActorTick(&squad));
        assert(!Trace(&wall,before,p,NAV_STAND) && NavDistance2(before,p) <= 36.01f);
    }
    assert(a->arrived && NavDistance2(p,nodes[1].pos) <= .01f);
    wall = 12;
    NavCheckLink(&g,nodes,&edge);
    NavCheckPlayerLinks(&g);
    assert(edge.collision == 2 && edge.playerCollision == 2);
    SpEnd(&h);
}

static int WaitingForGoal(SpId id)
{
    return id.slot == 0;
}

static void CrowdedCorner(void)
{
    SpHost h = {0};
    SpRecord records[8] = {0};
    SpWorld w;
    assert(SpBegin(&h,8,1));
    for (int i = 0; i < 8; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=2}, {.pos={120,48,0},.first=3,.count=1},
                       {.pos={120,-48,0},.first=4,.count=1}, {.pos={240,0,0}},
                       {.pos={120,160,0},.first=5,.count=1}};
    NavLink links[] = {{1,130},{2,130},{4,200},{3,130},{3,130},{3,200}};
    for (int i = 0; i < 5; ++i) {
        nodes[i].id = h.entities[i+3].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    int wall = 3;
    Nav g = {.world=&w,.count=5,.nodes=nodes,.links=links,.trace=Trace,.context=&wall};
    SpSquad squad;
    assert(ActorInit(&squad,&g,3,1,NULL));
    squad.scripted = 1;
    SpSoldier *a = ActorAdd(&squad,h.entities[0].pose.id,NAV_ALLY,0);
    for (int i = 1; i <= 2; ++i) {
        memcpy(h.entities[i].pose.origin,nodes[i].pos,sizeof(nodes[i].pos));
        assert(ActorAdd(&squad,h.entities[i].pose.id,NAV_ALLY,1));
    }
    assert(a && ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
    assert(ActorTick(&squad) && ActorTick(&squad) && h.entities[0].pose.origin[0] == 0);
    /* With both short routes occupied and a wall across the shortcut,
       take the longer walking route when it becomes available. */
    nodes[0].count = 3;
    assert(ActorTick(&squad) && a->next == 4 && h.entities[0].pose.origin[1] > 0);
    nodes[0].count = 2;
    memset(h.entities[0].pose.origin,0,sizeof(nodes[0].pos));
    a->next = -1;
    wall = 0;
    assert(ActorTick(&squad) && a->next == 3 && h.entities[0].pose.origin[0] == 6);
    /* A direct sweep to the mark clears briefly on the first step
       around the corner. Cutting across loses the link and sends the
       walker back to the start as soon as the sweep closes again. */
    wall = 4;
    nodes[1].pos[0] = 90;
    nodes[3].pos[0] = 180;
    nodes[0].count = 1;
    squad.soldiers[1].noclip = squad.soldiers[2].noclip = 1;
    h.entities[0].pose.origin[0] = 0;
    a->anchor = a->next = -1;
    assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
    for (int i = 0; i < 40 && !a->arrived; i++) assert(ActorTick(&squad));
    assert(a->arrived);
    /* The nearest route to a precise mark crosses a narrow passage.
       A teammate already inside the regroup area occupies its middle,
       leaving both endpoints free. The lower route still reaches it. */
    nodes[0].count = 2;
    nodes[1].pos[0] = 120;
    nodes[3].pos[0] = 240;
    SpSoldier *b = squad.soldiers+1;
    b->noclip = b->passive = 0;
    b->radius = w.bodies[nodes[4].id.slot].radius = 220;
    memcpy(h.entities[1].pose.origin,(float[3]){60,24,0},sizeof(nodes[0].pos));
    assert(ActorOrder(&squad,b,ACT_NODE,4,NULL,(SpId){0}));
    assert(ActorTick(&squad) && b->arrived);
    /* A soldier on the final approach can also block the direct link
       at a bend, even with room to move beside him on one map axis.
       Keep the normal open-ground route farther from the mark. */
    const struct { int goalX, wall, exits, next; } cases[] = {
        {255, 0, 2, 1}, {255, 13, 2, 2}, {255, 13, 1, 1}, {240, 0, 2, 2}
    };
    for (unsigned i = 0; i < sizeof(cases)/sizeof(*cases); i++) {
        nodes[3].pos[0] = cases[i].goalX;
        wall = cases[i].wall;
        nodes[0].count = cases[i].exits;
        memset(h.entities[0].pose.origin,0,sizeof(nodes[0].pos));
        a->anchor = 0;
        assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
        assert(ActorTick(&squad) && a->next == cases[i].next);
        assert(!g.dangerCount && !a->arrived && b->arrived && h.entities[1].pose.origin[0] == 60);
        if (a->next == 2) {
            for (int i = 0; i < 80 && !a->arrived; i++) assert(ActorTick(&squad));
            assert(a->arrived);
        }
    }
    /* A precise animation start can lie beyond the regroup area.
       Avoid a teammate in the walking link to its nearest node. */
    nodes[3].pos[0] = 270;
    memset(h.entities[0].pose.origin,0,sizeof(nodes[0].pos));
    a->anchor = 0;
    assert(ActorOrder(&squad,a,ACT_POSITION,-1,nodes[3].pos,(SpId){0}));
    assert(ActorTick(&squad) && a->next == 2 && b->arrived);
    /* A new point order starts just outside an occupied junction.
       The nearer exit doubles back through the waiting squadmate.
       Join the clear exit without first reaching the junction. */
    nodes[3].pos[0] = 195;
    memcpy(h.entities[1].pose.origin,(float[3]){5,22,0},sizeof(nodes[0].pos));
    wall = 15;
    for (int exit = 1; exit <= 3; exit += 2) {
        links[0].to = exit;
        memcpy(h.entities[0].pose.origin,(float[3]){0,-14,0},sizeof(nodes[0].pos));
        a->anchor = 0;
        assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
        assert(ActorTick(&squad) && a->next == 2 && h.entities[0].pose.origin[1] < -14);
        for (int i = 0; i < 80 && !a->arrived; ++i) assert(ActorTick(&squad));
        assert(a->arrived && b->arrived && !g.dangerCount);
    }
    /* The only passage is blocked between its endpoints. A soldier
       waiting inside a large area can step aside within it. */
    wall = 16;
    nodes[0].count = 1;
    links[0].to = 1;
    nodes[1].pos[1] = 0;
    h.entities[2].pose.origin[0] = -120;
    float *walker = h.entities[0].pose.origin, *waiting = h.entities[1].pose.origin;
    memcpy(walker,(float[3]){28,0,0},sizeof(nodes[0].pos));
    memcpy(waiting,(float[3]){60,0,0},sizeof(nodes[0].pos));
    a->anchor = 0;
    assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
    a->next = 1;
    b->radius = 10;
    nodes[4].pos[0] = 60;
    nodes[4].pos[1] = 0;
    assert(ActorTick(&squad) && b->arrived && walker[0] == 28);
    assert(NavDistance2(waiting,nodes[4].pos) <= b->radius*b->radius);
    b->radius = 100;
    nodes[4].cover = 1;
    memcpy(waiting,nodes[4].pos,sizeof(nodes[4].pos));
    assert(ActorTick(&squad) && NavDistance2(waiting,nodes[4].pos) == 0);
    nodes[4].cover = 0;
    for (int i = 0; i < 80 && !a->arrived; ++i) {
        float before[] = {waiting[0],waiting[1],waiting[2]};
        assert(ActorTick(&squad) && b->arrived && b->goal == 4);
        assert(NavDistance2(before,waiting) <= 36.01f);
        assert(NavDistance2(waiting,nodes[4].pos) <= b->radius*b->radius);
        assert(NavDistance2(walker,waiting) >= 30*30);
    }
    assert(a->arrived);
    /* A follower is already close enough to his leader, but is standing
       on another man's exact mark. Going around cannot reach that mark. */
    wall = 0;
    memcpy(waiting,nodes[1].pos,sizeof(nodes[1].pos));
    memcpy(walker,(float[3]){88,0,0},sizeof(nodes[0].pos));
    b->radius = 300;
    b->anchor = 1;
    assert(ActorOrder(&squad,b,ACT_FOLLOW,-1,NULL,h.entities[2].pose.id));
    a->anchor = 0;
    a->radius = 4;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    a->next = 1;
    for (int i = 0; i < 80 && !a->arrived; ++i) {
        float before[] = {waiting[0],waiting[1],waiting[2]};
        assert(ActorTick(&squad) && b->arrived && b->order == ACT_FOLLOW);
        assert(NavDistance2(before,waiting) <= 36.01f);
        assert(NavDistance2(walker,waiting) >= 30*30);
    }
    assert(a->arrived && NavDistance2(walker,nodes[1].pos) < .01f);
    /* A follower occupies the only landing. The actor with a script
       waiting for his goal must get close enough for local avoidance.
       The passage has no space for a sidestep until the landing. */
    wall = 16;
    nodes[1].pos[0] = 60;
    nodes[3].pos[0] = 320;
    memcpy(waiting,nodes[1].pos,sizeof(nodes[1].pos));
    memset(walker,0,sizeof(nodes[0].pos));
    a->anchor = 0;
    assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
    for (int i = 0; i < 10; ++i) assert(ActorTick(&squad));
    assert(walker[0] == 0 && waiting[0] == 60);
    squad.goalListener = WaitingForGoal;
    b->passive = 1;
    for (int i = 0; i < 4; ++i) assert(ActorTick(&squad) && walker[0] == 0);
    b->passive = 0;
    links[0].ladder = 1;
    for (int i = 0; i < 4; ++i) assert(ActorTick(&squad) && walker[0] == 0);
    links[0].ladder = 0;
    for (int i = 0; i < 90 && !a->arrived; ++i) {
        float before[] = {waiting[0],waiting[1],waiting[2]};
        assert(ActorTick(&squad) && b->arrived && b->order == ACT_FOLLOW);
        assert(NavDistance2(waiting,before) <= 36.01f);
        assert(NavDistance2(walker,waiting) >= 30*30);
    }
    assert(a->arrived && NavDistance2(walker,nodes[3].pos) < .01f);
    /* The passage widens at the landing. The walker's next step is
       free of the jamb even though a sweep to the middle of the
       follower's hull clips it. The follower has room to step aside. */
    wall = 20;
    memcpy(waiting,(float[3]){60,16,0},sizeof(nodes[0].pos));
    memcpy(walker,(float[3]){32,0,0},sizeof(nodes[0].pos));
    a->anchor = 0;
    assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
    a->next = 1;
    for (int i = 0; i < 80 && !a->arrived; ++i) {
        assert(ActorTick(&squad) && b->arrived);
        assert(NavDistance2(walker,waiting) >= 30*30);
    }
    assert(a->arrived && waiting[1] >= 30);
    /* A precise position order may end on a follower whose own
       anchor is elsewhere. Only the last few steps remain. */
    wall = 0;
    memcpy(waiting,nodes[1].pos,sizeof(nodes[1].pos));
    memcpy(walker,(float[3]){28,0,0},sizeof(nodes[0].pos));
    b->anchor = 4;
    a->anchor = 0;
    assert(ActorOrder(&squad,a,ACT_POSITION,-1,nodes[1].pos,(SpId){0}));
    a->next = 1;
    for (int i = 0; i < 50 && !a->arrived; ++i) {
        assert(ActorTick(&squad) && b->arrived && b->anchor == 4);
        assert(NavDistance2(walker,waiting) >= 30*30);
    }
    assert(a->arrived && NavDistance2(walker,nodes[1].pos) <= a->radius*a->radius);
    SpEnd(&h);
}

static int AreaListener(SpId id)
{
    return id.slot == 1 || id.slot == 2;
}

static void SharedArea(int waiting)
{
    SpHost h = {0};
    SpRecord records[8] = {0};
    SpWorld w;
    assert(SpBegin(&h,8,1));
    for (int i = 0; i < 8; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=3}, {.pos={40,0,0},.cover=1}, {.pos={0,60,0},.cover=1},
                       {.pos={50,50,0}}};
    NavLink links[] = {{1,40},{2,60},{3,71}};
    int wall = 0;
    Nav g = {.world=&w,.count=4,.nodes=nodes,.links=links,.trace=Trace,.context=&wall};
    for (int i = 0; i < 4; ++i) {
        nodes[i].id = h.entities[i+3].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    SpSquad squad;
    assert(ActorInit(&squad,&g,3,1,NULL));
    squad.scripted = 1;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    SpSoldier *b = ActorAdd(&squad,h.entities[2].pose.id,NAV_ALLY,0);
    assert(a && b);
    h.entities[4].pose.angles[1] = 105;
    nodes[1].type = nodes[2].type = "Cover Stand";
    nodes[1].stance = nodes[2].stance = NAV_STAND;
    b->agent.stances = NAV_STAND;
    a->radius = b->radius = w.bodies[nodes[3].id.slot].radius = 100;
    assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
    assert(ActorTick(&squad) && a->arrived && a->cover == -1);
    assert(ActorOrder(&squad,a,ACT_NODE,3,NULL,(SpId){0}));
    assert(ActorOrder(&squad,b,ACT_NODE,3,NULL,(SpId){0}));
    unsigned before = h.pending;
    if (waiting == 2) {
        /* A script marker may have no outgoing navigation links. */
        nodes[0].count = 0;
        g.groundMarks = 1;
    }
    if (waiting && waiting != 4) {
        /* The first goal notification wakes the script at the edge.
           An unchanged area order still sends the squad to cover. */
        squad.goalListener = AreaListener;
        assert(ActorTick(&squad) && a->arrived && b->arrived);
        assert(h.pending == before+2);
        assert(!h.entities[1].pose.origin[0] && !h.entities[2].pose.origin[1]);
        squad.goalListener = NULL;
    }
    if (waiting == 5) {
        /* The only free sidestep would take the soldier back out of
           the area and start the same failed reservation again. */
        a->radius = 71;
        memcpy(h.entities[2].pose.origin,nodes[2].pos,sizeof(nodes[2].pos));
        wall = 19;
    }
    if (waiting >= 3) {
        /* One obstruction blocks the edge. The other lets the long
           sweep pass but the next footstep only sidesteps the wall. */
        if (waiting != 5) wall = waiting == 3 ? 17 : 18;
        for (h.state.tick = 1; h.state.tick <= 100; ++h.state.tick) {
            assert(ActorTick(&squad));
            assert(NavDistance2(h.entities[1].pose.origin,nodes[3].pos) <= a->radius*a->radius);
        }
        assert(a->arrived && a->goal == 3 && a->cover == -1 && !nodes[1].owner.generation);
        assert(b->arrived && b->cover == 2 && h.pending == before+2);
        assert(!NavDistance2(h.entities[2].pose.origin,nodes[2].pos));
        SpEnd(&h);
        return;
    }
    for (int i = 0; i < 15; ++i) assert(ActorTick(&squad));
    assert(h.pending == before+2);
    assert(a->arrived && b->arrived && a->goal == 3 && b->goal == 3);
    assert(a->cover == 1 && b->cover == 2);
    assert(a->stance == NAV_CROUCH && b->stance == NAV_STAND);
    assert(h.entities[1].pose.angles[1] == 105);
    h.entities[1].pose.angles[1] = 32;
    assert(ActorTick(&squad) && h.entities[1].pose.angles[1] == 32);
    assert(!NavDistance2(h.entities[1].pose.origin,nodes[1].pos));
    assert(!NavDistance2(h.entities[2].pose.origin,nodes[2].pos));
    /* The crate blocks the hidden view. Scan over it before standing
       to engage, then duck again after losing the target. */
    wall = 2;
    h.entities[7].pose.origin[0] = 200;
    SpSoldier *enemy = ActorAdd(&squad,h.entities[7].pose.id,NAV_AXIS,1);
    a->fireAt = b->fireAt = 100;
    assert(enemy && !ActorVisible(&squad,a,enemy));
    assert(ActorTick(&squad) && a->stance == NAV_STAND && a->target.slot == 7);
    enemy->ignoreMe = 1;
    assert(ActorTick(&squad) && a->stance == NAV_CROUCH && !a->target.generation);
    assert(ActorOrder(&squad,a,ACT_HOLD,-1,NULL,(SpId){0}) && !nodes[1].owner.generation);
    SpEnd(&h);
}

static void Traversal(void)
{
    SpHost h = {0};
    SpRecord records[4] = {0};
    SpWorld w;
    assert(SpBegin(&h,4,1));
    for (int i = 0; i < 4; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {{.count=1}, {.pos={70,0,0}}};
    for (int i = 0; i < 2; ++i) {
        nodes[i].id = h.entities[i+2].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = NAV_ANY;
    }
    int ceiling = 0;
    NavLink edge = {.to=1,.cost=70};
    Nav g = {.world=&w,.groundMarks=1,.count=2,.nodes=nodes,.links=&edge,
             .trace=Obstacle,.context=&ceiling};
    SpSquad squad;
    assert(ActorInit(&squad,&g,2,1,NULL));
    squad.scripted = 1;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,0);
    assert(a);
    NavCheckLinks(&g);
    assert(edge.collision && !edge.clearance);
    edge.wallHop = 1;
    ceiling = 1;
    NavCheckLinks(&g);
    assert(edge.collision && !NavOpen(&g,0,1,a->agent));
    ceiling = 0;
    NavCheckLinks(&g);
    assert(!edge.collision && edge.clearance >= 24);
    /* The wall can be within a single horizontal step of both marks. */
    ceiling = 4;
    NavCheckLinks(&g);
    assert(!edge.collision && edge.clearance >= 8);
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    for (int i = 1; i <= NAV_HOP_STEPS; ++i) {
        assert(ActorTick(&squad));
        if (i == NAV_HOP_STEPS/2) assert(h.entities[1].pose.origin[2] >= 24);
    }
    assert(!a->hopStep && NavDistance2(h.entities[1].pose.origin,nodes[1].pos) < .01f);
    assert(ActorTick(&squad) && a->arrived);
    ceiling = 0;
    w.bodies[nodes[1].id.slot].radius = 45;
    a->radius = 45;
    h.entities[1].pose.origin[0] = 30;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    assert(ActorTick(&squad) && a->arrived && h.entities[1].pose.origin[0] == 30);
    ceiling = 2;
    edge.wallHop = 0;
    NavCheckLinks(&g);
    assert(!edge.collision && edge.stances == NAV_CROUCH);
    a->agent.stances = NAV_STAND;
    assert(!NavOpen(&g,0,1,a->agent));
    edge.ladder = 1;
    nodes[1].pos[2] = 144;
    ceiling = 1;
    NavCheckLinks(&g);
    assert(edge.collision && !NavOpen(&g,0,1,a->agent));
    ceiling = 0;
    NavCheckLinks(&g);
    assert(!edge.collision && NavOpen(&g,0,1,a->agent));
    h.entities[1].pose.origin[0] = 6;
    a->anchor = a->next = -1;
    a->radius = 1;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    for (int i = 0; i < NAV_CLIMB_STEPS+2; ++i) {
        assert(ActorTick(&squad));
        if (i == 14) assert(h.entities[1].pose.origin[0] == 0 && h.entities[1].pose.origin[2] == 72);
    }
    assert(a->arrived && !a->hopStep);
    /* A downward traversal must clear the upper ledge before dropping.
       The swept path and the actor must use the same samples. */
    nodes[0].pos[2] = 144;
    nodes[1].pos[2] = 0;
    ceiling = 1;
    NavCheckLinks(&g);
    assert(edge.collision && !NavOpen(&g,0,1,a->agent));
    ceiling = 0;
    NavCheckLinks(&g);
    assert(!edge.collision && NavOpen(&g,0,1,a->agent));
    memcpy(h.entities[1].pose.origin,nodes[0].pos,sizeof(nodes[0].pos));
    a->anchor = a->next = -1;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    for (int i = 1; i <= 40; ++i) {
        assert(ActorTick(&squad));
        if (i == 8) assert(h.entities[1].pose.origin[0] == 70 && h.entities[1].pose.origin[2] == 144);
        if (i == 20) assert(h.entities[1].pose.origin[2] == 71);
    }
    assert(!a->hopStep && NavDistance2(h.entities[1].pose.origin,nodes[1].pos) < .01f);
    assert(ActorTick(&squad) && a->arrived);
    nodes[0].pos[2] = 0;
    edge.ladder = 0;
    edge.window = 1;
    nodes[1].pos[2] = 0;
    a->agent.stances = NAV_ANY;
    ceiling = 1;
    NavCheckLinks(&g);
    assert(edge.collision && !NavOpen(&g,0,1,a->agent));
    ceiling = 0;
    NavCheckLinks(&g);
    assert(!edge.collision && edge.clearance >= 24);
    h.entities[1].pose.origin[0] = h.entities[1].pose.origin[2] = 0;
    a->anchor = a->next = -1;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    for (int i = 1; i <= NAV_WINDOW_STEPS; ++i) {
        assert(ActorTick(&squad));
        if (i == NAV_WINDOW_STEPS/2) assert(h.entities[1].pose.origin[2] >= 24);
    }
    assert(!a->hopStep && NavDistance2(h.entities[1].pose.origin,nodes[1].pos) < .01f);
    edge.window = 0;
    edge.drop = 1;
    nodes[0].pos[2] = 56;
    ceiling = 1;
    NavCheckLinks(&g);
    assert(edge.collision);
    ceiling = 3;
    NavCheckLinks(&g);
    assert(!edge.collision && edge.clearance);
    memcpy(h.entities[1].pose.origin,nodes[0].pos,sizeof(nodes[0].pos));
    a->anchor = a->next = -1;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    for (int i = 1; i <= NAV_DROP_STEPS; ++i) {
        assert(ActorTick(&squad));
        if (i < NAV_DROP_STEPS) assert(a->hopStep == i);
    }
    assert(!a->hopStep && NavDistance2(h.entities[1].pose.origin,nodes[1].pos) < .01f);
    edge.drop = 0;
    const struct { int kind, from, to, ticks; } ledges[] = {
        {NAV_STEP_DOWN, 44, 0, 13},
        {NAV_STEP_UP, 0, 44, 18},
        {NAV_CROUCH_JUMP, 84, 0, 19},
        {NAV_HIGH_DROP, 101, 0, 21}
    };
    for (unsigned j = 0; j < sizeof(ledges)/sizeof(*ledges); ++j) {
        edge.ledge = ledges[j].kind;
        nodes[0].pos[2] = ledges[j].from;
        nodes[1].pos[2] = ledges[j].to;
        ceiling = 1;
        NavCheckLinks(&g);
        assert(edge.collision);
        ceiling = 0;
        NavCheckLinks(&g);
        assert(!edge.collision && edge.clearance);
        memcpy(h.entities[1].pose.origin,nodes[0].pos,sizeof(nodes[0].pos));
        a->anchor = a->next = -1;
        assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
        int ticks = ledges[j].ticks;
        for (int i = 1; i <= ticks; ++i) {
            assert(ActorTick(&squad));
            if (i < ticks) assert(a->hopStep == i);
        }
        assert(!a->hopStep && NavDistance2(h.entities[1].pose.origin,nodes[1].pos) < .01f);
    }
    /* Even an ignored player occupies the landing until linked to
       the camera. The actor has to complete every remaining step. */
    SpSoldier *player = ActorAdd(&squad,h.entities[0].pose.id,NAV_ALLY,1);
    assert(player);
    player->ignoreMe = 1;
    memcpy(h.entities[0].pose.origin,nodes[1].pos,sizeof(nodes[1].pos));
    memcpy(h.entities[1].pose.origin,nodes[0].pos,sizeof(nodes[0].pos));
    a->anchor = a->next = -1;
    assert(ActorOrder(&squad,a,ACT_NODE,1,NULL,(SpId){0}));
    for (int i = 0; i < NavArcSteps(&edge); ++i) assert(ActorTick(&squad));
    assert(a->hopStep && !a->arrived);
    SpPair camera = {"model","xmodel/tag_origin"};
    records[2] = (SpRecord){&camera,1};
    h.entities[0].parent = h.entities[2].pose.id;
    for (int i = a->hopStep; i < NavArcSteps(&edge); ++i) assert(ActorTick(&squad));
    assert(!a->hopStep && ActorTick(&squad) && a->arrived);
    SpEnd(&h);
}

static int InBrush(SpId id, const float *p)
{
    return id.slot >= 1 && id.slot <= 3 && p[0] > 0 && p[2] < 72;
}

static int IdleOrigin(SpId id, float *out)
{
    assert(id.slot == 1);
    out[0] = 12;
    out[1] = out[2] = 0;
    return 1;
}

static void IdleArrival(void)
{
    SpHost h = {0};
    SpRecord records[2] = {0};
    SpWorld w;
    SpSquad squad;
    Nav g = {.world=&w};
    assert(SpBegin(&h,2,1) && SpSpawn(&h) && SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,"") && ActorInit(&squad,&g,1,7,NULL));
    squad.scripted = 1;
    squad.idleOrigin = IdleOrigin;
    squad.inVolume = InBrush;
    SpSoldier *a = ActorAdd(&squad,h.entities[1].pose.id,NAV_ALLY,1);
    assert(a);
    a->radius = 0;
    float mark[3] = {0};
    assert(ActorOrder(&squad,a,ACT_POSITION,-1,mark,(SpId){0}));
    assert(ActorTick(&squad) && !a->arrived && !h.pending);
    mark[0] = 12.125f;
    assert(ActorOrder(&squad,a,ACT_POSITION,-1,mark,(SpId){0}));
    assert(ActorTick(&squad) && !a->arrived && !h.pending);
    mark[0] = 0x1.800002p+3f; /* adjacent float after the clip transform */
    assert(ActorOrder(&squad,a,ACT_POSITION,-1,mark,(SpId){0}));
    a->volume = h.entities[0].pose.id;
    assert(ActorTick(&squad) && !a->arrived && !h.pending);
    a->volume = h.entities[1].pose.id;
    assert(ActorTick(&squad) && a->arrived && h.pending == 1);
    assert(ActorTick(&squad) && h.pending == 1 && !h.entities[1].pose.origin[0]);
    SpEnd(&h);
}

static void TeamContacts(void)
{
    const char map[] =
        "{\"classname\" \"trigger_multiple\" \"model\" \"*1\" \"spawnflags\" \"10\"}"
        "{\"classname\" \"trigger_once\" \"model\" \"*2\" \"spawnflags\" \"9\"}"
        "{\"classname\" \"trigger_multiple\" \"model\" \"*3\"}";
    SpHost h = {0};
    SpRecord records[8] = {0};
    SpWorld w;
    SpSquad squad;
    Nav g = {.world=&w};
    assert(SpBegin(&h, 8, 1) && SpSpawn(&h));
    assert(SpParse(&h, records, map, sizeof(map)));
    assert(SpSpawn(&h) && SpSpawn(&h) && SpPrepare(&w,&h,records,""));
    assert(ActorInit(&squad,&g,3,7,NULL));
    squad.inVolume = InBrush;
    assert(ActorAdd(&squad,h.entities[0].pose.id,NAV_ALLY,1));
    assert(ActorAdd(&squad,h.entities[4].pose.id,NAV_ALLY,1));
    assert(ActorAdd(&squad,h.entities[5].pose.id,NAV_AXIS,1));
    h.entities[0].pose.origin[0] = 1;
    assert(ActorTick(&squad) && !h.pending);
    h.entities[4].pose.origin[0] = h.entities[5].pose.origin[0] = 1;
    h.entities[4].pose.origin[2] = 80;
    squad.settleActor = Settle;
    assert(ActorTick(&squad) && h.pending == 2);
    assert(h.queue[0].source.slot == 1 && h.queue[0].attacker.slot == 4);
    assert(h.entities[4].pose.origin[2] == 80);
    assert(h.queue[1].source.slot == 2 && h.queue[1].attacker.slot == 5);
    assert(ActorTick(&squad) && h.pending == 3 && h.queue[2].attacker.slot == 4);
    w.bodies[4].dead = 1;
    assert(ActorTick(&squad) && h.pending == 3);
    SpEnd(&h);
}

/* Two branches at the same position belong to different squadmates.
   One target slot on the parent cannot describe both successors. */
static void FollowBranches(void)
{
    SpHost h = {0};
    SpWorld w;
    SpPair head[] = {{"targetname","head"},{"target","fork"}};
    SpPair branch[] = {{"targetname","fork"},{"target","last"}};
    SpPair other[] = {{"targetname","fork"}};
    SpPair last[] = {{"targetname","last"}};
    SpRecord records[8] = {[3]={head,2},[4]={branch,2},[5]={other,1},[6]={last,1}};
    assert(SpBegin(&h,8,1));
    for (int i = 0; i < 7; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&w,&h,records,""));
    NavNode nodes[] = {
        {.pos={0,0,0},.count=2},
        {.pos={96,48,0},.first=2,.count=2,.cover=1},
        {.pos={96,-48,0},.first=4,.count=2,.cover=1},
        {.pos={192,0,0},.first=6,.count=2}
    };
    NavLink links[] = {{1,108},{2,108},{0,108},{3,108},{0,108},{3,108},{1,108},{2,108}};
    int wall = 0;
    Nav g = {.world=&w,.count=4,.nodes=nodes,.links=links,.edges=8,.trace=Trace,.context=&wall};
    for (int i = 0; i < 4; ++i) {
        nodes[i].id = h.entities[i+3].pose.id;
        nodes[i].teams = NAV_BOTH;
        nodes[i].stance = nodes[i].cover ? NAV_CROUCH : NAV_ANY;
    }
    SpSquad s;
    assert(ActorInit(&s,&g,3,7,NULL));
    s.scripted = 1;
    SpSoldier *player = ActorAdd(&s,h.entities[0].pose.id,NAV_ALLY,1);
    SpSoldier *a = ActorAdd(&s,h.entities[1].pose.id,NAV_ALLY,0);
    SpSoldier *b = ActorAdd(&s,h.entities[2].pose.id,NAV_ALLY,0);
    assert(player && a && b);
    player->friendlyChain = nodes[0].id;
    for (int i = 0; i < 3; ++i)
        memcpy(h.entities[i].pose.origin,nodes[i ? i : 3].pos,sizeof(nodes[0].pos));
    assert(ActorOrder(&s,a,ACT_FOLLOW,-1,NULL,player->agent.who));
    assert(ActorOrder(&s,b,ACT_FOLLOW,-1,NULL,player->agent.who));
    assert(ActorTick(&s));
    assert(a->cover == 1 && b->cover == 2);
    assert(a->arrived && b->arrived && a->stance == NAV_CROUCH && b->stance == NAV_CROUCH);
    /* A radius permits an early goal event. It can leave the soldier
       a full body width away from the assigned cover. */
    nodes[1].type = "Cover Left";
    nodes[1].stance = NAV_CROUCH|NAV_STAND;
    w.bodies[4].radius = 32;
    h.entities[1].pose.origin[0] -= 29;
    unsigned before = h.pending;
    for (int i = 0; i < 10; ++i) assert(ActorTick(&s));
    assert(!NavDistance2(h.entities[1].pose.origin,nodes[1].pos));
    assert(h.pending == before && a->arrived);
    assert(a->stance == NAV_CROUCH);
    w.bodies[4].radius = 0;
    /* Crossing onto an isolated waypoint during a clear last approach
       must not send the follower back to the leader every other tick. */
    g.groundMarks = 1;
    nodes[3].count = 0;
    h.entities[1].pose.origin[0] = 171;
    h.entities[1].pose.origin[1] = 16;
    h.state.tick = 9;
    assert(NavNearest(&g,h.entities[1].pose.origin,a->agent) == 3);
    assert(ActorTick(&s) && a->cover == 1);
    nodes[3].count = 2;
    g.groundMarks = 0;
    memcpy(h.entities[1].pose.origin,nodes[1].pos,sizeof(nodes[1].pos));
    /* Names can also select a branch from the middle. Re-evaluating
       from a sibling must preserve both claims. */
    player->friendlyChain = nodes[2].id;
    assert(ActorTick(&s) && a->cover == 1 && b->cover == 2);
    SpPair limits[] = {{"followmin","0"},{"followmax","0"}};
    records[1] = (SpRecord){limits,2};
    assert(ActorTick(&s));
    assert(a->friendlyChain.generation == nodes[3].id.generation);
    assert(a->cover == -1 && b->cover == 2 && !nodes[1].owner.generation);
    limits[0].value = "1";
    assert(ActorTick(&s) && !a->friendlyChain.generation);
    records[1] = (SpRecord){0};
    memcpy(h.entities[1].pose.origin,nodes[0].pos,sizeof(nodes[0].pos));
    nodes[1].disabled = 1;
    assert(ActorTick(&s) && a->friendlyChain.generation == nodes[0].id.generation);
    nodes[1].disabled = 0;
    assert(ActorOrder(&s,a,ACT_HOLD,-1,NULL,(SpId){0}) && !a->friendlyChain.generation);
    player->friendlyChain = (SpId){0};
    assert(ActorTick(&s));
    assert(a->cover == -1 && b->cover == -1 && !b->friendlyChain.generation);
    assert(!nodes[2].owner.generation);
    /* A small formation mark coincides with a junction on another
       soldier's scripted route. Leave both ends free until he passes. */
    player->friendlyChain = nodes[0].id;
    assert(ActorOrder(&s,a,ACT_NODE,3,NULL,(SpId){0}));
    a->anchor = 0;
    a->next = 2;
    assert(CallsFollowPoint(&s,b,player) == 2);
    s.goalListener = AreaListener;
    assert(CallsFollowPoint(&s,b,player) == 2);
    memcpy(h.entities[1].pose.origin,nodes[2].pos,sizeof(nodes[2].pos));
    assert(CallsFollowPoint(&s,b,player) == 1);
    a->anchor = 2;
    a->next = 3;
    assert(CallsFollowPoint(&s,b,player) == 1);
    a->arrived = 1;
    assert(CallsFollowPoint(&s,b,player) == 2);
    assert(ActorOrder(&s,a,ACT_HOLD,-1,NULL,(SpId){0}));
    /* One follower reaches the perimeter halfway along a link. The
       next follower needs to get past on that same walking link. */
    s.goalListener = NULL;
    memcpy(h.entities[1].pose.origin,nodes[1].pos,sizeof(nodes[1].pos));
    memcpy(h.entities[2].pose.origin,nodes[2].pos,sizeof(nodes[2].pos));
    assert(ActorOrder(&s,a,ACT_FOLLOW,-1,NULL,player->agent.who));
    assert(ActorTick(&s) && a->cover == 1 && b->cover == 2);
    w.bodies[4].radius = 64;
    memcpy(h.entities[1].pose.origin,(float[3]){60,30,0},sizeof(nodes[0].pos));
    memcpy(h.entities[2].pose.origin,(float[3]){30,15,0},sizeof(nodes[0].pos));
    a->anchor = b->anchor = 0;
    a->next = b->next = 1;
    b->arrived = 0;
    b->radius = 512;
    assert(ActorTick(&s) && a->arrived && a->cover == 1);
    /* Yield sideways instead of taking the direct step to cover. */
    assert(h.entities[1].pose.origin[0] < 60 && h.entities[1].pose.origin[1] > 30);
    assert(ActorOrder(&s,a,ACT_HOLD,-1,NULL,(SpId){0}));
    /* A loop and an excluded head cannot become a formation. */
    player->friendlyChain = nodes[0].id;
    w.bodies[6].target = nodes[0].id;
    s.chain = NULL;
    assert(ActorTick(&s) && !b->friendlyChain.generation);
    w.bodies[6].target = (SpId){0};
    nodes[0].flags = 2;
    s.chain = NULL;
    assert(ActorTick(&s) && !b->friendlyChain.generation);
    SpEnd(&h);
}


int main(void)
{
    PushOrder(-1,0);
    PushOrder(0,0);
    PushOrder(1,1); /* shared obstruction */
    PushOrder(1,2); /* another body behind the player */
    PushOrder(1,3); /* wall in front of the soldier */
    PushOrder(1,0);
    FollowBranches();
    OrderedPace();
    BoardingMark();
    FollowAcrossGap();
    FollowingInTraffic();
    IdleArrival();
    TeamContacts();
    CrowdedStart();
    CrowdedCorner();
    SharedArea(0);
    SharedArea(1);
    SharedArea(2);
    SharedArea(3);
    SharedArea(4);
    SharedArea(5);
    Traversal();
    FILE *one = tmpfile(), *two = tmpfile();
    assert(one && two);
    uint64_t digest = Run(one);
    assert(digest == Run(two) && ftell(one) > 0);
    rewind(one);
    rewind(two);
    int ch;
    do {
        ch = fgetc(one);
        assert(ch == fgetc(two));
    } while (ch != EOF);
    fclose(one);
    fclose(two);
}
