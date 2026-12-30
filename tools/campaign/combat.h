#ifndef CAMPAIGN_COMBAT_H
#define CAMPAIGN_COMBAT_H
#include "actor.h"
#include "live.h"

int CombatTrace(SpSquad *, SpRayHit *, const float *, const float *, SpId, SpMission *, int);
float CombatAccuracy(const WeaponDef *, float, int);
void CombatMiss(const float *, float *, int, int);
const char *CombatDamageCause(const SpCommand *, const WeaponDef *);
int CombatDamage(const WeaponDef *, float, int, int, int);
int CombatHit(SpSquad *, SpId, SpId, int, const WeaponDef *, int, int,
              const float *, const float *, float);
int CombatBlast(SpSquad *, const float *, float, float, float, SpId, int);
int CombatBlastExcept(SpSquad *, const float *, float, float, float, SpId, int, SpId);
#endif
