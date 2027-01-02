#ifndef CAMPAIGN_ACTOR_VM_H
#define CAMPAIGN_ACTOR_VM_H
#include "nav.h"
#include "live.h"

/* Opt-in only. Collision stays in the map process, outside the VM library. */
struct WeaponDef;
SP_API int SpWeaponTrace(SpRayHit *, const float *, const float *, SpId, int);
SP_API int SpWeaponHit(SpId, SpId, int, const struct WeaponDef *, int, int,
                       const float *, const float *, float);
SP_API int SpWeaponBlast(const SpProjectile *, const struct WeaponDef *);
SP_API void SpGunNoise(SpId, const float *);
SP_API void SpBulletPass(SpId, const float *, const float *, float);
SP_API int SpActorAiming(SpId id);
SP_API int SpCompassAlly(SpId id);
SP_API const char *SpSoldierIdentity(SpId id, const char **role);
SP_API int SpActorPosture(SpId id, float *windowTime);
SP_API void SpTraceSoldiers(SpRayHit *, const float *, const float *, SpId);
SP_API Nav *SpCampaignGraph(void);
SP_API void SpProtectTestSquad(void);
SP_API int SpCampaignActors(const void *, size_t, int (*)(Nav *));
SP_API int SpActorSweep(const char *, const unsigned char *, size_t, int (*)(Nav *));
#if defined(CAMPAIGN_ACTOR_BINDINGS)
void ActorVMImpact(SpId,SpId,int,int,const float *,const float *);
void ActorVMBind(void);
void ActorVMReady(SpWorld *);
void ActorVMRelocated(SpId);
void ActorVMChainTouch(SpId);
int ActorVMGoal(SpId);
int ActorVMField(SpId, const char *, int);
int ActorVMTick(void);
int ActorVMPending(void);
int ActorVMCanFreeCorpse(SpId);
int ActorVMHasDeferredReference(SpId);
BuiltinFunction ActorVMFunction(const char *);
BuiltinMethod ActorVMMethod(const char *);
#endif
#endif
