#include "probe.h"
#include "mission.h"
#include <strings.h>

extern const char *Scr_GetString(unsigned);
extern int Scr_GetInt(unsigned);
extern void Scr_AddFloat(float);
extern void Scr_AddInt(int), Scr_AddBool(int), Scr_AddString(const char *);

static SpInventory *inventory;
void MissionWeapons(SpInventory *items) { inventory = items; }

void MissionWeapon(const char *name, int kind, int capacity, int maximum, int initial)
{
    if (inventory->count == SP_WEAPONS-1 || !*name || strlen(name) >= sizeof(inventory->items[0].name) ||
        SpWeaponIndex(inventory, name) || kind < SP_PRIMARY || kind > SP_EQUIPMENT ||
        initial < 0 || maximum < initial || maximum > 65535 || capacity < 0 || capacity > 65535)
        Failure("weapon-definition", inventory->count);
    SpWeapon *w = &inventory->items[++inventory->count];
    strcpy(w->name, name);
    w->kind = kind;
    w->capacity = capacity;
    w->maximum = maximum;
    w->initial = initial;
}

static SpInventory *PlayerInventory(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum)
        Stop("method actor-weapon");
    return inventory;
}
static int Index(void) { return SpWeaponIndex(inventory, Scr_GetString(0)); }
static int Slot(void)
{
    const char *name = Scr_GetString(0);
    if (!strcasecmp(name, "primary")) return inventory->slots[0];
    if (!strcasecmp(name, "primaryb")) return inventory->slots[1];
    Stop("method weapon-slot");
}
static const char *Name(int index) { return index ? inventory->items[index].name : "none"; }
static void Give(scr_entref_t ref)
{
    SpInventory *inv = PlayerInventory(ref);
    int index = Index();
    if (!index) Stop("method giveweapon-missing-definition");
    if (!SpGive(inv, index)) Stop("method giveweapon-full");
}
static void Take(scr_entref_t ref) { SpTake(PlayerInventory(ref), Index()); }
static void TakeAll(scr_entref_t ref)
{
    SpInventory *inv = PlayerInventory(ref);
    for (int i = 1; i <= inv->count; i++) SpTake(inv, i);
}
static void Switch(scr_entref_t ref)
{
    SpInventory *inv = PlayerInventory(ref);
    int i = Index();
    int ok = inv->items[i].owned && inv->items[i].kind == SP_PRIMARY;
    if (ok) inv->selected = i;
    Scr_AddBool(ok);
}
static void Offhand(scr_entref_t ref)
{
    SpInventory *inv = PlayerInventory(ref);
    int i = Index();
    int ok = inv->items[i].owned && (inv->items[i].kind == SP_FRAG || inv->items[i].kind == SP_SMOKE);
    if (ok) inv->offhand = i;
    Scr_AddBool(ok);
}
static void Has(scr_entref_t ref) { Scr_AddBool(PlayerInventory(ref)->items[Index()].owned); }
static void Current(scr_entref_t ref) { Scr_AddString(Name(PlayerInventory(ref)->current)); }
static void GetOffhand(scr_entref_t ref) { Scr_AddString(Name(PlayerInventory(ref)->offhand)); }
static void GetSlot(scr_entref_t ref) { PlayerInventory(ref); Scr_AddString(Name(Slot())); }
static void Ammo(scr_entref_t ref, int i, int clip, int set)
{
    SpWeapon *w = &PlayerInventory(ref)->items[i];
    int *value = clip ? &w->clip : &w->reserve;
    int max = clip ? w->capacity : w->maximum;
    if (!set) {
        Scr_AddInt(*value);
    } else if (w->owned) {
        int n = Scr_GetInt(1);
        *value = n < 0 ? 0 : n > max ? max : n;
    }
}
static void AmmoCount(scr_entref_t ref)
{
    SpWeapon *w = PlayerInventory(ref)->items + Index();
    Scr_AddInt(w->owned ? w->clip + (w->kind == SP_PRIMARY ? w->reserve : 0) : 0);
}
static void FractionMax(scr_entref_t ref)
{
    SpWeapon *w = PlayerInventory(ref)->items + Index();
    /* The throwable count lives in the clip. Guns have a separate stock. */
    int count = w->kind == SP_PRIMARY ? w->reserve : w->clip;
    int max = w->kind == SP_PRIMARY ? w->maximum : w->capacity;
    Scr_AddFloat(w->owned && max > 0 ? (float)count / max : 1);
}
static void GiveMax(scr_entref_t ref)
{
    SpWeapon *w = PlayerInventory(ref)->items + Index();
    if (!w->owned) return;
    if (w->kind == SP_PRIMARY) w->reserve = w->maximum;
    else w->clip = w->capacity;
}
static void SetClip(scr_entref_t r) { Ammo(r, Index(), 1, 1); }
static void GetClip(scr_entref_t r) { Ammo(r, Index(), 1, 0); }
static void SetSlotClip(scr_entref_t r) { Ammo(r, Slot(), 1, 1); }
static void GetSlotClip(scr_entref_t r) { Ammo(r, Slot(), 1, 0); }
static void SetSlotAmmo(scr_entref_t r) { Ammo(r, Slot(), 0, 1); }
static void GetSlotAmmo(scr_entref_t r) { Ammo(r, Slot(), 0, 0); }
static void Freeze(scr_entref_t r) { PlayerInventory(r)->frozen = !!Scr_GetInt(0); }
static void Disable(scr_entref_t r) { PlayerInventory(r)->disabled = 1; }
static void Enable(scr_entref_t r) { PlayerInventory(r)->disabled = 0; }
static void MeleeButton(scr_entref_t r) { Scr_AddBool((PlayerInventory(r)->buttons & 4) != 0); }
static void Attack(scr_entref_t r) { Scr_AddBool(PlayerInventory(r)->buttons & 1); }
static void Use(scr_entref_t r) { Scr_AddBool(PlayerInventory(r)->use); }
static void Ads(scr_entref_t r) { Scr_AddFloat(PlayerInventory(r)->ads); }
static void Aim(scr_entref_t r) { Scr_AddBool(PlayerInventory(r)->aiming); }
static void IsFiring(scr_entref_t r) { Scr_AddBool(PlayerInventory(r)->weaponState == 3); }
static void IsMeleeing(scr_entref_t r)
{
    int state = PlayerInventory(r)->weaponState;
    Scr_AddBool(state == 10 || state == 11);
}
static void IsThrowing(scr_entref_t r)
{
    int state = PlayerInventory(r)->weaponState;
    Scr_AddBool(state >= 12 && state <= 16);
}
static void Reload(scr_entref_t r) { Scr_AddBool(PlayerInventory(r)->reloading); }

BuiltinMethod MissionWeaponMethod(const char *name)
{
    static const struct { const char *name; void (*fn)(scr_entref_t); } table[] = {
        {"getammocount", AmmoCount}, {"getfractionmaxammo", FractionMax}, {"givemaxammo", GiveMax},
        {"giveweapon", Give}, {"takeweapon", Take}, {"takeallweapons", TakeAll},
        {"switchtoweapon", Switch}, {"switchtooffhand", Offhand}, {"hasweapon", Has},
        {"getcurrentweapon", Current}, {"getcurrentoffhand", GetOffhand},
        {"getweaponslotweapon", GetSlot}, {"setweaponclipammo", SetClip},
        {"getweaponclipammo", GetClip}, {"setweaponslotclipammo", SetSlotClip},
        {"getweaponslotclipammo", GetSlotClip}, {"setweaponslotammo", SetSlotAmmo},
        {"getweaponslotammo", GetSlotAmmo}, {"freezecontrols", Freeze},
        {"disableweapons", Disable}, {"enableweapons", Enable},
        {"meleebuttonpressed", MeleeButton}, {"attackbuttonpressed", Attack}, {"usebuttonpressed", Use},
        {"playerads", Ads}, {"isfiring", IsFiring}, {"ismeleeing", IsMeleeing}, {"isthrowinggrenade", IsThrowing},
        {"isads", Aim}, {"isreloading", Reload}, {0}
    };
    for (int i = 0; table[i].name; ++i)
        if (!strcmp(table[i].name, name))
            return (BuiltinMethod)table[i].fn;
    return NULL;
}
