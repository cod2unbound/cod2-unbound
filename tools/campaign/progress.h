#ifndef CAMPAIGN_PROGRESS_H
#define CAMPAIGN_PROGRESS_H
#include "save.h"

enum { SP_STAGES = 39, SP_CHAPTERS = 10, SP_SETTINGS = 7*SP_CHAPTERS, SP_VICTORY = 37, SP_CREDITS = 38,
       SP_CURRENT_SKILL = 12 + SP_STAGES, SP_PROGRESS_BYTES = SP_CURRENT_SKILL + 1 };
typedef struct {
    char name[SP_MAP_BYTES];
    unsigned chapter, level, requires;
} SpStage;
typedef struct { SpStage stages[SP_STAGES]; } SpOrder;
typedef struct {
    unsigned skill, stage, finished;
    unsigned char best[SP_STAGES];
} SpProgress;

int SpOrderValid(const SpOrder *);
int SpUnlocked(const SpOrder *, const SpProgress *, unsigned stage);
int SpChoose(const SpOrder *, SpProgress *, unsigned stage, unsigned skill);
int SpNext(const SpOrder *, SpProgress *, const char *completed);
int SpAdvanceProgress(const SpOrder *, SpProgress *, const char *completed, const char *target, unsigned skill);
void SpSettings(unsigned char *, const SpOrder *, const SpProgress *,
                const unsigned *pages, const unsigned char *prompts);
SpResult SpDecodeProgress(const SpOrder *, const SpSave *, SpProgress *);
SpResult SpStoreProgress(const char *, const SpOrder *, const unsigned char *, const SpProgress *);
#endif
