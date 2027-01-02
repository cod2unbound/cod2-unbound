#ifndef CAMPAIGN_HOST_H
#define CAMPAIGN_HOST_H
#include <stddef.h>
#include <stdint.h>

/* The script VM measures waits in twentieths of a second. */
enum { SP_TICK_MS = 50, SP_COMMANDS = 256 };
typedef struct { uint32_t slot, generation; } SpId;
typedef struct {
    SpId id;
    float origin[3], angles[3];
    uint32_t model;
} SpPose;
typedef struct {
    float feet[3], yaw;
} Player;
typedef struct {
    SpPose pose;
    int visible;
    SpId parent;
    float relative[3];
} SpEntity;
typedef struct {
    uint32_t sequence;
    SpId source;
    char name[48];
    SpId attacker;
    int amount, melee, blast, weapon, location;
    float direction[3], point[3];
} SpCommand;
typedef struct {
    uint32_t tick, seed, sequence, nextGeneration, remainder;
    int paused;
    Player player;
    float eye[3], viewAngles[3], velocity[3];
    int grounded;
} SpClock;
/* Fields stored as values. Map allocations and the published frame are
   reconstructed, never serialized as addresses or host struct bytes. */
typedef struct { const char *name, *type; size_t offset; } SpField;
#define SP_FIELD(T, member, kind) {#member, kind, offsetof(T, member)}
extern const SpField spClockFields[], spEntityFields[], spCommandFields[];

typedef struct {
    SpClock state;
    unsigned count, commands;
    SpCommand events[SP_COMMANDS];
    SpPose poses[];
} SpFrame;
typedef struct SpHost {
    SpClock state;
    SpEntity *entities;
    unsigned capacity, count, firstFree, pending;
    SpCommand queue[SP_COMMANDS];
    struct SpBlock *blocks;
    void *context;
    /* Optional presentation stamps. Never part of a checkpoint. */
    unsigned *pictureCuts;
} SpHost;
typedef int (*SpStep)(SpHost *);
typedef void (*SpPresent)(const SpFrame *, void *);
void *SpAlloc(SpHost *, size_t);
int SpBegin(SpHost *, unsigned capacity, uint32_t seed);
void SpEnd(SpHost *);
SpEntity *SpSpawn(SpHost *);
SpEntity *SpResolve(SpHost *, SpId);
int SpLink(SpHost *, SpId, SpId);
void SpSyncLinks(SpHost *);
int SpRemove(SpHost *, SpId);
int SpEmit(SpHost *, SpId, const char *);
SpFrame *SpFreeze(SpHost *);
int SpAdvance(SpHost *, unsigned elapsed, SpStep, SpPresent, void *);
#endif
