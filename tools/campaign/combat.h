#ifndef CAMPAIGN_COMBAT_H
#define CAMPAIGN_COMBAT_H
#include "actor.h"
#include "live.h"

int CombatTrace(SpSquad *, SpRayHit *, const float *, const float *, SpId, SpMission *, int);
int CombatDamage(const WeaponDef *, float, int, int, int);
int CombatBlast(SpSquad *, const float *, float, float, float, SpId, int);
#endif
