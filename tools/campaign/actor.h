#ifndef CAMPAIGN_ACTOR_H
#define CAMPAIGN_ACTOR_H
#include "nav.h"
#include <stdio.h>

enum { ACT_NEUTRAL = NAV_NEUTRAL, ACT_ALL_TEAMS = NAV_BOTH | ACT_NEUTRAL };
enum ActorOrder { ACT_AUTO, ACT_HOLD, ACT_NODE, ACT_POSITION, ACT_FOLLOW, ACT_COVER };
typedef struct {
    NavAgent agent;
    SpId target, follow, friendlyChain, volume;
    int order, goal, cover, anchor, next, stance, hopStep, hopRise;
    int passive, pacifist, ignoreMe, arrived, pendingGoal, noclip, threatBias;
    /* ACT_POSITION destination or ACT_NODE sample on an optional cover walk. */
    float position[3], heard[3], radius, sight2;
    unsigned listenUntil, painUntil, fireAt;
} SpSoldier;
typedef struct {
    Nav *nav;
    void (*vehicleCenter)(SpId, float *);
    unsigned (*vehicleProtection)(SpId);
    void (*settleActor)(SpId, float *);
    int (*idleOrigin)(SpId, float *);
    int (*inVolume)(SpId, const float *);
    int (*goalListener)(SpId);
    float (*visibility)(const float *, const float *);
    int scripted, protectSquad;
    float followStep, walkStep;
    void (*engage)(SpId);
    void (*lostSight)(SpId, int);
    SpSoldier *soldiers;
    float (*feet)[3]; /* transient trigger samples */
    unsigned count, capacity, seed;
    FILE *log;
    uint64_t digest;
    unsigned decisions, shots, moves, deaths;
    struct ChainMark *chain; /* derived from map targets */
} SpSquad;
/* Transient drive option. Keep bodies in the trace and leave explicit
   script damage, including staged deaths, under mission control. */
static inline int ActorProtected(const SpSquad *s, const SpSoldier *a)
{
    return s->protectSquad && a && a->agent.who.slot && a->agent.team == NAV_ALLY;
}
extern const SpField soldierFields[], squadFields[];
int ActorInit(SpSquad *, Nav *, unsigned, unsigned, FILE *);
SpSoldier *ActorAdd(SpSquad *, SpId, int, int);
SpSoldier *ActorFor(SpSquad *, SpId);
int ActorOrder(SpSquad *, SpSoldier *, int, int, const float *, SpId);
void ActorHear(SpSquad *, int, const float *, float);
int ActorDamageBy(SpSquad *, SpSoldier *, int, SpId);
int ActorDamage(SpSquad *, SpSoldier *, int);
int ActorVisible(SpSquad *, SpSoldier *, SpSoldier *);
void ActorShotOrigin(SpSquad *, SpSoldier *, float *);
int ActorSafe(SpSquad *, SpSoldier *, const float *, const float *);
enum CoverChoice { COVER_ANY, COVER_PREFER, COVER_BETTER, COVER_IGNORE };
int ActorChooseCover(SpSquad *, SpSoldier *, const float *, enum CoverChoice, int);
int ActorCover(SpSquad *, SpSoldier *, const float *);
int ActorCanReachMark(SpSquad *, SpSoldier *, int, int);
int CallsFollowPoint(SpSquad *, SpSoldier *, SpSoldier *);
int CallsFollowLimit(SpSquad *, SpSoldier *, int);
float CallsFollowRadius(SpSquad *, SpSoldier *);
int CallsChainPoint(SpSquad *, SpSoldier *);
int ActorTick(SpSquad *);
int ActorBenchmark(Nav *, unsigned, FILE *);
#endif
