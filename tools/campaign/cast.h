#ifndef CAMPAIGN_CAST_H
#define CAMPAIGN_CAST_H
#include "host.h"
typedef struct {
    const char *animation, *notify;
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
    SpTrack motion, face;
    float lookWeight, painWeight;
    /* Parent and child weights, with the flagged up clip as the clock. */
    float directions[4];
    int grenade;
    float release[3], velocity[3];
    const char *straight, *down;
    const char *aimClips[6];
} SpCastMember;
extern const SpField spCastFields[];
#endif
