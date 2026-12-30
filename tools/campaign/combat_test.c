#include "probe.h"
#include "combat.h"
#undef NDEBUG
#include <assert.h>

static int Sight(void *ctx, const float *from, const float *to, int stance)
{
    return *(int *)ctx && from[0] < 60 && to[0] > 60;
}

static void Center(SpId id, float *point)
{
    if (id.slot == 3) point[2] = 36;
}

static unsigned Protection(SpId id)
{
    return id.slot == 3 ? SP_HIT_BULLET | SP_HIT_GRENADE | SP_HIT_SPLASH : 0;
}

static void CrewFeet(SpId id, float *feet)
{
    if (id.slot == 2) feet[1] += 100;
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
    /* A shooter facing east turns its weapon south. A miss must pass
       beside the player even when the actor's body has not turned. */
    for (int side = 0; side < 2; ++side) {
        vec3_t muzzle = {0,600,57}, aim = {0,0,47};
        SpRayHit miss = {.fraction=1};
        CombatMiss(muzzle,aim,NAV_STAND,side);
        assert(!CombatTrace(&squad,&miss,muzzle,aim,near,NULL,0));
        float prone[3] = {0,0,14};
        ActorFor(&squad,self)->stance = NAV_PRONE;
        CombatMiss(muzzle,prone,NAV_PRONE,side);
        assert(!CombatTrace(&squad,&miss,muzzle,prone,near,NULL,0));
        ActorFor(&squad,self)->stance = NAV_STAND;
    }
    vec3_t above = {0,0,140}, below = {0,0,47};
    CombatMiss(above,below,NAV_STAND,1);
    assert(below[0] > 0 && below[1] == 0 && below[2] == 47);
    assert(!CombatTrace(&squad,&hit,from,to,self,NULL,0) && hit.fraction == .3f);
    /* Cover behind the closer soldier must not hide him. */
    hit.fraction = .6f;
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
    SpCommand shot = {.attacker=near,.weapon=1};
    assert(!strcmp(CombatDamageCause(&shot,&gun),"MOD_PISTOL_BULLET"));
    gun.bRifleBullet = 1;
    assert(!strcmp(CombatDamageCause(&shot,&gun),"MOD_RIFLE_BULLET"));
    shot.melee = 1;
    assert(!strcmp(CombatDamageCause(&shot,&gun),"MOD_MELEE"));
    shot.blast = 1;
    assert(!strcmp(CombatDamageCause(&shot,NULL),"MOD_GRENADE_SPLASH"));
    shot.weapon = 0;
    assert(!strcmp(CombatDamageCause(&shot,NULL),"MOD_EXPLOSIVE"));
    assert(!strcmp(CombatDamageCause(&(SpCommand){0},NULL),"MOD_UNKNOWN"));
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
    /* A stress drive keeps the player's squad alive through combat.
       Their bodies still stop bullets. Both enemies and the player
       still take damage, as do allies outside the check. */
    a->agent.team = NAV_ALLY;
    squad.protectSquad = 1;
    from[1] = to[1] = 0;
    from[2] = to[2] = 48;
    hit.fraction = 1;
    int part = CombatTrace(&squad,&hit,from,to,self,NULL,0);
    assert(part && hit.surface.slot == 1);
    assert(CombatHit(&squad,near,far,1,&gun,part,0,from,to,hit.fraction));
    assert(CombatBlast(&squad,h.entities[1].pose.origin,24,200,40,far,1));
    assert(!h.pending && world.bodies[1].health == 100);
    wall = 1;
    vec3_t blast = {40,0,42};
    world.playerIgnoresRadiusDamage = 1;
    assert(CombatBlast(&squad,blast,80,200,40,self,1));
    assert(!h.pending && world.bodies[0].health == 100);
    world.playerIgnoresRadiusDamage = 0;
    assert(CombatBlast(&squad,blast,80,200,40,self,1));
    assert(world.bodies[1].health == 100 && world.bodies[0].dead && h.queue[0].blast);
    wall = 0;
    squad.protectSquad = 0;
    assert(CombatBlast(&squad,blast,80,200,40,self,1));
    assert(world.bodies[1].dead && !world.bodies[2].dead && squad.deaths == 2);
    assert(h.queue[2].amount == 110 && h.queue[2].attacker.generation == self.generation);
    assert(!strcmp(h.queue[3].name,"death"));
    assert(CombatBlast(&squad,blast,80,200,40,self,1) && h.pending == 4);
    /* The route marker is underground. Blast exposure must use the
       physical target and still respect cover and direct-hit exclusion. */
    squad.vehicleCenter = Center;
    SpBody *tank = world.bodies+3;
    tank->damageable = 1;
    tank->health = 100;
    h.entities[3].pose.origin[0] = 80;
    h.entities[3].pose.origin[2] = -200;
    wall = 1;
    assert(CombatBlast(&squad,blast,60,30,30,self,1) && tank->health == 100);
    wall = 0;
    assert(CombatBlastExcept(&squad,blast,60,30,30,self,1,tank->id,SP_HIT_SPLASH) && tank->health == 100);
    assert(CombatBlast(&squad,blast,60,30,30,self,1) && tank->health == 70);
    assert(h.queue[4].point[2] == 36 && h.entities[3].pose.origin[2] == -200);
    /* A script may centre damage exactly on the vehicle's own origin.
       A weapon impact at the same off-road point is still out of range. */
    const float *origin = h.entities[3].pose.origin;
    assert(CombatBlast(&squad,origin,2,20,10,self,1) && tank->health == 70);
    vec3_t nearby = {80,0,-199};
    assert(CombatBlast(&squad,nearby,2,20,10,(SpId){0},0) && tank->health == 70);
    assert(CombatBlast(&squad,origin,2,20,10,(SpId){0},0) && tank->health == 50);
    assert(h.queue[5].point[2] == -200 && h.queue[5].amount == 20);
    /* Props and vehicles take the damage at the impact point, without
       a soldier's hit location or player-only multiplier. */
    SpBody *prop = world.bodies+3;
    prop->health = 150;
    vec3_t eye = {0,0,20}, end = {200,0,20};
    CombatHit(&squad,prop->id,self,1,&gun,0,0,eye,end,.5f);
    assert(prop->health == 100 && h.pending == 7 && h.queue[6].amount == 50);
    assert(h.queue[6].point[0] == 100 && h.queue[6].direction[0] == 1);
    CombatHit(&squad,prop->id,self,1,&gun,0,1,eye,end,.25f);
    assert(prop->health == 1 && h.queue[7].melee && h.queue[7].amount == 99);
    gun.minDamage = 0;
    CombatHit(&squad,prop->id,self,1,&gun,0,0,eye,end,1);
    assert(!prop->dead && h.pending == 8);
    /* A blocked hit cannot wake a damage listener or start a fire.
       Keep the same hull for piercing fire, rockets and script blasts. */
    squad.vehicleProtection = Protection;
    tank->health = 200;
    assert(CombatHit(&squad,tank->id,self,1,&gun,0,0,eye,end,.25f));
    assert(CombatHit(&squad,tank->id,self,1,&gun,0,1,eye,end,.25f));
    assert(CombatBlast(&squad,blast,60,30,30,self,1));
    assert(CombatBlastExcept(&squad,blast,60,30,30,self,1,(SpId){0},SP_HIT_SPLASH));
    assert(tank->health == 200 && h.pending == 8);
    gun.armorPiercing = 1;
    assert(CombatHit(&squad,tank->id,self,1,&gun,0,0,eye,end,.25f));
    assert(tank->health == 120);
    gun.armorPiercing = 0;
    gun.weapType = WEAPTYPE_PROJECTILE;
    assert(CombatHit(&squad,tank->id,self,1,&gun,0,0,eye,end,.25f));
    assert(tank->health == 40);
    assert(CombatBlast(&squad,origin,2,20,10,(SpId){0},0) && tank->health == 20);
    /* A linked loader stands beside the gun. His script position is
       the shared turret pivot even when his feet are in the blast. */
    h.entities[2].parent = tank->id;
    squad.settleActor = CrewFeet;
    vec3_t crew = {180,100,24}, pivot = {180,0,24};
    squad.protectSquad = 1;
    int health = world.bodies[2].health;
    assert(CombatBlast(&squad,pivot,10,5,5,self,1) && world.bodies[2].health == health);
    assert(CombatBlast(&squad,crew,10,5,5,self,1) && world.bodies[2].health == health-5);
    assert(h.entities[2].pose.origin[1] == 0);
    SpEnd(&h);
}
