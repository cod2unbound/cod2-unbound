#include "PC/qcommon/port_debug.h"
#include "common_types.h"
#include "PC/shared_calls.h"
#include "r_cod2x_xray.h"
#include "imports.h"
#include "bytematch.h"
#include "r_cod2x_film.h"
#include <stdio.h>
#include <stdarg.h>
#if COD2_HOSTED
#include "r_init/01.inc"
#endif
#if COD2_LINUX_D3D9
#include "platform/linux_gamma.h"
#include "platform/macos_display.h"
#elif COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
#include "win32/win_graphics_probe.h"
#include "platform/macos_display_modes.h"
#endif

extern int alwaysfails;
extern dvar_t *r_rendererInUse;
extern int g_disableRendering;
extern struct DxGlobals dx;
extern struct r_global_permanent_t rgp;
extern struct r_globals_t rg;
extern refimport_t ri;
#if COD2_HOSTED
#include "r_init/02.inc"
#endif
extern vidConfig_t vidConfig;
extern const char *DXGetErrorDescription9A(HRESULT hr);
extern void Material_FinishLoading(void);
extern void R_AddCmdTouchAllImages(void);
extern void R_InitImages(void);
extern void Material_Init(void);
#if COD2_RECONCILED
extern void R_InitFonts(void);
#else
extern int R_InitFonts(void);
#endif
extern void R_InitLightDefs(void);
extern void R_ClearFogs(void);
extern void R_InitDebug(void);
extern void *R_AllocStaticVertexBuffer(IDirect3DVertexBuffer9 **outBuf, int size);
extern void *R_AllocStaticIndexBuffer(IDirect3DIndexBuffer9 **outBuf, int size);
extern void R_FinishStaticVertexBuffer(IDirect3DVertexBuffer9 *buf);
extern void R_FinishStaticIndexBuffer(IDirect3DIndexBuffer9 *ib);
extern int rand(void);
#if COD2_RECONCILED
extern void R_ResetRendererRandom(void);
extern int R_RendererRandom(void);
#endif
extern void R_ShutdownRenderTargets(void);
extern void R_ShutdownStaticModelCache(void);
extern void R_FreeStaticVertexBuffer(IDirect3DVertexBuffer9 *buf);
extern void R_FreeStaticIndexBuffer(IDirect3DIndexBuffer9 *ib);
extern void WinSleep(int ms);
extern void R_ShutdownBackendData(void);
extern void R_ShutdownDebug(void);
extern void RB_SaveLightVisHistory(void);
extern void R_ShutdownLightDefs(void);
extern void R_ShutdownWorld(void);
extern void R_ShutdownFonts(void);
extern void R_ShutdownModels(void);
extern void Material_Shutdown(void);
extern void R_ShutdownImages(void);
extern void R_UnlockSkinnedCache(void);
extern void R_FlushStaticModelCache(void);
extern void R_UnregisterCmds(void);
extern void R_UnregisterDvars(void);
extern void RB_ClearAllStreamSources(void);
extern GfxDrawGroupGlueBehavior R_EndDrawGroupLoop(GfxDrawGroupType section, int viewIndex);
extern Bool Sys_IsMainThread(void);
extern void R_SyncRenderThread(void);
extern void RB_SetGammaRamp(const GfxGammaRamp *gammaTable);
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
extern void Win_D3D9_RestoreGammaRamp(void *deviceObject);
#endif
#if COD2_LINUX_D3D9 || (COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
extern unsigned Win_D3D9_MultisampleLevels(void *d3d, unsigned adapter, int windowed,
                                         int samples, unsigned *colorLevelCount);
extern HRESULT Win_D3D9_CreateGpuFence(void *device, void **query);
extern void Win_D3D9_ReleaseGpuFence(void *query);
#endif
extern double pow(double, double);
extern float floorf(float);
extern void R_EndDrawGroupSection(int section);
extern void R_IssueDrawGroups(void);
extern void R_AddCmdClearScreen(int whichToClear, const vec_t *color, float depth, int stencil);
extern void R_AddCmdSetViewport(int x, int y, int width, int height);
extern void R_AddCmdDrawStretchPic(float x, float y, float w, float h, float s0, float t0, float s1, float t1, const vec_t *color, MaterialHandle material);
extern void R_AddCmdDrawStretchPicRotate(float x, float y, float w, float h, float s0, float t0, float s1, float t1, float angle, const vec_t *color, MaterialHandle material);
extern void R_AddCmdDrawStretchRaw(int x, int y, int w, int h, int cols, int rows, const byte *data, int client, qboolean dirty);
extern void R_AddCmdDrawQuadPic(vec2_t *verts, const vec_t *color, MaterialHandle material);
extern void R_AddCmdDrawSprite(MaterialHandle material, const byte *rgbaColor, const vec_t *pos, float radius, float minScreenRadius, int renderFxFlags);

#if COD2_RECONCILED
static vec2_t cornerTexCoords[4] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
static const r_index_t quadIndices[6] = {0, 1, 2, 2, 1, 3};
#else
static vec2_t cornerTexCoords[4];
static const r_index_t quadIndices[6];
#endif

void R_FatalInitError(const char *msg);
const char *R_ErrorDescription(HRESULT hr);
static void R_CreateParticleCloudBuffer(void);
static void R_ReleaseForShutdownOrReset(void);
static Bool R_DisplayModeLess(const _D3DDISPLAYMODE *mode0, const _D3DDISPLAYMODE *mode1);
void R_UpdateGpuSyncType(void);
#if defined(COD2_X64) && (defined(__APPLE__) || COD2_WINDOWS_NATIVE || COD2_LINUX_D3D9)
extern qboolean RB_IsGpuFenceFinished(void);
extern void RB_AdaptiveGpuSyncWait(void);
extern void RB_GpuWaited(int ticks);
#endif
void R_EndRegistration(void);
static void R_EndView(int viewIndex);
static void R_DoneRenderingViews(void);
static void R_TrackStatistics(trStatistics_t *stats);
refexport_t *GetRefAPI(int apiVersion, refimport_t *rimp);
void R_Error(errorParm_t errorLevel, const char *msg, ...);
void R_GammaCorrect(byte *buffer, int bufSize);
static void R_InitSystems(void);
void R_FatalLockError(HRESULT hr);
static void R_Shutdown(qboolean destroyWindow);
void R_SetColorMappings(void);
static Bool R_CreateForInitOrReset(void);
void R_BeginRegistration(vidConfig_t *vidConfigOut);

#if COD2_RECONCILED
static void R_InitModelDObj(void)
{
    /* The original renderer reserved 100 bytes for an ILP32 DObj and passed
     * a 12-byte model descriptor. Both contain pointers in the native ABI. */
    static DObj modelDObj;
    DObjModel model = {0};
    ri.DObjCreate(&model, 1, NULL, (char *)&modelDObj, 0);
    rg.modelDObj = &modelDObj;
}
#endif
typedef unsigned char (*D3DDispModeCompFunc)(const _D3DDISPLAYMODE *, const _D3DDISPLAYMODE *);
void ZSt13__adjust_heapIP15_D3DDISPLAYMODEiS0_PFhRKS0_S3_EEvT_T0_S7_T1_T2_(_D3DDISPLAYMODE *first, int holeIndex, int len, _D3DDISPLAYMODE value, D3DDispModeCompFunc comp);
void ZSt16__insertion_sortIP15_D3DDISPLAYMODEPFhRKS0_S3_EEvT_S6_T0_(_D3DDISPLAYMODE *first, _D3DDISPLAYMODE *last, D3DDispModeCompFunc comp);
void ZSt16__introsort_loopIP15_D3DDISPLAYMODEiPFhRKS0_S3_EEvT_S6_T0_T1_(_D3DDISPLAYMODE *first, _D3DDISPLAYMODE *last, int depth_limit, D3DDispModeCompFunc comp);

void R_FatalInitError(const char *msg)
{
    ((void (*)(int, const char *, ...))ri.Printf)(0, (const char *)"********** DirectX returned an unrecoverable error code during initialization  **********\n");
    ((void (*)(int, const char *, ...))ri.Printf)(0, (const char *)"********** Initialization also happens while playing if DirectX loses a device **********\n");
    ((void (*)(int, const char *, ...))ri.Printf)(0, (const char *)"********** Consult the readme for how to continue from this problem            **********\n");
    ((void (*)(int, const char *, ...))ri.Printf)(0, "\n%s\n", msg);
    ((void (*)(void))ri.Sys_DirectXFatalError)();
}

const char *R_ErrorDescription(HRESULT hr)
{
    return DXGetErrorDescription9A(hr);
}

static void R_CreateParticleCloudBuffer(void)
{
    float *verts;
    unsigned short *indices;
    int xIter, yIter, zIter, corner;
    int vertexIndex = 0;

    verts = (float *)(R_AllocStaticVertexBuffer(&dx.particleCloudVertexBuffer, 0x14000));
    indices = (unsigned short *)(R_AllocStaticIndexBuffer(&dx.particleCloudIndexBuffer, 0x3000));

    for (xIter = 0; xIter < 8; xIter++) {
        float xBase = (float)xIter;
        int baseVertForX = xIter * 128;

        for (yIter = 0; yIter < 8; yIter++) {
            float yBase = (float)yIter;

            for (zIter = 0; zIter < 16; zIter++) {

#if COD2_RECONCILED
                /* Windows 10011d47..10011dba uses the renderer DLL CRT and
                 * float 1/32767, also advancing the subsequent water stream. */
                float px = ((float)R_RendererRandom() * 3.0518509447574615e-5f + xBase) * 0.25f - 1.0f;
                float py = ((float)R_RendererRandom() * 3.0518509447574615e-5f + yBase) * 0.25f - 1.0f;
                float pz = ((float)R_RendererRandom() * 3.0518509447574615e-5f + (float)zIter) * 0.125f - 1.0f;
#else
                float px = ((float)rand() * 4.656612873077393e-10f + xBase) * 0.25f - 1.0f;
                float py = ((float)rand() * 4.656612873077393e-10f + yBase) * 0.25f - 1.0f;
                float pz = ((float)rand() * 4.656612873077393e-10f + (float)zIter) * 0.125f - 1.0f;
#endif

                for (corner = 0; corner < 4; corner++) {

                    *verts++ = px;
                    *verts++ = py;
                    *verts++ = pz;

                    *verts++ = cornerTexCoords[corner][0];
                    *verts++ = cornerTexCoords[corner][1];
                }

                {
                    int baseVert = (baseVertForX + zIter) * 4;
                    int qi;
                    for (qi = 0; qi < 6; qi++) {
                        *indices++ = (unsigned short)(baseVert + quadIndices[qi]);
                    }
                }
            }
            baseVertForX += 16;
        }
    }

    R_FinishStaticIndexBuffer(dx.particleCloudIndexBuffer);
    R_FinishStaticVertexBuffer(dx.particleCloudVertexBuffer);
}

static inline void R_SafeRelease(void **objPtr)
{
    if (*objPtr) {
        do {
            void *obj = *objPtr;
            ((ULONG (D3DVTCC *)(void *))((*(void ***)obj)[2]))(obj);
            *objPtr = NULL;
        } while (*(int *)&alwaysfails);
    }
}

static void R_ReleaseForShutdownOrReset(void)
{
#if COD2_LINUX_D3D9
    LinuxGamma_Release();
#endif
#if COD2X_FILM
    R_Cod2xFilm_Release();
#if COD2X_XRAY_RENDER
    R_Cod2xXrayRelease();
#endif
#endif
#if COD2_RECONCILED
    int i, j;
    SunFlareDynamic *flares = (SunFlareDynamic *)imp_sunFlareArray;
    for (i = 0; i < dx.windowCount; ++i)
        R_SafeRelease((void **)&dx.windows[i].swapChain);
#if COD2_MAC_D3D9
    {
        extern void RB_FxLayer_Release(void);
        extern void RB_SceneTarget_Release(void);
        RB_FxLayer_Release();
        RB_SceneTarget_Release();
    }
#endif
    R_ShutdownRenderTargets();
    R_ShutdownStaticModelCache();
    R_SafeRelease((void **)&dx.dynamicIndexBufferPool[0].buffer);
    R_SafeRelease((void **)&dx.dynamicVertexBufferPool[0].buffer);
#if defined(__APPLE__)
    R_SafeRelease((void **)&dx.skinnedCacheVbPool[0].buffer);
#else
    for (i = 0; i < 2; ++i)
        R_SafeRelease((void **)&dx.skinnedCacheVbPool[i].buffer);
#endif
    if (dx.tempSkinBuf) {
        ri.Z_VirtualFreeInternal(dx.tempSkinBuf);
        dx.tempSkinBuf = NULL;
        dx.tempSkinPos = 0;
    }
    if (dx.particleCloudVertexBuffer) {
        R_FreeStaticVertexBuffer(dx.particleCloudVertexBuffer);
        dx.particleCloudVertexBuffer = NULL;
    }
    if (dx.particleCloudIndexBuffer) {
        R_FreeStaticIndexBuffer(dx.particleCloudIndexBuffer);
        dx.particleCloudIndexBuffer = NULL;
    }
#if COD2_LINUX_D3D9 || (COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
    Win_D3D9_ReleaseGpuFence(dx.flushGpuQuery);
    dx.flushGpuQuery = NULL;
    dx.flushGpuQueryIssued = 0;
    dx.gpuSyncDelay = 0;
#else
    R_SafeRelease((void **)&dx.flushGpuQuery);
#endif
    for (i = 0; i < 4; ++i)
        for (j = 0; j < 2; ++j)
            R_SafeRelease((void **)&flares[i].sunQuery[j]);
#else
    byte *d = (byte *)&dx;
    int i;

    {
        int scCount = *(int *)(d + 11592);
        for (i = 0; i < scCount; i++) {
            void **psc = (void **)(d + 0x2d50 + i * 16);
            R_SafeRelease(psc);
        }
    }

    R_ShutdownRenderTargets();
    R_ShutdownStaticModelCache();

    R_SafeRelease((void **)(d + 11656));

    R_SafeRelease((void **)(d + 11696));

    for (i = 0; i < 2; i++) {
        R_SafeRelease((void **)(d + 0x2d98 + i * 12));
    }

    if (*(void **)(d + 11728)) {

        ((void (*)(void *))ri.Z_VirtualFreeInternal)(*(void **)(d + 11728));
        *(void **)(d + 11728) = NULL;
        *(int *)(d + 11732) = 0;
    }

    if (*(void **)(d + 11704)) {
        R_FreeStaticVertexBuffer(*(IDirect3DVertexBuffer9 **)(d + 11704));
        *(void **)(d + 11704) = NULL;
    }
    if (*(void **)(d + 11708)) {
        R_FreeStaticIndexBuffer( (IDirect3DIndexBuffer9 *)(*(void **)(d + 11708)));
        *(void **)(d + 11708) = NULL;
    }

    R_SafeRelease((void **)(d + 11612));

    {
        byte *sunFlare = (byte *)imp_sunFlareArray;
        int view;
        for (view = 0; view < 4; view++) {
            byte *viewBase = sunFlare + view * 0x30;
            int tex;
            for (tex = 0; tex < 2; tex++) {
                R_SafeRelease((void **)(viewBase + 0x24 + tex * 4));
            }
        }
    }
#endif
}

static Bool R_DisplayModeLess(const _D3DDISPLAYMODE *mode0, const _D3DDISPLAYMODE *mode1)
{
    if (mode0->Width > mode1->Width)
        return 0;
    if (mode0->Width < mode1->Width)
        return 1;
    if (mode0->Height > mode1->Height)
        return 0;
    if (mode0->Height < mode1->Height)
        return 1;
    return mode0->RefreshRate < mode1->RefreshRate;
}

static HRESULT R_CreateDevice_impl(HWND hwnd, DWORD behavior, void *d3dpp)
{
    /* Typed field access: the original used (byte*)&dx + 12 (adapterIndex) and
     * + 8 (device-out), which are x86 offsets -- on x64 dx.device is at 16 and
     * adapterIndex at 24 (the leading pointers grew), so the device wrote over
     * dx.d3d9 and dx.device stayed NULL -> texture creation crashed. */
    HRESULT hr;
    int attempt;

    for (;;) {

#if COD2_RECONCILED
        ri.Printf(0, "Creating Direct3D device...\n");
#else
        ((void (*)(int, const char *))ri.Printf)(0, "Creating D3D device...\n");
#endif

        for (attempt = 0; attempt < 20; attempt++) {

            void *d3d9 = (void *)dx.d3d9;
            void **vtable = *(void ***)d3d9;
            hr = ((HRESULT(__attribute__((stdcall)) *)(void *, int, int, HWND, DWORD, void *, void **))
                      vtable[0x40 / 4])(d3d9, dx.adapterIndex, 1, hwnd, behavior, d3dpp, (void **)&dx.device);

            if (hr >= 0)
                return hr;

            WinSleep(100);
        }

#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
        /* A different adapter also needs a new mode and window placement. */
        return hr;
#else
        if (dx.adapterIndex == 0)
            return hr;

        dx.adapterIndex = 0;
#endif
    }
}

static HRESULT R_CreateDevice(HWND hwnd, DWORD behavior, void *d3dpp)
{
    return R_CreateDevice_impl(hwnd, behavior, d3dpp);
}

void R_UpdateGpuSyncType(void)
{
#if COD2_RECONCILED
    dx.gpuSync = (*(const dvar_t **)imp_r_multiGpu)->current.enabled ? 0 :
                 (*(const dvar_t **)imp_r_gpuSync)->current.integer;
#else

    int v;
    if (!*(byte *)(*(int *)imp_r_multiGpu + 8))
        v = *(int *)(*(int *)imp_r_gpuSync + 8);
    else
        v = 0;
    dx.gpuSync = v;
#endif
}

void R_EndRegistration(void)
{
    Material_FinishLoading();
    R_AddCmdTouchAllImages();
}

static void R_EndView(int viewIndex)
{
    R_EndDrawGroupLoop( (GfxDrawGroupType)(4), viewIndex);
    R_EndDrawGroupSection(4);
}

static void R_DoneRenderingViews(void)
{
    R_IssueDrawGroups();
}

static void R_TrackStatistics(trStatistics_t *stats)
{
    rg.stats = stats;
}

#if COD2_HOSTED
#include "r_init/03.inc"
#endif

refexport_t *GetRefAPI(int apiVersion, refimport_t *rimp)
{
    static refexport_t re;
    typedef void (*ri_Printf_fn)(int, const char *, ...);

    if (apiVersion == 60) {
        extern refexport_t *GetRefAPI_v60_adapt(refimport_t *);
        return GetRefAPI_v60_adapt(rimp);
    }

    memcpy(&ri, rimp, sizeof(ri));
    memset(&re, 0, sizeof(re));

    if (apiVersion != 59) {
        ((ri_Printf_fn)(*(void **)&ri))(0, "Mismatched REF_API_VERSION: expected %i, got %i\n", 59, apiVersion);
        return NULL;
    }

#if COD2_RECONCILED
    R_ResetRendererRandom();
#endif

    byte *r = (byte *)&re;
/* The offsets below are x86 byte offsets into refexport_t (4-byte pointer slots).
 * On x64 every slot is 8 bytes, so slot N sits at off*2. refexport_t is a uniform
 * array of pointer-sized slots (its lone bool member is slot-padded), so doubling
 * the x86 offset yields the correct x64 offset. Without this, re is built with
 * every function pointer at half its real offset -> garbage (re.BeginRegistration
 * faulted at CL_InitRenderer). (x64 port Stage 4.) */
#if defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
#define RE(off, fn) *(void **)(r + (off) * 2) = (void *)(fn)
#else
#define RE(off, fn) *(void **)(r + (off)) = (void *)(fn)
#endif

    RE(0, R_Shutdown);
    RE(4, R_BeginRegistration);
    RE(8, imp_R_RegisterModel);
    RE(12, imp_R_RegisterInlineModel);
    RE(48, imp_R_GetMinSpecImageMemory);
    RE(16, imp_Material_RegisterHandle);
    RE(20, imp_R_RegisterRawImage);
    RE(24, imp_Material_IsDefault);
    RE(28, imp_R_LoadWorld);
    RE(32, imp_R_GetWorldBounds);
    RE(36, imp_R_FinishLoadingModels);
    RE(40, imp_R_SetIgnorePrecacheErrors);
    RE(44, imp_R_GetIgnorePrecacheErrors);
    RE(68, R_EndRegistration);
    RE(52, imp_R_GetMaterialName);
    RE(56, imp_R_GetMaterialSubimageCount);
    RE(60, imp_R_IsMaterialRefractive);
    RE(64, imp_R_GetFarPlaneDist);
    RE(168, imp_R_BeginFrame);
    RE(172, imp_R_EndFrame);
    RE(176, imp_R_BeginDebugFrame);
    RE(180, imp_R_EndDebugFrame);
    RE(184, R_EndView);
    RE(188, R_DoneRenderingViews);
    RE(192, imp_R_AddCmdSaveScreen);
    RE(196, imp_R_AddCmdBlendSavedScreen);
    RE(200, R_AddCmdClearScreen);
    RE(204, R_AddCmdSetViewport);
    RE(208, imp_R_MarkFragments);
    RE(212, imp_R_ModelBounds);
    RE(72, imp_R_ClearScene);
    RE(76, imp_R_DefaultVertexFrames);
    RE(80, imp_R_AddPolyToScene);
    RE(84, imp_R_AddLightToScene);
    RE(88, imp_R_InterpretSunLightParseParams);
    RE(92, imp_R_ResetSunLightParseParams);
    RE(96, imp_R_SetCullDist);
    RE(100, imp_R_SetFog);
    RE(104, imp_R_SwitchFog);
    RE(108, imp_R_ArchiveFogState);
    RE(112, imp_R_ClearFogs);
    RE(116, imp_R_SetSunLightOverride);
    RE(120, imp_R_ResetSunLightOverride);
    RE(124, imp_R_RenderScene);
    RE(128, imp_R_BeginDelayedDrawing);
    RE(132, imp_R_EndDelayedDrawing);
    RE(136, imp_R_IssueDelayedDrawing);
    RE(140, imp_R_ClearFlares);
    RE(148, R_AddCmdDrawStretchPic);
    RE(152, R_AddCmdDrawStretchPicRotate);
    RE(156, R_AddCmdDrawStretchRaw);
    RE(160, R_AddCmdDrawQuadPic);
    RE(164, R_AddCmdDrawSprite);
    RE(144, imp_R_AddCmdSetMaterialColor);
    RE(224, imp_R_RegisterFont);
    RE(228, imp_R_ResetImageAllocations);
    RE(232, imp_R_FreeImageAllocations);
    RE(236, imp_R_BeginCubemapShot);
    RE(240, imp_R_EndCubemapShot);
    RE(244, imp_R_SaveCubemapShot);
    RE(248, imp_R_LightingFromCubemapShots);
    RE(252, imp_R_LocateDebugStrings);
    RE(256, imp_R_LocateDebugLines);
    RE(260, imp_R_AddPlume);
    RE(264, imp_R_ShutdownDebug);
    RE(216, R_TrackStatistics);
    RE(220, imp_R_PickMaterial);
    RE(268, imp_RB_UpdateColor);
    RE(272, imp_R_NormalizedTextScale);
    RE(276, imp_R_TextWidth);
    RE(280, imp_R_TextHeight);
    RE(284, imp_R_DrawText);
    RE(288, imp_R_AddCmdDrawTextInSpace);
    RE(292, imp_R_ConsoleTextWidth);
    RE(296, imp_R_DrawConsoleText);
    RE(300, imp_R_AddCmdDrawTextWithCursor);
    RE(304, imp_R_DObjGetSurfMaterials);
    RE(308, imp_R_DObjReplaceMaterial);
    RE(312, imp_R_ParseSunLight);
    RE(316, imp_Material_Duplicate);
#if COD2_HOSTED
    re.DuplicateFont = R_WebDuplicateFont;
#else
    RE(320, imp_R_DuplicateFont);
#endif
    /* XModelAllowReadSurface: a bool that occupies a full pointer slot at x86
     * offset 324. Like the RE() pointer slots it must be doubled on x64 (slot
     * sits at 324*2=648); writing the raw 324 left the real field false AND
     * corrupted the AddCmdDrawSprite pointer.
     *
     * Enabling it makes xmodels load their surfaces + skin materials, which is
     * required for ALL XModel geometry to render: static models (misc_model),
     * the viewmodel, and skinned player models. With it off, XModelGetSurfaces
     * returns 0 surfaces so static-model bounds never compute (they stay cleared
     * to +/-FLT_MAX and filter into solid leaves), and no dynamic model draws.
     *
     * This path exercises the DX9 material technique/pass/shader-argument data
     * structures. That subsystem used to crash on x64 while marshalling foliage
     * material techniques (the "data-blob wall"), so it was formerly gated behind
     * COD2_XSURF (default off). Subsequent data-blob retyping fixed those crashes:
     * validated crash-free with surfaces enabled across mp_toujane, mp_carentan,
     * mp_dawnville, mp_harbor, mp_leningrad, mp_matmata, mp_railyard, mp_burgundy.
     * Now default ON; set COD2_NOXSURF=1 to disable if a specific map regresses. */
#if defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__)
    {
        extern char *getenv(const char *);
        *(byte *)(r + 324 * 2) = getenv("COD2_NOXSURF") ? 0 : 1;
    }
#else
    *(byte *)(r + 324) = 1;
#endif
    RE(328, imp_R_SyncRenderThread);
    RE(332, imp_R_AbortRenderCommands);
#if defined(COD2_X64) && (defined(__APPLE__) || COD2_WINDOWS_NATIVE || COD2_LINUX_D3D9)
    /* Keep API59's layout and void wait ABI. Its native wait callback owns
     * Mac CL_SyncGpu's delay query and polling, with one renderer clock. */
    re.IsGpuFenceFinished = RB_IsGpuFenceFinished;
    re.SyncGpu = RB_AdaptiveGpuSyncWait;
    re.GpuWaited = RB_GpuWaited;
#else
    RE(336, imp_RB_IsGpuFenceFinished);
    RE(340, imp_RB_AdaptiveGpuSyncWait);
    RE(344, imp_RB_GpuWaited);
#endif
    RE(348, imp_R_SetLodOrigin);

#undef RE

    return &re;
}

void R_Error(errorParm_t errorLevel, const char *msg, ...)
{
    char text[1024];
    va_list vargs;

    if (Sys_IsMainThread())
        R_SyncRenderThread();

    if (dx.inScene) {
        void *dev = (void *)dx.device;
        void **vt = *(void ***)dev;
        ((int (*)(void *))vt[0xa8 / 4])(dev);
        dx.inScene = 0;
    }

    va_start(vargs, msg);
    vsnprintf(text, 0x3ff, msg, vargs);
    va_end(vargs);
    text[1023] = '\0';

#ifdef GFX_REAL_D3D9
    fprintf(stderr, "[R_ERROR] level=%d caller=%p msg='%s'\n",
            errorLevel, __builtin_return_address(0), text);
    fflush(stderr);
#endif
    ((void (*)(int, const char *, ...))ri.Error)(errorLevel, "%s", text);
}

void R_GammaCorrect(byte *buffer, int bufSize)
{
    unsigned short gammaTable[256];
    float invGamma;
    int i;

#if COD2_RECONCILED
    invGamma = 1.0f / (*(const dvar_t **)imp_r_gamma)->current.value;
#else
    invGamma = 1.0f / *(float *)(*(int *)imp_r_gamma + 8);
#endif

    if (invGamma == 1.0f) {

        for (i = 0; i < 256; i++)
            gammaTable[i] = (unsigned short)(i + (i << 8));
    } else {

        for (i = 0; i < 256; i++)
            gammaTable[i] = (unsigned short)(int)floorf((float)pow((double)(i / 255.0f), (double)invGamma) * 65535.0f + 0.5f);
    }

    for (i = 0; i < bufSize; i++)
        buffer[i] = (byte)(gammaTable[buffer[i]] / 257);
}

static void R_InitSystems(void)
{
    R_InitImages();
    Material_Init();
    R_InitFonts();
    rg.sceneWaterMapSetupsCount = 0;
    R_InitLightDefs();
    R_ClearFogs();
    R_InitDebug();
    *(char *)&rg = 1;
}

void R_FatalLockError(HRESULT hr)
{
    ((void (*)(int, const char *, ...))ri.Printf)(0, (const char *)"********** DirectX failed a call to lock a vertex buffer or an index buffer **********\n");
    ((void (*)(int, const char *, ...))ri.Printf)(0, "********** error information:  %s\n", DXGetErrorDescription9A(hr));
    ((void (*)(void))ri.Sys_DirectXFatalError)();
}

static void R_Shutdown(qboolean destroyWindow)
{
    byte *d = (byte *)&dx;

#ifdef GFX_REAL_D3D9
    if (COD2_DEBUG_ENV("REALD3D9_MATDIAG")) {
        fprintf(stderr, "[R_SHUTDOWN] destroyWindow=%d caller0=%p caller1=%p caller2=%p\n",
                destroyWindow, __builtin_return_address(0),
                __builtin_return_address(1), __builtin_return_address(2));
        fflush(stderr);
    }
#endif

    *(byte *)&rg = 0;

    if (dx.device) {
        if (!dx.deviceLost)
            RB_ClearAllStreamSources();
    }

    R_ShutdownBackendData();
    R_ShutdownDebug();
    RB_SaveLightVisHistory();
    R_ShutdownLightDefs();
    R_ShutdownWorld();
    R_ShutdownFonts();
    R_ShutdownModels();
    Material_Shutdown();
    R_ShutdownImages();

#if defined(COD2_X64)
    rgp.world = NULL;
#else
    *(int *)((byte *)&rgp + 4252) = 0;
#endif
    R_UnlockSkinnedCache();
    R_FlushStaticModelCache();

    if (destroyWindow) {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9 && COD2_CODX
        { extern void Win_D3D9_WindowGamma(int, float); Win_D3D9_WindowGamma(0, 1.0f); }
#endif
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
        Win_D3D9_RestoreGammaRamp(dx.device);
#endif
        R_ReleaseForShutdownOrReset();

#if COD2_RECONCILED
        while (dx.windowCount != 0) {
            int idx = --dx.windowCount;
            dx.windows[idx].hwnd = NULL;
        }
        R_SafeRelease((void **)&dx.device);
        R_SafeRelease((void **)&dx.d3d9);
#if COD2_LINUX_D3D9
        /* The Vulkan surface belongs to the device and must retire before its SDL window. */
        MacDisplay_ReleaseDisplay();
#endif
#else
        while (*(int *)(d + 11592) != 0) {
            int idx = *(int *)(d + 11592) - 1;
            *(int *)(d + 11592) = idx;
            *(void **)(d + 11584 + idx * 16 + 12) = NULL;
        }

        R_SafeRelease((void **)(d + 8));

        R_SafeRelease((void **)(d + 4));
#endif

        R_UnregisterDvars();
    }

    R_UnregisterCmds();
}

void R_SetColorMappings(void)
{
    unsigned short gammaRamp[256];
    float invGamma;
    int i;

#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9 && COD2_CODX
    /* Windowed CoD2x gamma is saved and restored per monitor on the main thread. */
    if (!vidConfig.isFullscreen)
        return;
#endif
    if (!vidConfig.deviceSupportsGamma)
        return;

#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    if ((*(const dvar_t **)imp_r_ignoreHwGamma)->current.enabled) {
        Win_D3D9_RestoreGammaRamp(dx.device);
        return;
    }
#endif
#if COD2_RECONCILED
    invGamma = 1.0f / (*(const dvar_t **)imp_r_gamma)->current.value;
#if defined(__APPLE__) || COD2_LINUX_D3D9
    if ((*(const dvar_t **)imp_r_ignoreHwGamma)->current.enabled)
        invGamma = 1.0f;
#endif
#else
    invGamma = 1.0f / *(float *)(*(int *)imp_r_gamma + 8);
#endif

    if (invGamma == 1.0f) {
        for (i = 0; i < 256; i++)
            gammaRamp[i] = (unsigned short)(i + (i << 8));
    } else {
        for (i = 0; i < 256; i++)
            gammaRamp[i] = (unsigned short)(int)floorf((float)pow((double)(i / 255.0f), (double)invGamma) * 65535.0f + 0.5f);
    }

#if COD2_HOSTED
#include "r_init/04.inc"
#else
    RB_SetGammaRamp( (const GfxGammaRamp *)(gammaRamp));
#endif
}

extern void R_InitRenderTargets(void);
extern void R_InitStaticModelCache(void);
extern void RB_SetInitialState(void);
extern const char *va(const char *fmt, ...);

static void R_DxFatalError(const char *fmt, int size, HRESULT hr)
{
#if COD2_RECONCILED
    R_FatalInitError(va(fmt, size, DXGetErrorDescription9A(hr)));
#else
    typedef void (*ri_fn)(int, const char *, ...);
    typedef void (*ri_err_fn)(void);
    ri_fn Printf = (ri_fn)ri.Printf;
    ri_err_fn Error = (ri_err_fn)ri.Sys_DirectXFatalError;
    const char *msg = va(fmt, size, DXGetErrorDescription9A(hr));
    Printf(0, "------- Initializing Renderer -------");
    Printf(0, "------- Renderer Initialization -------");
    Printf(0, "------- Server Initialization -------");
    Printf(0, "\n%s\n", msg);
    Error();
#endif
}

static Bool R_CreateForInitOrReset(void)
{
    typedef void (*ri_fn)(int, const char *, ...);
    byte *dxp = (byte *)(void *)&dx;
    int i;

#if COD2_RECONCILED
    ((ri_fn)ri.Printf)(0, "Initializing render targets...\n");
#else
    ((ri_fn)ri.Printf)(0, "R_InitRenderTargets");
#endif
    R_InitRenderTargets();
#if COD2_RECONCILED
    ((ri_fn)ri.Printf)(0, "Initializing static model cache...\n");
#else
    ((ri_fn)ri.Printf)(0, "R_InitStaticModelCache");
#endif
    R_InitStaticModelCache();
#if COD2_RECONCILED
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); Com_Printf("[dr] after staticmodelcache=%d\n", g_disableRendering); }
#if COD2_RECONCILED
    )
#endif
#if COD2_RECONCILED
    ((ri_fn)ri.Printf)(0, "Initializing dynamic buffers...\n");
#else
    ((ri_fn)ri.Printf)(0, "Dynamic buffers");
#endif

    /* Dynamic buffer pools: were hardcoded x86 DxGlobals byte offsets (dxp+116xx);
     * r_ib_state_t/r_vb_state_t are 16B on x64 (8B buffer ptr) so use typed fields. */
    int isDx7 = (r_rendererInUse->current.integer == 2);
    int vbSize = isDx7 ? 0x120000 : 0x200000;
    void *d3dDevice;
    void **vtable;
    HRESULT hr;
    typedef HRESULT(D3DVTCC * CreateVB_fn)(void *, int, int, int, int, void **, void *);
    typedef HRESULT(D3DVTCC * CreateIB_fn)(void *, int, int, int, int, void **, void *);

    dx.dynamicVertexBufferPool[0].used = 0;
    dx.dynamicVertexBufferPool[0].total = vbSize;
    d3dDevice = (void *)dx.device;
    vtable = *(void ***)d3dDevice;
    hr = ((CreateVB_fn)vtable[26])(d3dDevice, vbSize, 0x208, 0, 0, (void **)&dx.dynamicVertexBufferPool[0].buffer, NULL);
    if (hr < 0)
        R_DxFatalError("Couldn't create a %i-byte dynamic vertex buffer: %s", vbSize, hr);
    dx.dynamicVertexBuffer = &dx.dynamicVertexBufferPool[0];

#if defined(COD2_X64) && (defined(__APPLE__) || COD2_WINDOWS_NATIVE)
    for (i = 0; i < 1; i++) {
#else
    for (i = 0; i < 2; i++) {
#endif
        int loopVbSize = (r_rendererInUse->current.integer == 2) ? 0x480000 : 0x800000;
        dx.skinnedCacheVbPool[i].used = 0;
        dx.skinnedCacheVbPool[i].total = loopVbSize;
        d3dDevice = (void *)dx.device;
        vtable = *(void ***)d3dDevice;
        hr = ((CreateVB_fn)vtable[26])(d3dDevice, loopVbSize, 0x208, 0, 0, (void **)&dx.skinnedCacheVbPool[i].buffer, NULL);
        if (hr < 0)
            R_DxFatalError("Couldn't create a %i-byte dynamic vertex buffer: %s", loopVbSize, hr);
    }

    dx.dynamicIndexBufferPool[0].used = 0;
    dx.dynamicIndexBufferPool[0].total = 0x200000;
    d3dDevice = (void *)dx.device;
    vtable = *(void ***)d3dDevice;
    hr = ((CreateIB_fn)vtable[27])(d3dDevice, 0x200000, 0x208, 0x65, 0, (void **)&dx.dynamicIndexBufferPool[0].buffer, NULL);
    if (hr < 0)
        R_DxFatalError("Couldn't create a %i-byte dynamic index buffer: %s", 0x200000, hr);
    dx.dynamicIndexBuffer = &dx.dynamicIndexBufferPool[0];

    dx.tempSkinBuf = (byte *)((void *(*)(int))ri.Z_VirtualReserveInternal)(0xa00000);

#if COD2_RECONCILED
    ((ri_fn)ri.Printf)(0, "Initializing particle cloud buffer...\n");
#else
    ((ri_fn)ri.Printf)(0, "Particle cloud");
#endif
    R_CreateParticleCloudBuffer();
#if COD2_RECONCILED
    ((ri_fn)ri.Printf)(0, "Creating Direct3D queries...\n");
#else
    ((ri_fn)ri.Printf)(0, "State");
#endif

    dx.tempSkinPos = 0;
    dx.dynamicBufferFrame = 0;
#if COD2_RECONCILED
    dx.flushGpuQueryIssued = 0;
    dx.flushGpuQuery = NULL;
#if COD2_LINUX_D3D9 || (COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
    HRESULT fenceResult = Win_D3D9_CreateGpuFence(dx.device, (void **)&dx.flushGpuQuery);
    if (fenceResult < 0)
        ri.Printf(0, "Direct3D 9 GPU event query unavailable: %s\n", R_ErrorDescription(fenceResult));
#endif
#endif

#if COD2_RECONCILED
    SunFlareDynamic *sunFlares = (SunFlareDynamic *)imp_sunFlareArray;
    for (i = 0; i < 4; i++) {
        for (int slot = 0; slot < 2; ++slot) {
            typedef HRESULT(D3DVTCC *CreateQueryFn)(void *, int, void **);
            void **table = *(void ***)dx.device;
            sunFlares[i].sunQuery[slot] = NULL;
            HRESULT result = ((CreateQueryFn)table[118])(dx.device, 9,
                (void **)&sunFlares[i].sunQuery[slot]);
            if (result < 0)
                ri.Printf(0, "Couldn't create a sun occlusion query: %s\n", R_ErrorDescription(result));
            sunFlares[i].sunQueryIssued[slot] = 0;
        }
    }
#else
    byte *sunFlares = (byte *)imp_sunFlareArray;
    for (i = 0; i < 4; i++) {
        sunFlares[i * 0x30 + 0x2c] = 0;
        sunFlares[i * 0x30 + 0x2d] = 0;
    }
#endif

#if COD2_RECONCILED
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); Com_Printf("[dr] after stateblock=%d\n", g_disableRendering); }
#if COD2_RECONCILED
    )
#endif
#if COD2_RECONCILED
    ((ri_fn)ri.Printf)(0, "Setting initial state...\n");
#else
    ((ri_fn)ri.Printf)(0, "Initial state");
#endif
    RB_SetInitialState();
#if COD2_RECONCILED
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); Com_Printf("[dr] after setinitialstate=%d\n", g_disableRendering); }
#if COD2_RECONCILED
    )
#endif
    return 1;
}

extern void Swap_Init(void);
extern void R_RegisterDvars(void);
extern void R_RegisterCmds(void);
extern void R_InitBackendData(void);
extern void R_InitDrawGroups(void);
extern void R_InitSystems(void);
extern void FFT_Init(int *fftBitswap, complex_t *fftTrigTable);
extern void *Direct3DCreate9(int sdkVersion);  /* returns a pointer; `int` truncated it on x64 */
extern double sin(double);
#if defined(COD2_X64)
extern int R_CheckDxCaps(const D3DCAPS9 *caps);
extern void RB_InitSceneViewport(void);
#endif
#if COD2_WIN32_D3D9
extern void *Win_D3D9_Direct3DCreate9(void);
#if COD2_WINDOWS_NATIVE
extern int Dvar_GetInt(const char *name);
extern unsigned Win_D3D9_SelectAdapter(void *d3d, int monitorNumber);
extern const char *Win_D3D9_AdapterName(void *d3d, unsigned adapter);
extern void *Win_D3D9_PrepareWindow(void *d3d, unsigned adapter, int width, int height, int fullscreen, int refresh, int borderless);
#else
extern void *Win_D3D9_PrepareWindow(int width, int height, int fullscreen, int refresh);
#endif
extern void Win_D3D9_PresentParameters(const int *words, void *window, void *out);
#endif
#if defined(COD2_X64) && COD2_APPLE_SDK
static void R_InitNativeDeviceCaps(void)
{
    extern const dvar_t *r_rendererPreference;
    extern const dvar_t *r_aaSamples;
    D3DCAPS9 caps;
    void *d3d = dx.d3d9;
    void **methods = *(void ***)d3d;
    HRESULT hr = 0;
    int attempt;
    int requested;
    int renderer;
    int allowed;
    int best;

    /* SDL creates the current GL context in CreateDevice. Query the native
     * provider here, before material/system initialization consumes its caps. */
    for (attempt = 0; attempt < 20; ++attempt) {
        hr = ((HRESULT(D3DVTCC *)(void *, UINT, int, void *))methods[14])(
            d3d, dx.adapterIndex, 1, &caps);
        if (hr >= 0)
            break;
        WinSleep(100);
    }
    if (hr < 0) {
        R_FatalInitError(va("GetDeviceCaps failed: %s", R_ErrorDescription(hr)));
        return;
    }

    ri.Printf(0, "Pixel shader version is %i.%i\n",
              (caps.PixelShaderVersion >> 8) & 255, caps.PixelShaderVersion & 255);
    ri.Printf(0, "Vertex shader version is %i.%i\n",
              (caps.VertexShaderVersion >> 8) & 255, caps.VertexShaderVersion & 255);
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    Win_GraphicsProbeCaps(&caps);
#endif
    allowed = R_CheckDxCaps(&caps);
    requested = r_rendererPreference->current.integer;
    /* Follow Windows 0x100117cb, which keeps the best allowed path. Mac 0xcc599
     * hardcodes Direct3D 7 here, a visible downgrade on capable hardware. */
    best = (allowed & 2) ? 1 : 2;
    renderer = requested && ((allowed >> requested) & 1) ? requested : best;
    if (!requested) {
        ri.Printf(0, "Using %s code path because it is the best available path on this hardware.\n",
                  renderer == 1 ? "Direct3D 9" : "Direct3D 7");
    } else if (renderer == requested) {
        ri.Printf(0, "Using %s code path because r_rendererPreference is set to %s.\n",
                  renderer == 1 ? "Direct3D 9" : "Direct3D 7",
                  ri.Dvar_EnumToString((dvar_t *)r_rendererPreference));
    } else {
        ri.Printf(0, "Using %s code path because the requested %s code path is unavailable.\n",
                  renderer == 1 ? "Direct3D 9" : "Direct3D 7", requested == 1 ? "Direct3D 9" : "Direct3D 7");
    }
    ri.Dvar_SetInt(r_rendererInUse, renderer);

    vidConfig.maxTextureSize = caps.MaxTextureWidth < caps.MaxTextureHeight
        ? caps.MaxTextureWidth : caps.MaxTextureHeight;
    vidConfig.maxTextureMaps = caps.MaxSimultaneousTextures;
    vidConfig.maxTextureCoords = caps.MaxTextureBlendStages;
    vidConfig.maxActiveLights = caps.MaxActiveLights;
    vidConfig.deviceSupportsGamma = (caps.Caps2 >> 17) & 1;
    dx.maxClipPlanes = caps.MaxUserClipPlanes < 6 ? caps.MaxUserClipPlanes : 6;
    dx.anisotropicMinSupported = (caps.TextureFilterCaps >> 10) & 1;
    dx.anisotropicMagSupported = (caps.TextureFilterCaps >> 26) & 1;
    dx.maxAnisotropy = caps.MaxAnisotropy;
    dx.stencilTwoSided = (caps.StencilCaps >> 8) & 1;
    dx.stencilWrap = (caps.StencilCaps & 0xc0) == 0xc0;
    dx.slopeScaleDepthBias = (caps.RasterCaps >> 25) & 1;
    dx.canMipCubemaps = (caps.TextureCaps >> 16) & 1;
    dx.hasBlendOp = (caps.PrimitiveMiscCaps >> 11) & 1;
    dx.hasSeparateAlphaBlend = (caps.PrimitiveMiscCaps >> 17) & 1;
    dx.hasTransparencyMsaa = r_aaSamples->current.integer != 1 &&
        ((HRESULT(D3DVTCC *)(void *, UINT, int, int, DWORD, int, int))methods[10])(
            d3d, dx.adapterIndex, 1, 0x15, 0, 1, 0x41415353) == 0;
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    Win_GraphicsProbeMode(renderer, allowed, dx.hasTransparencyMsaa);
#endif
}

#if COD2_MAC_D3D9
/* The display's modes and the current one come from the display code, as the
 * OpenGL build's Direct3D layer has them (src/Mac/DirectX_9/CDirect3D.c): the
 * selected display's own sizes and refresh rates, read again when r_monitor or
 * the display changes. The Metal library does not know the display; asked,
 * it reports one 1920 x 1080 mode at 60 Hz. */
extern int MacDisplay_GetNumModes(void);
extern unsigned short MacDisplay_GetNthMode(int index, int *width, int *height, int *depth, int *refresh);
extern unsigned short MacDisplay_GetCurrentMode(int *width, int *height, int *depth, int *refresh);

static UINT R_MacDisplayModeCount(void)
{
    return (UINT)MacDisplay_GetNumModes();
}

static HRESULT R_MacDisplayMode(UINT index, D3DDISPLAYMODE *mode)
{
    int width = 0, height = 0, depth = 0, refresh = 0;
    memset(mode, 0, sizeof(*mode));
    if (index >= R_MacDisplayModeCount())
        return (HRESULT)(int32_t)0x8876086cu;
    MacDisplay_GetNthMode((int)index, &width, &height, &depth, &refresh);
    if (depth == 32) {
        mode->Width = width;
        mode->Height = height;
        mode->RefreshRate = refresh;
        mode->Format = (D3DFORMAT)22;
    }
    return 0;
}
#endif

#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
static const dvar_t *R_SaveAdapterEnum(const char *name, char *value, size_t size)
{
    extern const dvar_t *Dvar_FindVar(const char *name);
    const dvar_t *dvar = Dvar_FindVar(name);

    snprintf(value, size, "%s", ri.Dvar_GetVariantString(name));
    /* A renderer restart restores the latched name as a string. Only an
     * in-place adapter fallback has an enum whose backing table is reused. */
    if (!dvar || dvar->type != 6 /* enum */)
        return NULL;
    return dvar;
}

static const dvar_t *R_RegisterAdapterEnum(const char *name, const dvar_t *previous,
                                          const char **names, int defaultIndex, const char *requested)
{
    int isMode = !strcmp(name, "r_mode");
    int selected = defaultIndex;

    if (!previous) {
        const dvar_t *dvar = ri.Dvar_RegisterEnum(name, names, defaultIndex, 0x2021);
        /* A saved or launch size the adapter lacks has just become the default,
         * the smallest one. Take the nearest that fits inside it instead. */
        if (!isMode || dvar->current.integer != defaultIndex)
            return dvar;
        selected = MacPlatform_ChooseMode(names, requested);
        if (selected != defaultIndex) {
            ri.Printf(0, "Display no longer offers r_mode %s; using %s\n", requested, names[selected]);
            ri.Dvar_SetInt(dvar, selected);
        }
        return dvar;
    }

    DvarValue resetValue = {0};
    resetValue.integer = defaultIndex;
    ri.Dvar_ChangeResetValue(previous, resetValue);
    ri.Dvar_UpdateEnumDomain(previous, names);
    if (isMode) {
        selected = MacPlatform_ChooseMode(names, requested);
    } else {
        for (int i = 0; names[i]; ++i) {
            if (!strcmp(names[i], requested)) {
                selected = i;
                break;
            }
        }
    }
    ri.Dvar_SetInt(previous, selected);
    return previous;
}
#endif

static Bool R_InitNativeDisplayModes(void)
{
    extern const dvar_t *r_mode;
    extern const dvar_t *r_displayRefresh;
    void *d3d = dx.d3d9;
    void **methods = *(void ***)d3d;
    UINT modeCount;
    UINT modeIndex;
    int resolutions[256][2];
    int refreshRates[256];
    int resolutionCount = 0;
    int refreshCount = 0;
    int defaultMode = 0;
    int defaultRefresh = 0;
    int i;
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    static char resolutionNames[256][24];
    static char refreshNames[256][16];
    char requestedMode[sizeof(resolutionNames[0])];
    char requestedRefresh[sizeof(refreshNames[0])];
    const dvar_t *previousMode = R_SaveAdapterEnum("r_mode", requestedMode, sizeof(requestedMode));
    const dvar_t *previousRefresh = R_SaveAdapterEnum("r_displayRefresh", requestedRefresh, sizeof(requestedRefresh));
#else
    int requestedRefresh = 60;
    int selectedRefresh;
    char *text = dx.modeText;
    /* The previous enum can point into modeText. Read it before rebuilding. */
    sscanf(ri.Dvar_GetVariantString("r_displayRefresh"), "%i", &requestedRefresh);
#endif

#if COD2_MAC_D3D9
    (void)methods;
    modeCount = R_MacDisplayModeCount();
#else
    modeCount = ((UINT(D3DVTCC *)(void *, UINT, int))methods[6])(d3d, dx.adapterIndex, 0x16);
#endif
    dx.displayModeCount = 0;
    for (modeIndex = 0; modeIndex < modeCount && dx.displayModeCount < 256; ++modeIndex) {
        D3DDISPLAYMODE *mode = &dx.displayModes[dx.displayModeCount];
#if COD2_MAC_D3D9
        HRESULT hr = R_MacDisplayMode(modeIndex, mode);
#else
        HRESULT hr = ((HRESULT(D3DVTCC *)(void *, UINT, int, UINT, D3DDISPLAYMODE *))methods[7])(
            d3d, dx.adapterIndex, 0x16, modeIndex, mode);
#endif
        if (hr >= 0) {
            if (!mode->RefreshRate)
                mode->RefreshRate = 60;
            ++dx.displayModeCount;
        }
    }

    /* All enumerated modes have the same format. The Mac comparator orders
     * width, height, then refresh; equal entries are interchangeable. */
    for (i = 1; i < dx.displayModeCount; ++i) {
        D3DDISPLAYMODE mode = dx.displayModes[i];
        int at = i;
        while (at && R_DisplayModeLess((const _D3DDISPLAYMODE *)&mode,
                                      (const _D3DDISPLAYMODE *)&dx.displayModes[at - 1])) {
            dx.displayModes[at] = dx.displayModes[at - 1];
            --at;
        }
        dx.displayModes[at] = mode;
    }
    for (i = 0; i < dx.displayModeCount; ++i) {
        const D3DDISPLAYMODE *mode = &dx.displayModes[i];
        int at;
        if ((!resolutionCount || resolutions[resolutionCount - 1][0] != (int)mode->Width ||
             resolutions[resolutionCount - 1][1] != (int)mode->Height) &&
            mode->Width >= 640 && mode->Height >= 480) {
            resolutions[resolutionCount][0] = mode->Width;
            resolutions[resolutionCount++][1] = mode->Height;
        }
        for (at = 0; at < refreshCount && refreshRates[at] < (int)mode->RefreshRate; ++at) {}
        if (at == refreshCount || refreshRates[at] != (int)mode->RefreshRate) {
            memmove(&refreshRates[at + 1], &refreshRates[at], (refreshCount - at) * sizeof(refreshRates[0]));
            refreshRates[at] = mode->RefreshRate;
            ++refreshCount;
        }
    }
    if (!resolutionCount) {
#if !(COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
        R_FatalInitError(va("No valid resolutions of %i x %i or above found", 640, 480));
#endif
        return 0;
    }
    for (i = 0; i < resolutionCount; ++i) {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
        dx.resolutionNameTable[i] = resolutionNames[i];
        snprintf(resolutionNames[i], sizeof(resolutionNames[i]), "%ix%i", resolutions[i][0], resolutions[i][1]);
#else
        dx.resolutionNameTable[i] = text;
        text += sprintf(text, "%ix%i", resolutions[i][0], resolutions[i][1]) + 1;
        if (resolutions[i][0] < 640 || resolutions[i][1] < 480)
            defaultMode = i;
#endif
    }
    dx.resolutionNameTable[resolutionCount] = NULL;
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    r_mode = R_RegisterAdapterEnum("r_mode", previousMode, dx.resolutionNameTable, defaultMode, requestedMode);
#else
    r_mode = ri.Dvar_RegisterEnum("r_mode", dx.resolutionNameTable, defaultMode, 0x2021);
#endif
    for (i = 0; i < refreshCount; ++i) {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
        dx.refreshRateNameTable[i] = refreshNames[i];
        snprintf(refreshNames[i], sizeof(refreshNames[i]), "%i Hz", refreshRates[i]);
#else
        dx.refreshRateNameTable[i] = text;
        text += sprintf(text, "%i Hz", refreshRates[i]) + 1;
#endif
        if (refreshRates[defaultRefresh] < 60)
            defaultRefresh = i;
    }
    dx.refreshRateNameTable[refreshCount] = NULL;
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    r_displayRefresh = R_RegisterAdapterEnum(
        "r_displayRefresh", previousRefresh, dx.refreshRateNameTable, defaultRefresh, requestedRefresh);
#else
    /* Native registration supplies the sorted render sizes bounded by the
     * selected panel's native pixels, including Retina sizes absent from SDL's
     * point-size modes. Keep that domain. Refresh rates need an explicit update
     * because re-registering an enum does not replace its domain. */
    r_displayRefresh = ri.Dvar_RegisterEnum("r_displayRefresh", dx.refreshRateNameTable, defaultRefresh, 0x2021);
    ri.Dvar_UpdateEnumDomain(r_displayRefresh, dx.refreshRateNameTable);
    selectedRefresh = defaultRefresh;
    for (i = 0; i < refreshCount; ++i) {
        if (refreshRates[i] == requestedRefresh) {
            selectedRefresh = i;
            break;
        }
    }
    {
        DvarValue resetValue = {0};
        resetValue.integer = defaultRefresh;
        ri.Dvar_ChangeResetValue(r_displayRefresh, resetValue);
    }
    ri.Dvar_SetInt(r_displayRefresh, selectedRefresh);
#endif
    return 1;
}

static int R_ChooseNativeRefresh(int width, int height, int refresh)
{
    int low = 0;
    int high = dx.displayModeCount - 1;
    while (low <= high) {
        int mid = (low + high) / 2;
        const D3DDISPLAYMODE *mode = &dx.displayModes[mid];
        int diff = (int)mode->Width - width;
        if (!diff)
            diff = (int)mode->Height - height;
        if (!diff)
            diff = (int)mode->RefreshRate - refresh;
        if (!diff)
            return refresh;
        if (diff < 0)
            low = mid + 1;
        else
            high = mid - 1;
    }
    if (high >= 0 && dx.displayModes[high].Width == (UINT)width &&
        dx.displayModes[high].Height == (UINT)height)
        return dx.displayModes[high].RefreshRate;
    if (low < dx.displayModeCount && dx.displayModes[low].Width == (UINT)width &&
        dx.displayModes[low].Height == (UINT)height)
        return dx.displayModes[low].RefreshRate;
    /* SDL can render sizes that do not occur in the physical mode list. */
    return refresh;
}

static void R_SetNativeAspectRatio(void)
{
    extern const dvar_t *r_aspectRatio;
    int aspect = r_aspectRatio->current.integer;
    if (!aspect) {
        int width = vidConfig.width;
        int height = vidConfig.height;
        if (vidConfig.isFullscreen) {
            /* The original GetSystemMetrics facade reads the current display
             * dimensions. Use the native display provider, not its old stub. */
#if COD2_MAC_D3D9
            int current[4] = {0, 0, 0, 0};
            MacDisplay_GetCurrentMode(&current[0], &current[1], &current[2], &current[3]);
            if (current[0] > 0 && current[1] > 0) {
                width = current[0];
                height = current[1];
            }
#else
            D3DDISPLAYMODE mode;
            void *d3d = dx.d3d9;
            void **methods = *(void ***)d3d;
            if (((HRESULT(D3DVTCC *)(void *, UINT, D3DDISPLAYMODE *))methods[8])(
                    d3d, dx.adapterIndex, &mode) >= 0 && mode.Width > 0 && mode.Height > 0) {
                width = mode.Width;
                height = mode.Height;
            }
#endif
        }
        int ratio = (int)floorf(((float)height * 16.0f) / (float)width + 0.5f);
        aspect = ratio == 10 ? 2 : ratio > 9 ? 1 : 3;
    }
    if (aspect == 1)
        vidConfig.aspectRatioWindow = 1.3333333730697632f;
    else if (aspect == 2)
        vidConfig.aspectRatioWindow = 1.600000023841858f;
    else if (aspect == 3)
        vidConfig.aspectRatioWindow = 1.7777777910232544f;
    vidConfig.aspectRatioPixel = ((float)vidConfig.height * vidConfig.aspectRatioWindow) / (float)vidConfig.width;
}

static Bool R_InitNativeHardware(void)
{
    extern const dvar_t *r_mode;
    extern const dvar_t *r_displayRefresh;
    extern const dvar_t *r_fullscreen;
    extern const dvar_t *r_aaSamples;
    extern const dvar_t *r_swapInterval;
    extern const dvar_t *r_gamma;
    extern void *MacDisplay_GetMainWindow(void);
    void *d3d;
#if !COD2_LINUX_D3D9 && !(COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
    void **methods;
#endif

    if (!dx.d3d9) {
        ri.Printf(0, "Getting Direct3D 9 interface...\n");
#if COD2_WIN32_D3D9
        dx.d3d9 = (IDirect3D9 *)Win_D3D9_Direct3DCreate9();
#else
        dx.d3d9 = (IDirect3D9 *)Direct3DCreate9(0x20);
#endif
        if (!dx.d3d9) {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
            Win_GraphicsProbeError(WIN_GRAPHICS_D3D9_UNAVAILABLE);
#endif
            ri.Printf(0, "Direct3D 9 failed to initialize\n");
            R_FatalInitError("Couldn't initialize renderer");
            return 0;
        }
    }
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    Win_GraphicsProbeStage(WIN_GRAPHICS_D3D9_LOADED);
    dx.adapterIndex = Win_D3D9_SelectAdapter(
        dx.d3d9, r_fullscreen->current.enabled ? Dvar_GetInt("r_monitor") : 0);
    Win_GraphicsProbeAdapter(dx.d3d9, dx.adapterIndex);
#else
    dx.adapterIndex = 0;
#endif
    if (!R_InitNativeDisplayModes()) {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
        unsigned previousAdapter = dx.adapterIndex;
        dx.adapterIndex = 0;
        if (previousAdapter)
            Win_GraphicsProbeAdapter(dx.d3d9, dx.adapterIndex);
        if (!previousAdapter || !R_InitNativeDisplayModes()) {
            Win_GraphicsProbeError(WIN_GRAPHICS_NO_USABLE_ADAPTER);
            R_FatalInitError("No valid Direct3D display modes of 640 x 480 or above found");
            return 0;
        }
#else
        return 0;
#endif
    }
    d3d = dx.d3d9;
#if COD2_LINUX_D3D9 || (COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
    const int requestedSamples = r_aaSamples->current.integer;
#else
    methods = *(void ***)d3d;
#endif
    for (;;) {
        int width = 640;
        int height = 480;
        int refresh = 60;
        int fullscreen = r_fullscreen->current.enabled;
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
        int borderless = fullscreen && ri.Dvar_GetBool("r_borderless");
        fullscreen = fullscreen && !borderless;
#endif
        int samples;
        int parameters[14] = {0};
        HRESULT hr;

        sscanf(ri.Dvar_EnumToString((dvar_t *)r_mode), "%ix%i", &width, &height);
        sscanf(ri.Dvar_EnumToString((dvar_t *)r_displayRefresh), "%i Hz", &refresh);
        int requestedRefresh = refresh;
        refresh = R_ChooseNativeRefresh(width, height, requestedRefresh);
        /* The menu lists rates across all sizes. A different size may have
         * forced a fallback. Keep a window's future fullscreen choice intact. */
        if (fullscreen && refresh != requestedRefresh) {
            for (int i = 0; dx.refreshRateNameTable[i]; ++i) {
                int hz;
                if (sscanf(dx.refreshRateNameTable[i], "%i", &hz) == 1 && hz == refresh) {
                    ri.Dvar_SetInt(r_displayRefresh, i);
                    break;
                }
            }
        }
        ri.Printf(0, "Game window successfully created.\n");
        dx.multiSampleType = (D3DMULTISAMPLE_TYPE)0;
        dx.multiSampleQuality = 0;
#if COD2_LINUX_D3D9 || (COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
#if COD2_LINUX_D3D9
        const int windowed = 1; /* SDL owns fullscreen. DXVK always presents windowed. */
#else
        const int windowed = !fullscreen;
#endif
        unsigned qualityLevels = 0;
        unsigned colorLevels = 0;
        for (samples = r_aaSamples->current.integer; samples > 1; --samples) {
            qualityLevels = Win_D3D9_MultisampleLevels(
                d3d, dx.adapterIndex, windowed, samples, &colorLevels);
            if (qualityLevels) {
                dx.multiSampleType = (D3DMULTISAMPLE_TYPE)samples;
                dx.multiSampleQuality = qualityLevels - 1;
                break;
            }
        }
#else
        for (samples = r_aaSamples->current.integer; samples > 1; --samples) {
            DWORD qualityLevels;
            dx.multiSampleType = (D3DMULTISAMPLE_TYPE)samples;
            hr = ((HRESULT(D3DVTCC *)(void *, UINT, int, int, int, int, DWORD *))methods[11])(
                d3d, dx.adapterIndex, 1, 0x15, !fullscreen, samples, &qualityLevels);
            if (hr >= 0) {
                dx.multiSampleQuality = qualityLevels - 1;
                break;
            }
        }
        if (samples <= 1) {
            dx.multiSampleType = (D3DMULTISAMPLE_TYPE)0;
            dx.multiSampleQuality = 0;
        }
#endif

        /* This is the existing native device/reset word contract: its SDL
         * provider owns the window pointer. It is not D3DPRESENT_PARAMETERS. */
        parameters[0] = width;
        parameters[1] = height;
        parameters[2] = 0x15;
        parameters[3] = 1;
        parameters[4] = dx.multiSampleType;
        parameters[5] = dx.multiSampleQuality;
        parameters[6] = 1;
        parameters[7] = !fullscreen;
        parameters[8] = 0x4b;
        parameters[11] = r_swapInterval->current.enabled ? 1 : (int)0x80000000u;
        parameters[12] = fullscreen ? refresh : 0;
#if COD2_WIN32_D3D9
        void *presentation[16]; /* D3DPRESENT_PARAMETERS, 64 bytes on x86_64 */
#if COD2_WINDOWS_NATIVE
        Win_D3D9_PresentParameters(parameters, NULL, presentation);
        Win_GraphicsProbeRequest(presentation);
#if COD2_WIN_GRAPHICS_FIXTURES
        Win_GraphicsProbeForceFailure(0);
#endif
        HWND window = (HWND)Win_D3D9_PrepareWindow(d3d, dx.adapterIndex, width, height, fullscreen, refresh, borderless);
#else
        HWND window = (HWND)Win_D3D9_PrepareWindow(width, height, fullscreen, refresh);
#endif
        Win_D3D9_PresentParameters(parameters, window, presentation);
        hr = window ? R_CreateDevice_impl(window, 0x40, presentation) : (HRESULT)0x8876086c;
#else
        hr = R_CreateDevice_impl(NULL, 0x40, parameters);
#endif
        if (hr >= 0) {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
            Win_GraphicsProbeDevice(dx.device);
#if COD2_WIN_GRAPHICS_FIXTURES
            Win_GraphicsProbeForceFailure(1);
#endif
#endif
            /* Unlike AGL, SDL creates the current GL context in CreateDevice.
             * Query its capabilities before any renderer resources use them. */
            R_InitNativeDeviceCaps();
            dx.deviceLost = 0;
            R_UpdateGpuSyncType();
            vidConfig.width = width;
            vidConfig.height = height;
            vidConfig.displayFrequency = refresh;
            vidConfig.isFullscreen = fullscreen;
            R_SetNativeAspectRatio();
            RB_InitSceneViewport();
            if (R_CreateForInitOrReset()) {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
                ri.Printf(0, "Direct3D 9 adapter: %s (ordinal %u)\n",
                    Win_D3D9_AdapterName(d3d, dx.adapterIndex), dx.adapterIndex);
#endif
#if COD2_LINUX_D3D9 || (COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
                if (samples > 1) {
                    ri.Printf(0, "Direct3D 9 anti-aliasing: %ix requested, %ix selected, %u color quality levels, %u usable, using quality %u\n",
                        requestedSamples, samples, colorLevels, qualityLevels, (unsigned)dx.multiSampleQuality);
                } else {
                    ri.Printf(0, "Direct3D 9 anti-aliasing: %ix requested, multisampling off\n", requestedSamples);
                }
#endif
                ri.Dvar_ClearModified(r_gamma);
                R_InitSystems();
#if COD2_WIN32_D3D9
                dx.windows[0].hwnd = window;
#else
                dx.windows[0].hwnd = (HWND)MacDisplay_GetMainWindow();
#endif
                dx.windows[0].width = width;
                dx.windows[0].height = height;
                dx.windowCount = 1;
                ri.Sys_HideSplashWindow();
                dx.targetWindowIndex = 0;
                return 1;
            }
        } else {
            ri.Printf(0, "Couldn't create a Direct3D device: %s\n", DXGetErrorDescription9A(hr));
        }
        if (r_aaSamples->current.integer > 1) {
            ri.Dvar_SetInt(r_aaSamples, r_aaSamples->current.integer - 1);
        } else if (r_displayRefresh->current.integer > 0 && vidConfig.displayFrequency > 60) {
            ri.Dvar_SetInt(r_displayRefresh, r_displayRefresh->current.integer - 1);
        } else if (r_mode->current.integer > 0 && (vidConfig.width > 640 || vidConfig.height > 480)) {
            ri.Dvar_SetInt(r_mode, r_mode->current.integer - 1);
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
        } else if (dx.adapterIndex) {
            dx.adapterIndex = 0;
            Win_GraphicsProbeAdapter(d3d, dx.adapterIndex);
            if (!R_InitNativeDisplayModes()) {
                Win_GraphicsProbeError(WIN_GRAPHICS_NO_USABLE_ADAPTER);
                R_FatalInitError("No valid Direct3D display modes of 640 x 480 or above found");
                return 0;
            }
#endif
        } else {
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
            if (window)
                Win_GraphicsProbeError(WIN_GRAPHICS_DEVICE_REFUSED);
#endif
            R_FatalInitError("Couldn't initialize renderer");
            return 0;
        }
    }
}
#endif
static void R_BeginRegistration_impl(vidConfig_t *vidConfigOut)
{
    typedef void (*PrintFunc)(int, const char *, ...);
    PrintFunc ri_printf = (PrintFunc)ri.Printf;

#ifdef GFX_REAL_D3D9
    if (COD2_DEBUG_ENV("REALD3D9_MATDIAG")) {
        extern struct DxGlobals dx;
        fprintf(stderr, "[R_BEGINREG] called, dx.device=%p caller=%p\n",
                (void *)dx.device, __builtin_return_address(0));
        fflush(stderr);
    }
#endif

    if (!ri_printf)
        return;
    ri_printf(0, "----- R_Init -----\n");
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    extern void Cod2x_FeaturesRenderer(void);
    Cod2x_FeaturesRenderer();
#endif
    Swap_Init();
    R_RegisterDvars();
#if defined(COD2_X64) && COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    if (!dx.device) {
        extern const dvar_t *r_rendererPreference;
        Win_GraphicsProbeBegin(r_rendererPreference->current.integer);
    }
#endif
#if COD2X_FILM
    R_Cod2xFilm_Init();
#endif
    R_RegisterCmds();
    memset(&rg, 0, sizeof(r_globals_t));
    memset(&rgp, 0, sizeof(r_global_permanent_t));
    {
        extern void RB_InitBackendGlobalStructs(void);
        extern void RB_DecideDefaultSamplerState(void);
        RB_InitBackendGlobalStructs();
        RB_DecideDefaultSamplerState();
    }
    R_InitBackendData();
    R_InitDrawGroups();
#if COD2_RECONCILED && !COD2_APPLE_SDK
    /* Map changes keep the device and its render targets and buffer pools. */
    Bool createResources = dx.device == NULL;
#endif
#if COD2_RECONCILED
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); Com_Printf("[disrend] after R_InitDrawGroups = %d\n", g_disableRendering); }
#if COD2_RECONCILED
    )
#endif

#if defined(COD2_X64) && COD2_APPLE_SDK
    if (dx.device)
        R_InitSystems();
    else if (!R_InitNativeHardware())
        return;
#else
    if (dx.device) {

        R_InitSystems();
    } else {
#ifdef GFX_REAL_D3D9

        {
            extern void *RealD3D9_Direct3DCreate9(void);
            extern void *RealD3D9_CreateGameWindow(int, int);
            extern void RealD3D9_FillPresentParams(void *, void *, int, int);
            int width = 640, height = 480;
            void *hwnd;
            unsigned char pp[56];
            HRESULT hr;

            ri_printf(0, "Initializing REAL Direct3D9 (GFX_REAL_D3D9)\n");
            if (!dx.d3d9)
                dx.d3d9 = (IDirect3D9 *)RealD3D9_Direct3DCreate9();
            hwnd = RealD3D9_CreateGameWindow(width, height);
            RealD3D9_FillPresentParams(pp, hwnd, width, height);
            hr = R_CreateDevice_impl((HWND)hwnd, 0x40, pp);
            ri_printf(0, "REAL CreateDevice hr=0x%x device=%p\n", (unsigned)hr, (void *)dx.device);

            vidConfig.width = width;
            vidConfig.height = height;
            vidConfig.displayFrequency = 60;
            vidConfig.isFullscreen = 0;
            vidConfig.aspectRatioWindow = (float)width / (float)height;
            vidConfig.aspectRatioPixel = (float)height * vidConfig.aspectRatioWindow / (float)width;
        }
#else

        if (!dx.d3d9) {
            ri_printf(0, "Initializing Direct3D\n");
            dx.d3d9 = (IDirect3D9 *)Direct3DCreate9(0x20);
            if (!dx.d3d9) {
                ri_printf(0, "Direct3DCreate9 failed\n");
            }
        }

        {
            int d3dpp[14];
            int width = 640, height = 480;

#if COD2_HOSTED
#include "r_init/05.inc"
#elif COD2_APPLE_SDK
            extern const dvar_t *r_mode;
            if (r_mode && r_mode->current.integer >= 0 && r_mode->current.integer < r_mode->domain.enumeration.stringCount)
                sscanf(r_mode->domain.enumeration.strings[r_mode->current.integer], "%dx%d", &width, &height);
#endif
            memset(d3dpp, 0, sizeof(d3dpp));
            d3dpp[0] = width;
            d3dpp[1] = height;
            d3dpp[2] = 0x15;
            d3dpp[3] = 1;
            d3dpp[6] = 1;
            d3dpp[8] = 0x4b;
            d3dpp[11] = 1;

            R_CreateDevice_impl(0, 0x40, d3dpp);
#if COD2_HOSTED
#include "r_init/06.inc"
#endif

            vidConfig.width = width;
            vidConfig.height = height;
            vidConfig.displayFrequency = 60;
#if COD2_APPLE_SDK
            extern const dvar_t *r_fullscreen;
            vidConfig.isFullscreen = r_fullscreen && r_fullscreen->current.enabled;
#else
            vidConfig.isFullscreen = 0;
#endif
            vidConfig.aspectRatioWindow = (float)width / (float)height;
#if COD2_HOSTED
#include "r_init/07.inc"
#endif
            vidConfig.aspectRatioPixel = (float)height * vidConfig.aspectRatioWindow / (float)width;

        }
#endif

#if !defined(COD2_X64)
        R_InitSystems();
#endif
    }

#if COD2_RECONCILED
    if (createResources) {
#endif
#if defined(COD2_X64)
        dx.windows[0].width = vidConfig.width;
        dx.windows[0].height = vidConfig.height;
        dx.windowCount = 1;
        dx.targetWindowIndex = 0;
        R_UpdateGpuSyncType();
        RB_InitSceneViewport();
#endif
        if (!R_CreateForInitOrReset()) {
            ri_printf(0, "R_CreateForInitOrReset failed\n");
        }
#if defined(COD2_X64)
        R_InitSystems();
#endif
#if COD2_RECONCILED
    }
#endif
#endif
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    R_SetColorMappings();
#elif COD2_LINUX_D3D9 || defined(__EMSCRIPTEN__) || (defined(COD2_X64) && (defined(__APPLE__) || COD2_WINDOWS_NATIVE))
    /* Gamma belongs to presentation, including windowed native rendering. */
    vidConfig.deviceSupportsGamma = 1;
    R_SetColorMappings();
#endif

    {
        extern void RB_RegisterBackendAssets(void);
        RB_RegisterBackendAssets();
    }

    {
        int i;
        float *sinTable = rg.sinTable;
        for (i = 0; i < 1024; i++) {
#if COD2_RECONCILED
            double angle = (double)((float)i * 0.3515625f) * 0.017453292519943295;
#else
            double angle = (double)i * 0.3515625 * 0.017453292519943295;
#endif
            sinTable[i] = (float)sin(angle);
        }
    }

    FFT_Init(rg.fftBitswap, rg.fftTrigTable);

    {
#if COD2_RECONCILED
        R_InitModelDObj();
#else
        int args[3] = { 0, 0, 0 };
        ((void (*)(void *, int, void *, void *, int))ri.DObjCreate)(
            args, 1, NULL, rg.modelDObjBuf, 0);
        rg.modelDObj = (struct DObj_s *)rg.modelDObjBuf;
#endif
    }

    {
        extern int RB_CalcSunSpriteSamples(void);
        dx.sunSpriteSamples = RB_CalcSunSpriteSamples();
    }

#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    if (Win_GraphicsProbePending)
        Win_GraphicsProbeStage(WIN_GRAPHICS_SHADERS_READY);
#endif
    memcpy(vidConfigOut, imp_vidConfig, 44);
#if COD2_RECONCILED
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); Com_Printf("[disrend] R_Init end = %d\n", g_disableRendering); }
#if COD2_RECONCILED
    )
#endif
}

void R_BeginRegistration(vidConfig_t *vidConfigOut)
{
    R_BeginRegistration_impl(vidConfigOut);

    *(char *)&rg = 1;
}

extern void R_ReleaseAllModels(void);
extern void R_ReleaseLostImages(void);
extern void Material_ReleaseAll(void);
extern void R_ReleaseWorld(void);
extern void R_ReleaseForShutdownOrReset(void);
extern void R_ReloadWorld(void);
extern void Material_ReloadAll(void);
extern void R_ReloadLostImages(void);
extern void R_OptimizeAllModels(void);
extern int RB_CalcSunSpriteSamples(void);
extern r_global_permanent_t rgp;

Bool R_RecoverLostDevice(void)
{
    byte *dxp = (byte *)(void *)&dx;
    typedef void (*ri_fn)(int, const char *, ...);
    typedef void (*ri_err_fn)(void);
    ri_fn Printf = (ri_fn)ri.Printf;
    ri_err_fn Error = (ri_err_fn)ri.Sys_DirectXFatalError;

    void *d3dDevice = (void *)dx.device;
    void **vtable = *(void ***)d3dDevice;
    typedef HRESULT(D3DVTCC * TestCoopLevel_fn)(void *);
    HRESULT hr = ((TestCoopLevel_fn)vtable[3])(d3dDevice);

    if (hr == (HRESULT)0x88760868)
        return 0;

#if COD2_RECONCILED
    Printf(0, "Recovering lost device...\n");
#else
    Printf(0, "Recovering lost device");
#endif

#if COD2_LINUX_D3D9
    /* Recheck the SDL mode before tearing down resources for Reset. */
    HWND window = (HWND)Win_D3D9_PrepareWindow(dx.windows[0].width, dx.windows[0].height,
                                               vidConfig.isFullscreen != 0, vidConfig.displayFrequency);
    if (!window) {
        R_FatalInitError("Couldn't prepare the Vulkan window for a Direct3D device reset");
        return 0;
    }
    dx.windows[0].hwnd = window;
#endif
    R_ReleaseAllModels();
    R_ReleaseLostImages();
    Material_ReleaseAll();

    if (rgp.world)
        R_ReleaseWorld();

#if COD2_RECONCILED
    /* The native device provider takes presentation words and owns the SDL
     * window; it does not consume the original HWND word. */
    int displayMode = 0;
    int backBufWidth = dx.windows[0].width;
    int backBufHeight = dx.windows[0].height;
#else
    int displayMode = *(int *)(dxp + 11596);
    int backBufWidth = *(int *)(dxp + 11604);
    int backBufHeight = *(int *)(dxp + 11608);
#endif
    int refreshRate = vidConfig.displayFrequency;
    int isFullscreen = vidConfig.isFullscreen != 0;
    /* Windows and DXVK retain the color/depth pair validated at creation. */
#if !COD2_LINUX_D3D9 && !(COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
#if COD2_RECONCILED
    int aaSamples = (*(const dvar_t **)imp_r_aaSamples)->current.integer;
    dx.multiSampleType = (D3DMULTISAMPLE_TYPE)0;
    dx.multiSampleQuality = 0;
#else
    int aaSamples = *(int *)(*(int *)imp_r_aaSamples + 8);
#endif

    if (aaSamples > 1) {
        void *d3d = (void *)dx.d3d9;
        void **d3dVtable = *(void ***)d3d;
        typedef HRESULT(D3DVTCC * CheckMultiSample_fn)(void *, int, int, int, int, int, void *);
        int qualityLevels;
        int testSamples = aaSamples;
        while (testSamples > 1) {
            dx.multiSampleType = (D3DMULTISAMPLE_TYPE)(testSamples);
            hr = ((CheckMultiSample_fn)d3dVtable[11])(d3d,
                0,
                1, 0x15, !isFullscreen, testSamples, &qualityLevels);
            if (hr >= 0) {
                dx.multiSampleQuality = qualityLevels - 1;
                goto aa_done;
            }
            testSamples--;
        }
        dx.multiSampleType = (D3DMULTISAMPLE_TYPE)(0);
        dx.multiSampleQuality = 0;
    }

aa_done:;
#endif

    int d3dpp[14];
    memset(d3dpp, 0, sizeof(d3dpp));
    d3dpp[0] = backBufWidth;
    d3dpp[1] = backBufHeight;
    d3dpp[2] = 0x15;
    d3dpp[3] = 1;
    d3dpp[4] = dx.multiSampleType;
    d3dpp[5] = dx.multiSampleQuality;
    d3dpp[6] = 1;
    d3dpp[8] = 0x4b;

#if COD2_RECONCILED
    int swapInterval = (*(const dvar_t **)imp_r_swapInterval)->current.enabled;
#else
    int swapInterval = *(byte *)(*(int *)imp_r_swapInterval + 8);
#endif
    d3dpp[11] = swapInterval ? 1 : 0x80000000;
    d3dpp[10] = displayMode;
    d3dpp[9] = 0;
    if (isFullscreen) {
        d3dpp[7] = 0;
        d3dpp[12] = refreshRate;
    } else {
        d3dpp[7] = 1;
        d3dpp[12] = 0;
    }

    R_ReleaseForShutdownOrReset();

    d3dDevice = (void *)dx.device;
    vtable = *(void ***)d3dDevice;
    typedef HRESULT(D3DVTCC * Reset_fn)(void *, void *);
#if COD2_WIN32_D3D9
    void *presentation[16]; /* D3DPRESENT_PARAMETERS, 64 bytes on x86_64 */
    Win_D3D9_PresentParameters(d3dpp, dx.windows[0].hwnd, presentation);
    hr = ((Reset_fn)vtable[16])(d3dDevice, presentation);
#else
    hr = ((Reset_fn)vtable[16])(d3dDevice, d3dpp);
#endif

    if (hr < 0) {
#if COD2_RECONCILED
        R_FatalInitError(va("Couldn't reset a lost Direct3D device - IDirect3DDevice9::Reset returned 0x%08x (%s)",
                            (unsigned int)hr, DXGetErrorDescription9A(hr)));
#else
        const char *msg = va("Couldn't reset a lost Direct3D device - IDirect3DDevice9::Reset returned %s", DXGetErrorDescription9A(hr));
        Printf(0, "------- Initializing Renderer -------");
        Printf(0, "------- Renderer Initialization -------");
        Printf(0, "------- Server Initialization -------");
        Printf(0, "\n%s\n", msg);
        Error();
#endif
    }

    dx.deviceLost = 0;

    if (!R_CreateForInitOrReset()) {
#if COD2_RECONCILED
        R_FatalInitError("Couldn't reinitialize after a lost Direct3D device");
#else
        Printf(0, "------- Initializing Renderer -------");
        Printf(0, "------- Renderer Initialization -------");
        Printf(0, "------- Server Initialization -------");
        Printf(0, "\nFailed to recreate resources after device reset\n");
        Error();
#endif
    }

#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    R_SetColorMappings();
#endif
    if (rgp.world)
        R_ReloadWorld();

    Material_ReloadAll();
    R_ReloadLostImages();
    R_OptimizeAllModels();
    dx.sunSpriteSamples = RB_CalcSunSpriteSamples();

#if COD2_LINUX_D3D9 || (COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
    R_SetColorMappings();
#endif
#if COD2_RECONCILED
    Printf(0, "Finished recovering lost device.\n");
#else
    Printf(0, "Device recovered successfully");
#endif
    return 1;
}

void ZSt13__adjust_heapIP15_D3DDISPLAYMODEiS0_PFhRKS0_S3_EEvT_T0_S7_T1_T2_(
    _D3DDISPLAYMODE *first, int holeIndex, int len, _D3DDISPLAYMODE value, D3DDispModeCompFunc comp)
{
    int topIndex = holeIndex;
    int secondChild = 2 * holeIndex + 2;
    while (secondChild < len) {
        if (comp(&first[secondChild], &first[secondChild - 1]))
            secondChild--;
        first[holeIndex] = first[secondChild];
        holeIndex = secondChild;
        secondChild = 2 * secondChild + 2;
    }
    if (secondChild == len) {
        first[holeIndex] = first[len - 1];
        holeIndex = len - 1;
    }
    while (holeIndex > topIndex) {
        int parent = (holeIndex - 1) / 2;
        if (!comp(&first[parent], &value))
            break;
        first[holeIndex] = first[parent];
        holeIndex = parent;
    }
    first[holeIndex] = value;
}

void ZSt16__insertion_sortIP15_D3DDISPLAYMODEPFhRKS0_S3_EEvT_S6_T0_(
    _D3DDISPLAYMODE *first, _D3DDISPLAYMODE *last, D3DDispModeCompFunc comp)
{
    _D3DDISPLAYMODE *i;
    if (first == last)
        return;
    for (i = first + 1; i != last; i++) {
        _D3DDISPLAYMODE val = *i;
        if (comp(&val, first)) {
            int n = (int)(i - first);
            int k;
            for (k = 0; k < n; k++)
                i[-k] = i[-k - 1];
            *first = val;
        } else {
            _D3DDISPLAYMODE *prev = i - 1;
            _D3DDISPLAYMODE *hole = i;
            while (comp(&val, prev)) {
                *hole = *prev;
                hole = prev;
                prev--;
            }
            *hole = val;
        }
    }
}

void ZSt16__introsort_loopIP15_D3DDISPLAYMODEiPFhRKS0_S3_EEvT_S6_T0_T1_(
    _D3DDISPLAYMODE *first, _D3DDISPLAYMODE *last, int depth_limit, D3DDispModeCompFunc comp)
{
    while (last - first > 16) {
        if (depth_limit == 0) {
            int n = (int)(last - first);
            int half = (n - 2) / 2;
            int i;
            _D3DDISPLAYMODE *end;
            for (i = half; i >= 0; i--)
                ZSt13__adjust_heapIP15_D3DDISPLAYMODEiS0_PFhRKS0_S3_EEvT_T0_S7_T1_T2_(
                    first, i, n, first[i], comp);
            for (end = last - 1; end - first > 0; end--) {
                _D3DDISPLAYMODE value = *end;
                *end = *first;
                ZSt13__adjust_heapIP15_D3DDISPLAYMODEiS0_PFhRKS0_S3_EEvT_T0_S7_T1_T2_(
                    first, 0, (int)(end - first), value, comp);
            }
            return;
        }
        depth_limit--;
        {
            int n = (int)(last - first);
            _D3DDISPLAYMODE *midPtr = first + n / 2;
            _D3DDISPLAYMODE *pivotPtr;
            _D3DDISPLAYMODE pivot;
            _D3DDISPLAYMODE *lo, *hi;
            if (comp(first, midPtr)) {
                if (comp(midPtr, last - 1))
                    pivotPtr = midPtr;
                else if (comp(first, last - 1))
                    pivotPtr = last - 1;
                else
                    pivotPtr = first;
            } else {
                if (comp(first, last - 1))
                    pivotPtr = first;
                else if (comp(last - 1, midPtr))
                    pivotPtr = midPtr;
                else
                    pivotPtr = last - 1;
            }
            pivot = *pivotPtr;
            lo = first;
            hi = last;
            for (;;) {
#if COD2_RECONCILED
                while (comp(lo, &pivot))
                    lo++;
                hi--;
                while (comp(&pivot, hi))
                    hi--;
#else
                while (!comp(&pivot, lo))
                    lo++;
                hi--;
                while (!comp(hi, &pivot))
                    hi--;
#endif
                if (lo >= hi)
                    break;
                {
                    _D3DDISPLAYMODE tmp = *lo;
                    *lo = *hi;
                    *hi = tmp;
                }
                lo++;
            }
            ZSt16__introsort_loopIP15_D3DDISPLAYMODEiPFhRKS0_S3_EEvT_S6_T0_T1_(
                lo, last, depth_limit, comp);
            last = lo;
        }
    }
}
