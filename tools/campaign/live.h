#ifndef CAMPAIGN_LIVE_H
#define CAMPAIGN_LIVE_H
#include "world.h"
#include "inventory.h"
#include "presentation.h"
#include "cast.h"

/* A single VM owns the level for the lifetime of this process. The player
   and the VM take turns writing to it before the host freezes each frame. */
typedef struct {
    SpWorld *world;
    SpContact contact;
    const char *(*note)(const char *animation, unsigned index, float *fraction);
    const char *checkpoint;
    unsigned checkpointTick;
    SpCastMember **actors;
    SpInventory inventory;
    SpPresentation display;
    const char *hands;
    float fog[7], cullDistance;
    const char *stop, *firstBlocked;
    unsigned blocked;
} SpMission;

#define SP_API __attribute__((visibility("default")))
SP_API SpMission *SpMissionStart(const char *script);
SP_API int SpMissionTick(SpHost *);
SP_API void SpMissionFinish(void);
SP_API int SpMissionSweep(const char *script);
SP_API int SpMissionSweepMap(const char *, SpContact);
#endif
