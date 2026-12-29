#ifndef CAMPAIGN_VEHICLE_H
#define CAMPAIGN_VEHICLE_H
#include "live.h"

typedef struct {
    unsigned hull, wheels;
    int wreck, burning;
    float speed, distance;
} SpVehicleView;
SP_API void SpVehicleInput(int, int, int, int, float, float);
SP_API int SpVehicleViewFor(SpWorld *, SpId, SpVehicleView *);
#ifndef CAMPAIGN_ACTOR_BINDINGS
int VehicleClip(SpWorld *, SpId, SpId, trace_t *, const float *, const float *,
                const float *, const float *, int);
#endif

#ifdef CAMPAIGN_ACTOR_BINDINGS
int VehicleDefinition(const char *);
void VehicleReady(SpMission *, SpLineTrace, const SpPair *, const float (*)[4][3], unsigned);
void VehicleLink(SpId, SpId, const char *);
void VehicleSpawn(SpId);
void VehicleAttach(SpId, SpId);
int VehicleSpeed(SpId, float *);
int VehicleField(SpId, const char *, int);
int VehiclePending(void);
int VehicleTick(void);
BuiltinMethod TurretMethod(const char *);
BuiltinFunction TurretFunction(const char *);
BuiltinMethod VehicleMethod(const char *);
#endif
#endif
