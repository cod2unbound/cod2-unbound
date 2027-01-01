#ifndef CAMPAIGN_SAVE_H
#define CAMPAIGN_SAVE_H
#include "host.h"

/* A profile and its corresponding checkpoint change in one rename. */
enum { SP_SLOTS = 4, SP_MAP_BYTES = 48, SP_CONTENT_BYTES = 32, SP_SAVE_LIMIT = 48 << 20 };
typedef struct {
    unsigned char *data;
    size_t size, capacity;
    int failed;
} SpBuffer;
typedef struct {
    char map[SP_MAP_BYTES];
    unsigned char content[SP_CONTENT_BYTES];
    SpBuffer progress, inputs, state;
    /* One unconfirmed script request, never part of the on-disk envelope. */
    SpBuffer staged;
    unsigned stagedId, stagedSkill;
    size_t stagedInputs;
} SpSave;
typedef enum {
    SP_OK, SP_MISSING, SP_DAMAGED, SP_VERSION, SP_MAP, SP_CONTENT, SP_IO, SP_DIVERGED, SP_CHOICE
} SpResult;

void SpBytes(SpBuffer *, const void *, size_t);
void SpNumber(SpBuffer *, uint32_t);
void SpString(SpBuffer *, const char *);
uint32_t SpWord(const unsigned char *);
void SpClear(SpBuffer *);
void SpDiscard(SpSave *);
const char *SpMessage(SpResult);
SpResult SpArchiveCurrent(const char *home);
SpResult SpPublish(const char *home, const SpSave *);
SpResult SpKeepCheckpoint(const char *home, unsigned slot, const SpSave *running);
SpResult SpRecover(const char *home, const SpSave *verified);
SpResult SpReadSave(const char *home, int previous, const char *map,
                    const unsigned char *content, SpSave *out);
#endif
