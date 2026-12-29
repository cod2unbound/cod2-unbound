#ifndef CAMPAIGN_OVERLAY_H
#define CAMPAIGN_OVERLAY_H
#include "live.h"
const char *SpUseHint(SpWorld *);
void SpOverlayInit(void);
int SpMenuInput(SpPresentation *, int);
int SpPlaySounds(SpMission *, uint16_t *delays, int replay);
void SpOverlayDraw(SpMission *, const SpFrame *, int, int);
int SpFilm(SpPresentation *, int, int, int);
#endif
