#ifndef CAMPAIGN_OVERLAY_H
#define CAMPAIGN_OVERLAY_H
#include "live.h"
void SpOverlayInit(void);
struct Material *SpHudMaterial(const char *, int);
void SpOverlayTick(const SpMission *, const SpClock *, int);
void SpSaveNotice(unsigned tick);
void SpSaveWarning(unsigned tick, int suspended);
int SpPromptHit(SpPresentation *, int x, int y);
int SpMenuInput(SpPresentation *, int);
int SpPlaySounds(SpMission *, uint16_t *delays, int replay);
void SpOverlayDraw(SpMission *, const SpFrame *, int, int);
int SpFilm(SpPresentation *, int, int, int);
#endif
