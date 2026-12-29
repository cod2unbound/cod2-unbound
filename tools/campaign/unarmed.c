/* An unarmed local player has no weapon or third-person animation tree. */
#include "probe.h"
#ifdef CAMPAIGN_WINDOW
#include "unarmed.h"
#endif
void BG_AnimUpdatePlayerStateConditions(pmove_t *pm) {}
int BG_AnimScriptEvent(playerState_t *ps, scriptAnimEventTypes_t event, int cont, int force) { return 0; }
int BG_AnimScriptAnimation(playerState_t *ps, aistateEnum_t state, scriptAnimMoveTypes_t move, int cont) { return 0; }
void BG_UpdateConditionValue(int n, int c, int v, int bits) {}
int BG_PlayAnim(playerState_t *ps, int n, animBodyPart_t body, int t, int timer, int cont, int force) { return 0; }
#ifndef CAMPAIGN_WINDOW
void PM_AdjustAimSpreadScale(pmove_t *pm, pml_t *l) {}
void PM_UpdateAimDownSightFlag(pmove_t *pm, pml_t *l) {}
void PM_UpdateAimDownSightLerp(pmove_t *pm, pml_t *l) {}
void PM_Weapon(pmove_t *pm, pml_t *l) {}
void PM_ResetWeaponState(playerState_t *ps) {}
void PM_ExitAimDownSight(playerState_t *ps) {}
int PM_WeaponAmmoAvailable(playerState_t *ps) { return 0; }
int PM_InteruptWeaponWithProneMove(playerState_t *ps) { return 0; }
#endif
