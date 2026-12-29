#include "inventory.h"
#include <strings.h>

const SpField spWeaponFields[] = {
    SP_FIELD(SpWeapon, name, "string48"), SP_FIELD(SpWeapon, owned, "bool"),
    SP_FIELD(SpWeapon, clip, "i32"), SP_FIELD(SpWeapon, reserve, "i32"), {0}
};
const SpField spInventoryFields[] = {
    SP_FIELD(SpInventory, items, "weapon[]"), SP_FIELD(SpInventory, slots, "weapon-id[2]"),
    SP_FIELD(SpInventory, selected, "weapon-id"), SP_FIELD(SpInventory, offhand, "weapon-id"),
    SP_FIELD(SpInventory, current, "weapon-id"), SP_FIELD(SpInventory, frozen, "bool"),
    SP_FIELD(SpInventory, disabled, "bool"), SP_FIELD(SpInventory, buttons, "i32"),
    SP_FIELD(SpInventory, use, "bool"), SP_FIELD(SpInventory, ads, "f32"), SP_FIELD(SpInventory, aiming, "bool"),
    SP_FIELD(SpInventory, reloading, "bool"), SP_FIELD(SpInventory, weaponState, "i32"), {0}
};

int SpWeaponIndex(const SpInventory *inv, const char *name)
{
    for (int i = 1; i <= inv->count; i++)
        if (!strcasecmp(inv->items[i].name, name))
            return i;
    return 0;
}

void SpTake(SpInventory *inv, int index)
{
    if (index <= 0 || index > inv->count)
        return;
    SpWeapon *w = &inv->items[index];
    w->owned = w->clip = w->reserve = 0;
    for (int i = 0; i < 2; ++i)
        if (inv->slots[i] == index)
            inv->slots[i] = 0;
    if (inv->selected == index)
        inv->selected = inv->slots[0] ? inv->slots[0] : inv->slots[1];
    if (inv->current == index)
        inv->current = 0;
    if (inv->offhand == index)
        inv->offhand = 0;
}

int SpGive(SpInventory *inv, int index)
{
    if (index <= 0 || index > inv->count)
        return 0;
    SpWeapon *w = &inv->items[index];
    if (w->owned)
        return 1;
    if (w->kind == SP_PRIMARY) {
        if (inv->slots[0] && inv->slots[1])
            return 0;
        inv->slots[!!inv->slots[0]] = index;
        if (!inv->selected)
            inv->selected = index;
    } else if (w->kind == SP_FRAG && !inv->offhand) {
        inv->offhand = index;
    }
    w->owned = 1;
    w->clip = w->initial < w->capacity ? w->initial : w->capacity;
    w->reserve = w->kind == SP_PRIMARY ? w->initial - w->clip : 0;
    return 1;
}
