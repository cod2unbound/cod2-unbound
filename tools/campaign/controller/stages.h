#ifndef CAMPAIGN_STAGES_H
#define CAMPAIGN_STAGES_H

#include "archive.h"
#include "../progress.h"

typedef struct {
    SpOrder order;
    unsigned pages[SP_STAGES];
    const SpMember *maps[SP_STAGES];
} SpStages;

int SpReadStages(SpStages *, const SpStock *);
int SpEntities(SpBuffer *, const SpMember *);
#endif
