#ifndef CAMPAIGN_INVENTORY_H
#define CAMPAIGN_INVENTORY_H
#include "host.h"
enum { SP_WEAPONS = 128, SP_PRIMARY = 1, SP_FRAG, SP_SMOKE, SP_EQUIPMENT };
typedef struct {
    char name[48];
    int kind, capacity, maximum, initial;
    int owned, clip, reserve;
} SpWeapon;
typedef struct {
    SpWeapon items[SP_WEAPONS];
    int count, slots[2], selected, offhand, current;
    float ads;
    int frozen, disabled, buttons, use, aiming, reloading, weaponState;
} SpInventory;

/* The movement code owns the weapon state, from binocular raise to drop. */
static inline int SpUsingBinoculars(int state) { return state >= 17 && state <= 22; }

extern const SpField spWeaponFields[], spInventoryFields[];
int SpWeaponIndex(const SpInventory *, const char *);
int SpGive(SpInventory *, int);
void SpTake(SpInventory *, int);
#endif
