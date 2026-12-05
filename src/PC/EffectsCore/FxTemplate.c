#include "common_types.h"
#include "imports.h"

#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
/* Flag names/masks verified against the Mac 1.3 tables at 0x36a800/0x36a760. */
static const FxFlagEntry fxAttributeFlags[] = {
    { "depthHack", { 0x1, 0 } },
    { "setShaderTime", { 0x4, 0 } },
    { "useModel", { 0x10, 0 } },
    { "useBBox", { 0x40, 0 } },
    { "usePhysics", { 0x20, 0 } },
    { "impactKills", { 0x400, 0 } },
    { "impactFx", { 0x800, 0 } },
    { "deathFx", { 0x200, 0 } },
    { "useAlpha", { 0x80, 0 } },
    { "useRandomColors", { 0x2000, 0 } },
    { "useRandomAlpha", { 0x4000, 0 } },
    { "useRandomSize", { 0x8000, 0 } },
    { "useRandomSize2", { 0x10000, 0 } },
    { "useRandomLength", { 0x20000, 0 } },
    { "useRandomRotationDelta", { 0x40000, 0 } },
    { "useRandomVelocity", { 0x80000, 0 } },
    { "useRandomVelocity2", { 0x100000, 0 } },
    { "absoluteVel", { 0x200000, 0 } },
    { "absoluteVel2", { 0x400000, 0 } },
    { "affectedByWind", { 0x800000, 0 } },
    { "emitFx", { 0x100, 0 } },
    { "relative", { 0x2, 0 } },
    { "blocksSight", { 0x1000, 0 } },
    { "disableFarPlaneCulling", { 0x2000000, 0 } },
};
static const FxFlagEntry fxSpawnFlags[] = {
    { "org2fromTrace", { 0, 0x8 } },
    { "traceImpactFx", { 0, 0x10 } },
    { "org2isOffset", { 0, 0x20 } },
    { "cheapOrgCalc", { 0, 0x40 } },
    { "cheapOrg2Calc", { 0, 0x80 } },
    { "orgOnSphere", { 0, 0x1 } },
    { "orgOnCylinder", { 0, 0x4 } },
    { "axisFromSphere", { 0, 0x2 } },
    { "randrotaroundfwd", { 0, 0x100 } },
    { "evenDistribution", { 0, 0x200 } },
    { "frustumCull", { 0, 0x400 } },
    { "absoluteVel", { 0x200000, 0 } },
    { "absoluteAccel", { 0x400000, 0 } },
};
#else
extern const FxFlagEntry fxAttributeFlags[26];
extern const FxFlagEntry fxSpawnFlags[13];
#endif
extern Bool g_rendererExists;

extern MaterialHandle Material_RegisterHandle(const char *name, int imageTrack, int materialType);
extern void MediaHandles_Shutdown(const MediaHandles *_this);
extern void Com_Printf(const char *fmt, ...);
extern qboolean Com_ValidXModelName(const char *name);
#if COD2_APPLE_SDK && defined(DEDICATED)
extern void *Hunk_AllocInternal(int size);
extern struct XModel *XModelPrecache(const char *name, Alloc_t Alloc, Alloc_t AllocColl);
static void *FX_DedicatedModelAlloc(int size)
{
    return Hunk_AllocInternal(size);
}

struct XModel *FX_XModelPrecache(const char *name)
{
    return XModelPrecache(name, FX_DedicatedModelAlloc, FX_DedicatedModelAlloc);
}
#else
extern struct XModel *FX_XModelPrecache(const char *name);
#endif
extern float flrand(float min, float max);

extern void *Hunk_AllocateTempMemoryInternal(int size);
extern void Hunk_FreeTempMemory(void *buf);
extern const FxCurve *FxCurve_AllocAndCreateWithKeys(const float *keyArray, int dimensionCount, int keyCount);
extern void FxChannel_CreateDefault(FxChannel *createe, int dimensions, float value1, float value2);
extern void FxChannel_CreateViaMigration(const FxChannelBackwardCompatible *source, int dimensions, float lifetime, int forceUnitScale, FxChannel *target);
extern Bool GPValue_IsList(const GPValue *_this);
extern const char *GPValue_GetTopValue(const GPValue *_this);
extern void MediaHandles_AddHandle(const MediaHandles *_this, TMediaElement item);
extern void MediaHandles_AddEffect(const MediaHandles *_this, EffectTemplate *fx);
extern EffectTemplate *FX_RegisterEffect(const char *fileName);
extern int I_stricmp(const char *s1, const char *s2);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern int atoi(const char *s);
extern double atof(const char *s);

#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <strings.h>

extern int stricmp(const char *s1, const char *s2);

COD2_ASSERT_FIELD(struct FxRange, mMin, 0x00);
COD2_ASSERT_FIELD(struct FxRange, mMax, 0x04);

COD2_ASSERT_FIELD(struct PrimitiveTemplate, mName,             0x00);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mMaterialImpact,   0x20);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSpawnDelay,       0x48);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSpawnCount,       0x50);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mLife,             0x58);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSpawnRange,       0x60);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mMediaHandles,     0x68);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mImpactFxHandles,  0x70);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mDeathFxHandles,   0x78);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mEmitterFxHandles, 0x80);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mPlayFxHandles,    0x88);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mAttributeFlags,   0x90);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mNonUniformScale,  0x9c);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, useLength,         0x9d);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mMin,              0xa0);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mMax,              0xac);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mOrigin1X,         0xb8);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mOrigin1Y,         0xc0);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mOrigin1Z,         0xc8);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mOrigin2X,         0xd0);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mOrigin2Y,         0xd8);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mOrigin2Z,         0xe0);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mRadius,           0xe8);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mHeight,           0xf0);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mWindModifier,     0xf8);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mFxChannels,       0x100);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mRotation,         0x220);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mAngle1,           0x228);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mAngle2,           0x230);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mAngle3,           0x238);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mAngle1Delta,      0x240);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mAngle2Delta,      0x248);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mAngle3Delta,      0x250);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mGravity,          0x258);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mDensity,          0x260);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mVariance,         0x268);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mTexCoordS,        0x270);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mTexCoordT,        0x278);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mElasticity,       0x280);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSequenceStartFrameMode,  0x288);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSequenceFixedFrameValue, 0x28c);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSequencePlayRateMode,    0x290);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSequenceFixedFpsValue,   0x294);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSequenceLoopMode,        0x298);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, mSequenceLoopTimes,       0x29c);
COD2_ASSERT_FIELD(struct PrimitiveTemplate, spawnFrustumCullRadius,   0x2a0);

COD2_ASSERT_FIELD(struct FxChannelBackwardCompatible, start,        0x00);
COD2_ASSERT_FIELD(struct FxChannelBackwardCompatible, end,          0x18);
COD2_ASSERT_FIELD(struct FxChannelBackwardCompatible, parm,         0x30);
COD2_ASSERT_FIELD(struct FxChannelBackwardCompatible, flags,        0x38);
COD2_ASSERT_FIELD(struct FxChannelBackwardCompatible, containsData, 0x3c);
COD2_ASSERT_SIZE (struct FxChannelBackwardCompatible, 0x40);
#if defined(COD2_X64)
_Static_assert(sizeof(BackCompatibleParameters) == 0x600, "FX compatibility scratch size");
#if __SIZEOF_POINTER__ == 8
_Static_assert(sizeof(PrimitiveTemplate) == 0x330, "FX native template size");
_Static_assert(sizeof(FxChannel) == 16, "FX native channel stride");
#endif
#endif

void FxRange_SetRange(const FxRange *_this, float min, float max);
void PrimitiveTemplate_Shutdown(const PrimitiveTemplate *_this);
float FxRange_GetValPct(const FxRange *_this, float percent);
Bool PrimitiveTemplate_ParseGroupFlags(const PrimitiveTemplate *_this, const char *val, int *groupFlags);
void FX_Print(const char *msg, ...);
MaterialHandle FX_RegisterMaterial(const char *material);
struct XModel *FX_ModelRegister(const char *name);
float FxRange_GetVal(const FxRange *_this);
void PrimitiveTemplate_Init(const PrimitiveTemplate *_this);
void PrimitiveTemplate_ParseChannelCurve(const PrimitiveTemplate *_this, GPValue *pairs, FxChannelId channel);
Bool PrimitiveTemplate_ParseImpactFxStrings(const PrimitiveTemplate *_this, GPValue *grp);
Bool PrimitiveTemplate_ParseDeathFxStrings(const PrimitiveTemplate *_this, GPValue *grp);
Bool PrimitiveTemplate_ParseEmitterFxStrings(const PrimitiveTemplate *_this, GPValue *grp);
Bool PrimitiveTemplate_ParsePlayFxStrings(const PrimitiveTemplate *_this, GPValue *grp);
void PrimitiveTemplate_ParseChannelRgbCurve(const PrimitiveTemplate *_this, GPValue *pairs, FxChannelId channel);
void PrimitiveTemplate_CreateBackCompatibleRotationDeltaCurve(const PrimitiveTemplate *_this, float initialValue, float keyScale, float lifetime, int channelId, float graphScale);
Bool PrimitiveTemplate_ParseMaterials(const PrimitiveTemplate *_this, GPValue *grp);
Bool PrimitiveTemplate_ParseFlags(const PrimitiveTemplate *_this, const char *line, const FxFlagEntry *flagEntries, int flagEntryCount);
Bool PrimitiveTemplate_ParseModels(const PrimitiveTemplate *_this, GPValue *grp);
Bool PrimitiveTemplate_ParseRotationDelta(const PrimitiveTemplate *_this, const char *val);
Bool PrimitiveTemplate_ParseChannel(const PrimitiveTemplate *_this, BackCompatibleParameters *backCompatibleParameters, GPGroup *grp, FxChannelId channelId, const PrimitiveTemplate *_this_4, const char *val, const PrimitiveTemplate *_this_6, const char *val_7, const PrimitiveTemplate *_this_8, const char *val_9, const PrimitiveTemplate *_this_10, const char *val_11);
Bool PrimitiveTemplate_ParseVelocity(const PrimitiveTemplate *_this, const char *val);
Bool PrimitiveTemplate_ParseAcceleration(const PrimitiveTemplate *_this, const char *val);
Bool PrimitiveTemplate_ParsePrimitiveInternal(const PrimitiveTemplate *_this, BackCompatibleParameters *backCompatibleParameters, GPGroup *grp);
Bool PrimitiveTemplate_ParsePrimitive(const PrimitiveTemplate *_this, GPGroup *grp);

#define GPV_STRING(v) ((v)->name)
#define GPV_NEXT(v) ((GPValue *)(v)->next)
#define GPV_LIST(v) ((v)->valueList)

#define GPG_PAIRS(g) ((g)->pairList)
#define GPG_SUBGROUPS(g) ((GPValue *)(g)->subGroupList)

static int ParseFloatRange(const char *val, float *outMin, float *outMax)
{
    float a, b;
    int n = sscanf(val, "%f %f", &a, &b);
#if defined(COD2_X64)
    if (n <= 0)
#else
    if (n == 0)
#endif
        return 0;
    if (n == 1)
        b = a;
    *outMin = a;
    *outMax = b;
    return 1;
}

Bool PrimitiveTemplate_ParsePrimitive(const PrimitiveTemplate *_this, GPGroup *grp)
{
    BackCompatibleParameters *backCompatibleParameters;
    Bool result;

    backCompatibleParameters = (BackCompatibleParameters *)Hunk_AllocateTempMemoryInternal(0x600);
    result = PrimitiveTemplate_ParsePrimitiveInternal(_this, backCompatibleParameters, grp);
    Hunk_FreeTempMemory(backCompatibleParameters);
    return result;
}

static inline __attribute__((always_inline)) int ParseVec3Range(const char *val, float *minV, float *maxV)
{
    int n = sscanf(val, "%f %f %f   %f %f %f",
                   &minV[0], &minV[1], &minV[2],
                   &maxV[0], &maxV[1], &maxV[2]);
    if (n <= 2 || n == 4 || n == 5)
        return 0;
    if (n == 3) {
        maxV[0] = minV[0];
        maxV[1] = minV[1];
        maxV[2] = minV[2];
    }
    return n;
}

static inline __attribute__((always_inline)) void EnsureMinMax(float *a, float *b)
{
    if (*a > *b) {
        float t = *a;
        *a = *b;
        *b = t;
    }
}

#if defined(COD2_X64)
static inline __attribute__((always_inline)) float AbsCeil(float val)
{
    /* cvttss2si returns INT_MIN for unordered/out-of-range input; x86 negation
     * leaves that sentinel unchanged rather than overflowing a C signed int. */
    int iv = val >= -2147483648.0f && val < 2147483648.0f ? (int)val : INT32_MIN;
    if (iv < 0 && iv != INT32_MIN)
        iv = -iv;
    return (float)iv;
}
#else
static inline __attribute__((always_inline)) float AbsCeil(float val)
{
    int iv = (int)val;
    if (iv <= -1) {
        iv = -iv;
    }
    return (float)iv;
}

#endif

#if COD2_APPLE_SDK
#define FX_PARSE_CHANNEL_OFFSET(offset) offsetof(PrimitiveTemplate, mFxChannels[((offset) - 0x100) / 0xc])
#else
#define FX_PARSE_CHANNEL_OFFSET(offset) offset
#endif

static inline __attribute__((always_inline)) void CreateTwoKeyCurve(byte *_this, int channelOffset, float initialValue, float maxRange)
{
    float keys[4];
    keys[0] = 0.0f;
    if (maxRange != 0.0f) {
        keys[1] = initialValue / maxRange;
    } else {
        keys[1] = 0.0f;
    }
    keys[2] = 1.0f;
    keys[3] = keys[1];

    const FxCurve *curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 2);
#if COD2_APPLE_SDK
    FxChannel *channel = (FxChannel *)(_this + channelOffset);
    channel->curve = curve;
    channel->scaleRange.mMin = maxRange;
    channel->scaleRange.mMax = maxRange;
#else
    *(const FxCurve **)(_this + channelOffset) = curve;
    *(float *)(_this + channelOffset + 4) = maxRange;
    *(float *)(_this + channelOffset + 8) = maxRange;
#endif
}

static inline __attribute__((always_inline)) void CreateAccelCurve(byte *_this, int channelOffset, float initialValue, float maxScale, float maxRange)
{
    float keys[4];
    float scale = maxScale * 0.001f;
    float range = maxRange * scale;
    keys[0] = 0.0f;
    keys[1] = 0.0f;
    keys[2] = 1.0f;
    keys[3] = initialValue * scale;
    if (maxRange != 0.0f) {
        keys[3] = keys[3] / maxRange;
    } else {
        keys[3] = 0.0f;
    }

    const FxCurve *curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 2);
#if COD2_APPLE_SDK
    FxChannel *channel = (FxChannel *)(_this + channelOffset);
    channel->curve = curve;
    channel->scaleRange.mMin = range;
    channel->scaleRange.mMax = range;
#else
    *(const FxCurve **)(_this + channelOffset) = curve;
    *(float *)(_this + channelOffset + 4) = range;
    *(float *)(_this + channelOffset + 8) = range;
#endif
}

static inline __attribute__((always_inline)) void CreateAccelCurveUnit(byte *_this, int channelOffset, float initialValue, float maxScale, float maxRange)
{
    float keys[4];
    float scale = maxScale * 0.001f;
    keys[0] = 0.0f;
    keys[1] = 0.0f;
    keys[2] = 1.0f;
    keys[3] = initialValue * scale;
    if (maxRange != 0.0f) {
        keys[3] = keys[3] / maxRange;
    } else {
        keys[3] = 0.0f;
    }

    const FxCurve *curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 2);
#if COD2_APPLE_SDK
    FxChannel *channel = (FxChannel *)(_this + channelOffset);
    channel->curve = curve;
    channel->scaleRange.mMin = 1.0f;
    channel->scaleRange.mMax = 1.0f;
#else
    *(const FxCurve **)(_this + channelOffset) = curve;
    *(float *)(_this + channelOffset + 4) = 1.0f;
    *(float *)(_this + channelOffset + 8) = 1.0f;
#endif
}

void FxRange_SetRange(const FxRange *_this, float min, float max)
{
    FxRange *r = (FxRange *)_this;
    r->mMin = min;
    r->mMax = max;
}

void PrimitiveTemplate_Shutdown(const PrimitiveTemplate *_this)
{
    PrimitiveTemplate *pt = (PrimitiveTemplate *)_this;
    MediaHandles_Shutdown(&pt->mMediaHandles);
    MediaHandles_Shutdown(&pt->mImpactFxHandles);
    MediaHandles_Shutdown(&pt->mDeathFxHandles);
    MediaHandles_Shutdown(&pt->mEmitterFxHandles);
    MediaHandles_Shutdown(&pt->mPlayFxHandles);
}

float FxRange_GetValPct(const FxRange *_this, float percent)
{
    float base = _this->mMin;
    float range = _this->mMax - base;
    return base + range * percent;
}

Bool PrimitiveTemplate_ParseGroupFlags(const PrimitiveTemplate *_this, const char *val, int *groupFlags)
{
    char flags_buf[0x80] = { 0 };   /* was C99 designated init { [0x60] = '0' } (VC7.1 rejects) */
    int count;
    int i;
    Bool result = 1;

    flags_buf[0x60] = '0';
    (void)_this;
    count = sscanf(val, "%s %s %s %s", flags_buf, flags_buf + 0x20, flags_buf + 0x40, flags_buf + 0x60);

    *groupFlags = 0;

    for (i = 0; i + 1 <= count; i++) {
        const char *tok = &flags_buf[i << 5];

        if (stricmp(tok, "linear") == 0)
            *groupFlags |= 1;
        else if (stricmp(tok, "nonlinear") == 0)
            *groupFlags |= 4;
        else if (stricmp(tok, "wave") == 0)
            *groupFlags |= 8;
        else if (stricmp(tok, "random") == 0)
            *groupFlags |= 2;
        else if (stricmp(tok, "clamp") == 0)
            *groupFlags |= 0xc;
        else
            result = 0;

        if (i + 1 == 4)
            return result;
    }

    return 1;
}

void FX_Print(const char *msg, ...)
{
    char text[1024];
    va_list argptr;

    va_start(argptr, msg);
    vsnprintf(text, 0x400, msg, argptr);
    va_end(argptr);

    Com_Printf(text);
}

#if !COD2_APPLE_SDK || !defined(DEDICATED)
MaterialHandle FX_RegisterMaterial(const char *material)
{
    return Material_RegisterHandle(material, 3, 6);
}
#endif

struct XModel *FX_ModelRegister(const char *name)
{
    if (!Com_ValidXModelName(name)) {
        return NULL;
    }

    return FX_XModelPrecache(name + 7);
}

Bool PrimitiveTemplate_ParseMaterials(const PrimitiveTemplate *_this, GPValue *grp)
{
    GPValue *p;
    const char *str;
    TMediaElement media;

#if !COD2_APPLE_SDK || !defined(DEDICATED)
    if (!g_rendererExists)
        return 1;
#endif

    if (GPValue_IsList(grp)) {
        for (p = GPV_LIST(grp); p; p = GPV_NEXT(p)) {
#if COD2_APPLE_SDK && defined(DEDICATED)
            if (!GPV_STRING(p) || !*GPV_STRING(p))
                return 0;
#else
            media.material = Material_RegisterHandle(GPV_STRING(p), 3, 6);
            #if COD2_APPLE_SDK
            MediaHandles_AddHandle(&((PrimitiveTemplate *)_this)->mMediaHandles, media);
#else
            MediaHandles_AddHandle((MediaHandles *)((byte *)_this + 0x68), media);
#endif
#endif
        }
        return 1;
    }

    str = GPValue_GetTopValue(grp);
    if (!str) {
        FX_Print("PrimitiveTemplate::ParseMaterials called with an empty list!\n");
        return 0;
    }
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    media.material = Material_RegisterHandle(str, 3, 6);
#if COD2_APPLE_SDK
    MediaHandles_AddHandle(&((PrimitiveTemplate *)_this)->mMediaHandles, media);
#else
    MediaHandles_AddHandle((MediaHandles *)((byte *)_this + 0x68), media);
#endif
#endif
    return 1;
}

Bool PrimitiveTemplate_ParseModels(const PrimitiveTemplate *_this, GPValue *grp)
{
    PrimitiveTemplate *thisPtr = (PrimitiveTemplate *)_this;
    GPValue *p;
    const char *str;
    struct XModel *model;
    TMediaElement media;

    if (GPValue_IsList(grp)) {
        for (p = GPV_LIST(grp); p; p = GPV_NEXT(p)) {
            str = GPV_STRING(p);
            if (!Com_ValidXModelName(str)) {
                FX_Print("PrimitiveTemplate::ParseModels, could not register model '%s'\n", str);
                return 0;
            }
            model = FX_XModelPrecache(str + 7);
            if (!model) {
                FX_Print("PrimitiveTemplate::ParseModels, could not register model '%s'\n", str);
                return 0;
            }
            media.model = model;
            MediaHandles_AddHandle(&thisPtr->mMediaHandles, media);
        }
        return 1;
    }

    str = GPValue_GetTopValue(grp);
    if (!str) {
        FX_Print("PrimitiveTemplate::ParseModels called with an empty list!\n");
        return 0;
    }
    if (!Com_ValidXModelName(str)) {
        FX_Print("PrimitiveTemplate::ParseModels, could not register model '%s'\n", str);
        return 0;
    }
    model = FX_XModelPrecache(str + 7);
    if (!model) {
        FX_Print("PrimitiveTemplate::ParseModels, could not register model '%s'\n", str);
        return 0;
    }
    media.model = model;
    MediaHandles_AddHandle(&thisPtr->mMediaHandles, media);
    return 1;
}

Bool PrimitiveTemplate_ParseImpactFxStrings(const PrimitiveTemplate *_this, GPValue *grp)
{
    PrimitiveTemplate *thisPtr = (PrimitiveTemplate *)_this;
    GPValue *p;
    const char *str;
    EffectTemplate *fx;

    if (GPValue_IsList(grp)) {
        for (p = GPV_LIST(grp); p; p = GPV_NEXT(p)) {
            fx = FX_RegisterEffect(GPV_STRING(p));
            if (!fx) {
                FX_Print("FxTemplate: Impact effect file not found.\n");
                return 0;
            }
            MediaHandles_AddEffect(&thisPtr->mImpactFxHandles, fx);
        }
        thisPtr->mAttributeFlags |= 0x820;
        return 1;
    }

    str = GPValue_GetTopValue(grp);
    if (!str) {
        FX_Print("PrimitiveTemplate::ParseImpactFxStrings called with an empty list!\n");
        return 0;
    }
    fx = FX_RegisterEffect(str);
    if (!fx) {
        FX_Print("FxTemplate: Impact effect file not found.\n");
        return 0;
    }
    MediaHandles_AddEffect(&thisPtr->mImpactFxHandles, fx);
    thisPtr->mAttributeFlags |= 0x820;
    return 1;
}

Bool PrimitiveTemplate_ParseDeathFxStrings(const PrimitiveTemplate *_this, GPValue *grp)
{
    PrimitiveTemplate *thisPtr = (PrimitiveTemplate *)_this;
    GPValue *p;
    const char *str;
    EffectTemplate *fx;

    if (GPValue_IsList(grp)) {
        for (p = GPV_LIST(grp); p; p = GPV_NEXT(p)) {
            fx = FX_RegisterEffect(GPV_STRING(p));
            if (!fx) {
                FX_Print("FxTemplate: Death effect file not found.\n");
                return 0;
            }
            MediaHandles_AddEffect(&thisPtr->mDeathFxHandles, fx);
        }
        thisPtr->mAttributeFlags |= 0x200;
        return 1;
    }

    str = GPValue_GetTopValue(grp);
    if (!str) {
        FX_Print("PrimitiveTemplate::ParseDeathFxStrings called with an empty list!\n");
        return 0;
    }
    fx = FX_RegisterEffect(str);
    if (!fx) {
        FX_Print("FxTemplate: Death effect file not found.\n");
        return 0;
    }
    MediaHandles_AddEffect(&thisPtr->mDeathFxHandles, fx);
    thisPtr->mAttributeFlags |= 0x200;
    return 1;
}

Bool PrimitiveTemplate_ParseEmitterFxStrings(const PrimitiveTemplate *_this, GPValue *grp)
{
    PrimitiveTemplate *thisPtr = (PrimitiveTemplate *)_this;
    GPValue *p;
    const char *str;
    EffectTemplate *fx;

    if (GPValue_IsList(grp)) {
        for (p = GPV_LIST(grp); p; p = GPV_NEXT(p)) {
            fx = FX_RegisterEffect(GPV_STRING(p));
            if (!fx) {
                FX_Print("FxTemplate: Emitter effect file not found.\n");
                return 0;
            }
            MediaHandles_AddEffect(&thisPtr->mEmitterFxHandles, fx);
        }
        thisPtr->mAttributeFlags |= 0x100;
        return 1;
    }

    str = GPValue_GetTopValue(grp);
    if (!str) {
        FX_Print("PrimitiveTemplate::ParseEmitterFxStrings called with an empty list!\n");
        return 0;
    }
    fx = FX_RegisterEffect(str);
    if (!fx) {
        FX_Print("FxTemplate: Emitter effect file not found.\n");
        return 0;
    }
    MediaHandles_AddEffect(&thisPtr->mEmitterFxHandles, fx);
    thisPtr->mAttributeFlags |= 0x100;
    return 1;
}

Bool PrimitiveTemplate_ParsePlayFxStrings(const PrimitiveTemplate *_this, GPValue *grp)
{
    PrimitiveTemplate *thisPtr = (PrimitiveTemplate *)_this;
    GPValue *p;
    const char *str;
    EffectTemplate *fx;

    if (GPValue_IsList(grp)) {
        for (p = GPV_LIST(grp); p; p = GPV_NEXT(p)) {
            fx = FX_RegisterEffect(GPV_STRING(p));
            if (!fx) {
                FX_Print("FxTemplate: Effect file not found.\n");
                return 0;
            }
            MediaHandles_AddEffect(&thisPtr->mPlayFxHandles, fx);
        }
        return 1;
    }

    str = GPValue_GetTopValue(grp);
    if (!str) {
        FX_Print("PrimitiveTemplate::ParsePlayFxStrings called with an empty list!\n");
        return 0;
    }
    fx = FX_RegisterEffect(str);
    if (!fx) {
        FX_Print("FxTemplate: Effect file not found.\n");
        return 0;
    }
    MediaHandles_AddEffect(&thisPtr->mPlayFxHandles, fx);
    return 1;
}

float FxRange_GetVal(const FxRange *_this)
{
    float base = _this->mMin;
    float amplitude = _this->mMax;

    if (base == amplitude) {
        return base;
    }

    return flrand(base, amplitude);
}

void PrimitiveTemplate_Init(const PrimitiveTemplate *_this)
{
    PrimitiveTemplate *t = (PrimitiveTemplate *)_this;

    t->mLife.mMin = 1.0f;
    t->mLife.mMax = 1.0f;
    t->mSpawnCount.mMin = 1.0f;
    t->mSpawnCount.mMax = 1.0f;
    t->mRadius.mMin = 1.0f;
    t->mRadius.mMax = 1.0f;
    t->mHeight.mMin = 1.0f;
    t->mHeight.mMax = 1.0f;

    byte *tb = (byte *)t;
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[0].curve, 3, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[1].curve, 3, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[2].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[3].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[4].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[5].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[6].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[7].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[8].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[9].curve, 1, 1.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[10].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[11].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[12].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[13].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[14].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[15].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[16].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[17].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[18].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[19].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[20].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[21].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[22].curve, 1, 0.0f, 0.0f);
    FxChannel_CreateDefault((FxChannel *)&((PrimitiveTemplate *)tb)->mFxChannels[23].curve, 1, 0.0f, 0.0f);

    t->mTexCoordS.mMin = 1.0f;
    t->mTexCoordS.mMax = 1.0f;
    t->mTexCoordT.mMin = 1.0f;
    t->mTexCoordT.mMax = 1.0f;
    t->mVariance.mMin = 1.0f;
    t->mVariance.mMax = 1.0f;
    t->mDensity.mMin = 10.0f;
    t->mDensity.mMax = 10.0f;

    t->mSequenceStartFrameMode = (StartFrameMode)(0);
    t->mSequenceFixedFrameValue = 1;
    t->mSequencePlayRateMode = (PlayRateMode)(0);
    t->mSequenceFixedFpsValue = 1.0f;
    t->mSequenceLoopMode = (LoopMode)(0);
    t->mSequenceLoopTimes = 1;
    t->spawnFrustumCullRadius = 0.0f;
}

#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
static void PrimitiveTemplate_ParseCurve(const PrimitiveTemplate *_this, GPValue *pairs, FxChannelId channel, int dimensions)
{
    GPValue *list = GPV_LIST(pairs);
    int count = 0;
    for (GPValue *p = list; p; p = GPV_NEXT(p))
        ++count;
    if (count == 0)
        return;
    int stride = dimensions + 1;
    float *keys = Hunk_AllocateTempMemoryInternal(count * stride * sizeof(*keys));
    /* Retail ignores sscanf's result. Define its otherwise unwritten slots. */
    memset(keys, 0, count * stride * sizeof(*keys));
    float *key = keys;
    for (GPValue *p = list; p; p = GPV_NEXT(p), key += stride) {
        if (dimensions == 3)
            sscanf(GPV_STRING(p), "%f %f %f %f", key, key + 1, key + 2, key + 3);
        else
            sscanf(GPV_STRING(p), "%f %f", key, key + 1);
    }
    ((PrimitiveTemplate *)_this)->mFxChannels[channel].curve =
        FxCurve_AllocAndCreateWithKeys(keys, dimensions, count);
    Hunk_FreeTempMemory(keys);
}

void PrimitiveTemplate_ParseChannelCurve(const PrimitiveTemplate *_this, GPValue *pairs, FxChannelId channel)
{
    PrimitiveTemplate_ParseCurve(_this, pairs, channel, 1);
}

void PrimitiveTemplate_ParseChannelRgbCurve(const PrimitiveTemplate *_this, GPValue *pairs, FxChannelId channel)
{
    PrimitiveTemplate_ParseCurve(_this, pairs, channel, 3);
}
#else
void PrimitiveTemplate_ParseChannelCurve(const PrimitiveTemplate *_this, GPValue *pairs, FxChannelId channel)
{
    byte *thisPtr = (byte *)_this;
    GPValue *list;
    int keyCount;
    float *keys;

    list = GPV_LIST(pairs);

    keyCount = 0;
    if (list) {
        GPValue *p = list;
        while (p) {
            keyCount++;
            p = GPV_NEXT(p);
        }
    }

#if defined(COD2_X64)
    int dimensions = (channel == FXCHAN_COLOR || channel == FXCHAN_COLOR_RAND) ? 3 : 1;
    int keySize = dimensions + 1;
    keys = (float *)Hunk_AllocateTempMemoryInternal(keyCount * keySize * sizeof(*keys));
#else
    keys = (float *)Hunk_AllocateTempMemoryInternal(keyCount * 8);
#endif

    if (list) {
        float *cur = keys;
        GPValue *p = list;
        keyCount = 0;
        do {
#if defined(COD2_X64)
            if (dimensions == 3)
                sscanf(GPV_STRING(p), "%f %f %f %f", &cur[0], &cur[1], &cur[2], &cur[3]);
            else
                sscanf(GPV_STRING(p), "%f %f", &cur[0], &cur[1]);
#else
            sscanf(GPV_STRING(p), "%f %f", &cur[0], &cur[1]);
#endif
            keyCount++;
            p = GPV_NEXT(p);
#if defined(COD2_X64)
            cur += keySize;
#else
            cur += 2;
#endif
        } while (p);
    } else {
        keyCount = 0;
    }

#if defined(COD2_X64)
    ((PrimitiveTemplate *)thisPtr)->mFxChannels[channel].curve =
        FxCurve_AllocAndCreateWithKeys(keys, dimensions, keyCount);
#else
#if COD2_APPLE_SDK
    ((PrimitiveTemplate *)thisPtr)->mFxChannels[channel].curve =
        FxCurve_AllocAndCreateWithKeys(keys, 1, keyCount);
#else
    int channelOffset = channel * 3;
    *(const FxCurve **)(((char *)thisPtr + offsetof(PrimitiveTemplate, mFxChannels[0].curve)) + channelOffset * 4) =
        FxCurve_AllocAndCreateWithKeys(keys, 1, keyCount);
#endif
#endif

    Hunk_FreeTempMemory(keys);
}
#endif

#if defined(COD2_X64)
void PrimitiveTemplate_CreateBackCompatibleRotationDeltaCurve(const PrimitiveTemplate *_this, float initialValue, float keyScale, float lifetime, int channelId, float graphScale)
{
    float keys[40];
    float timeStep = (lifetime / 20.0f) * 0.00065f;
    float endT = timeStep - 1.0f;
    float negT = 0.0f - timeStep;
    float factor = 1.0f;
    if (0.0f > negT)
        factor = 0.0f > endT ? 1.0f - timeStep : 0.0f;
    for (int i = 0; i < 20; ++i) {
        keys[i * 2] = (float)i / 19.0f;
        if (i == 0)
            keys[1] = keyScale == 0.0f ? initialValue : initialValue / keyScale;
        else if (0.0f > negT)
            keys[i * 2 + 1] = factor * keys[(i - 1) * 2 + 1];
        else
            keys[i * 2 + 1] = keys[(i - 1) * 2 + 1];
    }
    FxChannel *channel = &((PrimitiveTemplate *)_this)->mFxChannels[channelId];
    channel->curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 20);
    channel->scaleRange.mMin = graphScale;
    channel->scaleRange.mMax = graphScale;
}
#else
void PrimitiveTemplate_CreateBackCompatibleRotationDeltaCurve(const PrimitiveTemplate *_this, float initialValue, float keyScale, float lifetime, int channelId, float graphScale)
{
    byte *thisPtr = (byte *)_this;
    float keys[40];
    int i;

    float timeStep = lifetime / 20.0f * 0.00065f;
    float oneF = 1.0f;
    float endT = timeStep - oneF;
    float negT = -timeStep;

    for (i = 0; i < 20; i++) {
        keys[i * 2] = (float)i / 19.0f;

        if (i == 0) {
            if (keyScale == 0.0f) {

                keys[1] = initialValue;
            } else {
                keys[1] = initialValue / keyScale;
            }
        } else {

            if (keyScale == 0.0f) {

                keys[i * 2 + 1] = keys[(i - 1) * 2 + 1];
            } else if (negT < 0.0f && endT < 0.0f) {

                float factor = oneF - timeStep;
                keys[i * 2 + 1] = keys[(i - 1) * 2 + 1] * factor;
            } else if (negT < 0.0f) {

                keys[i * 2 + 1] = keys[(i - 1) * 2 + 1] * negT;
            } else if (endT < 0.0f) {

                keys[i * 2 + 1] = keys[(i - 1) * 2 + 1];
            } else {

                keys[i * 2 + 1] = keys[(i - 1) * 2 + 1];
            }
        }
    }

#if COD2_APPLE_SDK
    FxChannel *channel = &((PrimitiveTemplate *)thisPtr)->mFxChannels[channelId];
    channel->curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 20);
    channel->scaleRange.mMin = graphScale;
    channel->scaleRange.mMax = graphScale;
#else
    int chanOff = channelId * 3 * 4;
    *(const FxCurve **)(((char *)thisPtr + offsetof(PrimitiveTemplate, mFxChannels[0].curve)) + chanOff) =
        FxCurve_AllocAndCreateWithKeys(keys, 1, 20);

    *(unsigned int *)(((char *)thisPtr + offsetof(PrimitiveTemplate, mFxChannels[0].curve)) + chanOff + 4) = *(unsigned int *)&graphScale;
    *(unsigned int *)(((char *)thisPtr + offsetof(PrimitiveTemplate, mFxChannels[0].curve)) + chanOff + 8) = *(unsigned int *)&graphScale;
#endif
}
#endif

Bool PrimitiveTemplate_ParseFlags(const PrimitiveTemplate *_this, const char *line, const FxFlagEntry *flagEntries, int flagEntryCount)
{
    byte *thisPtr = (byte *)_this;
    int lineLen;
    char *flag;
    int parsedLength;
    int flagLength;
    int entryIndex;

    lineLen = strlen(line);
    if (lineLen == 0)
        return 0;

    flag = (char *)Hunk_AllocateTempMemoryInternal(lineLen + 1);

    parsedLength = 0;
    while (parsedLength < lineLen) {

        if (sscanf(line + parsedLength, "%s", flag) != 1) {
            Hunk_FreeTempMemory(flag);
            return 0;
        }

        flagLength = strlen(flag);

        int found = 0;
        for (entryIndex = 0; entryIndex < flagEntryCount; entryIndex++) {
            if (stricmp(flagEntries[entryIndex].flag, flag) == 0) {
                ((PrimitiveTemplate *)thisPtr)->mAttributeFlags |= flagEntries[entryIndex].masks[0];
                ((PrimitiveTemplate *)thisPtr)->mSpawnFlags |= flagEntries[entryIndex].masks[1];
                found = 1;
                break;
            }
        }

        if (!found) {
            Hunk_FreeTempMemory(flag);
            return 0;
        }

        parsedLength += flagLength + 1;
    }

    Hunk_FreeTempMemory(flag);
    return 1;
}

Bool PrimitiveTemplate_ParseRotationDelta(const PrimitiveTemplate *_this, const char *val)
{
    PrimitiveTemplate *thisPtr = (PrimitiveTemplate *)_this;
    float minVal, maxVal;

    int n = sscanf(val, "%f %f", &minVal, &maxVal);
#if defined(COD2_X64)
    if (n <= 0)
#else
    if (n == 0)
#endif
        return 0;
    if (n == 1)
        maxVal = minVal;

    EnsureMinMax(&minVal, &maxVal);

    float absMin = AbsCeil(minVal);
    float keyScaleVal = absMin;
    if (keyScaleVal < maxVal)
        keyScaleVal = maxVal;
    keyScaleVal = keyScaleVal + keyScaleVal;

    float lifetime = thisPtr->mLife.mMin;
    PrimitiveTemplate_CreateBackCompatibleRotationDeltaCurve(_this, minVal, keyScaleVal, lifetime, 0xa, keyScaleVal);

    if (minVal != maxVal) {
        thisPtr->mAttributeFlags |= 0x40000;
        float lifetime2 = thisPtr->mLife.mMax;
        PrimitiveTemplate_CreateBackCompatibleRotationDeltaCurve(_this, maxVal, keyScaleVal, lifetime2, 0xb, 1.0f);
    }

    return 1;
}

#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
Bool PrimitiveTemplate_ParseVelocity(const PrimitiveTemplate *_this, const char *val)
{
    float lo[3], hi[3], bounds[3];
    if (!ParseVec3Range(val, lo, hi))
        return 0;
    for (int i = 0; i < 3; ++i) {
        EnsureMinMax(lo + i, hi + i);
        float absolute = AbsCeil(lo[i]);
        bounds[i] = hi[i] > absolute ? hi[i] : absolute;
        bounds[i] += bounds[i];
    }
    float scale = !(bounds[0] - bounds[1] < 0.0f) ? bounds[0] : bounds[1];
    scale = !(scale - bounds[2] < 0.0f) ? scale : bounds[2];
    PrimitiveTemplate *pt = (PrimitiveTemplate *)_this;
    for (int i = 0; i < 3; ++i) {
        float value = scale != 0.0f ? lo[i] / scale : 0.0f;
        float keys[4] = {0.0f, value, 1.0f, value};
        FxChannel *channel = &pt->mFxChannels[FXCHAN_VELOCITY_X + i];
        channel->curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 2);
        channel->scaleRange.mMin = scale;
        channel->scaleRange.mMax = scale;
    }
    if (lo[0] != hi[0] || lo[1] != hi[1] || lo[2] != hi[2]) {
        pt->mAttributeFlags |= 0x80000;
        for (int i = 0; i < 3; ++i) {
            float value = scale != 0.0f ? hi[i] / scale : 0.0f;
            float keys[4] = {0.0f, value, 1.0f, value};
            FxChannel *channel = &pt->mFxChannels[FXCHAN_VELOCITY_X_RAND + i];
            channel->curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 2);
            channel->scaleRange.mMin = 1.0f;
            channel->scaleRange.mMax = 1.0f;
        }
    }
    return 1;
}
#else
Bool PrimitiveTemplate_ParseVelocity(const PrimitiveTemplate *_this, const char *val)
{
    byte *thisPtr = (byte *)_this;
    float minV[3], maxV[3];

    int n = ParseVec3Range(val, minV, maxV);
    if (!n)
        return 0;

    EnsureMinMax(&minV[0], &maxV[0]);
    EnsureMinMax(&minV[1], &maxV[1]);
    EnsureMinMax(&minV[2], &maxV[2]);

    float maxX = AbsCeil(minV[0]);
    if (maxX < maxV[0])
        maxX = maxV[0];
    float maxY = AbsCeil(minV[1]);
    if (maxY < maxV[1])
        maxY = maxV[1];
    float maxZ = AbsCeil(minV[2]);
    if (maxZ < maxV[2])
        maxZ = maxV[2];
    maxX *= 2.0f;
    maxY *= 2.0f;
    maxZ *= 2.0f;

    float totalMax;

    if (maxX - maxY >= 0.0f)
        totalMax = maxX;
    else
        totalMax = maxY;

    if (totalMax - maxZ >= 0.0f)
        ;
    else
        totalMax = maxZ;

    CreateTwoKeyCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x190), minV[0], totalMax);

    CreateTwoKeyCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x19c), minV[1], totalMax);

    CreateTwoKeyCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1a8), minV[2], totalMax);

    int allEqual = 1;
    if (minV[0] != maxV[0] || minV[1] != maxV[1] || minV[2] != maxV[2])
        allEqual = 0;

    if (!allEqual) {

        ((PrimitiveTemplate *)thisPtr)->mAttributeFlags |= 0x80000;

        CreateTwoKeyCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1b4), maxV[0], 1.0f);

        CreateTwoKeyCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1c0), maxV[1], 1.0f);

        CreateTwoKeyCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1cc), maxV[2], 1.0f);
    }

    return 1;
}
#endif

#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
Bool PrimitiveTemplate_ParseAcceleration(const PrimitiveTemplate *_this, const char *val)
{
    float lo[3], hi[3], bounds[3];
    if (!ParseVec3Range(val, lo, hi))
        return 0;
    for (int i = 0; i < 3; ++i) {
        EnsureMinMax(lo + i, hi + i);
        float absolute = AbsCeil(lo[i]);
        bounds[i] = hi[i] > absolute ? hi[i] : absolute;
        bounds[i] += bounds[i];
    }
    PrimitiveTemplate *pt = (PrimitiveTemplate *)_this;
    float scale = !(bounds[0] - bounds[1] < 0.0f) ? bounds[0] : bounds[1];
    scale = !(scale - bounds[2] < 0.0f) ? scale : bounds[2];
    float life = pt->mLife.mMax;
    scale = scale * (life * 0.001f);
    for (int i = 0; i < 3; ++i) {
        float value = (life * lo[i]) * 0.001f;
        value = scale != 0.0f ? value / scale : 0.0f;
        float keys[4] = {0.0f, 0.0f, 1.0f, value};
        FxChannel *channel = &pt->mFxChannels[FXCHAN_VELOCITY2_X + i];
        channel->curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 2);
        channel->scaleRange.mMin = scale;
        channel->scaleRange.mMax = scale;
    }
    if (lo[0] != hi[0] || lo[1] != hi[1] || lo[2] != hi[2]) {
        pt->mAttributeFlags |= 0x100000;
        for (int i = 0; i < 3; ++i) {
            float value = (hi[i] * life) * 0.001f;
            value = scale != 0.0f ? value / scale : 0.0f;
            float keys[4] = {0.0f, 0.0f, 1.0f, value};
            FxChannel *channel = &pt->mFxChannels[FXCHAN_VELOCITY2_X_RAND + i];
            channel->curve = FxCurve_AllocAndCreateWithKeys(keys, 1, 2);
            channel->scaleRange.mMin = 1.0f;
            channel->scaleRange.mMax = 1.0f;
        }
    }
    return 1;
}
#else
Bool PrimitiveTemplate_ParseAcceleration(const PrimitiveTemplate *_this, const char *val)
{
    byte *thisPtr = (byte *)_this;
    float minV[3], maxV[3];
    float maxX, maxY, maxZ, totalMax;
    float lifeMax;
    int n;
    int allEqual;

    n = ParseVec3Range(val, minV, maxV);
    if (!n)
        return 0;

    EnsureMinMax(&minV[0], &maxV[0]);
    EnsureMinMax(&minV[1], &maxV[1]);
    EnsureMinMax(&minV[2], &maxV[2]);

    maxX = AbsCeil(minV[0]);
    if (maxX < maxV[0])
        maxX = maxV[0];
    maxY = AbsCeil(minV[1]);
    if (maxY < maxV[1])
        maxY = maxV[1];
    maxZ = AbsCeil(minV[2]);
    if (maxZ < maxV[2])
        maxZ = maxV[2];
    maxX *= 2.0f;
    maxY *= 2.0f;
    maxZ *= 2.0f;

    totalMax = maxX;
    if (totalMax < maxY)
        totalMax = maxY;
    if (totalMax < maxZ)
        totalMax = maxZ;

    lifeMax = ((PrimitiveTemplate *)thisPtr)->mLife.mMax;

    CreateAccelCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1d8), minV[0], lifeMax, totalMax);
    CreateAccelCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1e4), minV[1], lifeMax, totalMax);
    CreateAccelCurve(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1f0), minV[2], lifeMax, totalMax);

    allEqual = (minV[0] == maxV[0] && minV[1] == maxV[1] && minV[2] == maxV[2]);
    if (!allEqual) {
        ((PrimitiveTemplate *)thisPtr)->mAttributeFlags |= 0x100000;
        CreateAccelCurveUnit(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x1fc), maxV[0], lifeMax, totalMax);
        CreateAccelCurveUnit(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x208), maxV[1], lifeMax, totalMax);
        CreateAccelCurveUnit(thisPtr, FX_PARSE_CHANNEL_OFFSET(0x214), maxV[2], lifeMax, totalMax);
    }

    return 1;
}
#endif

static int PrimitiveTemplate_ChannelDimensions(FxChannelId channelId)
{
    if (channelId == FXCHAN_COLOR || channelId == FXCHAN_COLOR_RAND)
        return 3;
    return 1;
}

static Bool PrimitiveTemplate_ParseChannelRanges(const char *val, int dimensions, FxRange *ranges)
{
    float minV[3], maxV[3];
    float minVal, maxVal;
    int i;

    if (!val)
        return 0;

    if (dimensions == 3) {
        if (!ParseVec3Range(val, minV, maxV))
            return 0;
        for (i = 0; i < 3; i++) {
            EnsureMinMax(&minV[i], &maxV[i]);
            ranges[i].mMin = minV[i];
            ranges[i].mMax = maxV[i];
        }
        return 1;
    }

    if (!ParseFloatRange(val, &minVal, &maxVal))
        return 0;
    EnsureMinMax(&minVal, &maxVal);
    ranges[0].mMin = minVal;
    ranges[0].mMax = maxVal;
    return 1;
}

static void PrimitiveTemplate_CopyChannelRanges(FxRange *dst, const FxRange *src, int dimensions)
{
    int i;

    for (i = 0; i < dimensions; i++)
        dst[i] = src[i];
}

static void PrimitiveTemplate_ParseChannelFlags(FxChannelBackwardCompatible *channel, const char *val)
{
    char token[64];
    int offset;

    if (!val)
        return;

    offset = 0;
    while (sscanf(val + offset, "%63s", token) == 1) {
        int len = strlen(token);

        if (stricmp(token, "random") == 0 || stricmp(token, "rand") == 0)
            channel->flags |= 2;
        else if (stricmp(token, "delay") == 0 || stricmp(token, "fadein") == 0)
            channel->flags = (channel->flags & ~0xc) | 4;
        else if (stricmp(token, "wave") == 0 || stricmp(token, "cos") == 0 || stricmp(token, "cosine") == 0)
            channel->flags = (channel->flags & ~0xc) | 8;
        else if (stricmp(token, "fadeout") == 0)
            channel->flags = (channel->flags & ~0xc) | 0xc;

        offset += len;
        while (val[offset] == ' ' || val[offset] == '\t')
            offset++;
        if (!val[offset])
            break;
    }
}

#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
Bool PrimitiveTemplate_ParseChannel(const PrimitiveTemplate *_this, BackCompatibleParameters *backCompatibleParameters, GPGroup *grp, FxChannelId channelId, const PrimitiveTemplate *_this_4, const char *val, const PrimitiveTemplate *_this_6, const char *val_7, const PrimitiveTemplate *_this_8, const char *val_9, const PrimitiveTemplate *_this_10, const char *val_11)
{
    (void)_this_4; (void)val; (void)_this_6; (void)val_7;
    (void)_this_8; (void)val_9; (void)_this_10; (void)val_11;
    FxChannelBackwardCompatible *channel = &backCompatibleParameters->fxChannels[channelId];
    for (GPValue *pair = GPG_PAIRS(grp); pair; pair = GPV_NEXT(pair)) {
        const char *key = GPV_STRING(pair);
        const char *value = GPValue_GetTopValue(pair);
        if (stricmp(key, "curve") == 0) {
            if ((unsigned int)channelId <= 1)
                PrimitiveTemplate_ParseChannelRgbCurve(_this, pair, channelId);
            else
                PrimitiveTemplate_ParseChannelCurve(_this, pair, channelId);
        } else if (stricmp(key, "scale") == 0) {
            float lo, hi;
            if (ParseFloatRange(value, &lo, &hi)) {
                ((PrimitiveTemplate *)_this)->mFxChannels[channelId].scaleRange.mMin = lo;
                ((PrimitiveTemplate *)_this)->mFxChannels[channelId].scaleRange.mMax = hi;
            }
        } else if (stricmp(key, "start") == 0 || stricmp(key, "end") == 0) {
            FxRange *ranges = stricmp(key, "start") == 0 ? channel->start : channel->end;
            if ((unsigned int)channelId <= 1) {
                float lo[3], hi[3];
                if (!ParseVec3Range(value, lo, hi))
                    continue;
                for (int i = 0; i < 3; ++i) {
                    ranges[i].mMin = lo[i];
                    ranges[i].mMax = hi[i];
                }
            } else {
                float lo, hi;
                if (!ParseFloatRange(value, &lo, &hi))
                    continue;
                EnsureMinMax(&lo, &hi);
                ranges[0].mMin = lo;
                ranges[0].mMax = hi;
            }
            channel->containsData = 1;
        } else if (stricmp(key, "parm") == 0 || stricmp(key, "parms") == 0) {
            float lo, hi;
            if (ParseFloatRange(value, &lo, &hi)) {
                channel->parm.mMin = lo;
                channel->parm.mMax = hi;
                channel->containsData = 1;
            }
        } else if (stricmp(key, "flags") == 0 || stricmp(key, "flag") == 0) {
            int flags;
            if (PrimitiveTemplate_ParseGroupFlags(_this, value, &flags)) {
                channel->flags |= flags;
                channel->containsData = 1;
            }
        } else {
            FX_Print("Unknown key parsing a channel: %s\n", key);
        }
    }
    return 1;
}
#else
Bool PrimitiveTemplate_ParseChannel(const PrimitiveTemplate *_this, BackCompatibleParameters *backCompatibleParameters, GPGroup *grp, FxChannelId channelId, const PrimitiveTemplate *_this_4, const char *val, const PrimitiveTemplate *_this_6, const char *val_7, const PrimitiveTemplate *_this_8, const char *val_9, const PrimitiveTemplate *_this_10, const char *val_11)
{
    FxChannelBackwardCompatible *channel;
    GPValue *first;
    GPValue *pair;
    int dimensions;
    Bool parsed;

    (void)_this_4;
    (void)val;
    (void)_this_6;
    (void)val_7;
    (void)_this_8;
    (void)val_9;
    (void)_this_10;
    (void)val_11;

    if (!backCompatibleParameters || !grp || channelId < 0 || channelId >= FXCHAN_COUNT)
        return 0;

    channel = &backCompatibleParameters->fxChannels[channelId];
    dimensions = PrimitiveTemplate_ChannelDimensions(channelId);
    first = GPG_PAIRS(grp);
    if (!first)
        return 0;

    if (!GPV_LIST(first)) {
        if (!PrimitiveTemplate_ParseChannelRanges(GPV_STRING(first), dimensions, channel->start))
            return 0;
        PrimitiveTemplate_CopyChannelRanges(channel->end, channel->start, dimensions);
        channel->flags |= 1;
        channel->containsData = 1;
        return 1;
    }

    parsed = 0;
    for (pair = first; pair; pair = GPV_NEXT(pair)) {
        const char *key = GPV_STRING(pair);
        const char *topValue = GPValue_GetTopValue(pair);

        if (!key)
            continue;

        if (stricmp(key, "start") == 0 || stricmp(key, "begin") == 0) {
            if (!PrimitiveTemplate_ParseChannelRanges(topValue, dimensions, channel->start))
                return 0;
            channel->flags |= 1;
            channel->containsData = 1;
            parsed = 1;
        } else if (stricmp(key, "end") == 0) {
            if (!PrimitiveTemplate_ParseChannelRanges(topValue, dimensions, channel->end))
                return 0;
            channel->flags |= 1;
            channel->containsData = 1;
            parsed = 1;
        } else if (stricmp(key, "value") == 0) {
            if (!PrimitiveTemplate_ParseChannelRanges(topValue, dimensions, channel->start))
                return 0;
            PrimitiveTemplate_CopyChannelRanges(channel->end, channel->start, dimensions);
            channel->flags |= 1;
            channel->containsData = 1;
            parsed = 1;
        } else if (stricmp(key, "parm") == 0 || stricmp(key, "param") == 0 || stricmp(key, "delay") == 0) {
            if (!PrimitiveTemplate_ParseChannelRanges(topValue, 1, &channel->parm))
                return 0;
            parsed = 1;
        } else if (stricmp(key, "flags") == 0 || stricmp(key, "flag") == 0) {
            PrimitiveTemplate_ParseChannelFlags(channel, topValue);
            parsed = 1;
#if defined(COD2_X64)
        } else if (stricmp(key, "scale") == 0) {
            float minVal, maxVal;
            if (ParseFloatRange(topValue, &minVal, &maxVal)) {
                FxChannel *target = &((PrimitiveTemplate *)_this)->mFxChannels[channelId];
                target->scaleRange.mMin = minVal;
                target->scaleRange.mMax = maxVal;
                parsed = 1;
            }
#endif
        } else if (stricmp(key, "curve") == 0 || stricmp(key, "graph") == 0) {
            PrimitiveTemplate_ParseChannelCurve(_this, pair, channelId);
            parsed = 1;
        }
    }

    return parsed;
}
#endif

#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
static int PrimitiveTemplate_ChannelForName(const char *name)
{
    static const char *const names[FXCHAN_COUNT] = {
        "rgb", "rgbRand", "alpha", "alphaRand", "size", "sizeRand",
        "size2", "size2Rand", "length", "lengthRand", "rotationDelta", "rotationDeltaRand",
        "velocityX", "velocityY", "velocityZ", "velocityXRand", "velocityYRand", "velocityZRand",
        "velocity2X", "velocity2Y", "velocity2Z", "velocity2XRand", "velocity2YRand", "velocity2ZRand"
    };
    for (int i = 0; i < FXCHAN_COUNT; ++i)
        if (stricmp(name, names[i]) == 0)
            return i;
    if (stricmp(name, "rgb2") == 0) return FXCHAN_COLOR_RAND;
    if (stricmp(name, "width") == 0) return FXCHAN_SIZE;
    if (stricmp(name, "width2") == 0) return FXCHAN_SIZE2;
    if (stricmp(name, "height") == 0) return FXCHAN_LENGTH;
    return -1;
}

Bool PrimitiveTemplate_ParsePrimitiveInternal(const PrimitiveTemplate *_this, BackCompatibleParameters *backCompatibleParameters, GPGroup *grp)
{
    PrimitiveTemplate *pt = (PrimitiveTemplate *)_this;
    const char *key = NULL;
    memset(backCompatibleParameters, 0, sizeof(*backCompatibleParameters));
    for (int i = 0; i < FXCHAN_COUNT; ++i) {
        FxChannelBackwardCompatible *bc = &backCompatibleParameters->fxChannels[i];
        for (int d = 0; d < 3; ++d) {
            bc->start[d].mMin = bc->start[d].mMax = 1.0f;
            bc->end[d].mMin = bc->end[d].mMax = 1.0f;
        }
        bc->parm.mMin = bc->parm.mMax = 1.0f;
    }
    for (GPValue *pair = GPG_PAIRS(grp); pair; pair = GPV_NEXT(pair)) {
        key = GPV_STRING(pair);
        const char *value = GPValue_GetTopValue(pair);
        FxRange *range = NULL;
        if (stricmp(key, "count") == 0) range = &pt->mSpawnCount;
        else if (stricmp(key, "shaders") == 0 || stricmp(key, "shader") == 0) {
            if (!PrimitiveTemplate_ParseMaterials(_this, pair)) goto error_key;
        } else if (stricmp(key, "models") == 0 || stricmp(key, "model") == 0) {
            if (!PrimitiveTemplate_ParseModels(_this, pair)) goto error_key;
        } else if (stricmp(key, "impactfx") == 0) {
            if (!PrimitiveTemplate_ParseImpactFxStrings(_this, pair)) goto error_key;
        } else if (stricmp(key, "deathfx") == 0) {
            if (!PrimitiveTemplate_ParseDeathFxStrings(_this, pair)) goto error_key;
        } else if (stricmp(key, "emitfx") == 0) {
            if (!PrimitiveTemplate_ParseEmitterFxStrings(_this, pair)) goto error_key;
        } else if (stricmp(key, "playfx") == 0) {
            if (!PrimitiveTemplate_ParsePlayFxStrings(_this, pair)) goto error_key;
        } else if (stricmp(key, "life") == 0) range = &pt->mLife;
        else if (stricmp(key, "cullrange") == 0) pt->mSpawnRange.mMax = (float)atof(value);
        else if (stricmp(key, "spawnRange") == 0) {
            float lo, hi;
            if (!ParseFloatRange(value, &lo, &hi) || lo > hi) goto error_key;
            pt->mSpawnRange.mMin = lo;
            pt->mSpawnRange.mMax = hi;
        } else if (stricmp(key, "delay") == 0) range = &pt->mSpawnDelay;
        else if (stricmp(key, "bounce") == 0 || stricmp(key, "intensity") == 0) {
            float lo, hi;
            if (!ParseFloatRange(value, &lo, &hi) || lo > hi || lo < 0.0f || lo > 1.0f || hi < 0.0f || hi > 1.0f)
                goto error_key;
            pt->mElasticity.mMin = lo;
            pt->mElasticity.mMax = hi;
            pt->mAttributeFlags |= 0x20;
        } else if (stricmp(key, "min") == 0 || stricmp(key, "max") == 0) {
            float vector[3];
            /* Mac aliases the two triples: a six-value input keeps the last. */
            int n = sscanf(value, "%f %f %f   %f %f %f", vector, vector + 1, vector + 2, vector, vector + 1, vector + 2);
            if (n <= 2 || n == 4 || n == 5) goto error_key;
            memcpy(stricmp(key, "min") == 0 ? pt->mMin : pt->mMax, vector, sizeof(vector));
            pt->mAttributeFlags |= 0x60;
        } else if (stricmp(key, "angle") == 0 || stricmp(key, "angles") == 0 || stricmp(key, "angleDelta") == 0 ||
                   stricmp(key, "origin") == 0 || stricmp(key, "origin2") == 0) {
            float lo[3], hi[3];
            if (!ParseVec3Range(value, lo, hi)) goto error_key;
            FxRange *ranges[3];
            if (stricmp(key, "angle") == 0 || stricmp(key, "angles") == 0) {
                ranges[0] = &pt->mAngle1; ranges[1] = &pt->mAngle2; ranges[2] = &pt->mAngle3;
            } else if (stricmp(key, "angleDelta") == 0) {
                ranges[0] = &pt->mAngle1Delta; ranges[1] = &pt->mAngle2Delta; ranges[2] = &pt->mAngle3Delta;
            } else if (stricmp(key, "origin") == 0) {
                ranges[0] = &pt->mOrigin1X; ranges[1] = &pt->mOrigin1Y; ranges[2] = &pt->mOrigin1Z;
            } else {
                ranges[0] = &pt->mOrigin2X; ranges[1] = &pt->mOrigin2Y; ranges[2] = &pt->mOrigin2Z;
            }
            for (int i = 0; i < 3; ++i) {
                ranges[i]->mMin = lo[i];
                ranges[i]->mMax = hi[i];
            }
        } else if (stricmp(key, "velocity") == 0 || stricmp(key, "vel") == 0) {
            if (!PrimitiveTemplate_ParseVelocity(_this, value)) goto error_key;
        } else if (stricmp(key, "acceleration") == 0 || stricmp(key, "accel") == 0) {
            if (!PrimitiveTemplate_ParseAcceleration(_this, value)) goto error_key;
        } else if (stricmp(key, "gravity") == 0) range = &pt->mGravity;
        else if (stricmp(key, "density") == 0) range = &pt->mDensity;
        else if (stricmp(key, "variance") == 0) range = &pt->mVariance;
        else if (stricmp(key, "radius") == 0) range = &pt->mRadius;
        else if (stricmp(key, "height") == 0) range = &pt->mHeight;
        else if (stricmp(key, "wind") == 0) range = &pt->mWindModifier;
        else if (stricmp(key, "rotation") == 0) range = &pt->mRotation;
        else if (I_stricmp(key, "rotationDelta") == 0) {
            if (!PrimitiveTemplate_ParseRotationDelta(_this, value)) goto error_key;
        } else if (stricmp(key, "flags") == 0 || stricmp(key, "flag") == 0) {
            if (!PrimitiveTemplate_ParseFlags(_this, value, fxAttributeFlags, sizeof(fxAttributeFlags) / sizeof(fxAttributeFlags[0]))) goto error_key;
        } else if (stricmp(key, "spawnFlags") == 0 || stricmp(key, "spawnFlag") == 0) {
            if (!PrimitiveTemplate_ParseFlags(_this, value, fxSpawnFlags, sizeof(fxSpawnFlags) / sizeof(fxSpawnFlags[0]))) goto error_key;
        } else if (stricmp(key, "nonUniformScale") == 0) pt->mNonUniformScale = atoi(value) != 0;
        else if (stricmp(key, "useLength") == 0) pt->useLength = atoi(value) != 0;
        else if (stricmp(key, "name") == 0) {
            if (!value) goto error_key;
            I_strncpyz(pt->mName, value, sizeof(pt->mName));
        } else if (stricmp(key, "shaderImpact") == 0) I_strncpyz(pt->mMaterialImpact, value, sizeof(pt->mMaterialImpact));
        else if (stricmp(key, "sequenceStartFrameMode") == 0) {
            int n = atoi(value);
            if ((unsigned int)n > 2) goto error_key;
            pt->mSequenceStartFrameMode = (StartFrameMode)n;
        } else if (stricmp(key, "sequenceFixedFrameValue") == 0) {
            pt->mSequenceFixedFrameValue = atoi(value);
            if (pt->mSequenceFixedFrameValue <= 0) goto error_key;
        } else if (stricmp(key, "sequencePlayRateMode") == 0) {
            int n = atoi(value);
            if ((unsigned int)n > 1) goto error_key;
            pt->mSequencePlayRateMode = (PlayRateMode)n;
        } else if (stricmp(key, "sequenceFixedFpsValue") == 0) {
            pt->mSequenceFixedFpsValue = (float)atof(value);
            if (pt->mSequenceFixedFpsValue < 0.0f) goto error_key;
        } else if (stricmp(key, "sequenceLoopMode") == 0) {
            int n = atoi(value);
            if ((unsigned int)n > 1) goto error_key;
            pt->mSequenceLoopMode = (LoopMode)n;
        } else if (stricmp(key, "sequenceLoopTimes") == 0) {
            pt->mSequenceLoopTimes = atoi(value);
            if (pt->mSequenceLoopTimes < 0) goto error_key;
        } else if (stricmp(key, "spawnFrustumCullRadius") == 0) {
            float n = (float)atof(value);
            if (n < 0.0f) goto error_key;
            pt->spawnFrustumCullRadius = n;
        } else {
            FX_Print("Unknown key parsing an effect primitive: %s\n", key);
            return 0;
        }
        if (range && !ParseFloatRange(value, &range->mMin, &range->mMax))
            goto error_key;
    }
    if (pt->mMin[0] > pt->mMax[0] || pt->mMin[1] > pt->mMax[1] || pt->mMin[2] > pt->mMax[2]) {
        FX_Print("^1FX bounding box mins / maxs invalid for effect '%s'\n", _this);
        return 0;
    }
    if (pt->mMax[0] - pt->mMin[0] > pt->mMax[2] - pt->mMin[2] ||
        pt->mMax[1] - pt->mMin[1] > pt->mMax[2] - pt->mMin[2]) {
        FX_Print("^1FX bounding box width or depth is larger than height for effect '%s'\n", _this);
        return 0;
    }
    for (GPGroup *group = grp->subGroupList; group; group = (GPGroup *)group->nextUnsorted) {
        key = group->name;
        int channel = PrimitiveTemplate_ChannelForName(key);
        if (channel < 0) {
            FX_Print("Unknown group key parsing a particle: %s\n", key);
            return 0;
        }
        if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, group, (FxChannelId)channel,
                                            NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL))
            goto error_key;
    }
    for (int i = 0; i < FXCHAN_COUNT; ++i) {
        FxChannelBackwardCompatible *bc = &backCompatibleParameters->fxChannels[i];
        if (bc->containsData) {
            float lifetime = pt->mLife.mMin + (pt->mLife.mMax - pt->mLife.mMin) * 0.5f;
            FxChannel_CreateViaMigration(bc, i == FXCHAN_COLOR ? 3 : 1, lifetime, i == FXCHAN_ALPHA, &pt->mFxChannels[i]);
        }
    }
    return 1;
error_key:
    FX_Print("^1FX Error while parsing key '%s'\n", key);
    return 0;
}
#else
Bool PrimitiveTemplate_ParsePrimitiveInternal(const PrimitiveTemplate *_this, BackCompatibleParameters *backCompatibleParameters, GPGroup *grp)
{
    byte *thisPtr = (byte *)_this;
    PrimitiveTemplate *pt = (PrimitiveTemplate *)_this;
    GPValue *pairs;
    const char *key;
    const char *val;
    float minVal, maxVal;
    float minV[3], maxV[3];
    int n;

    pairs = GPG_PAIRS(grp);

    memset(backCompatibleParameters, 0, 0x600);
    {
        int channelId;
        byte *bcp = (byte *)backCompatibleParameters;
        for (channelId = 0; channelId < 24; channelId++) {
            byte *chan = bcp + channelId * 0x40;
            int d;
            for (d = 0; d < 3; d++) {

                *(float *)(chan + d * 8 + 0x00) = 1.0f;
                *(float *)(chan + d * 8 + 0x04) = 1.0f;

                *(float *)(chan + 0x18 + d * 8 + 0x00) = 1.0f;
                *(float *)(chan + 0x18 + d * 8 + 0x04) = 1.0f;

                *(float *)(chan + 0x30) = 1.0f;
                *(float *)(chan + 0x34) = 1.0f;
            }
        }
    }

    while (pairs) {
        key = GPV_STRING(pairs);
        val = GPValue_GetTopValue(pairs);

        if (stricmp(key, "count") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;
            pt->mSpawnCount.mMin = minVal;
            pt->mSpawnCount.mMax = maxVal;
        }

        else if (stricmp(key, "shaders") == 0 || stricmp(key, "shader") == 0) {
            if (!PrimitiveTemplate_ParseMaterials(_this, pairs))
                goto error_key;
        }

        else if (stricmp(key, "models") == 0 || stricmp(key, "model") == 0) {
            if (!PrimitiveTemplate_ParseModels(_this, pairs))
                goto error_key;
        }

        else if (stricmp(key, "impactfx") == 0) {
            if (!PrimitiveTemplate_ParseImpactFxStrings(_this, pairs))
                goto error_key;
        }

        else if (stricmp(key, "deathfx") == 0) {
            if (!PrimitiveTemplate_ParseDeathFxStrings(_this, pairs))
                goto error_key;
        }

        else if (stricmp(key, "emitfx") == 0) {
            if (!PrimitiveTemplate_ParseEmitterFxStrings(_this, pairs))
                goto error_key;
        }

        else if (stricmp(key, "playfx") == 0) {
            if (!PrimitiveTemplate_ParsePlayFxStrings(_this, pairs))
                goto error_key;
        }

        else if (stricmp(key, "life") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;

            pt->mLife.mMin = maxVal;
            pt->mLife.mMax = minVal;
        }

        else if (stricmp(key, "cullrange") == 0) {
            pt->mSpawnRange.mMax = (float)atof(val);
        }

        else if (stricmp(key, "spawnRange") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;
            if (minVal > maxVal)
                goto error_key;
            pt->mSpawnRange.mMin = minVal;
            pt->mSpawnRange.mMax = maxVal;
        }

        else if (stricmp(key, "delay") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;

            pt->mSpawnDelay.mMin = maxVal;
            pt->mSpawnDelay.mMax = minVal;
        }

        else if (stricmp(key, "bounce") == 0 || stricmp(key, "intensity") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;
            if (minVal > maxVal)
                goto error_key;
            if (minVal < 0.0f)
                goto error_key;
            if (minVal > 1.0f)
                goto error_key;
            if (0.0f > maxVal)
                goto error_key;
            if (maxVal > 1.0f)
                goto error_key;
            pt->mElasticity.mMin = minVal;
            pt->mElasticity.mMax = maxVal;
            pt->mAttributeFlags |= 0x20;
        }

        else if (stricmp(key, "min") == 0) {
            n = sscanf(val, "%f %f %f   %f %f %f",
                       &minV[0], &minV[1], &minV[2],
                       &maxV[0], &maxV[1], &maxV[2]);
            if (n <= 2 || n == 4 || n == 5)
                goto error_key;
            pt->mMin[0] = minV[0];
            pt->mMin[1] = minV[1];
            pt->mMin[2] = minV[2];
            pt->mAttributeFlags |= 0x60;
        }

        else if (stricmp(key, "max") == 0) {
            n = sscanf(val, "%f %f %f   %f %f %f",
                       &maxV[0], &maxV[1], &maxV[2],
                       &minV[0], &minV[1], &minV[2]);
            if (n <= 2 || n == 4 || n == 5)
                goto error_key;
            pt->mMax[0] = maxV[0];
            pt->mMax[1] = maxV[1];
            pt->mMax[2] = maxV[2];
            pt->mAttributeFlags |= 0x60;
        }

        else if (stricmp(key, "angle") == 0 || stricmp(key, "angles") == 0) {
            n = ParseVec3Range(val, minV, maxV);
            if (!n)
                goto error_key;

            pt->mAngle1.mMin = maxV[0];
            pt->mAngle1.mMax = minV[0];
            pt->mAngle2.mMin = maxV[1];
            pt->mAngle2.mMax = minV[1];
            pt->mAngle3.mMin = maxV[2];
            pt->mAngle3.mMax = minV[2];
        }

        else if (stricmp(key, "angleDelta") == 0) {
            n = ParseVec3Range(val, minV, maxV);
            if (!n)
                goto error_key;
            pt->mAngle1Delta.mMin = minV[0];
            pt->mAngle1Delta.mMax = maxV[0];
            pt->mAngle2Delta.mMin = minV[1];
            pt->mAngle2Delta.mMax = maxV[1];
            pt->mAngle3Delta.mMin = minV[2];
            pt->mAngle3Delta.mMax = maxV[2];
        }

        else if (stricmp(key, "velocity") == 0 || stricmp(key, "vel") == 0) {
            if (!PrimitiveTemplate_ParseVelocity(_this, val))
                goto error_key;
        }

        else if (stricmp(key, "acceleration") == 0 || stricmp(key, "accel") == 0) {
            if (!PrimitiveTemplate_ParseAcceleration(_this, val))
                goto error_key;
        }

        else if (stricmp(key, "gravity") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;
            pt->mGravity.mMin = minVal;
            pt->mGravity.mMax = maxVal;
        }

        else if (stricmp(key, "density") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;

            pt->mDensity.mMin = maxVal;
            pt->mDensity.mMax = minVal;
        }

        else if (stricmp(key, "variance") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;

            pt->mVariance.mMin = maxVal;
            pt->mVariance.mMax = minVal;
        }

        else if (stricmp(key, "origin") == 0) {
            n = ParseVec3Range(val, minV, maxV);
            if (!n)
                goto error_key;
            pt->mOrigin1X.mMin = minV[0];
            pt->mOrigin1X.mMax = maxV[0];
            pt->mOrigin1Y.mMin = minV[1];
            pt->mOrigin1Y.mMax = maxV[1];
            pt->mOrigin1Z.mMin = minV[2];
            pt->mOrigin1Z.mMax = maxV[2];
        }

        else if (stricmp(key, "origin2") == 0) {
            n = ParseVec3Range(val, minV, maxV);
            if (!n)
                goto error_key;

            pt->mOrigin2X.mMin = maxV[0];
            pt->mOrigin2X.mMax = minV[0];
            pt->mOrigin2Y.mMin = maxV[1];
            pt->mOrigin2Y.mMax = minV[1];
            pt->mOrigin2Z.mMin = maxV[2];
            pt->mOrigin2Z.mMax = minV[2];
        }

        else if (stricmp(key, "radius") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;
            pt->mRadius.mMin = minVal;
            pt->mRadius.mMax = maxVal;
        }

        else if (stricmp(key, "height") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;

            pt->mHeight.mMin = maxVal;
            pt->mHeight.mMax = minVal;
        }

        else if (stricmp(key, "wind") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;
            pt->mWindModifier.mMin = minVal;
            pt->mWindModifier.mMax = maxVal;
        }

        else if (stricmp(key, "rotation") == 0) {
            if (!ParseFloatRange(val, &minVal, &maxVal))
                goto error_key;
            pt->mRotation.mMin = minVal;
            pt->mRotation.mMax = maxVal;
        }

        else if (I_stricmp(key, "rotationDelta") == 0) {
            if (!PrimitiveTemplate_ParseRotationDelta(_this, val))
                goto error_key;
        }

        else if (stricmp(key, "flags") == 0 || stricmp(key, "flag") == 0) {
#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
            if (!PrimitiveTemplate_ParseFlags(_this, val, fxAttributeFlags, sizeof(fxAttributeFlags) / sizeof(fxAttributeFlags[0])))
#else
            if (!PrimitiveTemplate_ParseFlags(_this, val, fxAttributeFlags, 26))
#endif
                goto error_key;
        }

        else if (stricmp(key, "spawnFlags") == 0 || stricmp(key, "spawnFlag") == 0) {
            if (!PrimitiveTemplate_ParseFlags(_this, val, fxSpawnFlags, 13))
                goto error_key;
        }

        else if (stricmp(key, "nonUniformScale") == 0) {
            pt->mNonUniformScale = (atoi(val) != 0);
        }

        else if (stricmp(key, "useLength") == 0) {
            pt->useLength = (atoi(val) != 0);
        }

        else if (stricmp(key, "name") == 0) {
            if (!val)
                goto error_key;
            I_strncpyz(pt->mName, val, 0x20);
        }

        else if (stricmp(key, "shaderImpact") == 0) {
            I_strncpyz(pt->mMaterialImpact, val, 0x20);
        }

        else if (stricmp(key, "sequenceStartFrameMode") == 0) {
            n = atoi(val);
            if ((unsigned int)n > 2)
                goto error_key;
            pt->mSequenceStartFrameMode = (StartFrameMode)(n);
        }

        else if (stricmp(key, "sequenceFixedFrameValue") == 0) {
            n = atoi(val);
            pt->mSequenceFixedFrameValue = n;
            if (n <= 0)
                goto error_key;
        }

        else if (stricmp(key, "sequencePlayRateMode") == 0) {
            n = atoi(val);
            if ((unsigned int)n > 1)
                goto error_key;
            pt->mSequencePlayRateMode = (PlayRateMode)(n);
        }

        else if (stricmp(key, "sequenceFixedFpsValue") == 0) {
            float fpsVal = (float)atof(val);
            pt->mSequenceFixedFpsValue = fpsVal;
            if (fpsVal < 0.0f)
                goto error_key;
        }

        else if (stricmp(key, "sequenceLoopMode") == 0) {
            n = atoi(val);
            if ((unsigned int)n > 1)
                goto error_key;
            pt->mSequenceLoopMode = (LoopMode)(n);
        }

        else if (stricmp(key, "sequenceLoopTimes") == 0) {
            n = atoi(val);
            pt->mSequenceLoopTimes = n;
            if (n < 0)
                goto error_key;
        }

        else if (stricmp(key, "spawnFrustumCullRadius") == 0) {
            float radius = (float)atof(val);
            pt->spawnFrustumCullRadius = radius;
            if (radius < 0.0f)
                goto error_key;
        }

        else if (stricmp(key, "rgb") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(0), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "rgb2") == 0 || stricmp(key, "rgbRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(1), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "alpha") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(2), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "alphaRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(3), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "size") == 0 || stricmp(key, "width") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(4), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "sizeRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(5), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "size2") == 0 || stricmp(key, "width2") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(6), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "size2Rand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(7), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "length") == 0 || stricmp(key, "height") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(8), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "lengthRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(9), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "rotationDelta") == 0) {

            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(10), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "rotationDeltaRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(11), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocityX") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(12), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocityY") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(13), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocityZ") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(14), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocityXRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(15), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocityYRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(16), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocityZRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(17), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocity2X") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(18), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocity2Y") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(19), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocity2Z") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(20), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocity2XRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(21), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocity2YRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(22), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else if (stricmp(key, "velocity2ZRand") == 0) {
            if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)pairs, (FxChannelId)(23), 0, 0, 0, 0, 0, 0, 0, 0))
                goto check_key_error;
        } else {
            FX_Print("Unknown key parsing an effect primitive: %s\n", key);
            return 0;
        }

        pairs = GPV_NEXT(pairs);
        continue;

    check_key_error:
        if (key) {
            FX_Print("^1FX Error while parsing key '%s'\n", key);
            return 0;
        }

        goto post_parse;
    error_key:
        if (key) {
            FX_Print("^1FX Error while parsing key '%s'\n", key);
            return 0;
        }
        goto post_parse;
    }

post_parse:

    {
        GPValue *sub = GPG_SUBGROUPS(grp);
        while (sub) {
            const char *subKey = GPV_STRING(sub);

            if (stricmp(subKey, "rgb") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(0), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "rgb2") == 0 || stricmp(subKey, "rgbRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(1), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "alpha") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(2), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "alphaRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(3), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "size") == 0 || stricmp(subKey, "width") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(4), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "sizeRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(5), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "size2") == 0 || stricmp(subKey, "width2") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(6), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "size2Rand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(7), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "length") == 0 || stricmp(subKey, "height") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(8), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "lengthRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(9), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "rotationDelta") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(10), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "rotationDeltaRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(11), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocityX") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(12), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocityY") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(13), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocityZ") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(14), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocityXRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(15), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocityYRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(16), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocityZRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(17), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocity2X") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(18), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocity2Y") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(19), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocity2Z") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(20), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocity2XRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(21), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocity2YRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(22), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else if (stricmp(subKey, "velocity2ZRand") == 0) {
                if (!PrimitiveTemplate_ParseChannel(_this, backCompatibleParameters, (GPGroup *)sub, (FxChannelId)(23), 0, 0, 0, 0, 0, 0, 0, 0)) {
                    if (subKey) {
                        FX_Print("^1FX Error while parsing key '%s'\n", subKey);
                        return 0;
                    }
                    goto do_migration;
                }
            } else {
                FX_Print("Unknown group key parsing a particle: %s\n", subKey);
                return 0;
            }

            sub = GPV_NEXT(sub);
        }
    }

do_migration:

    {
        int channelId;

        byte *bcp = (byte *)backCompatibleParameters;
        FxChannel *channels = (FxChannel *)&((PrimitiveTemplate *)thisPtr)->mFxChannels[0].curve;
        float *lifePtr = (float *)&((PrimitiveTemplate *)thisPtr)->mLife.mMin;

        for (channelId = 0; channelId < 24; channelId++) {
            FxChannelBackwardCompatible *bc = (FxChannelBackwardCompatible *)(bcp + channelId * 0x40);
            if (!bc->containsData)
                continue;

            int dimensions;
            int forceUnitScale;
            if (channelId == 2) {

                dimensions = 1;
                forceUnitScale = 1;
            } else if (channelId == 0) {

                dimensions = 3;
                forceUnitScale = 0;
            } else if (channelId == 1) {

                dimensions = 1;
                forceUnitScale = 0;
            } else {
                dimensions = 1;
                forceUnitScale = 0;
            }

            float lifetime = lifePtr[0];
            float lifeMax = lifePtr[1];
            float lifeMid = lifetime + (lifeMax - lifetime) * 0.5f;

            FxChannel_CreateViaMigration(bc, dimensions, lifeMid, forceUnitScale, &channels[channelId]);
        }
    }

    {
        float minX = pt->mMin[0];
        float maxX = pt->mMax[0];
        if (minX > maxX) {
            FX_Print("^1FX bounding box mins / maxs invalid for effect '%s'\n", _this);
            return 0;
        }
        float minY = pt->mMin[1];
        float maxY = pt->mMax[1];
        if (minY > maxY) {
            FX_Print("^1FX bounding box mins / maxs invalid for effect '%s'\n", _this);
            return 0;
        }
        float minZ = pt->mMin[2];
        float maxZ = pt->mMax[2];
        if (minZ > maxZ) {
            FX_Print("^1FX bounding box mins / maxs invalid for effect '%s'\n", _this);
            return 0;
        }

        float rangeZ = maxZ - minZ;
        float rangeX = maxX - minX;
        float rangeY = maxY - minY;
        if (rangeX > rangeZ || rangeY > rangeZ) {
            FX_Print("^1FX bounding box width or depth is larger than height for effect '%s'\n", _this);
            return 0;
        }
    }

    return 1;
}
#endif
