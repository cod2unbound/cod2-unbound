#ifndef CAMPAIGN_CAST_H
#define CAMPAIGN_CAST_H
#include "host.h"
typedef struct {
    const char *animation, *notify;
    /* While paused (duration > 0, rate == 0), began holds elapsed ticks. */
    unsigned began, duration, nextNote;
    float rate;
    int loop;
} SpTrack;
typedef struct {
    SpId id;
    float finish[4];
    int scripted;
    const char *body, *head, *hat, *weapon, *weaponTag;
    const char *prop, *propTag, *headTag, *hatTag;
    SpTrack motion, face, equipment;
    float lookWeight, painWeight;
    /* Parent and three child weights. Combat uses up/straight/down.
       Scripted looks use body/left/right, with a separate face clock. */
    float directions[4];
    int grenade;
    float release[3], velocity[3];
    const char *straight, *down;
    const char *aimClips[6];
} SpCastMember;
extern const SpField spCastFields[];
#endif
