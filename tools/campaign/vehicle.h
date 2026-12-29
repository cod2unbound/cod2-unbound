#ifndef CAMPAIGN_VEHICLE_H
#define CAMPAIGN_VEHICLE_H
#include "live.h"

#ifdef CAMPAIGN_ACTOR_BINDINGS
int VehicleDefinition(const char *);
void VehicleReady(SpMission *, SpLineTrace, const SpPair *, const float (*)[4][3], unsigned);
void VehicleLink(SpId, SpId, const char *);
void VehicleAttach(SpId, SpId);
int VehicleSpeed(SpId, float *);
int VehiclePending(void);
int VehicleTick(void);
BuiltinMethod VehicleMethod(const char *);
#endif
#endif
