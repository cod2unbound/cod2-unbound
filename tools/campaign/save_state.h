#ifndef CAMPAIGN_SAVE_STATE_H
#define CAMPAIGN_SAVE_STATE_H
#include "save.h"
#include "live.h"
#include "nav.h"

typedef int (*SpNested)(SpBuffer *, const void *, const SpField *);
void SpFields(SpBuffer *, const void *, const SpField *, SpNested);
void SpWords(SpBuffer *, const void *, unsigned);
void SpCaptureObstacles(SpBuffer *, const Nav *);
typedef void (*SpCaptureBrushes)(SpBuffer *, const Nav *);
void SpCaptureActors(SpBuffer *, SpCaptureBrushes);
void SpCaptureArms(SpBuffer *);
void SpCaptureVehicles(SpBuffer *);
unsigned SpArchiveThreads(SpBuffer *);
SP_API int SpConfigureSave(unsigned skill, const unsigned char *settings, const char *detail);
SP_API int SpMissionOutcome(void);
SP_API const char *SpMissionDestination(void);
SP_API const char *SpMissionAward(unsigned);
SP_API const char *SpFailureReason(void);
SP_API unsigned SpCaptureVM(SpBuffer *, SpCaptureBrushes);
SP_API int SpCheckpointRequested(void);
SP_API int SpCheckpointStaged(void);
SP_API void SpCheckpointCommitted(void);
#endif
