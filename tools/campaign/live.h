#ifndef CAMPAIGN_LIVE_H
#define CAMPAIGN_LIVE_H
#include "world.h"
#include "inventory.h"
#include "presentation.h"
#include "cast.h"

typedef struct {
    SpId surface;
    float fraction, normal[3];
    unsigned surfaceType;
} SpRayHit;
typedef SpRayHit (*SpLineTrace)(SpWorld *,const float *,const float *,SpId);
typedef int (*SpVehiclePush)(SpWorld *, unsigned, const SpPose *, const SpPose *, SpPose *, int);
struct WeaponDef;
enum { SP_PROJECTILES = 16 };
typedef struct {
    SpId id, owner;
    int index;
    unsigned until;
    float origin[3], velocity[3];
} SpProjectile;

/* The script launchers use the first unoccupied slot. Save the thrower
   with the projectile even when there is no corresponding entity yet. */
static inline SpProjectile *SpFreeProjectile(SpProjectile *pool)
{
    for (unsigned i = 0; pool && i < SP_PROJECTILES; ++i)
        if (!pool[i].index && !pool[i].id.generation) return pool+i;
    return NULL;
}

/* A single VM owns the level for the lifetime of this process. The player
   and the VM take turns writing to it before the host freezes each frame. */
typedef struct {
    SpWorld *world;
    SpContact contact, projectileContact;
    int (*grenadeSweep)(const SpBody *, const SpPose *, const float *, const float *);
    /* Consumed in the same tick, after flying props get their VM ids. */
    struct { float from[3]; int damage; } flight[SP_PROJECTILES];
    SpProjectile *projectiles;
    int (*throwProfile)(int, float *, float *, int *);
    int (*throwTo)(int, const float *, const float *, float);
    const char *(*note)(const char *animation, unsigned index, float *fraction);
    const char *checkpoint;
    unsigned checkpointTick, checkpointId;
    int deferred; /* 1 captures a candidate, 2 publishes that same candidate. */
    SpCastMember **actors;
    SpRayHit (*line)(SpWorld *,const float *,const float *,SpId);
    const struct WeaponDef *(*definition)(int);
    int (*tracePose)(const SpPose *, const SpCastMember *, int, const float *, const float *, float *);
    void (*settleActor)(SpId, float *);
    int (*propTag)(const SpCastMember *, const char *, float (*)[3]);
    int (*camera)(const SpCastMember *, const char *, float (*)[3]);
    SpInventory inventory;
    SpPresentation display;
    const char *hands;
    float fog[7], cullDistance;
    const char *stop, *firstBlocked;
    unsigned blocked;
} SpMission;

#ifdef _WIN32
#ifdef campaign_vm_EXPORTS
#define SP_API __declspec(dllexport)
#else
#define SP_API __declspec(dllimport)
#endif
#else
#define SP_API __attribute__((visibility("default")))
#endif
SP_API float SpVisibility(const float *, const float *);
SP_API unsigned SpEffectCount(void);
SP_API const char *SpNextEffect(unsigned *,float *,float *);
typedef void (*SpPlayLoop)(const char *,const float *,const float *,const float *);
SP_API void SpLoopEffects(unsigned previousMs, unsigned nowMs, const float *eye, SpPlayLoop play);
SP_API int SpTracerSegment(const SpTracer *,unsigned,float *,float *);
SP_API float SpShockView(const SpPresentation *,unsigned,float *);
SP_API float SpShockSensitivity(const SpPresentation *);
SP_API void SpShake(const SpPresentation *, unsigned, const float *, float *);
typedef SpRayHit (*SpMaskedLine)(SpWorld *,const float *,const float *,SpId,int);
SP_API void SpSetMaskedLine(SpMaskedLine);
SP_API void SpSetLineTrace(SpLineTrace);
SP_API void SpSetAliasLookup(int (*lookup)(const char *));
SP_API void SpUsePlayErrors(void);
SP_API float SpCompassRange(void);
SP_API void SpApplyGlow(void (*set)(const char *, float));
SP_API SpMission *SpMissionStart(const char *script, SpContact contact);
SP_API int SpMissionTick(SpHost *);
SP_API int SpMissionTakePrimary(SpId, int fixedAmmo);
SP_API void SpMissionFinish(void);
SP_API int SpMissionSweep(const char *script);
SP_API int SpMissionSweepMap(const char *, SpContact);
#endif
