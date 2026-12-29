#ifndef CAMPAIGN_LIVE_H
#define CAMPAIGN_LIVE_H
#include "world.h"
#include "inventory.h"
#include "presentation.h"
#include "cast.h"

typedef struct {
    SpId surface;
    float fraction, normal[3];
} SpRayHit;
typedef SpRayHit (*SpLineTrace)(SpWorld *,const float *,const float *,SpId);
struct WeaponDef;
enum { SP_PROJECTILES = 16 };
typedef struct {
    SpId id, owner;
    int index;
    unsigned until;
    float origin[3], velocity[3];
} SpProjectile;

/* A single VM owns the level for the lifetime of this process. The player
   and the VM take turns writing to it before the host freezes each frame. */
typedef struct {
    SpWorld *world;
    SpContact contact, projectileContact;
    SpProjectile *projectiles;
    int (*tryThrow)(SpId, int, const float *, const float *);
    int (*throwTo)(SpId, int, const float *, const float *, float);
    const char *(*note)(const char *animation, unsigned index, float *fraction);
    const char *checkpoint;
    unsigned checkpointTick, checkpointId;
    int deferred; /* 1 captures a candidate, 2 publishes that same candidate. */
    SpCastMember **actors;
    SpRayHit (*line)(SpWorld *,const float *,const float *,SpId);
    const struct WeaponDef *(*definition)(int);
    int (*tracePose)(const SpPose *, const SpCastMember *, int, const float *, const float *, float *);
    SpInventory inventory;
    SpPresentation display;
    const char *hands;
    float fog[7], cullDistance;
    const char *stop, *firstBlocked;
    unsigned blocked;
} SpMission;

#define SP_API __attribute__((visibility("default")))
SP_API void SpSetLineTrace(SpLineTrace);
SP_API void SpSetAliasLookup(int (*lookup)(const char *));
SP_API SpMission *SpMissionStart(const char *script);
SP_API int SpMissionTick(SpHost *);
SP_API void SpMissionFinish(void);
SP_API int SpMissionSweep(const char *script);
SP_API int SpMissionSweepMap(const char *, SpContact);
#endif
