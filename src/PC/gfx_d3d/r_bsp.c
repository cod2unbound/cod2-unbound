#include "common_types.h"
#include "cod2_host.h"
extern dvar_t *r_rendererInUse;
#include "imports.h"
extern refimport_t ri;
#include "bytematch.h"
#include <string.h>

extern void R_FreeStaticVertexBuffer(IDirect3DVertexBuffer9 *vb);
extern void *R_AllocStaticVertexBuffer(IDirect3DVertexBuffer9 **vb_out, int size);
extern void R_FinishStaticVertexBuffer(IDirect3DVertexBuffer9 *vb);
extern void Com_Memcpy(void *dest, const void *src, int count);
extern void R_InterpretSunLightParseParamsIntoLights(SunLightParseParams *sunParse, GfxLight *lights);
extern float ColorNormalize(float *in, float *out);
extern GfxWorld *R_LoadWorldInternal(const char *name);
extern void RB_InitLightVisHistory(const char *name);
extern void R_FlushSun(void);
extern void R_ResetShadowCookies(void);
extern void R_InitStaticModelIndexCache(void);
extern void *Hunk_AllocInternal(int size);
extern void R_InitStaticModelDynamicData(int index);
extern GfxImage * Image_Register(const char *imageName, int semantic, int imageTrack);

extern r_global_permanent_t rgp;

extern byte r_frontEndData_ptr[];

extern vec3_t vec3_colorintensity;

static inline __attribute__((always_inline)) dvar_t *R_DvarFromImport(void *imp)
{
    return *(dvar_t **)imp;
}

void R_ResetSunLightOverride(void);
void R_ReleaseWorld(void);
void R_GetWorldBounds(vec_t *min, vec_t *max);
void R_InterpretSunLightParseParams(SunLightParseParams *sunParse);
void R_SetSunLightOverride(const vec_t *sunColor);
IDirect3DVertexBuffer9 *R_CreateWorldVertexBuffer(GfxWorldVertex *vertices, int vertexCount);
void R_ReloadWorld(void);
void R_ShutdownWorld(void);
void R_UpdateLightsFromDvars(void);
void R_LoadWorld(const char *name, int *checksum);
void R_ResetSunLightParseParams(void);

void R_ResetSunLightOverride(void)
{
    byte *world = (*(byte **)&rgp.world);

    vec_t *dst = (vec_t *)&((GfxWorld *)world)->sunLight.color[0];
    const vec_t *src = (const vec_t *)&((GfxWorld *)world)->sunColorFromBsp[0];
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

void R_ReleaseWorld(void)
{

#if defined(COD2_X64)
    if (rgp.world->vd.worldVb != NULL) {
        R_FreeStaticVertexBuffer(rgp.world->vd.worldVb);
        rgp.world->vd.worldVb = NULL;
    }
#else
    if (*(void **)((*(byte **)&rgp.world) + 0x30) != NULL) {
        R_FreeStaticVertexBuffer(*(IDirect3DVertexBuffer9 **)((*(byte **)&rgp.world) + 0x30));
        *(void **)((*(byte **)&rgp.world) + 0x30) = NULL;
    }
#endif
}

void R_GetWorldBounds(vec_t *min, vec_t *max)
{

#if defined(COD2_X64)
    const vec_t *bmin = rgp.world->mins;
#else
    const vec_t *bmin = (const vec_t *)((*(byte **)&rgp.world) + 0x13c);
#endif
    min[0] = bmin[0];
    min[1] = bmin[1];
    min[2] = bmin[2];

#if defined(COD2_X64)
    const vec_t *bmax = rgp.world->maxs;
#else
    const vec_t *bmax = (const vec_t *)((*(byte **)&rgp.world) + 0x148);
#endif
    max[0] = bmax[0];
    max[1] = bmax[1];
    max[2] = bmax[2];
}

void R_InterpretSunLightParseParams(SunLightParseParams *sunParse)
{

#if defined(COD2_X64)
    R_InterpretSunLightParseParamsIntoLights(sunParse, &rgp.world->sunLight);
#else
    R_InterpretSunLightParseParamsIntoLights(sunParse, (GfxLight *)((*(byte **)&rgp.world) + 0xb4));
#endif

    {
        byte *world = (*(byte **)&rgp.world);
        vec_t *dst = (vec_t *)&((GfxWorld *)world)->sunColorFromBsp[0];
        const vec_t *src = (const vec_t *)&((GfxWorld *)world)->sunLight.color[0];
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
    }
}

void R_SetSunLightOverride(const vec_t *sunColor)
{
    const dvar_t *device = r_rendererInUse;

    if (device->current.integer == 2)
        return;

    {
        byte *world = (*(byte **)&rgp.world);

        vec_t *dst = (vec_t *)&((GfxWorld *)world)->sunLight.color[0];
        dst[0] = sunColor[0];
        dst[1] = sunColor[1];
        dst[2] = sunColor[2];
    }
}

IDirect3DVertexBuffer9 *R_CreateWorldVertexBuffer(GfxWorldVertex *vertices, int vertexCount)
{
    IDirect3DVertexBuffer9 *worldVb;
    byte *dataPtr;
    int sizeVerts;
    int vertIndex;

    sizeVerts = (r_rendererInUse->current.integer == 2) ? 0x20 : 0x44;
    sizeVerts *= vertexCount;

    dataPtr = (byte *)R_AllocStaticVertexBuffer(&worldVb, sizeVerts);

    if (r_rendererInUse->current.integer != 2) {

        Com_Memcpy(dataPtr, vertices, sizeVerts);
    } else {

        for (vertIndex = 0; vertIndex < vertexCount; vertIndex++) {
            byte *src = (byte *)vertices + vertIndex * 0x44;
            byte *dst = dataPtr + vertIndex * 0x20;

            *(int *)(dst + 0x00) = *(int *)(src + 0x00);
            *(int *)(dst + 0x04) = *(int *)(src + 0x04);
            *(int *)(dst + 0x08) = *(int *)(src + 0x08);

            *(int *)(dst + 0x0c) = *(int *)(src + 0x18);
            *(int *)(dst + 0x10) = *(int *)(src + 0x1c);
            *(int *)(dst + 0x14) = *(int *)(src + 0x20);
            *(int *)(dst + 0x18) = *(int *)(src + 0x24);
            *(int *)(dst + 0x1c) = *(int *)(src + 0x28);
        }
    }

#if (COD2_APPLE_SDK && !COD2_WIN32_D3D9) || defined(__EMSCRIPTEN__)
    /* World vertex colours are Direct3D colours, blue first in memory, as in
     * the map file. The draw path hands these two vertex layouts to OpenGL
     * as red first without converting them per draw, so the copy that goes
     * to the card is stored red first. Without this, tinted vertex colours
     * (the sand along the foot of mp_toujane's walls) came out blue. */
    {
        int stride = (r_rendererInUse->current.integer == 2) ? 0x20 : 0x44;
        int colorOffset = (r_rendererInUse->current.integer == 2) ? 0x0c : 0x18;
        for (vertIndex = 0; vertIndex < vertexCount; vertIndex++) {
            byte *color = dataPtr + vertIndex * stride + colorOffset;
            byte blue = color[0];
            color[0] = color[2];
            color[2] = blue;
        }
    }
#endif
    R_FinishStaticVertexBuffer(worldVb);
#if COD2_HOSTED
    Host_SetWorldVertices(dataPtr, vertexCount, sizeVerts);
#endif
    return (IDirect3DVertexBuffer9 *)worldVb;
}

void R_ReloadWorld(void)
{
    byte *world = (*(byte **)&rgp.world);

    (*(void **)&((GfxWorld *)world)->vd.worldVb) = R_CreateWorldVertexBuffer(
        ((GfxWorld *)world)->vd.vertices,
        ((GfxWorld *)world)->vertexCount);
}

void R_ShutdownWorld(void)
{
    byte *world = (*(byte **)&rgp.world);

    if (world == NULL)
        return;

    {
        void *vb = (*(void **)&((GfxWorld *)world)->vd.worldVb);
        if (vb != NULL) {
            R_FreeStaticVertexBuffer((IDirect3DVertexBuffer9 *)vb);
#if defined(COD2_X64)
            rgp.world->vd.worldVb = NULL;
#else
            *(void **)((*(byte **)&rgp.world) + 0x30) = NULL;
#endif
        }
    }

    (*(void **)&rgp.world) = NULL;
}

void R_UpdateLightsFromDvars(void)
{
    byte sunParse[128];
    dvar_t *dvar;
    int channelIter;
    byte *world;

    dvar = R_DvarFromImport(imp_r_lightTweakAmbient);
    *(float *)(sunParse + 0x40) = dvar->current.value;

    dvar = R_DvarFromImport(imp_r_lightTweakDiffuseFraction);
    *(float *)(sunParse + 0x50) = dvar->current.value;

    dvar = R_DvarFromImport(imp_r_lightTweakSunLight);
    *(float *)(sunParse + 0x54) = dvar->current.value;

    dvar = R_DvarFromImport(imp_r_lightTweakAmbientColor);
    for (channelIter = 0; channelIter < 3; channelIter++) {
        *(float *)(sunParse + 0x44 + channelIter * 4) = (float)dvar->current.color[channelIter];
    }
    ColorNormalize((float *)(sunParse + 0x44), (float *)(sunParse + 0x44));

    dvar = R_DvarFromImport(imp_r_lightTweakSunColor);
    for (channelIter = 0; channelIter < 3; channelIter++) {
        *(float *)(sunParse + 0x58 + channelIter * 4) = (float)dvar->current.color[channelIter];
    }
    ColorNormalize((float *)(sunParse + 0x58), (float *)(sunParse + 0x58));

    dvar = R_DvarFromImport(imp_r_lightTweakSunDiffuseColor);
    for (channelIter = 0; channelIter < 3; channelIter++) {
        *(float *)(sunParse + 0x64 + channelIter * 4) = (float)dvar->current.color[channelIter];
    }
    ColorNormalize((float *)(sunParse + 0x64), (float *)(sunParse + 0x64));

    sunParse[0x70] = 1;

    dvar = R_DvarFromImport(imp_r_lightTweakSunDirection);
    {
        vec_t *src = dvar->current.vector;
        *(int *)(sunParse + 0x74) = *(int *)(src + 0);
        *(int *)(sunParse + 0x78) = *(int *)(src + 1);
        *(int *)(sunParse + 0x7c) = *(int *)(src + 2);
    }

    world = (*(byte **)&rgp.world);
    if (world) {   /* no world (e.g. main menu, no map loaded) -> nothing to update */
#if defined(COD2_X64)
        R_InterpretSunLightParseParamsIntoLights((SunLightParseParams *)sunParse, &((GfxWorld *)world)->sunLight);
#else
        R_InterpretSunLightParseParamsIntoLights((SunLightParseParams *)sunParse, (GfxLight *)(world + 0xb4));
#endif

        {
            vec_t *dst = (vec_t *)&((GfxWorld *)world)->sunColorFromBsp[0];
            const vec_t *src = (const vec_t *)&((GfxWorld *)world)->sunLight.color[0];
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
        }
    }
}

void R_LoadWorld(const char *name, int *checksum)
{
    byte *world;
    byte *worldData;
    refimport_t *refimport;
    dvar_t *dvar;
    byte *frontEnd;
    int i;

    RB_InitLightVisHistory(name);
    world = (byte *)R_LoadWorldInternal(name);
    (*(void **)&rgp.world) = world;

    if (checksum != NULL) {
        *checksum = (*(int *)&((GfxWorld *)world)->checksum);
    }

    world = *(byte **)&rgp.world;
    worldData = (byte *)(((char *)world + offsetof(GfxWorld, sunParse.name[0])));

    refimport = (refimport_t *)&ri;

#if COD2_RECONCILED
    /* Mac 1.3 reads fields relative to one sunParse base (0xe1d3c onward). */
    const SunLightParseParams *sun = &((GfxWorld *)world)->sunParse;
    refimport->Dvar_SetFloat(R_DvarFromImport(imp_r_lightTweakAmbient), sun->ambientScale);
    refimport->Dvar_SetFloat(R_DvarFromImport(imp_r_lightTweakDiffuseFraction), sun->diffuseFraction);
    refimport->Dvar_SetFloat(R_DvarFromImport(imp_r_lightTweakSunLight), sun->sunLight);
    refimport->Dvar_SetColor(R_DvarFromImport(imp_r_lightTweakAmbientColor),
                           sun->ambientColor[0], sun->ambientColor[1], sun->ambientColor[2], 1.0f);
    refimport->Dvar_SetColor(R_DvarFromImport(imp_r_lightTweakSunColor),
                           sun->sunColor[0], sun->sunColor[1], sun->sunColor[2], 1.0f);
    refimport->Dvar_SetColor(R_DvarFromImport(imp_r_lightTweakSunDiffuseColor),
                           sun->diffuseColor[0], sun->diffuseColor[1], sun->diffuseColor[2], 1.0f);
    refimport->Dvar_SetVec3(R_DvarFromImport(imp_r_lightTweakSunDirection),
                          sun->angles[0], sun->angles[1], sun->angles[2]);
#else
    refimport->Dvar_SetFloat(R_DvarFromImport(imp_r_lightTweakAmbient), (*(float *)&((GfxWorld *)worldData)->sunParse.name[12]));
    refimport->Dvar_SetFloat(R_DvarFromImport(imp_r_lightTweakDiffuseFraction), (*(float *)&((GfxWorld *)worldData)->sunParse.name[28]));
    refimport->Dvar_SetFloat(R_DvarFromImport(imp_r_lightTweakSunLight), (*(float *)&((GfxWorld *)worldData)->sunParse.name[32]));

    refimport->Dvar_SetColor(R_DvarFromImport(imp_r_lightTweakAmbientColor),
                             (*(float *)&((GfxWorld *)worldData)->sunParse.name[16]), (*(float *)&((GfxWorld *)worldData)->sunParse.name[20]),
                             (*(float *)&((GfxWorld *)worldData)->sunParse.name[24]), 1.0f);
    refimport->Dvar_SetColor(R_DvarFromImport(imp_r_lightTweakSunColor),
                             (*(float *)&((GfxWorld *)worldData)->sunParse.name[36]), (*(float *)&((GfxWorld *)worldData)->sunParse.name[40]),
                             (*(float *)&((GfxWorld *)worldData)->sunParse.name[44]), 1.0f);
    refimport->Dvar_SetColor(R_DvarFromImport(imp_r_lightTweakSunDiffuseColor),
                             (*(float *)&((GfxWorld *)worldData)->sunParse.name[48]), (*(float *)&((GfxWorld *)worldData)->sunParse.name[52]),
                             (*(float *)&((GfxWorld *)worldData)->sunParse.name[56]), 1.0f);

    refimport->Dvar_SetVec3(R_DvarFromImport(imp_r_lightTweakSunDirection),
                            ((GfxWorld *)worldData)->sunParse.ambientScale, ((GfxWorld *)worldData)->sunParse.ambientColor[0],
                            ((GfxWorld *)worldData)->sunParse.ambientColor[1]);
#endif

#if COD2_RECONCILED
    /* Mac 0xe1e36 saves the map values here. A fast restart can reset
     * these dvars from systeminfo without reloading the world. */
    dvar = R_DvarFromImport(imp_r_lightTweakAmbient);
    refimport->Dvar_ChangeResetValue(dvar, dvar->current);
    dvar = R_DvarFromImport(imp_r_lightTweakDiffuseFraction);
    refimport->Dvar_ChangeResetValue(dvar, dvar->current);
    dvar = R_DvarFromImport(imp_r_lightTweakSunLight);
    refimport->Dvar_ChangeResetValue(dvar, dvar->current);
    dvar = R_DvarFromImport(imp_r_lightTweakAmbientColor);
    refimport->Dvar_ChangeResetValue(dvar, dvar->current);
    dvar = R_DvarFromImport(imp_r_lightTweakSunColor);
    refimport->Dvar_ChangeResetValue(dvar, dvar->current);
    dvar = R_DvarFromImport(imp_r_lightTweakSunDiffuseColor);
    refimport->Dvar_ChangeResetValue(dvar, dvar->current);
    dvar = R_DvarFromImport(imp_r_lightTweakSunDirection);
    refimport->Dvar_ChangeResetValue(dvar, dvar->current);
#else
    dvar = R_DvarFromImport(imp_r_lightTweakAmbient);
    refimport->Dvar_SetModified(dvar);
    dvar = R_DvarFromImport(imp_r_lightTweakDiffuseFraction);
    refimport->Dvar_SetModified(dvar);
    dvar = R_DvarFromImport(imp_r_lightTweakSunLight);
    refimport->Dvar_SetModified(dvar);
    dvar = R_DvarFromImport(imp_r_lightTweakAmbientColor);
    refimport->Dvar_SetModified(dvar);
    dvar = R_DvarFromImport(imp_r_lightTweakSunColor);
    refimport->Dvar_SetModified(dvar);
    dvar = R_DvarFromImport(imp_r_lightTweakSunDiffuseColor);
    refimport->Dvar_SetModified(dvar);
    dvar = R_DvarFromImport(imp_r_lightTweakSunDirection);
    refimport->Dvar_SetModified(dvar);
#endif

    R_UpdateLightsFromDvars();
    R_FlushSun();
    R_ResetShadowCookies();
    R_InitStaticModelIndexCache();

    frontEnd = (byte *)imp_rg;
    world = (*(byte **)&rgp.world);

    ((r_globals_t *)frontEnd)->smodelDyncs =
        (GfxStaticModelDynamic *)Hunk_AllocInternal(((GfxWorld *)world)->smodelCount * (int)sizeof(GfxStaticModelDynamic));
    world = (*(byte **)&rgp.world);
    ((r_globals_t *)frontEnd)->surfaces =
        (GfxSurfaceDynamic *)Hunk_AllocInternal(((GfxWorld *)world)->surfaceCount * (int)sizeof(GfxSurfaceDynamic));
    world = (*(byte **)&rgp.world);
    ((r_globals_t *)frontEnd)->cullGroups =
        (GfxCullGroupDynamic *)Hunk_AllocInternal(((GfxWorld *)world)->cullGroupCount * (int)sizeof(GfxCullGroupDynamic));

    world = (*(byte **)&rgp.world);
    if (((GfxWorld *)world)->smodelCount > 0) {
        for (i = 0; i < ((GfxWorld *)world)->smodelCount; i++) {
            R_InitStaticModelDynamicData(i);
        }
    }

    {
        const dvar_t *device = r_rendererInUse;
        if (device->current.integer == 2) {
            (*(void **)&rgp.sunHalfAngleImage) =
                Image_Register("$sunhalfangle", 1, 0);
        }
    }
}

void R_ResetSunLightParseParams(void)
{
    R_UpdateLightsFromDvars();
}

vec3_t vec3_colorintensity = { 0.299f, 0.587f, 0.114f }; /* truncated 8->3 (blob over-capture) */
