#ifndef CAMPAIGN_CAST_H
#define CAMPAIGN_CAST_H
#include "host.h"
typedef struct {
    SpId id, goalEntity;
    float goal[3], rate;
    const char *body, *head, *hat, *weapon, *weaponTag, *animation, *notify;
    unsigned began, duration, nextNote;
    int hasGoal, loop;
} SpCastMember;
extern const SpField spCastFields[];
#endif
