/* Decode inventory and vehicle records in the same order as the probes. */
#include "records.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *data;
    const char *keys[1024], *values[1024];
    unsigned count;
    int bad;
} Fields;

static int Parse(Fields *f, const SpMember *m, int vehicle)
{
    *f = (Fields){0};
    f->data = (char *)SpReadMember(m, vehicle ? 65536 : 8201);
    if (!f->data || strlen(f->data) != m->size) return 0;
    char *next = strchr(f->data, '\\');
    if (next) *next++ = 0;
    if (strcmp(f->data, vehicle ? "VEHICLEFILE" : "WEAPONFILE")) return 0;
    while (next) {
        char *key = next, *value = strchr(key, '\\');
        if (!value) return !vehicle;
        *value++ = 0;
        next = strchr(value, '\\');
        if (next) *next++ = 0;
        if (f->count == 1024) return 0;
        f->keys[f->count] = key;
        f->values[f->count++] = value;
    }
    return 1;
}

static const char *Get(const Fields *f, const char *key, const char *fallback)
{
    for (unsigned i = f->count; i; --i)
        if (!strcmp(f->keys[i-1], key))
            return *f->values[i-1] ? f->values[i-1] : fallback;
    return fallback;
}

static double Value(Fields *f, const char *key, double fallback, double limit)
{
    const char *s = Get(f, key, NULL);
    char *end;
    double v = s ? strtod(s, &end) : fallback;
    if ((s && (*end || s == end)) || !isfinite(v) || v < 0 || v > limit)
        f->bad = 1;
    return v;
}

static int Vehicle(SpBuffer *out, const char *name, Fields *f)
{
    const char *parameters[] = {"maxSpeed", "accel", "rotRate", "turretHorizSpanLeft",
        "turretHorizSpanRight", "turretVertSpanUp", "turretVertSpanDown", "turretRotRate"};
    const char *audio[] = {"lowIdleSnd", "highIdleSnd", "lowEngineSnd", "highEngineSnd",
        "turretSpinSnd", "turretStopSnd"};
    const char *damage[] = {"bulletDamage", "armorPiercingDamage", "grenadeDamage",
        "projectileDamage", "projectileSplashDamage"};
    const char *weapon = Get(f, "turretWeapon", "-");
    char kind[32];
    if (snprintf(kind, sizeof(kind), "%s", Get(f, "type", "")) >= (int)sizeof(kind)) return 0;
    for (char *p = kind; *p; ++p) if (*p == ' ') *p = '_';
    if (!SpTokenValid(kind, 31, "") || !SpTokenValid(weapon, 63, "-")) return 0;
    SpFormat(out, "vehicle %s %s", name, kind);
    for (int j = 0; j < 8; ++j) SpFormat(out, " %.9g", Value(f, parameters[j], -1, 10000));
    double scale = !strcmp(Get(f, "texureScroll", ""), "1")
        ? Value(f, "texureScrollScale", -1, 10000) : 0;
    SpFormat(out, " %s\nmotor %s %.9g %.9g", weapon, name, scale, Value(f, "engineSndSpeed", 0, 10000));
    for (int j = 0; j < 6; ++j) {
        const char *alias = Get(f, audio[j], "-");
        if (!SpTokenValid(alias, 63, "-")) return 0;
        SpFormat(out, " %s", alias);
    }
    SpFormat(out, "\nprotection %s", name);
    for (int j = 0; j < 5; ++j) {
        const char *bit = Get(f, damage[j], "1");
        if (strcmp(bit, "1") && strcmp(bit, "0")) return 0;
        SpFormat(out, " %s", bit);
    }
    SpFormat(out, "\nimpact %s %.9g %.9g\n", name, Value(f, "collisionDamage", 0, 1000000),
             Value(f, "collisionSpeed", 0, 10000));
    SpFormat(out, "suspension %s %.9g\n", name, Value(f, "suspensionTravel", 0, 10000));
    return !f->bad;
}

static int Mount(SpBuffer *out, const char *name, Fields *f)
{
    if (strcmp(Get(f, "weaponClass", ""), "turret") && !strstr(name, "_turret")) return 1;
    const char *alias = Get(f, "fireSound", Get(f, "loopFireSound", "-"));
    if (!SpTokenValid(alias, 63, "-")) return 0;
    const char *keys[] = {"leftArc", "rightArc", "topArc", "bottomArc", "maxHorTurnSpeed",
        "maxRange", "fireTime", "damage", "playerDamage"};
    double defaults[] = {45, 45, 40, 40, 90, 0, .1, 20, Value(f, "damage", 10, 1e6)};
    SpFormat(out, "mount %s %s", name, alias);
    for (int i = 0; i < 9; ++i) {
        double v = Value(f, keys[i], defaults[i], 1e6);
        if (i == 5 && !v)
            v = Get(f, "minDamageRange", NULL) ? Value(f, "minDamageRange", 0, 1e6)
                                               : Value(f, "enemyCrosshairRange", 4096, 1e6);
        SpFormat(out, " %.9g", v);
    }
    char flash[64];
    if (snprintf(flash, sizeof(flash), "%s", Get(f, "worldFlashEffect", "-")) >= (int)sizeof(flash)) return 0;
    SpLower(flash);
    if (strcmp(flash, "-")) {
        size_t n = strlen(flash);
        if (n <= 7 || strncmp(flash, "fx/", 3) || strcmp(flash + n - 4, ".efx")) return 0;
        flash[n-4] = 0;
        if (!SpTokenValid(flash + 3, 55, "/")) return 0;
        flash[n-4] = '.';
    }
    SpFormat(out, " %s\n", flash);
    return !f->bad;
}

static int Weapon(SpBuffer *out, const char *name, Fields *f)
{
    const char *offhand = Get(f, "offhandClass", "");
    int kind = !strcmp(offhand, "Frag Grenade") ? 2 : !strcmp(offhand, "Smoke Grenade") ? 3 :
               !strcmp(Get(f, "weaponSlot", ""), "primary") ? 1 : 4;
    SpFormat(out, "weapon %s %d", name, kind);
    const char *counts[] = {"clipSize", "maxAmmo", "startAmmo"};
    for (int i = 0; i < 3; ++i) {
        char *end;
        long n = strtol(Get(f, counts[i], "0"), &end, 10);
        if (*end || n < 0 || n > 65535) return 0;
        SpFormat(out, " %ld", n);
    }
    const char *stats[] = {"damage", "minDamage", "maxDamageRange", "minDamageRange", "hipSpreadStandMin"};
    SpFormat(out, "\nballistics %s", name);
    for (int i = 0; i < 5; ++i) SpFormat(out, " %.9g", Value(f, stats[i], 0, 1e9));
    SpBytes(out, "\n", 1);
    const char *models[] = {Get(f, "worldModel", ""), Get(f, "projectileModel", "")};
    for (int i = 0; i < 2; ++i)
        if (!strncmp(models[i], "xmodel/", 7) && SpTokenValid(models[i]+7, 96, "-"))
            SpFormat(out, "%s %s %s\n", i ? "projectile" : "gun", name, models[i]);
    const char *sound = Get(f, "fireSound", "");
    if (SpTokenValid(sound, 63, "-")) SpFormat(out, "shot %s %s\n", name, sound);
    SpFormat(out, "range %s", name);
    for (int i = 0; i < 2; ++i) {
        double value = Value(f, i ? "maxDist" : "fightDist", 0, 1e9);
        if (value == floor(value)) SpFormat(out, " %.1f", value);
        else SpFormat(out, " %.15g", value);
    }
    SpBytes(out, "\n", 1);
    return !f->bad;
}

static int ByName(const void *a, const void *b)
{
    const SpMember *const *left = a, *const *right = b;
    return strcmp((*left)->key, (*right)->key);
}

int SpEquipment(SpBuffer *out, const SpStock *stock)
{
    /* Vehicles and mounts follow archive order. Personal weapons follow
       name order, independent of which numbered patch supplied them. */
    const SpMember *weapons[1024];
    unsigned count = 0;
    Fields f;
    for (int pass = 0; pass < 2; ++pass) {
        const char *prefix = pass ? "weapons/sp/" : "vehicles/";
        size_t length = strlen(prefix);
        for (unsigned pack = 0; pack < stock->numbered; ++pack) {
            for (unsigned i = 0; i < stock->count; ++i) {
                const SpMember *m = stock->members + i;
                if (m->pack != pack || strncmp(m->key, prefix, length)) continue;
                const char *name = m->key + length;
                if (!SpTokenValid(name, pass ? 47 : 63, "-")) continue;
                if (pass) {
                    if (count == 1024) return 0;
                    weapons[count++] = m;
                }
                int ok = Parse(&f, m, !pass) && (pass ? Mount(out, name, &f) : Vehicle(out, name, &f));
                free(f.data);
                if (!ok) return 0;
            }
        }
    }
    qsort(weapons, count, sizeof(*weapons), ByName);
    for (unsigned i = 0; i < count; ++i) {
        int ok = Parse(&f, weapons[i], 0) && Weapon(out, weapons[i]->key + 11, &f);
        free(f.data);
        if (!ok) return 0;
    }
    return !out->failed;
}
