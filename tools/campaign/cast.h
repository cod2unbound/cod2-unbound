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
    SpTrack motion, face;
    float lookWeight, painWeight;
} SpCastMember;
extern const SpField spCastFields[];
#endif
