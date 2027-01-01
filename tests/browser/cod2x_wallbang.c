/* sv_wallbang: on a match hosted in a page a rifle bullet goes through a thin wall and hurts less.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -DCOD2_FEATURE_SCRIPT_NET=1 -w -Isrc
 * -Isrc/headers -Isrc/PC/qcommon -Isrc/web/seams -I. tests/browser/cod2x_wallbang.c
 * -sERROR_ON_UNDEFINED_SYMBOLS=0 -o wallbang.js && node wallbang.js */
#include "PC/game_mp/g_weapon_mp.c"
#include "PC/game_mp/g_cod2x_wallbang.c"
#include <assert.h>
#include <stdio.h>

enum { WALL = 1022, WOOD = 21, METAL = 13 };
serverStatic_t svs;
level_locals_t level;
const char *g_HitLocNames[19];
static gentity_t entities[1024];
void *imp_g_entities = entities;
static unsigned char priorities[32];
void *imp_riflePriorityMap = priorities, *imp_bulletPriorityMap = priorities;
static dvar_t dvars[32];
static int dvarCount, material, hits, damage, flags;

static dvar_t *add(void)
{
    assert(dvarCount < 32);
    return &dvars[dvarCount++];
}
const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short set)
{
    dvar_t *var = add();
    var->current.enabled = value;
    return var;
}
const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short set)
{
    dvar_t *var = add();
    var->current.integer = value;
    return var;
}
const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, unsigned short set)
{
    dvar_t *var = add();
    var->current.value = value;
    return var;
}
void Com_DPrintf(const char *format, ...) {}
gentity_t *G_TempEntity(const vec_t *origin, int event)
{
    /* The wall exit is a separate effect from the entry and the hit beyond it. */
    return origin[0] > 109 && origin[0] < 111 ? &entities[2] : &entities[3];
}
const byte DirToByte(const vec_t *dir) { return 0; }
void G_CheckHitTriggerDamage(gentity_t *attacker, vec_t *start, vec_t *end, int amount, int mod) {}
void G_Damage(gentity_t *target, gentity_t *inflictor, gentity_t *attacker, const vec_t *dir, const vec_t *point,
              int amount, int dflags, int mod, const hitLocation_t location, int offset)
{
    assert(target == &entities[1]);
    ++hits;
    damage = amount;
    flags = dflags;
}
/* A wall ten units thick at x 100, and a player at x 200. */
void G_LocationalTrace(trace_t *trace, const vec_t *start, const vec_t *end, int skip, int mask, unsigned char *map)
{
    float at = start[0] < 100 ? 100 : 200;
    memset(trace, 0, sizeof(*trace));
    trace->fraction = (at - start[0]) / (end[0] - start[0]);
    trace->normal[0] = -1;
    trace->entityNum = at == 100 ? WALL : 1;
    trace->surfaceFlags = material << 20;
}
void SV_Trace(trace_t *trace, const vec_t *start, const vec_t *mins, const vec_t *maxs, const vec_t *end,
              int skip, int mask, qboolean locational, unsigned char *map, qboolean models)
{
    memset(trace, 0, sizeof(*trace));
    trace->fraction = 1;
    trace->entityNum = 1023;
    if (end[0] < start[0]) { /* back towards the wall */
        if (start[0] > 110 && end[0] < 110) {
            trace->fraction = (start[0] - 110) / (start[0] - end[0]);
            trace->normal[0] = 1;
            trace->entityNum = WALL;
            trace->surfaceFlags = material << 20;
        } else if (start[0] <= 110) {
            trace->startsolid = 1;
        }
    }
}

static void fire(int allowed, int wall, int rifle)
{
    WeaponDef weapon = {0};
    weaponParms wp = {.weapDef = &weapon};
    vec3_t start = {0, 0, 0}, end = {8192, 0, 0};
    weapon.bRifleBullet = rifle;
    weapon.damage = weapon.minDamage = 100;
    weapon.fMaxDamageRange = weapon.fMinDamageRange = 5000;
    ((dvar_t *)sv_wallbang)->current.enabled = allowed;
    material = wall;
    hits = damage = flags = 0;
    G_Cod2xWallbangFire(Bullet_Fire_Extended, &entities[0], (void *)&entities[0], start, end, 1, &wp, &entities[0], 0);
}

int main(void)
{
    entities[0].s.number = 0;
    entities[1].s.number = 1;
    entities[1].takedamage = 1;
    G_Cod2xWallbangInit();
    assert(!sv_wallbang->current.enabled);

    fire(0, WOOD, 1);
    assert(!hits);
    /* Ten of the 24 units wood allows: 0.58 of the power, and 0.6 behind a wall. */
    fire(1, WOOD, 1);
    if (hits != 1 || damage < 34 || damage > 35 || !(flags & G_COD2X_DAMAGE_WALLBANG)) {
        printf("hits %d damage %d flags %x\n", hits, damage, flags);
        assert(!"through wood");
    }
    fire(1, METAL, 1);
    assert(!hits);
    fire(1, WOOD, 0);
    assert(!hits);

    /* Five bits in the map, but the material list ends at asphalt. */
    assert(WB_SurfaceType(22 << 20) == 22);
    assert(WB_SurfaceType(23 << 20) == 0);
    assert(WB_SurfaceType(31 << 20) == 0);
    fire(1, 22, 1);
    assert(!hits);
    fire(1, 0, 1);
    assert(hits == 1 && damage > 0 && entities[2].s.surfType == 0);
    const int defaultDamage = damage, defaultFlags = flags;
    for (int unknown = 23; unknown <= 31; ++unknown) {
        entities[2].s.surfType = 22;
        fire(1, unknown, 1);
        assert(hits == 1 && damage == defaultDamage && flags == defaultFlags);
        assert(entities[2].s.surfType == 0);
    }

    printf("CoD2x wall penetration on a browser host: pass\n");
    return 0;
}
