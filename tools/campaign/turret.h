#ifndef CAMPAIGN_TURRET_H
#define CAMPAIGN_TURRET_H
#include "vehicle_internal.h"
#include "actor.h"

typedef struct GunDef {
    char name[64], sound[64], flash[64];
    float left, right, up, down, rate, range;
    unsigned cooldown;
    int damage, playerDamage;
} GunDef;
typedef struct Gun {
    SpId id, owner, target;
    float base[3], offset[3], angles[3], seat[3];
    int mounted, health, disabled, firing, aimPoint, aligned, requested, fireOrder;
    unsigned next, burstEnd, pauseEnd, burst, pause;
    GunDef def;
} Gun;

extern const SpField gunFields[];
int GunsInit(Fleet *, const GunDef *, unsigned);
Gun *GunAdd(Fleet *, SpId);
Gun *GunFor(Fleet *, SpId);
Gun *MannedBy(Fleet *, SpId);
int GunCanUse(Fleet *, Gun *, SpId);
int GunUse(Fleet *, Gun *, SpId);
int GunRelease(Fleet *, Gun *);
void CallsGunRest(Fleet *, Gun *, int restore);
int GunsStep(Fleet *);
void GunRequest(Fleet *, Gun *);
int TryUse(Fleet *);
int PlayerGun(Fleet *, Gun *);
float GunPlayerSpread(Fleet *, const Gun *);
int GunForward(Fleet *, Gun *, const float *);
int GunDirected(Fleet *, Gun *, const float *, float);
int GunAim(Gun *, const float *, const float *);
void GunMuzzle(Fleet *, Gun *, float *);
int GunShot(Fleet *, Gun *, const float *, const float *);
#ifdef CAMPAIGN_ACTOR_BINDINGS
int TurretDefinition(const char *);
int TurretField(Gun *, const char *, int);
void TurretReady(Fleet *);
void VehicleSquad(SpSquad *);
#endif
#endif
