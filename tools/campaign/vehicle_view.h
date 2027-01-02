#ifndef CAMPAIGN_VEHICLE_VIEW_H
#define CAMPAIGN_VEHICLE_VIEW_H
#include "vehicle.h"
#include "player.h"

int SpCompatibleLoops(const snd_alias_t *, const snd_alias_t *);
enum { SP_VEHICLE_PREPARE, SP_VEHICLE_DRAW, SP_VEHICLE_TRAILS };
int SpVehicleModel(SpMission *, const SpPose *, const char *, int);
void SpVehicleSounds(SpWorld *, const SpFrame *, int);
void SpVehicleStartFx(void);
void SpVehicleEffects(SpWorld *, const SpFrame *);
int SpVehicleCheck(int);
void SpVehicleControls(SpPlayer *);
void SpVehicleCamera(SpWorld *, refdef_t *);
int SpVehicleProof(SpWorld *);
#endif
