#ifndef CAMPAIGN_OVERLAY_H
#define CAMPAIGN_OVERLAY_H
#include "live.h"
void SpOverlayInit(void);
int SpMenuInput(SpPresentation *, int);
int SpPlaySounds(SpMission *);
void SpOverlayDraw(SpMission *, const SpFrame *, int, int);
int SpFilm(SpPresentation *, int, int, int);
#endif
