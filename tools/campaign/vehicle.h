#ifndef CAMPAIGN_VEHICLE_H
#define CAMPAIGN_VEHICLE_H
#include "live.h"

typedef struct {
    unsigned hull, wheels;
    int wreck, burning, compass, silent;
    float speed, distance, scroll, rpm, turret, barrel, suspension[3];
    const char (*sound)[64];
} SpVehicleView;
typedef struct { const char *name; float center[3]; } SpWheel;
SP_API unsigned SpVehicleWheels(SpWorld *, SpId, SpWheel [32]);
SP_API int SpPlayerAtGun(SpWorld *);
SP_API int SpVehiclePassenger(SpWorld *);
SP_API void SpMountedAim(SpWorld *, float *, float *);
SP_API const char *SpMountedWeapon(SpWorld *);
SP_API const char *SpGunFlash(SpWorld *, SpId);
SP_API const char *SpGunSound(SpWorld *, SpId);
typedef int (*SpVehicleContacts)(SpWorld *, SpId, unsigned, const float *, const float *);
SP_API void SpVehicleContactProvider(SpVehicleContacts);
SP_API void SpVehiclePushProvider(SpVehiclePush);
SP_API void SpVehicleGroundProvider(const char *(*)(SpWorld *,const float *));
SP_API void SpVehicleInput(int, int, int, int, float, float);
SP_API int SpVehicleViewFor(SpWorld *, SpId, SpVehicleView *);
typedef struct {
    SpPose body;
    unsigned hull;
    char name[160];
    const char *role;
} SpVehicleLabel;
SP_API int SpVehicleIdentity(SpWorld *, SpId, SpVehicleLabel *);
SP_API unsigned SpVehicleHull(SpWorld *, SpId, SpPose *);
#ifndef CAMPAIGN_ACTOR_BINDINGS
const char *VehicleTerrain(SpWorld *,const float *);
int SpVehicleDriveProbe(const char *);
int CallsVehicleContacts(SpWorld *, SpId, unsigned, const float *, const float *);
int VehiclePush(SpWorld *, unsigned, const SpPose *, const SpPose *, SpPose *, int);
int VehicleClip(SpWorld *, SpId, SpId, trace_t *, const float *, const float *,
                const float *, const float *, int);
#endif

#ifdef CAMPAIGN_ACTOR_BINDINGS
int VehicleDefinition(const char *);
void VehicleReady(SpMission *, SpLineTrace, const SpPair *, const float (*)[4][3], unsigned);
void VehicleLink(SpId, SpId, const char *);
void VehicleSpawn(SpId);
void VehicleRelocated(SpId);
void VehicleAttach(SpId, SpId);
int VehicleSpeed(SpId, float *);
int VehicleField(SpId, const char *, int);
int VehiclePending(void);
int VehicleTick(void);
void TurretBind(void);
BuiltinMethod TurretMethod(const char *);
BuiltinFunction TurretFunction(const char *);
BuiltinMethod VehicleMethod(const char *);
#endif
#endif
