#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
#include "com_random.h"
#endif
#if defined(COD2_X64)
#include "PC/qcommon/port_debug.h"
#endif
#include "common_types.h"
#include "imports.h"
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)
#include <stdlib.h>
extern void Com_Printf(const char *format, ...);
#endif
extern level_locals_t level;
extern scr_const_t scr_const;

extern float sqrtf(float x);
extern float tanf(float x);
#if !defined(COD2_X64)
extern int rand(void);
#endif

#define _ENT(e) ((gentity_t *)(e))

#define ENTITY_STRIDE sizeof(gentity_s)

extern byte level_ptr[];
extern byte scr_const_ptr[];
extern byte g_entities_ptr[];
extern entityHandler_t entityHandlers[20];
extern byte *vec3_origin_ptr;
extern byte *pPriorityMap;

#define LEVEL_TIME (level.time)
#define LEVEL_PREVIOUSTIME (level.previousTime)

#define HANDLER_MOD(h) (entityHandlers[(h)].methodOfDeath)
#define HANDLER_SPLASHMOD(h) (entityHandlers[(h)].splashMethodOfDeath)

#define G_ENTITY(num) ((gentity_t *)(g_entities_ptr + (num) * ENTITY_STRIDE))

enum {
    GMISSILE_ENTITYNUM_WORLD = 0x3fe,
    GMISSILE_FL_GUIDED = 0x10000,
    GMISSILE_FL_TURRET = 0x20000,
#if COD2_RECONCILED
    GMISSILE_EF_BOUNCE = 0x1000000,
    GMISSILE_FL_GRENADE_PASS = 0x8000,
#endif
};

void G_ExplodeMissile(gentity_t *ent);
gentity_t *fire_grenade(gentity_t *self, vec_t *start, vec_t *dir, int grenadeWPID, int time);
gentity_t *fire_rocket(gentity_t *self, vec_t *start, vec_t *dir);
static void G_MissileLandAngles(gentity_t *ent, trace_t *trace, vec_t *vAngles, qboolean bForceAlign);
static qboolean G_BounceMissile(gentity_t *ent, trace_t *trace);
void G_RunMissile(gentity_t *ent);

extern WeaponDef *BG_GetWeaponDef(int weaponIndex);
extern void BG_EvaluateTrajectory(const trajectory_t *tr, int atTime, vec_t *result);
extern void BG_EvaluateTrajectoryDelta(const trajectory_t *tr, int atTime, vec_t *result);
extern void G_SetOrigin(gentity_t *ent, const vec_t *origin);
extern void G_SetAngle(gentity_t *ent, const vec_t *angle);
extern void G_TraceCapsule(trace_t *results, const vec_t *start, const vec_t *mins, const vec_t *maxs, const vec_t *end, int passEntityNum, int contentmask);
extern const byte DirToByte(const vec_t *dir);
extern void G_AddEvent(gentity_t *ent, int event, int eventParm);
extern int SV_PointContents(const vec_t *p, int passEntityNum, int contentmask);
extern void SV_LinkEntity(gentity_t *ent);
extern qboolean G_RadiusDamage(const vec_t *origin, gentity_t *inflictor, gentity_t *attacker, float fInnerDamage, float fOuterDamage, float radius, gentity_t *ignore, int mod);
extern void Server_SwitchToValidFxScheduler(void);
#if defined(COD2_X64) || (COD2_APPLE_SDK && defined(DEDICATED))
extern EffectTemplate *FX_RegisterEffect(const char *name);
extern float FX_GetEffectLength(EffectTemplate *handle);
#else
extern int FX_RegisterEffect(const char *name);
extern float FX_GetEffectLength(int handle);
#endif
extern gentity_t *G_Spawn(void);
extern void Scr_SetString(scr_string_t *dst, unsigned int str);
extern void vectoangles(const vec_t *vec, vec_t *angles);
extern const float AngleNormalize360(const float angle);
extern const float AngleNormalize180(const float angle);
extern const float AngleSubtract(const float a1, const float a2);
extern float PitchForYawOnNormal(const float fYaw, const vec_t *normal);
extern float flrand(float min, float max);
extern float randomf(void);
extern const vec_t Vec3Normalize(vec_t *v);
extern const vec_t Vec3NormalizeTo(const vec_t *v, vec_t *out);
extern void G_LocationalTrace(trace_t *result, const vec_t *start, const vec_t *end, int skipNumber, int mask, byte *priorityMap);
extern gentity_t * G_TempEntity(const vec_t *origin, int event);
extern void G_FreeEntity(gentity_t *ent);
extern int G_RunThink(gentity_t *ent);
extern int LogAccuracyHit(gentity_t *target, gentity_t *attacker);
extern void G_Damage(gentity_t *target, gentity_t *inflictor, gentity_t *attacker, vec_t *dir, vec_t *point, int damage, int dflags, int mod, int hitClient, int hitLoc);
extern void G_CheckHitTriggerDamage(gentity_t *attacker, vec_t *start, vec_t *end, int damage, int mod);
extern void G_GrenadeTouchTriggerDamage(gentity_t *ent, vec_t *oldOrigin, vec_t *origin, int radius, int mod);
extern void SnapVectorTowards(vec_t *v, vec_t *to);

static inline void VectorCopy(const vec_t *src, vec_t *dst)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

static inline void VectorSubtract(const vec_t *a, const vec_t *b, vec_t *out)
{
    out[0] = a[0] - b[0];
    out[1] = a[1] - b[1];
    out[2] = a[2] - b[2];
}

static inline void VectorAdd(const vec_t *a, const vec_t *b, vec_t *out)
{
    out[0] = a[0] + b[0];
    out[1] = a[1] + b[1];
    out[2] = a[2] + b[2];
}

static inline void VectorScale(const vec_t *v, float scale, vec_t *out)
{
    out[0] = v[0] * scale;
    out[1] = v[1] * scale;
    out[2] = v[2] * scale;
}

static inline void VectorClear(vec_t *v)
{
    v[0] = 0.0f;
    v[1] = 0.0f;
    v[2] = 0.0f;
}

static inline float VectorLength(const vec_t *v)
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static inline float DotProduct(const vec_t *a, const vec_t *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static inline void VectorMA(const vec_t *a, float scale, const vec_t *b, vec_t *out)
{
    out[0] = a[0] + scale * b[0];
    out[1] = a[1] + scale * b[1];
    out[2] = a[2] + scale * b[2];
}

static inline float SnapFloat(float f)
{
    return (float)(int)f;
}

static inline void SnapVector(vec_t *v)
{
    v[0] = SnapFloat(v[0]);
    v[1] = SnapFloat(v[1]);
    v[2] = SnapFloat(v[2]);
}

static inline void LerpPosition(const vec_t *start, const vec_t *end, float fraction, vec_t *out)
{
    out[0] = start[0] + (end[0] - start[0]) * fraction;
    out[1] = start[1] + (end[1] - start[1]) * fraction;
    out[2] = start[2] + (end[2] - start[2]) * fraction;
}
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)

static void G_MissileCombatTrace(const gentity_t *ent, const char *phase, const trace_t *trace)
{
    if (!COD2_NATIVE_TRACE_ENABLED())
        return;

    const trajectory_t *pos = &ent->s.pos;
    Com_Printf("[combat-missile] time=%i entity=%i phase=%s weapon=%i flags=%x owner=%i mask=%x origin=%.3f,%.3f,%.3f type=%i base=%.3f,%.3f,%.3f delta=%.3f,%.3f,%.3f trTime=%i ground=%i nextthink=%i fraction=%.6f startsolid=%i contents=%x hit=%i normal=%.3f,%.3f,%.3f\n",
        LEVEL_TIME, ent->s.number, phase, ent->s.weapon, ent->s.eFlags,
        ent->r.ownerNum, ent->clipmask,
        ent->r.currentOrigin[0], ent->r.currentOrigin[1], ent->r.currentOrigin[2],
        pos->trType, pos->trBase[0], pos->trBase[1], pos->trBase[2],
        pos->trDelta[0], pos->trDelta[1], pos->trDelta[2], pos->trTime,
        ent->s.groundEntityNum, ent->nextthink,
        trace ? trace->fraction : -1.0f, trace ? trace->startsolid : -1,
        trace ? trace->contents : 0, trace ? trace->entityNum : -1,
        trace ? trace->normal[0] : 0.0f, trace ? trace->normal[1] : 0.0f,
        trace ? trace->normal[2] : 0.0f);
}
#endif

void G_ExplodeMissile(gentity_t *ent)
{
    WeaponDef *weapDef;
    vec3_t origin;
    vec3_t end;
    trace_t trace;

    weapDef = BG_GetWeaponDef((_ENT(ent)->s.weapon));

#if defined(COD2_X64)
    if (weapDef->offhandClass == OFFHAND_CLASS_SMOKE_GRENADE && ent->s.groundEntityNum == 0x3FF) {
#else
    if (weapDef->projExplosion == 2 && (_ENT(ent)->s.groundEntityNum) == 0x3FF) {
#endif
        (_ENT(ent)->nextthink) = 50;
        return;
    }

    BG_EvaluateTrajectory((&_ENT(ent)->s.pos), LEVEL_TIME, origin);

    SnapVector(origin);

    G_SetOrigin(ent, origin);
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)
    G_MissileCombatTrace(ent, "explode", NULL);
#endif

    (_ENT(ent)->s.eType) = 0;

    (_ENT(ent)->s.eFlags) |= 0x20;

    (_ENT(ent)->flags) |= 0x800;

    (_ENT(ent)->r.svFlags) |= 8;

    VectorCopy((_ENT(ent)->r.currentOrigin), end);
    end[2] -= 16.0f;

    G_TraceCapsule(&trace, (_ENT(ent)->r.currentOrigin), (vec_t *)vec3_origin_ptr, (vec_t *)vec3_origin_ptr, end,
                   (_ENT(ent)->s.number), 0x811);

    if (weapDef->projExplosion == 2) {
        G_AddEvent(ent, 0xBF, DirToByte(trace.normal));
    } else {
        G_AddEvent(ent, 0xBC, DirToByte(trace.normal));
    }

    if (SV_PointContents((_ENT(ent)->r.currentOrigin), -1, 0x20)) {

        (_ENT(ent)->s.surfType) = 0x14;
    } else {

        (_ENT(ent)->s.surfType) = (trace.surfaceFlags & 0x1F00000) >> 20;
    }

    if (weapDef->szProjExplosionEffect && *weapDef->szProjExplosionEffect) {

        (_ENT(ent)->s.eFlags) |= 0x10000;
        Server_SwitchToValidFxScheduler();
#if defined(COD2_X64) || (COD2_APPLE_SDK && defined(DEDICATED))
        EffectTemplate *fxHandle = FX_RegisterEffect(weapDef->szProjExplosionEffect);
#else
        int fxHandle = FX_RegisterEffect(weapDef->szProjExplosionEffect);
#endif
        (_ENT(ent)->s.time) = LEVEL_TIME;
        float fxLength = FX_GetEffectLength(fxHandle);
        (_ENT(ent)->s.time2) = LEVEL_TIME + (int)(fxLength + 1.0f);
    } else {

        (_ENT(ent)->freeAfterEvent) = 1;
    }

#if defined(COD2_X64)
    if (weapDef->iExplosionInnerDamage) {
#else
    if (weapDef->iExplosionRadius > 0) {
#endif
        int splashMod = HANDLER_SPLASHMOD((_ENT(ent)->handler));
#if defined(COD2_X64)
        G_RadiusDamage((_ENT(ent)->r.currentOrigin), ent, COD2_GEntityFromHandle(_ENT(ent)->parent),
                       (float)weapDef->iExplosionInnerDamage,
                       (float)weapDef->iExplosionOuterDamage,
                       (float)weapDef->iExplosionRadius,
                       ent, splashMod);
#else
        G_RadiusDamage((_ENT(ent)->r.currentOrigin), ent, COD2_GEntityFromHandle(_ENT(ent)->parent),
                       (float)weapDef->iExplosionRadius,
                       (float)weapDef->iExplosionOuterDamage,
                       (float)weapDef->iExplosionInnerDamage,
                       ent, splashMod);
#endif
    }

    SV_LinkEntity(ent);
}

gentity_t *fire_grenade(gentity_t *self, vec_t *start, vec_t *dir, int grenadeWPID, int time)
{
    gentity_t *bolt;
    WeaponDef *weapDef;
    gclient_t *cl;
    vec3_t angles;

    bolt = G_Spawn();

    cl = (_ENT(self)->client);

    if (cl && ((gclient_t *)cl)->ps.grenadeTimeLeft != 0) {

        (_ENT(bolt)->nextthink) = LEVEL_TIME + ((gclient_t *)cl)->ps.grenadeTimeLeft;
        ((gclient_t *)cl)->ps.grenadeTimeLeft = 0;
        cl = (_ENT(self)->client);
    } else {

        (_ENT(bolt)->nextthink) = LEVEL_TIME + time;
    }

    if (cl) {
        ((gclient_t *)cl)->ps.grenadeTimeLeft = 0;
    }

    (_ENT(bolt)->handler) = 7;

    (_ENT(bolt)->s.eType) = 4;

    (_ENT(bolt)->r.svFlags) = 8;

    (_ENT(bolt)->s.weapon) = grenadeWPID;

    (_ENT(bolt)->r.ownerNum) = (_ENT(self)->s.number);

    (_ENT(bolt)->parent) = COD2_GEntityHandle(self);

    weapDef = BG_GetWeaponDef(grenadeWPID);

    Scr_SetString(&(_ENT(bolt)->classname), scr_const.grenade);

    (_ENT(bolt)->damage) = weapDef->damage;

    (_ENT(bolt)->s.eFlags) = 0x1000000;

    (_ENT(bolt)->clipmask) = 0x2802891;

    (_ENT(bolt)->s.time) = LEVEL_TIME + 50;

    (&_ENT(bolt)->s.pos)->trType = (trType_t)(5);

    (&_ENT(bolt)->s.pos)->trTime = LEVEL_TIME;

    VectorCopy(start, (&_ENT(bolt)->s.pos)->trBase);

    VectorCopy(dir, (&_ENT(bolt)->s.pos)->trDelta);

    SnapVector((&_ENT(bolt)->s.pos)->trDelta);

    (&_ENT(bolt)->s.apos)->trType = (trType_t)(2);

    (&_ENT(bolt)->s.apos)->trTime = LEVEL_TIME;

    vectoangles(dir, (&_ENT(bolt)->s.apos)->trBase);

    (&_ENT(bolt)->s.apos)->trBase[0] = AngleNormalize360((&_ENT(bolt)->s.apos)->trBase[0] - 120.0f);

    (&_ENT(bolt)->s.apos)->trDelta[0] = flrand(-45.0f, 45.0f) + 720.0f;
    (&_ENT(bolt)->s.apos)->trDelta[1] = 0.0f;
    (&_ENT(bolt)->s.apos)->trDelta[2] = flrand(-45.0f, 45.0f) + 360.0f;

    VectorCopy(start, (_ENT(bolt)->r.currentOrigin));

    VectorCopy((&_ENT(bolt)->s.apos)->trBase, (_ENT(bolt)->r.currentAngles));

    return bolt;
}

gentity_t *fire_rocket(gentity_t *self, vec_t *start, vec_t *dir)
{
    gentity_t *bolt;
    WeaponDef *weapDef;

    Vec3Normalize(dir);

    weapDef = BG_GetWeaponDef((_ENT(self)->s.weapon));

    bolt = G_Spawn();

    Scr_SetString(&(_ENT(bolt)->classname), scr_const.rocket);

    (_ENT(bolt)->nextthink) = LEVEL_TIME + 30000;

    (_ENT(bolt)->handler) = 8;

    (_ENT(bolt)->s.eType) = 4;

    (_ENT(bolt)->s.eFlags) |= 0x400;

    (_ENT(bolt)->r.svFlags) = 8;

    (_ENT(bolt)->s.weapon) = (_ENT(self)->s.weapon);

    (_ENT(bolt)->r.ownerNum) = (_ENT(self)->s.number);

    (_ENT(bolt)->parent) = COD2_GEntityHandle(self);

    (_ENT(bolt)->damage) = weapDef->damage;

    (_ENT(bolt)->clipmask) = 0x2802891;

    (_ENT(bolt)->s.time) = LEVEL_TIME + 50;

    (&_ENT(bolt)->s.pos)->trType = (trType_t)(2);

    (&_ENT(bolt)->s.pos)->trTime = LEVEL_TIME - 50;

    VectorCopy(start, (&_ENT(bolt)->s.pos)->trBase);

    VectorScale(dir, (float)weapDef->iProjectileSpeed, (&_ENT(bolt)->s.pos)->trDelta);

    SnapVector((&_ENT(bolt)->s.pos)->trDelta);

    VectorCopy(start, (_ENT(bolt)->r.currentOrigin));

    vectoangles(dir, (_ENT(bolt)->r.currentAngles));
    G_SetAngle(bolt, (_ENT(bolt)->r.currentAngles));

    (_ENT(bolt)->grenade.time) = (float)((WeaponDef *)weapDef)->destabilizeDistance / (float)weapDef->iProjectileSpeed * 1000.0f;

    (_ENT(bolt)->flags) |= ((_ENT(self)->flags) & GMISSILE_FL_TURRET);

    return bolt;
}

static void G_MissileLandAngles(gentity_t *ent, trace_t *trace, vec_t *vAngles, qboolean bForceAlign)
{
    int hitTime;
    float fSurfacePitch;
    float fAngleDelta;
    float fAbsAngDelta;

    hitTime = LEVEL_PREVIOUSTIME + (int)((float)(LEVEL_TIME - LEVEL_PREVIOUSTIME) * trace->fraction);

    BG_EvaluateTrajectory((&_ENT(ent)->s.apos), hitTime, vAngles);

    if (trace->normal[2] > 0.1f) {

        fSurfacePitch = PitchForYawOnNormal(vAngles[1], trace->normal);
        fAngleDelta = AngleSubtract(fSurfacePitch, vAngles[0]);
        fAbsAngDelta = fAngleDelta < 0 ? -fAngleDelta : fAngleDelta;

        if (!bForceAlign) {

            VectorCopy(vAngles, (&_ENT(ent)->s.apos)->trBase);
            (&_ENT(ent)->s.apos)->trTime = hitTime;

            if (fAbsAngDelta < 80.0f) {

                float rnd = randomf();
                (&_ENT(ent)->s.apos)->trDelta[0] = -((&_ENT(ent)->s.apos)->trDelta[0] * (rnd * 0.3f + 0.85f));
            } else {

                float rnd = randomf();
                (&_ENT(ent)->s.apos)->trDelta[0] = (&_ENT(ent)->s.apos)->trDelta[0] * (rnd * 0.3f + 0.85f);
            }
        }

        vAngles[0] = AngleNormalize180(vAngles[0]);

        if (bForceAlign || fAbsAngDelta < 45.0f) {

            float absYaw = vAngles[0] < 0 ? -vAngles[0] : vAngles[0];
            if (absYaw > 90.0f) {
                vAngles[0] = AngleNormalize360(fSurfacePitch + 180.0f);
            } else {
                vAngles[0] = AngleNormalize360(fSurfacePitch);
            }
            return;
        }

        if (fAbsAngDelta < 80.0f) {

            vAngles[0] = AngleNormalize360(vAngles[0] + fAngleDelta * 0.25f);
            return;
        }

        vAngles[0] = AngleNormalize360(vAngles[0]);
        return;
    }

    if (bForceAlign) {
        return;
    }

#if COD2_RECONCILED
    (&_ENT(ent)->s.apos)->trDelta[0] = AngleNormalize360((&_ENT(ent)->s.apos)->trDelta[0] + (float)((Com_CrtRand() & 0x7F) - 0x3F));
#else
    (&_ENT(ent)->s.apos)->trDelta[0] = AngleNormalize360((&_ENT(ent)->s.apos)->trDelta[0] + (float)((rand() & 0x7F) - 0x3F));
#endif
}

static qboolean G_BounceMissile(gentity_t *ent, trace_t *trace)
{
    WeaponDef *weapDef;
    int contents;
    int surfType;
    vec3_t velocity;
    vec3_t vAngles;
    float dot;
    float speed;

    weapDef = BG_GetWeaponDef((_ENT(ent)->s.weapon));

    contents = SV_PointContents((_ENT(ent)->r.currentOrigin), -1, 0x20);

    surfType = (trace->surfaceFlags & 0x1F00000) >> 20;

    int hitTime = LEVEL_PREVIOUSTIME + (int)((float)(LEVEL_TIME - LEVEL_PREVIOUSTIME) * trace->fraction);
    BG_EvaluateTrajectoryDelta((&_ENT(ent)->s.pos), hitTime, velocity);

#if COD2_WINDOWS_NATIVE
    /* The retail x87 bounce adds the Y and Z products before X. */
    dot = velocity[1] * trace->normal[1] + velocity[2] * trace->normal[2]
        + velocity[0] * trace->normal[0];
#else
    dot = DotProduct(velocity, trace->normal);
#endif

    VectorMA(velocity, -2.0f * dot, trace->normal, (&_ENT(ent)->s.pos)->trDelta);

    if ((double)trace->normal[2] > 0.7) {
        (_ENT(ent)->s.groundEntityNum) = trace->entityNum;
    }

#if COD2_RECONCILED
    if (ent->s.eFlags & GMISSILE_EF_BOUNCE) {
#else
    if ((_ENT(ent)->s.eFlags) & 0x10000) {
#endif

#if COD2_WINDOWS_NATIVE
        speed = sqrtf(velocity[1] * velocity[1] + velocity[2] * velocity[2]
                    + velocity[0] * velocity[0]);
#else
        speed = VectorLength(velocity);
#endif

#if defined(COD2_X64)
        if (speed > 0.0f && dot <= 0.0f) {
#else
        if (speed > 0.0f && dot < 0.0f) {
#endif

            float parallelBounce = weapDef->parallelBounce[surfType];
            float perpBounce = weapDef->perpendicularBounce[surfType];

#if COD2_WINDOWS_NATIVE
            /* Retail rounds the reciprocal before multiplying by the dot product. */
            float incidence = (-1.0f / speed) * dot;
            float bounceFactor = parallelBounce + (perpBounce - parallelBounce) * incidence;
#else
            float bounceFactor = parallelBounce + (perpBounce - parallelBounce) * (dot / -speed);
#endif

            VectorScale((&_ENT(ent)->s.pos)->trDelta, bounceFactor, (&_ENT(ent)->s.pos)->trDelta);
        }

        if ((double)trace->normal[2] > 0.7) {

            float newSpeed = VectorLength((&_ENT(ent)->s.pos)->trDelta);
            if (newSpeed < 20.0f) {

                G_SetOrigin(ent, (_ENT(ent)->r.currentOrigin));

                G_MissileLandAngles(ent, trace, vAngles, 1);
                G_SetAngle(ent, vAngles);
                return 0;
            }
        }
    }

    {
        float nudge_z = trace->normal[2] * 0.1f;
        if (nudge_z > 0.0f)
            nudge_z = 0.0f;

        (_ENT(ent)->r.currentOrigin)
        [0] += trace->normal[0] * 0.1f;
        (_ENT(ent)->r.currentOrigin)
        [1] += trace->normal[1] * 0.1f;
        (_ENT(ent)->r.currentOrigin)
        [2] += nudge_z;
    }

    VectorCopy((_ENT(ent)->r.currentOrigin), (&_ENT(ent)->s.pos)->trBase);

    (&_ENT(ent)->s.pos)->trTime = LEVEL_TIME;

    G_MissileLandAngles(ent, trace, vAngles, 0);

    VectorCopy(vAngles, (&_ENT(ent)->s.apos)->trBase);

    (&_ENT(ent)->s.apos)->trTime = LEVEL_TIME;

    if (contents) {
        return 0;
    }

    {
        vec3_t velChange;
        VectorSubtract((&_ENT(ent)->s.pos)->trDelta, velocity, velChange);
        float changeSpeed = VectorLength(velChange);
#if defined(COD2_X64)
        return changeSpeed > 100.0f;
#else
        if (changeSpeed <= 100.0f) {
            return 0;
        }
        return 1;
#endif
    }
}

void G_RunMissile(gentity_t *ent)
{
    vec3_t origin;
    vec3_t vOldOrigin;
    vec3_t dir;
    vec3_t endpos;
    vec3_t trNormal;
    trace_t tr;
    trace_t trDown;
    float fraction;
    int methodOfDeath;
    int hitClient;
    WeaponDef *weapDef;
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)

    G_MissileCombatTrace(ent, "frame", NULL);
#endif

    if ((&_ENT(ent)->s.pos)->trType == 0 && (_ENT(ent)->s.groundEntityNum) != 0x3FE) {

        VectorCopy((_ENT(ent)->r.currentOrigin), origin);
        origin[2] -= 1.5f;

        G_LocationalTrace(&tr, (_ENT(ent)->r.currentOrigin), origin,
                          (_ENT(ent)->r.ownerNum), (_ENT(ent)->clipmask), pPriorityMap);
        if (tr.startsolid) {

            tr.fraction = 0.0f;
            VectorSubtract((_ENT(ent)->r.currentOrigin), origin, dir);
            Vec3NormalizeTo(dir, tr.normal);
        }

        if (tr.fraction == 1.0f) {

            (&_ENT(ent)->s.pos)->trType = (trType_t)(5);
            (&_ENT(ent)->s.pos)->trTime = LEVEL_TIME;
            (&_ENT(ent)->s.pos)->trDuration = 0;
            VectorCopy((_ENT(ent)->r.currentOrigin), (&_ENT(ent)->s.pos)->trBase);
            VectorClear((&_ENT(ent)->s.pos)->trDelta);
        }
    }

    VectorCopy((_ENT(ent)->r.currentOrigin), vOldOrigin);

    BG_EvaluateTrajectory((&_ENT(ent)->s.pos), LEVEL_TIME, origin);

    VectorSubtract(origin, (_ENT(ent)->r.currentOrigin), dir);

    float dirLen = Vec3Normalize(dir);
#if defined(COD2_X64)
    if (dirLen < 0.001f) {
        goto run_think;
    }
#else
    if (dirLen == 0.0f) {
        goto run_think_check;
    }
#endif

    {
        float absVelZ = (&_ENT(ent)->s.pos)->trDelta[2];
        if (absVelZ < 0)
            absVelZ = -absVelZ;

        if (absVelZ > 30.0f) {

            if (!SV_PointContents((_ENT(ent)->r.currentOrigin), -1, 0x20)) {

                G_LocationalTrace(&tr, (_ENT(ent)->r.currentOrigin), origin,
                                  (_ENT(ent)->r.ownerNum), (_ENT(ent)->clipmask) | 0x20, pPriorityMap);

                if (tr.startsolid) {
                    tr.fraction = 0.0f;
                    VectorSubtract((_ENT(ent)->r.currentOrigin), origin, dir);
                    Vec3NormalizeTo(dir, tr.normal);
                }

                goto after_trace;
            }
        }
    }

    G_LocationalTrace(&tr, (_ENT(ent)->r.currentOrigin), origin,
                      (_ENT(ent)->r.ownerNum), (_ENT(ent)->clipmask), pPriorityMap);
    if (tr.startsolid) {
        tr.fraction = 0.0f;
        VectorSubtract((_ENT(ent)->r.currentOrigin), origin, dir);
        Vec3NormalizeTo(dir, tr.normal);
    }

after_trace:
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)
    G_MissileCombatTrace(ent, "move", &tr);
#endif

    if ((tr.surfaceFlags & 0x1F00000) == 0x1400000) {

        vec3_t splashDir;
        Vec3NormalizeTo((&_ENT(ent)->s.pos)->trDelta, splashDir);

        if (splashDir[2] < 0.0f) {
            splashDir[2] = -splashDir[2];
        }

        gentity_t *tent = G_TempEntity((_ENT(ent)->r.currentOrigin), 0xB6);

        ((gentity_t *)tent)->s.eventParm = DirToByte(tr.normal);
        ((tent)->s.scale) = DirToByte(splashDir);

        ((tent)->s.surfType) = (tr.surfaceFlags & 0x1F00000) >> 20;

        ((gentity_t *)tent)->s.otherEntityNum = (_ENT(ent)->s.number);

        G_LocationalTrace(&tr, (_ENT(ent)->r.currentOrigin), origin,
                          (_ENT(ent)->r.ownerNum), (_ENT(ent)->clipmask), pPriorityMap);
        if (tr.startsolid) {
            tr.fraction = 0.0f;
            VectorSubtract((_ENT(ent)->r.currentOrigin), origin, dir);
            Vec3NormalizeTo(dir, tr.normal);
        }
    }

    methodOfDeath = HANDLER_MOD((_ENT(ent)->handler));

    if (methodOfDeath == 3) {

        gentity_t *other = G_ENTITY(tr.entityNum);

#if defined(COD2_X64)
        if (other->flags & GMISSILE_FL_GRENADE_PASS) {
#else
        if (((other)->flags) < 0) {
#endif

            int savedHealth = ((other)->r.contents);
            ((other)->r.contents) = 0;

            G_LocationalTrace(&tr, (_ENT(ent)->r.currentOrigin), origin,
                              (_ENT(ent)->r.ownerNum), (_ENT(ent)->clipmask), pPriorityMap);
            if (tr.startsolid) {
                tr.fraction = 0.0f;
                VectorSubtract((_ENT(ent)->r.currentOrigin), origin, dir);
                Vec3NormalizeTo(dir, tr.normal);
            }

            ((other)->r.contents) = savedHealth;
        }
    }

    fraction = tr.fraction;
    LerpPosition((_ENT(ent)->r.currentOrigin), origin, fraction, endpos);

    VectorCopy(endpos, (_ENT(ent)->r.currentOrigin));

#if COD2_RECONCILED
    if (ent->s.eFlags & GMISSILE_EF_BOUNCE) {
#else
    if ((_ENT(ent)->s.eFlags) & 0x10000) {
#endif

#if COD2_RECONCILED
        if (fraction == 1.0f || (fraction < 1.0f && tr.normal[2] > 0.7f)) {
#else
        if (fraction != 1.0f || (fraction == 1.0f && tr.normal[2] > 0.7f)) {
#endif

            VectorCopy(endpos, origin);
            origin[0] = (_ENT(ent)->r.currentOrigin)[0];
            origin[1] = ((ent)->r.currentOrigin[1]);
            origin[2] = ((ent)->r.currentOrigin[2]) - 1.5f;

            G_LocationalTrace(&trDown, (_ENT(ent)->r.currentOrigin), origin,
                              (_ENT(ent)->r.ownerNum), (_ENT(ent)->clipmask), pPriorityMap);
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)
            G_MissileCombatTrace(ent, "down", &trDown);
#endif
            if (trDown.startsolid) {
                trDown.fraction = 0.0f;
                VectorSubtract((_ENT(ent)->r.currentOrigin), origin, dir);
                Vec3NormalizeTo(dir, trDown.normal);
            }

            if (trDown.fraction != 1.0f && trDown.entityNum == 0x3FE) {

                tr = trDown;
                fraction = tr.fraction;

                LerpPosition((_ENT(ent)->r.currentOrigin), origin, fraction, endpos);

#if COD2_RECONCILED
                ent->s.pos.trBase[2] += endpos[2] + 1.5f - ent->r.currentOrigin[2];
#else
                ((ent)->s.origin2[0]) += endpos[2] + 1.5f - ((ent)->r.currentOrigin[2]);
#endif

                VectorCopy(endpos, (_ENT(ent)->r.currentOrigin));

                ((ent)->r.currentOrigin[2]) += 1.5f;
            }
        }
    }

    SV_LinkEntity(ent);

    weapDef = BG_GetWeaponDef((_ENT(ent)->s.weapon));

    if (methodOfDeath == 3) {
        G_GrenadeTouchTriggerDamage(ent, vOldOrigin, (_ENT(ent)->r.currentOrigin),
#if defined(COD2_X64)
                                    weapDef->iExplosionInnerDamage, 3);
#else
                                    weapDef->iExplosionRadius, 3);
#endif
    }

    if (tr.fraction == 1.0f) {

        float speed = VectorLength((&_ENT(ent)->s.pos)->trDelta);
        if (speed == 0.0f) {
            goto run_think;
        }

        (_ENT(ent)->s.groundEntityNum) = 0x3FF;

#if defined(COD2_X64)
        if (weapDef->weapType == WEAPTYPE_PROJECTILE && !(ent->flags & GMISSILE_FL_TURRET)) {
#else
        if (weapDef->weapClass == 2 && !((_ENT(ent)->flags) & GMISSILE_FL_TURRET)) {
#endif

            int totalTime = (int)(_ENT(ent)->grenade.time) + (&_ENT(ent)->s.pos)->trTime;
#if defined(COD2_X64)
            if (totalTime >= LEVEL_TIME) {
#else
            if (totalTime < LEVEL_TIME) {
#endif
                goto run_think;
            }

            WeaponDef *weaponDef = BG_GetWeaponDef((_ENT(ent)->s.weapon));

            VectorCopy((&_ENT(ent)->s.pos)->trDelta, dir);
            Vec3Normalize(dir);

#if defined(COD2_X64)
            float scale = tanf((float)((double)weaponDef->destabilizationAngleMax * 0.017453292519943295));
#else
            float scale = tanf((float)weaponDef->fAdsAimPitch * 0.017453292519943295f);
#endif

            vec3_t perturbation;
            int i;
            for (i = 0; i < 3; i++) {
                perturbation[i] = flrand(-1.0f, 1.0f);
            }

            VectorScale(perturbation, scale, perturbation);
            VectorAdd(dir, perturbation, dir);
            Vec3Normalize(dir);

            VectorScale(dir, (float)weaponDef->iProjectileSpeed, (&_ENT(ent)->s.pos)->trDelta);

            VectorCopy((_ENT(ent)->r.currentOrigin), (&_ENT(ent)->s.pos)->trBase);

            vectoangles(dir, (_ENT(ent)->r.currentAngles));
            G_SetAngle(ent, (_ENT(ent)->r.currentAngles));

            (&_ENT(ent)->s.pos)->trTime = LEVEL_TIME;

            if ((_ENT(ent)->flags) & GMISSILE_FL_GUIDED) {

                (_ENT(ent)->grenade.time) *= ((WeaponDef *)weaponDef)->destabilizationTimeReductionRatio;
            } else {

                (_ENT(ent)->grenade.time) = 1000.0f * ((WeaponDef *)weaponDef)->destabilizationBaseTime;
            }

            (_ENT(ent)->flags) |= GMISSILE_FL_GUIDED;
        }

        goto run_think;
    }

    if (tr.surfaceFlags & 0x10) {
        G_FreeEntity(ent);
        return;
    }

    {
        gentity_t *other = G_ENTITY(tr.entityNum);

        (_ENT(ent)->s.surfType) = (tr.surfaceFlags & 0x1F00000) >> 20;

#if COD2_RECONCILED
        {
#else
        if ((_ENT(other)->takedamage) || ((_ENT(ent)->s.eFlags) & 0x10000)) {
#endif

#if COD2_RECONCILED
            if (other->takedamage ? !ent->damage : (ent->s.eFlags & GMISSILE_EF_BOUNCE)) {
#else
            if (!(_ENT(other)->takedamage)) {
#endif

                gclient_t *otherClient = (_ENT(other)->client);
#if COD2_RECONCILED
                if (other->takedamage && otherClient) {
#else
                if (otherClient) {
#endif

                    if (tr.surfaceFlags == 0) {
                        tr.surfaceFlags = 0x700000;
                    }
                }

                qboolean bounceResult = G_BounceMissile(ent, &tr);
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)
                G_MissileCombatTrace(ent, "bounce", &tr);
#endif
                if (bounceResult && !tr.startsolid) {

                    G_AddEvent(ent, 0xBB, (tr.surfaceFlags & 0x1F00000) >> 20);
                }

                if ((_ENT(ent)->s.eType) != 4) {
                    goto done;
                }
                goto run_think;
            }

            WeaponDef *hitWeapDef = BG_GetWeaponDef((_ENT(ent)->s.weapon));
            int hitMOD = HANDLER_MOD((_ENT(ent)->handler));

            hitClient = 0;

#if defined(COD2_X64)
            if (other->takedamage && ent->damage) {
#else
            if ((_ENT(ent)->damage)) {
#endif

                gentity_t *attacker;
#if defined(COD2_X64)
                attacker = G_ENTITY(ent->r.ownerNum);
#else
                if ((_ENT(ent)->r.ownerNum) == 0x3FF) {
                    attacker = NULL;
                } else {
                    attacker = G_ENTITY((_ENT(ent)->r.ownerNum));
                }
#endif

                hitClient = LogAccuracyHit(other, attacker) ? 1 : 0;

                BG_EvaluateTrajectoryDelta((&_ENT(ent)->s.pos), LEVEL_TIME, dir);

                float speed = VectorLength(dir);

                if (speed != 0.0f) {

                } else {
                    dir[2] = 1.0f;
                }

                gentity_t *damageAttacker;
                if ((_ENT(ent)->r.ownerNum) == 0x3FF) {
                    damageAttacker = NULL;
                } else {
                    damageAttacker = G_ENTITY((_ENT(ent)->r.ownerNum));
                }

                G_Damage(other, ent, damageAttacker, dir, (_ENT(ent)->r.currentOrigin),
                         (_ENT(ent)->damage), 0, hitMOD, 0, 0);
            }

            if ((_ENT(ent)->damage)) {
                gentity_t *trigAttacker;
                if ((_ENT(ent)->r.ownerNum) == 0x3FF) {
                    trigAttacker = G_ENTITY(GMISSILE_ENTITYNUM_WORLD);
                } else {
                    trigAttacker = G_ENTITY((_ENT(ent)->r.ownerNum));
                }
                G_CheckHitTriggerDamage(trigAttacker, (_ENT(ent)->r.currentOrigin), endpos,
                                        (_ENT(ent)->damage), hitMOD);
            }

            {
                int didHitClient = hitClient;
                if (!didHitClient && tr.entityNum == 0) {
                    didHitClient = 0;
                }
                if (didHitClient || tr.partName != 0) {
                    didHitClient = 1;
                }

#if defined(COD2_X64)
                int impactEvent = didHitClient ? 0xBE : 0xBD;
#else
                int impactEvent = didHitClient ? 0xBD : 0xBE;
#endif
                G_AddEvent(ent, impactEvent, DirToByte(tr.normal));
            }

            (_ENT(ent)->s.surfType) = (tr.surfaceFlags & 0x1F00000) >> 20;

            (_ENT(ent)->freeAfterEvent) = 1;

            (_ENT(ent)->s.eType) = 0;
            (_ENT(ent)->s.eFlags) = ((_ENT(ent)->s.eFlags) ^ 2) | 0x20;

            (_ENT(ent)->flags) |= 0x800;

            SnapVectorTowards(endpos, (&_ENT(ent)->s.pos)->trBase);

            G_SetOrigin(ent, endpos);

#if defined(COD2_X64)
            if (hitWeapDef->iExplosionInnerDamage) {
#else
            if (hitWeapDef->iExplosionRadius > 0) {
#endif
                int splashMod = HANDLER_SPLASHMOD((_ENT(ent)->handler));
#if defined(COD2_X64)
                G_RadiusDamage(endpos, ent, COD2_GEntityFromHandle(_ENT(ent)->parent),
                               (float)hitWeapDef->iExplosionInnerDamage,
                               (float)hitWeapDef->iExplosionOuterDamage,
                               (float)hitWeapDef->iExplosionRadius,
                               other, splashMod);
#else
                G_RadiusDamage(endpos, ent, COD2_GEntityFromHandle(_ENT(ent)->parent),
                               (float)hitWeapDef->iExplosionRadius,
                               (float)hitWeapDef->iExplosionOuterDamage,
                               (float)hitWeapDef->iExplosionInnerDamage,
                               ent, splashMod);
#endif
            }

            SV_LinkEntity(ent);
        }
    }

    if ((_ENT(ent)->s.eType) == 4) {
        goto run_think;
    }

done:
    return;

#if !defined(COD2_X64)
run_think_check:
    if (dirLen != 0.0f || (_ENT(ent)->s.eType) != 4) {
        goto done;
    }
#endif

run_think:
    G_RunThink(ent);
}
