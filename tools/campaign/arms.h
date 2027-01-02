#ifndef CAMPAIGN_ARMS_H
#define CAMPAIGN_ARMS_H
#include "live.h"
#include "player.h"

int SpArmsInit(SpMission *);
int SpArmsCheck(int);
int SpArmsCanTopUp(int);
int SpArmsInput(SpPlayer *);
int SpArmsEvents(SpPlayer *, int);
void SpArmsDiscardBursts(void);
void SpArmsReplaying(int active);
int SpArmsBurstPending(int);
float SpArmsZoom(refdef_t *);
void SpArmsQueueBursts(void);
void SpArmsDraw(refdef_t *, const float *);
void SpArmsReticle(const refdef_t *);
void SpChooseWeapon(int);
#endif
