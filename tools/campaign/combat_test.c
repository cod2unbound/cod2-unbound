#include "probe.h"
#include "combat.h"
#undef NDEBUG
#include <assert.h>

static int Sight(void *ctx, const float *from, const float *to, int stance)
{
    return *(int *)ctx && from[0] < 60 && to[0] > 60;
}

int main(void)
{
    SpHost h = {0};
    SpRecord records[4] = {0};
    SpWorld world;
    int wall = 0;
    Nav nav = {.world=&world,.context=&wall,.trace=Sight};
    SpSquad squad;
    assert(SpBegin(&h,4,1));
    for (int i = 0; i < 4; ++i) assert(SpSpawn(&h));
    assert(SpPrepare(&world,&h,records,"") && ActorInit(&squad,&nav,4,1,NULL));
    SpId self = h.entities[0].pose.id, near = h.entities[1].pose.id, far = h.entities[2].pose.id;
    assert(ActorAdd(&squad,self,NAV_ALLY,1));
    assert(ActorAdd(&squad,far,NAV_AXIS,0));
    SpSoldier *a = ActorAdd(&squad,near,NAV_AXIS,0);
    h.entities[1].pose.origin[0] = 100;
    h.entities[2].pose.origin[0] = 180;
    vec3_t from = {0,0,64}, to = {200,0,64};
    SpRayHit hit = {.fraction=.3f};
    assert(!CombatTrace(&squad,&hit,from,to,self,NULL,0) && hit.fraction == .3f);
    hit.fraction = 1;
    assert(CombatTrace(&squad,&hit,from,to,self,NULL,0) == HITLOC_HEAD && hit.surface.slot == 1);
    a->stance = NAV_CROUCH;
    hit.fraction = 1;
    assert(CombatTrace(&squad,&hit,from,to,self,NULL,0) == HITLOC_HEAD && hit.surface.slot == 2);
    a->stance = NAV_STAND;
    from[2] = to[2] = 48;
    hit.fraction = 1;
    assert(CombatTrace(&squad,&hit,from,to,self,NULL,0) == HITLOC_TORSO_UPR);
    from[1] = to[1] = 12;
    hit.fraction = 1;
    assert(CombatTrace(&squad,&hit,from,to,self,NULL,0) == HITLOC_L_ARM_UPR);
    from[2] = to[2] = 65;
    hit.fraction = 1;
    assert(!CombatTrace(&squad,&hit,from,to,self,NULL,0));
    WeaponDef gun = {.damage=80,.minDamage=20,.fMaxDamageRange=50,.fMinDamageRange=150,
                     .iMeleeDamage=99,.locationDamageMultipliers={[HITLOC_HEAD]=1.5f,[HITLOC_TORSO_UPR]=.5f}};
    assert(CombatDamage(&gun,0,HITLOC_HEAD,0,0) == 120);
    assert(CombatDamage(&gun,100,HITLOC_TORSO_UPR,0,0) == 25);
    assert(CombatDamage(&gun,200,HITLOC_TORSO_UPR,0,0) == 10);
    assert(CombatDamage(&gun,30,HITLOC_HEAD,1,0) == 99);
    assert(CombatDamage(&gun,100,HITLOC_TORSO_UPR,0,1) == 25);
    gun.playerDamage = 30;
    gun.minPlayerDamage = 10;
    assert(CombatDamage(&gun,100,HITLOC_TORSO_UPR,0,1) == 10);
    vec2_t graph[] = {{0,1},{.25f,.5f},{1,0}};
    gun.accuracyGraphKnotCount[1] = 3;
    gun.accuracyGraphKnots[1] = graph;
    assert(CombatAccuracy(&gun,1024,1) == .75f);
    assert(CombatAccuracy(&gun,1024,0) == 0);
    assert(CombatAccuracy(&gun,9000,1) == 0);
    wall = 1;
    vec3_t blast = {40,0,42};
    assert(CombatBlast(&squad,blast,80,200,40,self,1));
    assert(world.bodies[1].health == 100 && world.bodies[0].dead && h.queue[0].blast);
    wall = 0;
    assert(CombatBlast(&squad,blast,80,200,40,self,1));
    assert(world.bodies[1].dead && !world.bodies[2].dead && squad.deaths == 2);
    assert(h.queue[2].amount == 110 && h.queue[2].attacker.generation == self.generation);
    assert(!strcmp(h.queue[3].name,"death"));
    assert(CombatBlast(&squad,blast,80,200,40,self,1) && h.pending == 4);
    SpEnd(&h);
}
