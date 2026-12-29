#ifndef CAMPAIGN_CALLS_SOUND_H
#define CAMPAIGN_CALLS_SOUND_H
#include "live.h"

int CallsMix(const SpMission *);
int CallsSoundData(char *, const char *);
void CallsSoundStart(SpMission *);
SP_API int CallsSoundStep(SpMission *);
void CallsBlend(scr_entref_t);
#endif
