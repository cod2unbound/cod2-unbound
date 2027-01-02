#ifndef CAMPAIGN_WORLD_H
#define CAMPAIGN_WORLD_H
#include "host.h"

typedef struct { const char *key, *value; } SpPair;
typedef struct { SpPair *fields; unsigned count; } SpRecord;
typedef struct {
    float from[3], to[3];
    unsigned start, duration;
    float accelerate, decelerate, gravity;
} SpMotion;
/* The high bits of the saved local control mask have no usercmd binding. */
enum { SP_BLOCK_STAND = 1u<<29, SP_CAMERA_CUT = 1u<<30 };
enum SpTrigger { SP_NONE, SP_TOUCH, SP_ONCE, SP_USE, SP_DAMAGE, SP_LOOK };
typedef struct {
    SpId id, target, nextTarget;
    SpMotion move, turn;
    unsigned brush;
    int contents, solid, trigger, inside, fired, health, dead, damageable;
    float radius, height;
    /* A walkable passenger deck, in vehicle-local coordinates. */
    float deckMin[2], deckMax[2], deckZ;
    int deck;
} SpBody;
typedef struct SpWorld {
    SpHost *host;
    SpBody *bodies;
    SpRecord *records;
    unsigned *traceSlots, traceCount; /* Derived broad phase, in slot order. */
    SpId start, vehicle;
    unsigned starts, targets, triggers, brushes;
    unsigned blockedButtons;
    int (*look)(const SpBody *, const SpPose *, const SpClock *);
    float (*useScore)(struct SpWorld *, const SpBody *, const SpPose *);
    int healthShield;
    int playerIgnoresRadiusDamage;
    int using, playerStance; /* PM_GetEffectiveStance after collision */
    uint32_t mapGeneration; /* Last entity loaded from the map, before script spawns. */
    float (*itemTrace)(struct SpWorld *, const float *, const float *, float *);
    struct SpPlayer *movement;
    int (*pushPlayer)(struct SpPlayer *, const float *);
} SpWorld;
extern const SpField spBodyFields[], spWorldFields[];
typedef int (*SpContact)(const SpBody *, const SpPose *, const float *);
int SpParse(SpHost *, SpRecord *, const char *, size_t);
const char *SpRead(const SpRecord *, const char *);
int SpPrepare(SpWorld *, SpHost *, SpRecord *, const char *);
void SpIndexCollider(SpWorld *, unsigned);
SpBody *SpBodyFor(SpWorld *, SpId);
const char *SpPickupName(SpWorld *, SpId);
int SpPlaceMapPickup(SpWorld *, SpId);
int SpTakePickup(SpWorld *, SpId);
int SpMove(SpWorld *, SpId, int, const float *, float, float, float);
int SpGravity(SpWorld *, SpId, const float *, float, float);
int SpHurt(SpWorld *, SpId, int);
int SpHurtBy(SpWorld *, SpId, int, SpId);
int SpAdvanceMovers(SpWorld *);
const char *SpUseHint(SpWorld *);
int SpCheckTriggers(SpWorld *, int, SpContact);
int SpWorldTick(SpWorld *, int, SpContact);
#endif
