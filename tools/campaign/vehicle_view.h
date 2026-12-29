#ifndef CAMPAIGN_VEHICLE_VIEW_H
#define CAMPAIGN_VEHICLE_VIEW_H
#include "vehicle.h"
#include "player.h"

int SpVehicleModel(SpMission *, const SpPose *, const char *, int);
void SpVehicleSounds(SpWorld *, const SpFrame *, int);
int SpVehicleFxActive(void);
void SpVehicleStartFx(void);
void SpVehicleEffects(SpWorld *, const SpFrame *);
int SpVehicleCheck(int);
void SpVehicleControls(SpPlayer *);
void SpVehicleCamera(SpWorld *, refdef_t *);
int SpVehicleProof(SpWorld *);
#endif
