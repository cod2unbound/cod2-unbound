#ifndef CAMPAIGN_SAVE_STATE_H
#define CAMPAIGN_SAVE_STATE_H
#include "save.h"
#include "live.h"
#include "nav.h"

typedef int (*SpNested)(SpBuffer *, const void *, const SpField *);
void SpFields(SpBuffer *, const void *, const SpField *, SpNested);
void SpWords(SpBuffer *, const void *, unsigned);
void SpCaptureObstacles(SpBuffer *, const Nav *);
void SpCaptureActors(SpBuffer *);
SP_API int SpBindActorSave(const unsigned char *, size_t, int (*)(Nav *),
                           void (*)(SpBuffer *, const Nav *));
unsigned SpArchiveThreads(SpBuffer *);
SP_API int SpConfigureSave(unsigned skill, const unsigned char *settings);
SP_API int SpMissionOutcome(void);
SP_API const char *SpMissionDestination(void);
SP_API unsigned SpCaptureVM(SpBuffer *);
SP_API int SpCheckpointRequested(void);
#endif
