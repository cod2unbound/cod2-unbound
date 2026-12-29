#ifndef CAMPAIGN_CAST_H
#define CAMPAIGN_CAST_H
#include "host.h"
typedef struct {
    SpId id;
    float rate;
    const char *body, *head, *hat, *weapon, *weaponTag, *animation, *notify;
    unsigned began, duration, nextNote;
    int loop;
} SpCastMember;
extern const SpField spCastFields[];
#endif
