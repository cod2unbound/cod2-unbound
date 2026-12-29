#ifndef CAMPAIGN_LIVE_H
#define CAMPAIGN_LIVE_H
#include "world.h"
#include "inventory.h"
#include "presentation.h"
#include "cast.h"

enum { SP_PROJECTILES = 16 };
typedef struct {
    SpId id;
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
    int (*throwProfile)(int, float *, float *, int *);
    int (*throwTo)(int, const float *, const float *, float);
    const char *(*note)(const char *animation, unsigned index, float *fraction);
    const char *checkpoint;
    unsigned checkpointTick, checkpointId;
    int deferred; /* 1 captures a candidate, 2 publishes that same candidate. */
    SpCastMember **actors;
    int (*camera)(const SpCastMember *, const char *, float (*)[3]);
    SpInventory inventory;
    SpPresentation display;
    const char *hands;
    float fog[7], cullDistance;
    const char *stop, *firstBlocked;
    unsigned blocked;
} SpMission;

#define SP_API __attribute__((visibility("default")))
typedef struct {
    SpId surface;
    float fraction, normal[3];
} SpRayHit;
typedef SpRayHit (*SpLineTrace)(SpWorld *,const float *,const float *,SpId);
SP_API int SpTracerSegment(const SpTracer *,unsigned,float *,float *);
SP_API float SpShockView(const SpPresentation *,unsigned,float *);
SP_API float SpShockSensitivity(const SpPresentation *);
SP_API void SpShake(const SpPresentation *, unsigned, const float *, float *);
typedef SpRayHit (*SpMaskedLine)(SpWorld *,const float *,const float *,SpId,int);
SP_API void SpSetMaskedLine(SpMaskedLine);
SP_API void SpSetLineTrace(SpLineTrace);
SP_API void SpSetAliasLookup(int (*lookup)(const char *));
SP_API SpMission *SpMissionStart(const char *script);
SP_API int SpMissionTick(SpHost *);
SP_API void SpMissionFinish(void);
SP_API int SpMissionSweep(const char *script);
SP_API int SpMissionSweepMap(const char *, SpContact);
#endif
