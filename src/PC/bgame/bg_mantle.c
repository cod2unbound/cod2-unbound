#include "common_types.h"
#include "imports.h"
#include <string.h>

static inline float fabsf_local(float x)
{
    return __builtin_fabsf(x);
}

static const dvar_t *mantle_enable;
static const dvar_t *mantle_debug;
static const dvar_t *mantle_check_range;
static const dvar_t *mantle_check_radius;
static const dvar_t *mantle_check_angle;
static const dvar_t *mantle_view_yawcap;

#if defined(COD2_X64)
static MantleAnimTransition s_mantleTrans[8] = {
    { 1, 8, 57.0f },
    { 2, 8, 51.0f },
    { 3, 9, 45.0f },
    { 4, 9, 39.0f },
    { 5, 9, 33.0f },
    { 6, 10, 27.0f },
    { 7, 10, 21.0f },
    { 0, 0, 0.0f },
};
#else
__attribute__((used, aligned(4)))
#if defined(COD2_X64)
uint32_t s_mantleTrans[24] = {
#else
UInt32 s_mantleTrans[24] = {
#endif
    0x00000001,
    0x00000008,
    0x42640000,
    0x00000002,
    0x00000008,
    0x424c0000,
    0x00000003,
    0x00000009,
    0x42340000,
    0x00000004,
    0x00000009,
    0x421c0000,
    0x00000005,
    0x00000009,
    0x42040000,
    0x00000006,
    0x0000000a,
    0x41d80000,
    0x00000007,
    0x0000000a,
    0x41a80000,
    0x00000000,
    0x00000000,
    0x00000000,
};
#endif
__attribute__((used, aligned(4)))
const char *s_mantleAnimNames[] = {
    "mp_mantle_root",
    "mp_mantle_up_57",
    "mp_mantle_up_51",
    "mp_mantle_up_45",
    "mp_mantle_up_39",
    "mp_mantle_up_33",
    "mp_mantle_up_27",
    "mp_mantle_up_21",
    "mp_mantle_over_high",
    "mp_mantle_over_mid",
    "player_mantle_over_low",
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
};
static char (*s_mantleAnims)[64];

#if !defined(COD2_X64)
#define s_mantleTrans ((MantleAnimTransition *)s_mantleTrans)
#endif

#ifdef __EMSCRIPTEN__
#include "web/dvar_register.h"
#else
extern const dvar_t *Dvar_RegisterBool(const char *name, int value, int flags);
extern const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, int flags);
#endif
extern void *Hunk_AllocAlignInternal(int size, int align);
extern void *XAnimCreateAnims(const char *name, int count, void *allocFunc);
extern void XAnimBlend(XAnim *anims, unsigned int animIndex, const char *name, unsigned int children, unsigned int num, unsigned int flags);
#if defined(COD2_X64)
extern XAnimParts * XAnimPrecache(const char *, Alloc_t);
#else
extern void XAnimPrecache(const char *name, void *allocFunc);
#endif
extern void XAnimCreate(struct XAnim_s *anims, unsigned int index, const char *name);
extern void XAnimGetAbsDelta(const struct XAnim_s *anims, unsigned int animIndex, float *rot, float *delta, float frac);
extern int XAnimGetLengthMsec(const struct XAnim_s *anims, unsigned int animIndex);
extern void Com_Error(int level, const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern const float AngleDelta(const float angle1, const float angle2);
extern const float AngleNormalize360Accurate(float a);
extern void VectorAngleMultiply(float *trans, float yaw);
extern void BG_AddPredictableEventToPlayerstate(int newEvent, int eventParm, playerState_t *ps);
extern int BG_AnimScriptAnimation(playerState_t *ps, aistateEnum_t state,
                                  scriptAnimMoveTypes_t movetype, int force);
extern int BG_AnimScriptEvent(playerState_t *ps, scriptAnimEventTypes_t event, qboolean isContinue, qboolean force);
extern void PM_trace(pmove_t *pm, trace_t *results, const vec_t *start, const vec_t *mins, const vec_t *maxs, const vec_t *end, int passEntityNum, int contentMask);
extern const char *va(const char *fmt, ...);
extern const vec_t Vec3Normalize(vec_t *v);
extern const float vectoyaw(const vec_t *vec);
extern double acos(double x);

void Mantle_RegisterDvars(void);
static void *MantleXAnimPrecacheAlloc(int size);
void Mantle_ShutdownAnims(void);
void Mantle_ClearHint(playerState_t *ps);
void Mantle_CapView(playerState_t *ps);
Bool Mantle_IsWeaponInactive(playerState_t *ps);
void Mantle_CreateAnims(MantleAnimAlloc xanimAlloc);
static void __attribute_regparm__(3) Mantle_GetAnimDelta(MantleState *mstate, int time, float *delta);
void Mantle_Move(pmove_t *pm, playerState_t *ps, pml_t *pml);
static Bool __attribute_regparm__(3) Mantle_CheckLedge(pmove_t *pm, pml_t *pml, byte *mresults, float height);
void Mantle_Check(pmove_t *pm, pml_t *pml);

void Mantle_RegisterDvars(void)
{
    mantle_enable = Dvar_RegisterBool("mantle_enable", 1, 0x1180);
    mantle_debug = Dvar_RegisterBool("mantle_debug", 0, 0x1180);
    mantle_check_range = Dvar_RegisterFloat("mantle_check_range", 20.0f, 0.0f, 128.0f, 0x1180);
    mantle_check_radius = Dvar_RegisterFloat("mantle_check_radius", 0.1f, 0.0f, 15.0f, 0x1180);
    mantle_check_angle = Dvar_RegisterFloat("mantle_check_angle", 60.0f, 0.0f, 180.0f, 0x1180);
    mantle_view_yawcap = Dvar_RegisterFloat("mantle_view_yawcap", 60.0f, 0.0f, 180.0f, 0x1180);
}

static void *MantleXAnimPrecacheAlloc(int size)
{
    return Hunk_AllocAlignInternal(size, 4);
}

void Mantle_ShutdownAnims(void)
{
    s_mantleAnims = 0;
}

void Mantle_ClearHint(playerState_t *ps)
{
    ps->mantleState.flags &= ~8;
}

void Mantle_CapView(playerState_t *ps)
{
    float yawcap;
    float delta;
    float negcap;

    if (!mantle_enable->current.enabled)
        return;

    delta = AngleDelta(ps->mantleState.yaw, ps->viewangles[1]);

    yawcap = mantle_view_yawcap->current.value;
    negcap = -yawcap;

    if (delta < negcap || delta > yawcap) {

        while (delta < negcap)
            delta += yawcap;
        while (delta > yawcap)
            delta -= yawcap;
    } else {
        return;
    }

    {
        float clampVal;
        if (delta > 0.0f)
            clampVal = negcap;
        else
            clampVal = yawcap;

        {
            int viewDelta = (int)(delta * 182.04444885253906f) & 0xffff;
            ps->delta_angles[1] += viewDelta;
        }

        ps->viewangles[1] = AngleNormalize360Accurate(clampVal + ps->mantleState.yaw);
    }
}

Bool Mantle_IsWeaponInactive(playerState_t *ps)
{
    MantleState *mstate;

    if (!mantle_enable->current.enabled)
        return 0;

    mstate = &ps->mantleState;

    if (!(ps->pm_flags & 4))
        return 0;

    return s_mantleTrans[mstate->transIndex].overAnimIndex != 10;
}

void Mantle_CreateAnims(MantleAnimAlloc xanimAlloc)
{
    int i;
    float rot[4];
    float delta[3];

    if (s_mantleAnims != 0)
        return;

    s_mantleAnims = (char (*)[64])(XAnimCreateAnims("PLAYER_MANTLE", 11, xanimAlloc));
    XAnimBlend( (XAnim *)(s_mantleAnims), 0, s_mantleAnimNames[0], 1, 10, 0);

    for (i = 1; i < 11; i++) {
        XAnimPrecache(s_mantleAnimNames[i], MantleXAnimPrecacheAlloc);
        XAnimCreate((struct XAnim_s *)s_mantleAnims, i, s_mantleAnimNames[i]);
    }

    for (i = 0; i < 7; i++) {
        int upAnimIdx = s_mantleTrans[i].upAnimIndex;
        int overAnimIdx = s_mantleTrans[i].overAnimIndex;

        XAnimGetAbsDelta((const struct XAnim_s *)s_mantleAnims, upAnimIdx, rot, delta, 1.0f);
        if (fabsf_local(delta[0] - 16.0f) > 1.0f)
            Com_Error(1, "Mantle anim [%s] has X translation %f, should be %f\n", s_mantleAnimNames[upAnimIdx], (double)delta[0], 16.0);
        if (fabsf_local(delta[1]) > 1.0f)
            Com_Error(1, "Mantle anim [%s] has Y translation %f, should be %f\n", s_mantleAnimNames[upAnimIdx], (double)delta[1], 0.0);
        if (fabsf_local(delta[2] - s_mantleTrans[i].height) > 1.0f)
            Com_Error(1, "Mantle anim [%s] has Z translation %f, should be %f\n", s_mantleAnimNames[upAnimIdx], (double)delta[2], (double)s_mantleTrans[i].height);

        XAnimGetAbsDelta((const struct XAnim_s *)s_mantleAnims, overAnimIdx, rot, delta, 1.0f);
        if (fabsf_local(delta[0] - 31.0f) > 1.0f)
            Com_Error(1, "Mantle anim [%s] has X translation %f, should be %f\n", s_mantleAnimNames[overAnimIdx], (double)delta[0], 31.0);
        if (fabsf_local(delta[1]) > 1.0f)
            Com_Error(1, "Mantle anim [%s] has Y translation %f, should be %f\n", s_mantleAnimNames[overAnimIdx], (double)delta[1], 0.0);
        if (fabsf_local(delta[2] + 18.0f) > 1.0f)
            Com_Error(1, "Mantle anim [%s] has Z translation %f, should be %f\n", s_mantleAnimNames[overAnimIdx], (double)delta[2], -18.0);
    }
}

static void __attribute_regparm__(3) Mantle_GetAnimDelta(MantleState *mstate, int time, float *delta)
{
    float rot[4];
    float trans[3];
    int upLen;
    int overLen = 0;

    upLen = XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[mstate->transIndex].upAnimIndex);

    if (mstate->flags & 1) {
        overLen = XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[mstate->transIndex].overAnimIndex);
    }

    if (upLen >= time) {

        float frac = (float)time / (float)upLen;
        XAnimGetAbsDelta((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[mstate->transIndex].upAnimIndex, rot, delta, frac);
    } else {

        XAnimGetAbsDelta((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[mstate->transIndex].upAnimIndex, rot, trans, 1.0f);

        {
            float overFrac = (float)(time - upLen) / (float)overLen;
            XAnimGetAbsDelta((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[mstate->transIndex].overAnimIndex, rot, delta, overFrac);
        }

        delta[0] += trans[0];
        delta[1] += trans[1];
        delta[2] += trans[2];
    }

    VectorAngleMultiply(delta, mstate->yaw);
}

void Mantle_Move(pmove_t *pm, playerState_t *ps, pml_t *pml)
{
    MantleState *mstate;
    int upLen;
    int mantleLength;
    int prevTime;
    int deltaTime;
    float trans[3];
    float prevTrans[3];
    float scale;

    if (!mantle_enable->current.enabled)
        return;

    mstate = &ps->mantleState;

    mstate->flags &= ~8;

    if (mstate->flags & 2) {
        BG_AddPredictableEventToPlayerstate(0x8d, 0, ps);
    }

    {
        int idx = mstate->transIndex;
        upLen = XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[idx].upAnimIndex);
    }

    {
        int overLen = 0;
        if (mstate->flags & 1) {
            int idx = mstate->transIndex;
            overLen = XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[idx].overAnimIndex);
        }
        mantleLength = upLen + overLen;
    }

    prevTime = mstate->timer;

    {
        int newTime = prevTime + pml->msec;
        if (newTime > mantleLength)
            newTime = mantleLength;
        mstate->timer = newTime;
    }

    deltaTime = mstate->timer - prevTime;

    Mantle_GetAnimDelta(mstate, prevTime, prevTrans);
    Mantle_GetAnimDelta(mstate, mstate->timer, trans);

    {
        int currentUpLen;
        int moveType;

        currentUpLen = XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[mstate->transIndex].upAnimIndex);
        if (mstate->flags & 1) {
            XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[mstate->transIndex].overAnimIndex);
        }

        if (currentUpLen < mstate->timer) {
            moveType = s_mantleTrans[mstate->transIndex].overAnimIndex + 20;
        } else {
            moveType = s_mantleTrans[mstate->transIndex].upAnimIndex + 20;
        }

        BG_AnimScriptAnimation(ps, AISTATE_COMBAT, (scriptAnimMoveTypes_t)moveType, 1);
    }

    trans[0] -= prevTrans[0];
    trans[1] -= prevTrans[1];
    trans[2] -= prevTrans[2];

    ps->origin[0] += trans[0];
    ps->origin[1] += trans[1];
    ps->origin[2] += trans[2];

    scale = 1.0f / ((float)deltaTime * 0.001f);
    ps->velocity[0] = trans[0] * scale;
    ps->velocity[1] = trans[1] * scale;
    ps->velocity[2] = trans[2] * scale;

    if (mantleLength == mstate->timer) {
        ps->pm_flags &= ~4;
        pm->mantleStarted = 0;

        if (mstate->flags & 1) {
            BG_AnimScriptEvent(ps, ANIM_ET_JUMP, 0, 1);
        }

        if (mstate->flags & 4) {
            BG_AddPredictableEventToPlayerstate(0x8c, 0, ps);
            ps->eFlags &= ~0x4000;
        }
    }
}

static Bool __attribute_regparm__(3) Mantle_CheckLedge(pmove_t *pm, pml_t *pml, byte *mresults_raw, float height)
{
    MantleResults *mr = (MantleResults *)mresults_raw;
    trace_t tr;
    trace_t wallTr;
    playerState_t *ps = pm->ps;
    float playerRadius = ps->maxs[0];
    float mins[3], maxs[3];
    float start[3], end[3];

    {
        const char *msg = va("Checking for ledge at %f units", (double)height);
        if (mantle_debug->current.enabled)
            Com_Printf("%s\n", msg);
    }

    mins[0] = -playerRadius;
    mins[1] = -playerRadius;
    mins[2] = 0.0f;
    maxs[0] = playerRadius;
    maxs[1] = playerRadius;
    maxs[2] = playerRadius * 2.0f;

    start[0] = mr->startPos[0];
    start[1] = mr->startPos[1];
    start[2] = mr->startPos[2];

    start[2] += height;

    end[0] = mr->dir[0] * 16.0f + start[0];
    end[1] = mr->dir[1] * 16.0f + start[1];
    end[2] = mr->dir[2] * 16.0f + start[2];

    PM_trace(pm, &tr, start, mins, maxs, end, ps->clientNum, pm->tracemask);

    if (tr.startsolid || tr.fraction < 1.0f) {

        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Ledge is too far away");
#else
            Com_Printf("%s\n", "Mantle Failed: Can't reach ledge from below");
#endif
        return 0;
    }

    start[0] = end[0];
    start[1] = end[1];
    start[2] = end[2];
    end[2] = mr->startPos[2] + 18.0f;

    PM_trace(pm, &tr, start, mins, maxs, end, ps->clientNum, pm->tracemask);

    if (tr.startsolid || tr.fraction == 1.0f) {

        if (mantle_debug->current.enabled)
            Com_Printf("%s\n", "Mantle Failed: Can't find ledge");
        return 0;
    }

    if (tr.normal[2] < 0.7f) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Ledge is too steep");
#else
            Com_Printf("%s\n", "Mantle Failed: Surface too steep");
#endif
        return 0;
    }

    mr->ledgePos[0] = end[0];
    mr->ledgePos[1] = end[1];
    mr->ledgePos[2] = start[2] + (end[2] - start[2]) * tr.fraction;

    maxs[2] = 50.0f;

    {
        PM_trace(pm, &tr, mr->ledgePos, mins, maxs, mr->ledgePos, ps->clientNum, pm->tracemask);
        if (tr.startsolid) {
            if (mantle_debug->current.enabled)
#if defined(COD2_X64)
                Com_Printf("%s\n", "Mantle Failed: Player can't fit crouched on ledge");
#else
                Com_Printf("%s\n", "Mantle Failed: No room on ledge");
#endif
            return 0;
        }
    }

    ps->mantleState.flags |= 8;
    mr->flags |= 8;

    if (mantle_debug->current.enabled)
#if defined(COD2_X64)
        Com_Printf("%s\n", "Mantle available!");
#else
        Com_Printf("%s\n", "Mantle: Found ledge");
#endif

    if (!(pm->cmd.buttons & 0x400))
        return 1;

    if (mr->flags & 1) {

        float wallMins[3], wallMaxs[3];
        float wallStart[3], wallEnd[3];

        wallMins[0] = ps->mins[0];
        wallMins[1] = ps->mins[1];
        wallMins[2] = ps->mins[2];
        wallMaxs[0] = ps->maxs[0];
        wallMaxs[1] = ps->maxs[1];
        wallMaxs[2] = 50.0f;

        wallStart[0] = mr->ledgePos[0];
        wallStart[1] = mr->ledgePos[1];
        wallStart[2] = mr->ledgePos[2];

#if defined(COD2_X64)
        wallStart[0] += mr->dir[0] * 31.0f;
        wallStart[1] += mr->dir[1] * 31.0f;
        wallStart[2] += mr->dir[2] * 31.0f;
        wallEnd[0] = wallStart[0];
        wallEnd[1] = wallStart[1];
        wallEnd[2] = wallStart[2] - 18.0f;
#else
        wallEnd[0] = mr->dir[0] * 31.0f + wallStart[0];
        wallEnd[1] = mr->dir[1] * 31.0f + wallStart[1];
        wallEnd[2] = mr->dir[2] * 31.0f + wallStart[2] - 18.0f;
#endif

        PM_trace(pm, &wallTr, wallStart, wallMins, wallMaxs, wallEnd, ps->clientNum, pm->tracemask);

        if (!wallTr.startsolid && wallTr.fraction >= 1.0f) {

            mr->endPos[0] = wallEnd[0];
            mr->endPos[1] = wallEnd[1];
            mr->endPos[2] = wallStart[2] + (wallEnd[2] - wallStart[2]) * wallTr.fraction;
        } else {

            mr->flags &= ~1;
            mr->endPos[0] = mr->ledgePos[0];
            mr->endPos[1] = mr->ledgePos[1];
            mr->endPos[2] = mr->ledgePos[2];
        }
    } else {

        mr->endPos[0] = mr->ledgePos[0];
        mr->endPos[1] = mr->ledgePos[1];
        mr->endPos[2] = mr->ledgePos[2];
    }

    if (!(ps->eFlags & 4)) {

        float *pMins = ps->mins;
        float *pMaxs = ps->maxs;

        PM_trace(pm, &tr, mr->ledgePos, pMins, pMaxs, mr->ledgePos, ps->clientNum, pm->tracemask);
        if (tr.startsolid)
            mr->flags |= 2;

        PM_trace(pm, &tr, mr->endPos, pMins, pMaxs, mr->endPos, ps->clientNum, pm->tracemask);
        if (!tr.startsolid)
            mr->flags |= 4;
    }

    {
        MantleState *mantleState = &ps->mantleState;
        float heightDiff;
        int bestTrans = 0;
        float bestDist;
        int mantleTime;
        float animDelta[3];

        mantleState->yaw = vectoyaw(mr->dir);
        mantleState->timer = 0;

        heightDiff = mr->ledgePos[2] - mr->startPos[2];
        bestDist = fabsf_local(s_mantleTrans[0].height - heightDiff);
        {
            int j;
            for (j = 1; j < 7; j++) {
                float dist = fabsf_local(s_mantleTrans[j].height - heightDiff);
                if (dist < bestDist) {
                    bestTrans = j;
                    bestDist = dist;
                }
            }
        }

        mantleState->transIndex = bestTrans;
        mantleState->flags = mr->flags;

        {
            int idx = bestTrans;
            int upAnimLen = XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[idx].upAnimIndex);
            int overAnimLen = 0;
            if (mantleState->flags & 1) {
                overAnimLen = XAnimGetLengthMsec((const struct XAnim_s *)s_mantleAnims, s_mantleTrans[idx].overAnimIndex);
            }
            mantleTime = upAnimLen + overAnimLen;
        }

        Mantle_GetAnimDelta(mantleState, mantleTime, animDelta);
        {
            ps->origin[0] = mr->endPos[0] - animDelta[0];
            ps->origin[1] = mr->endPos[1] - animDelta[1];
            ps->origin[2] = mr->endPos[2] - animDelta[2];
        }

        ps->pm_flags |= 4;
        ps->eFlags |= 0x4000;

        pm->mantleEndPos[0] = mr->endPos[0];
        pm->mantleEndPos[1] = mr->endPos[1];
        pm->mantleEndPos[2] = mr->endPos[2];
        pm->mantleDuration = mantleTime;
        pm->mantleStarted = 1;
    }

    return 1;
}

void Mantle_Check(pmove_t *pm, pml_t *pml)
{
    playerState_t *ps;
    float playerRadius;
    float mins[3], maxs[3];
    float start[3], end[3];
    float traceDir[3];
    float mantleDir[3];
#if defined(COD2_X64)
    trace_t trace;
#else
    byte trace[0x38];
#endif
    float len;
#if defined(COD2_X64)
    MantleResults mresults;
#else
    byte mresults[0x38];
#endif
    trace_t *tr;
    MantleResults *results;

    if (mantle_debug->current.enabled)
#if defined(COD2_X64)
        Com_Printf("%s\n", "====== Mantle Debug ======");
#else
        Com_Printf("%s\n", "Mantle_Check");
#endif

    if (!mantle_enable->current.enabled) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Not enabled");
#else
            Com_Printf("%s\n", "Mantle disabled");
#endif
        return;
    }

    ps = pm->ps;

    ps->mantleState.flags &= ~8;

    if (ps->pm_type > 5) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Player is dead");
#else
            Com_Printf("%s\n", "Mantle Failed: Bad movement type");
#endif
        return;
    }

    if (ps->pm_flags & 4) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Player already mantling");
#else
            Com_Printf("%s\n", "Mantle Failed: Already mantling");
#endif
        return;
    }

    if (ps->eFlags & 0xc) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Player not standing");
#else
            Com_Printf("%s\n", "Mantle Failed: Prone or going prone");
#endif
        return;
    }

    if (ps->weaponstate >= 0x11 && ps->weaponstate <= 0x16) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Player using binoculars");
#else
            Com_Printf("%s\n", "Mantle Failed: Bad weapon state");
#endif
        return;
    }

    {
        float checkRadius;
        float scale;
        float checkRange;

        playerRadius = ps->maxs[0];
        checkRadius = mantle_check_radius->current.value;

        mins[0] = -checkRadius;
        mins[1] = -checkRadius;
        mins[2] = ps->mins[2];

        maxs[0] = checkRadius;
        maxs[1] = checkRadius;
        maxs[2] = ps->maxs[2];

        scale = playerRadius - checkRadius;
        checkRange = scale + mantle_check_range->current.value;

        traceDir[0] = pml->forward[0];
        traceDir[1] = pml->forward[1];
        traceDir[2] = 0.0f;

        Vec3Normalize(traceDir);

        start[0] = ps->origin[0] + traceDir[0] * (-scale);
        start[1] = ps->origin[1] + traceDir[1] * (-scale);
        start[2] = ps->origin[2] + traceDir[2] * (-scale);

        end[0] = ps->origin[0] + traceDir[0] * checkRange;
        end[1] = ps->origin[1] + traceDir[1] * checkRange;
        end[2] = ps->origin[2] + traceDir[2] * checkRange;
    }

#if defined(COD2_X64)
    tr = &trace;
    results = &mresults;
    PM_trace(pm, tr, start, mins, maxs, end, ps->clientNum, 0x1000000);
    if (tr->allsolid || tr->startsolid) {
#else
    tr = (trace_t *)trace;
    results = (MantleResults *)mresults;

    PM_trace(pm, (trace_t *)(trace), start, mins, maxs, end, ps->clientNum, 0x1000000);

    if (tr->allsolid == 0 && tr->startsolid == 0) {
#endif
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Mantle brush is too thick");
#else
            Com_Printf("%s\n", "Mantle Failed: No wall found");
#endif
        return;
    }

    if (tr->fraction == 1.0f) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: No mantle surface found");
#else
            Com_Printf("%s\n", "Mantle Failed: Trace went full distance");
#endif
        return;
    }

    if (!(tr->surfaceFlags & 0x6000000)) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: No mantle surface with MANTLE_ON or MANTLE_OVER found");
#else
            Com_Printf("%s\n", "Mantle Failed: Surface not mantleable");
#endif
        return;
    }

    mantleDir[0] = -tr->normal[0];
    mantleDir[1] = -tr->normal[1];
    mantleDir[2] = 0.0f;

    len = Vec3Normalize(mantleDir);
    if (len < 0.0001f) {
        if (mantle_debug->current.enabled)
#if defined(COD2_X64)
            Com_Printf("%s\n", "Mantle Failed: Mantle surface has vertical normal");
#else
            Com_Printf("%s\n", "Mantle Failed: Bad wall normal");
#endif
        return;
    }

    {
        float dot = traceDir[0] * mantleDir[0] + traceDir[1] * mantleDir[1] + traceDir[2] * mantleDir[2];
        double angle = acos((double)dot) * 57.29577951308232;
        if (angle > (double)mantle_check_angle->current.value) {
            if (mantle_debug->current.enabled)
#if defined(COD2_X64)
                Com_Printf("%s\n", "Mantle Failed: Player is not facing mantle surface");
#else
                Com_Printf("%s\n", "Mantle Failed: Bad approach angle");
#endif
            return;
        }
    }

#if defined(COD2_X64)
    memset(&mresults, 0, sizeof(mresults));
#else
    memset(mresults, 0, sizeof(MantleResults));
#endif

    results->dir[0] = mantleDir[0];
    results->dir[1] = mantleDir[1];
    results->dir[2] = mantleDir[2];

    results->startPos[0] = ps->origin[0];
    results->startPos[1] = ps->origin[1];
    results->startPos[2] = ps->origin[2];

    if (tr->surfaceFlags & 0x4000000) {
        results->flags |= 1;
    }

#if defined(COD2_X64)
    if (Mantle_CheckLedge(pm, pml, (byte *)&mresults, 60.0f))
        return;
    if (Mantle_CheckLedge(pm, pml, (byte *)&mresults, 40.0f))
        return;
    Mantle_CheckLedge(pm, pml, (byte *)&mresults, 20.0f);
#else
    if (Mantle_CheckLedge(pm, pml, mresults, 60.0f))
        return;
    if (Mantle_CheckLedge(pm, pml, mresults, 40.0f))
        return;
    Mantle_CheckLedge(pm, pml, mresults, 20.0f);
#endif
}
