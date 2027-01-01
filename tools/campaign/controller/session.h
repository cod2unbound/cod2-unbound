#ifndef CAMPAIGN_SESSION_H
#define CAMPAIGN_SESSION_H

#include "choices.h"

typedef struct {
    SpStock stock;
    SpStages stages;
    SpChoices menu;
    SpBuffer scripts;
} SpInstall;

typedef struct {
    SpResult state;
    SpProgress progress;
    unsigned tick;
} SpProfile;

typedef struct {
    SpProfile profile;
    int64_t seconds;
} SpSlot;

int SpInspect(SpInstall *, const char *main);
void SpCloseInstall(SpInstall *);
SpProfile SpProfileAt(const SpInstall *, const char *home);
int SpUnreadable(SpResult);
int SpCanContinue(const SpProfile *);
int SpStartStage(const SpInstall *, const char *home, SpProfile *, unsigned stage, unsigned skill);
int SpCompleteStage(const SpInstall *, const char *home, SpProfile *, unsigned stage,
                    const char *target, unsigned skill);
int SpPacket(SpBuffer *, const SpInstall *, const SpProfile *, const SpSlot *, int stage, int credits);
#endif
