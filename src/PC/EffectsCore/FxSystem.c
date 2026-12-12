#include "common_types.h"
#include "imports.h"
extern const dvar_t *fx_freeze;   /* real global; imp_fx_freeze holds its value but is stubbed (import_pointers.c not in corpus) */

#include <string.h>
extern refexport_t re;

extern float sinf(float x);
extern float cosf(float x);
extern double tan(double x);
#if COD2_RECONCILED
extern int CM_BoxTrace(trace_t *, const vec_t *, const vec_t *, const vec_t *, const vec_t *, clipHandle_t, int);
#else
extern void CM_BoxTrace(trace_t *results, const vec_t *start, const vec_t *end, const vec_t *mins, const vec_t *maxs, unsigned int model, int brushmask);
#endif
#if defined(COD2_X64)
extern GfxEntity * R_AddRefEntityToScene(const GfxEntity *, GfxModel, const struct centity_s *);
#else
extern GfxEntity *R_AddRefEntityToScene(GfxEntity *ent, const struct XModel *model, int unk);
#endif
#if COD2_RECONCILED
extern void FX_AddScheduledEffects(const vec_t *, const vec_t *);
#else
extern void FX_AddScheduledEffects(void);
#endif
extern void FX_UpdateAllNonBolt(void);
extern void FX_UpdateAllBolt(void);
extern void FxArchive_ReadData(const FxArchive *_this, void *p, int byteCount);
extern void FxArchive_WriteData(const FxArchive *_this, const void *p, int byteCount);

void FxHelper_FxHelper(const FxHelper *_this);
void FxHelper_Init(const FxHelper *_this);
void FxHelper_AdjustTime(const FxHelper *_this, int intime);
void FxHelper_WarpTime(const FxHelper *_this, int intime);
void FxHelper_Trace(const FxHelper *_this, trace_t *tr, vec_t *start, const vec_t *min, const vec_t *max, vec_t *end, int skipEntNum, int flags);
void FxHelper_AddFxToScene(const FxHelper *_this, GfxEntity *ent, const struct XModel *model);
void FxHelper_SetIgnorePrecacheErrors(const FxHelper *_this, int ignore);
const char *FxHelper_GetMaterialName(const FxHelper *_this, MaterialHandle handle);
int FxHelper_GetMaterialSubimageCount(const FxHelper *_this, MaterialHandle handle);
Bool FxHelper_IsMaterialRefractive(const FxHelper *_this, MaterialHandle handle);
void FxHelper_AddLightToScene(const FxHelper *_this, vec_t *org, float radius, float red, float green, float blue);
void FxHelper_CameraShake(const FxHelper *_this, vec_t *origin, float intensity, int radius, int time_);
int FxHelper_GetSeed(const FxHelper *_this);
Bool FxHelper_CullSphere(const FxHelper *_this, const vec_t *worldPos, float radius, int planeCount);
Bool FxHelper_CullSpherePreviousFrame(const FxHelper *_this, const vec_t *worldPos, float radius);
Bool FxHelper_CullCylinder(const FxHelper *_this, const vec_t *worldPos0, const vec_t *worldPos1, float radius0, float radius1, int planeCount);
void FxHelper_CalcFrustumPlanes(const FxHelper *_this, refdef_t *refdef, float zfar);
void FxHelper_AdjustCamera(const FxHelper *_this, refdef_t *refdef, float zfar);
void FxHelper_Archive(const FxHelper *_this, FxArchive *arch);

#define RE (&re)
#define FX_HELPER (*(FxHelper **)imp_theFxHelper)

void FxHelper_FxHelper(const FxHelper *_this)
{
    FxHelper *self = (FxHelper *)_this;
    self->mTime = 0;
    self->mOldTime = 0;
    self->mFrameTime = 0;
    self->mTimeFrozen = 0;
}

void FxHelper_Init(const FxHelper *_this)
{
    FxHelper *self = (FxHelper *)_this;
    self->time = 0;
    self->mTime = 0;
    self->mOldTime = 0;
    self->mFrameTime = 0;
    self->mTimeFrozen = 0;
    self->mSeed = 0;
}

void FxHelper_AdjustTime(const FxHelper *_this, int intime)
{
    FxHelper *self = (FxHelper *)_this;
#if defined(COD2_X64)
    /* Byte 8 is current.enabled only in the i386 dvar_t; on LP64 it is flags. */
    if (fx_freeze->current.enabled) {
#else
    char *frozenStruct = (char *)fx_freeze;

    if (frozenStruct[8]) {
#endif
        self->mFrameTime = 0;
    } else {
        if (self->time == 0) {
            self->mFrameTime = 0;
        } else {
            int delta = intime - self->time;
            self->mFrameTime = delta;
            if (delta < 0) {
                self->mFrameTime = 0;
            } else if (delta > 200) {
                self->mFrameTime = 200;
            }
        }
        self->mOldTime = self->mTime;
        self->mTime += self->mFrameTime;
    }

    self->time = intime;
    self->mSeed = intime;
    memcpy(&self->mPrevCamera, &self->mCamera, sizeof(FxCamera));
}

void FxHelper_WarpTime(const FxHelper *_this, int intime)
{
    FxHelper *self = (FxHelper *)_this;
#if !defined(COD2_X64)
    char *frozenStruct = (char *)fx_freeze;
#endif
    int frameTime;

#if defined(COD2_X64)
    if (fx_freeze->current.enabled || self->time == 0) {
#else
    if (frozenStruct[8] || self->time == 0) {
#endif
        self->mFrameTime = 0;
        goto set_time_seed;
    }

    self->mOldTime = self->mTime;
    frameTime = intime - self->mTime;

    if (frameTime < 0) {
        self->mTime = intime;
    set_time_seed:
        self->time = intime;
        self->mSeed = intime;
        return;
    }

    self->mFrameTime = 0;

    while (frameTime > 200) {
        self->mFrameTime = 200;

#if COD2_RECONCILED
        FX_AddScheduledEffects(NULL, NULL);
#else
        FX_AddScheduledEffects();
#endif
        FX_UpdateAllNonBolt();
        FX_UpdateAllBolt();
        self->mOldTime = self->mTime;
        self->mTime += self->mFrameTime;
        frameTime -= 200;
    }

    self->mFrameTime = frameTime;

#if COD2_RECONCILED
    FX_AddScheduledEffects(NULL, NULL);
#else
    FX_AddScheduledEffects();
#endif
    FX_UpdateAllNonBolt();
    FX_UpdateAllBolt();
    self->mTime += self->mFrameTime;
    self->time = intime;
    self->mSeed = intime;
}

void FxHelper_Trace(const FxHelper *_this, trace_t *tr, vec_t *start, const vec_t *min, const vec_t *max, vec_t *end, int skipEntNum, int flags)
{
    CM_BoxTrace(tr, start, end, min, max, 0, flags);
    if (tr->fraction == 1.0f) {
        tr->entityNum = 1023;
    } else {
        tr->entityNum = 1022;
    }
}

void FxHelper_AddFxToScene(const FxHelper *_this, GfxEntity *ent, const struct XModel *model)
{

#if defined(COD2_X64)
    R_AddRefEntityToScene(ent, (GfxModel){ .model = model }, NULL);
#else
    R_AddRefEntityToScene(ent, model, 0);
#endif
}

void FxHelper_SetIgnorePrecacheErrors(const FxHelper *_this, int ignore)
{
    RE->SetIgnorePrecacheErrors((unsigned char)ignore);
}

const char *FxHelper_GetMaterialName(const FxHelper *_this, MaterialHandle handle)
{
    return RE->GetMaterialName(handle);
}

int FxHelper_GetMaterialSubimageCount(const FxHelper *_this, MaterialHandle handle)
{
    return RE->GetMaterialSubimageCount(handle);
}

Bool FxHelper_IsMaterialRefractive(const FxHelper *_this, MaterialHandle handle)
{
    return RE->IsMaterialRefractive(handle);
}

void FxHelper_AddLightToScene(const FxHelper *_this, vec_t *org, float radius, float red, float green, float blue)
{
    RE->AddLightToScene(org, radius, red, green, blue);
}

void FxHelper_CameraShake(const FxHelper *_this, vec_t *origin, float intensity, int radius, int time_)
{
}

int FxHelper_GetSeed(const FxHelper *_this)
{
    FxHelper *self = (FxHelper *)_this;
    int seed = self->mSeed;
#if defined(COD2_X64)
    self->mSeed = (int)((unsigned int)seed * 0x369d035u);
#else
    self->mSeed = seed * 0x369d035;
#endif
    return seed;
}

Bool FxHelper_CullSphere(const FxHelper *_this, const vec_t *worldPos, float radius, int planeCount)
{
    FxHelper *helper = FX_HELPER;
    float negRadius = -radius;
    int i;

    for (i = 0; i < planeCount; i++) {
        float dot = worldPos[0] * helper->mCamera.frustum[i][0] + worldPos[1] * helper->mCamera.frustum[i][1] + worldPos[2] * helper->mCamera.frustum[i][2] - helper->mCamera.frustum[i][3];
        if (dot < negRadius) {
            return 1;
        }
    }
    return 0;
}

Bool FxHelper_CullSpherePreviousFrame(const FxHelper *_this, const vec_t *worldPos, float radius)
{
    FxHelper *helper = FX_HELPER;
    float negRadius = -radius;
    int numPlanes = helper->mPrevCamera.numPlanes;
    int i;

    for (i = 0; i < numPlanes; i++) {
        float dot = worldPos[0] * helper->mPrevCamera.frustum[i][0] + worldPos[1] * helper->mPrevCamera.frustum[i][1] + worldPos[2] * helper->mPrevCamera.frustum[i][2] - helper->mPrevCamera.frustum[i][3];
        if (dot < negRadius) {
            return 1;
        }
    }
    return 0;
}

Bool FxHelper_CullCylinder(const FxHelper *_this, const vec_t *worldPos0, const vec_t *worldPos1, float radius0, float radius1, int planeCount)
{
    FxHelper *helper = FX_HELPER;
    float negRadius0 = -radius0;
    float negRadius1 = -radius1;
    int i;

    for (i = 0; i < planeCount; i++) {
        float dot0 = worldPos0[0] * helper->mCamera.frustum[i][0] + worldPos0[1] * helper->mCamera.frustum[i][1] + worldPos0[2] * helper->mCamera.frustum[i][2] - helper->mCamera.frustum[i][3];
#if defined(COD2_X64)
        /* Mac's jbe also enters this branch for an unordered comparison. */
        if (!(dot0 > negRadius0)) {
#else
        if (dot0 <= negRadius0) {
#endif
            float dot1 = worldPos1[0] * helper->mCamera.frustum[i][0] + worldPos1[1] * helper->mCamera.frustum[i][1] + worldPos1[2] * helper->mCamera.frustum[i][2] - helper->mCamera.frustum[i][3];
#if defined(COD2_X64)
            if (!(dot1 > negRadius1)) {
#else
            if (dot1 <= negRadius1) {
#endif
                return 1;
            }
        }
    }
    return 0;
}

void FxHelper_CalcFrustumPlanes(const FxHelper *_this, refdef_t *refdef, float zfar)
{
    FxHelper *self = (FxHelper *)_this;
    float fAngle, s, c;
    int i;

    self->mCamera.frustum[0][0] = refdef->viewaxis[0][0];
    self->mCamera.frustum[0][1] = refdef->viewaxis[0][1];
    self->mCamera.frustum[0][2] = refdef->viewaxis[0][2];

    fAngle = (float)((double)refdef->fov_x * 0.008726646259971648);
    s = sinf(fAngle);
    c = cosf(fAngle);

#if defined(COD2_X64)
    self->mCamera.frustum[1][0] = c * refdef->viewaxis[1][0] + s * refdef->viewaxis[0][0];
    self->mCamera.frustum[1][1] = c * refdef->viewaxis[1][1] + s * refdef->viewaxis[0][1];
    self->mCamera.frustum[1][2] = c * refdef->viewaxis[1][2] + s * refdef->viewaxis[0][2];

    c = -c;
    self->mCamera.frustum[2][0] = c * refdef->viewaxis[1][0] + s * refdef->viewaxis[0][0];
    self->mCamera.frustum[2][1] = c * refdef->viewaxis[1][1] + s * refdef->viewaxis[0][1];
    self->mCamera.frustum[2][2] = c * refdef->viewaxis[1][2] + s * refdef->viewaxis[0][2];
#else
    self->mCamera.frustum[1][0] = s * refdef->viewaxis[0][0] + c * refdef->viewaxis[1][0];
    self->mCamera.frustum[1][1] = s * refdef->viewaxis[0][1] + c * refdef->viewaxis[1][1];
    self->mCamera.frustum[1][2] = s * refdef->viewaxis[0][2] + c * refdef->viewaxis[1][2];

    self->mCamera.frustum[2][0] = s * refdef->viewaxis[0][0] - c * refdef->viewaxis[1][0];
    self->mCamera.frustum[2][1] = s * refdef->viewaxis[0][1] - c * refdef->viewaxis[1][1];
    self->mCamera.frustum[2][2] = s * refdef->viewaxis[0][2] - c * refdef->viewaxis[1][2];
#endif

    fAngle = (float)((double)refdef->fov_y * 0.008726646259971648);
    s = sinf(fAngle);
    c = cosf(fAngle);

#if defined(COD2_X64)
    self->mCamera.frustum[3][0] = c * refdef->viewaxis[2][0] + s * refdef->viewaxis[0][0];
    self->mCamera.frustum[3][1] = c * refdef->viewaxis[2][1] + s * refdef->viewaxis[0][1];
    self->mCamera.frustum[3][2] = c * refdef->viewaxis[2][2] + s * refdef->viewaxis[0][2];

    c = -c;
    self->mCamera.frustum[4][0] = c * refdef->viewaxis[2][0] + s * refdef->viewaxis[0][0];
    self->mCamera.frustum[4][1] = c * refdef->viewaxis[2][1] + s * refdef->viewaxis[0][1];
    self->mCamera.frustum[4][2] = c * refdef->viewaxis[2][2] + s * refdef->viewaxis[0][2];
#else
    self->mCamera.frustum[3][0] = s * refdef->viewaxis[0][0] + c * refdef->viewaxis[2][0];
    self->mCamera.frustum[3][1] = s * refdef->viewaxis[0][1] + c * refdef->viewaxis[2][1];
    self->mCamera.frustum[3][2] = s * refdef->viewaxis[0][2] + c * refdef->viewaxis[2][2];

    self->mCamera.frustum[4][0] = s * refdef->viewaxis[0][0] - c * refdef->viewaxis[2][0];
    self->mCamera.frustum[4][1] = s * refdef->viewaxis[0][1] - c * refdef->viewaxis[2][1];
    self->mCamera.frustum[4][2] = s * refdef->viewaxis[0][2] - c * refdef->viewaxis[2][2];
#endif

    self->mCamera.numPlanes = 5;

    if (zfar > 0.0f) {
        self->mCamera.frustum[5][0] = -refdef->viewaxis[0][0];
        self->mCamera.frustum[5][1] = -refdef->viewaxis[0][1];
        self->mCamera.frustum[5][2] = -refdef->viewaxis[0][2];
        self->mCamera.numPlanes = 6;
    }

    for (i = 0; i < self->mCamera.numPlanes; i++) {
        self->mCamera.frustum[i][3] = self->mCamera.vieworg[0] * self->mCamera.frustum[i][0] + self->mCamera.vieworg[1] * self->mCamera.frustum[i][1] + self->mCamera.vieworg[2] * self->mCamera.frustum[i][2];
    }

    if (zfar > 0.0f) {
        self->mCamera.frustum[5][3] -= zfar;
    }
}

void FxHelper_AdjustCamera(const FxHelper *_this, refdef_t *refdef, float zfar)
{
    FxHelper *self = (FxHelper *)_this;

    self->mCamera.vieworg[0] = refdef->vieworg[0];
    self->mCamera.vieworg[1] = refdef->vieworg[1];
    self->mCamera.vieworg[2] = refdef->vieworg[2];

    FxHelper_CalcFrustumPlanes(_this, refdef, zfar);

    if (refdef->fov_x == 80.0f) {
        self->adsZoomFactor = 1.0f;
    } else {
        double tanRef = tan(40.0 * 0.017453292519943295);
#if defined(COD2_X64)
        double tanCur = tan((double)(refdef->fov_x * 0.5f) * 0.017453292519943295);
#else
        double tanCur = tan((double)refdef->fov_x * 0.5 * 0.017453292519943295);
#endif
        self->adsZoomFactor = (float)(tanRef / tanCur);
    }
}

void FxHelper_Archive(const FxHelper *_this, FxArchive *arch)
{
    FxHelper *self = (FxHelper *)_this;
    int i;
#if !defined(COD2_X64)
    unsigned char *archFlags = (unsigned char *)arch;
#endif

#if defined(COD2_X64)
    if (arch->isReading) {
#else
    if (archFlags[4]) {
#endif
        FxArchive_ReadData(arch, &i, 4);
        self->mTime = i;
    } else {
        i = self->mTime;
        FxArchive_WriteData(arch, &i, 4);
    }

#if defined(COD2_X64)
    if (arch->isReading) {
#else
    if (archFlags[4]) {
#endif
        FxArchive_ReadData(arch, &i, 4);
        self->mOldTime = i;
    } else {
        i = self->mOldTime;
        FxArchive_WriteData(arch, &i, 4);
    }

#if defined(COD2_X64)
    if (arch->isReading) {
#else
    if (archFlags[4]) {
#endif
        FxArchive_ReadData(arch, &i, 4);
        self->mFrameTime = i;
    } else {
        i = self->mFrameTime;
        FxArchive_WriteData(arch, &i, 4);
    }

#if defined(COD2_X64)
    if (arch->isReading) {
#else
    if (archFlags[4]) {
#endif
        FxArchive_ReadData(arch, &i, 4);
        self->mTimeFrozen = i;
    } else {
        i = self->mTimeFrozen;
        FxArchive_WriteData(arch, &i, 4);
    }

#if defined(COD2_X64)
    if (arch->isReading) {
#else
    if (archFlags[4]) {
#endif
        self->time = 0;
    }
}
