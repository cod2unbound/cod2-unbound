#ifndef CAMPAIGN_PROGRESS_H
#define CAMPAIGN_PROGRESS_H
#include "save.h"
#include "detail.h"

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
/* Legacy journals carry no extra bytes and always mean Full. The
   optional extension records the exact switches selected at launch so
   a table update or a later menu change cannot affect a replay. */
enum { SP_DETAIL_OFFSET = SP_PROGRESS_BYTES + 3,
       SP_PROGRESS_MAX = SP_DETAIL_OFFSET + SP_DETAIL_COUNT + 1 };

static inline int SpProfileProgress(const SpBuffer *p)
{
    if (p->size == SP_PROGRESS_BYTES) return 1;
    return p->size == SP_PROGRESS_MAX && !memcmp(p->data+SP_PROGRESS_BYTES,"BD1",3) &&
           !p->data[SP_PROGRESS_MAX-1] && SpDetailValid((const char *)p->data+SP_DETAIL_OFFSET);
}

static inline const char *SpSavedDetail(const SpBuffer *p)
{
    return p->size == SP_PROGRESS_MAX ? (const char *)p->data+SP_DETAIL_OFFSET : NULL;
}

static inline int SpFreezeDetail(SpSave *save, const char *reduced, const char *table)
{
    if (!SpProfileProgress(&save->progress)) return 0;
    if (save->state.size || SpSavedDetail(&save->progress) || !reduced ||
        strcmp(reduced,"1") || !SpDetailValid(table)) return 1;
    SpBytes(&save->progress,"BD1",3);
    SpBytes(&save->progress,table,SP_DETAIL_COUNT+1);
    return !save->progress.failed;
}
#endif
