#include "PC/qcommon/port_debug.h"
#include "common_types.h"
extern dvar_t *r_rendererInUse;
extern Bool g_RenderToShadowCookie;
extern Bool g_InhibitCopy;
#include "imports.h"
#if defined(COD2_X64)
#include "PC/gfx_d3d/r_log.h"
#endif
#if COD2_APPLE_SDK
#include "platform/macos_display.h"
#endif
/* dvar globals */
extern const dvar_t *r_aaAlpha;
extern const dvar_t *r_anisotropy;
extern const dvar_t *r_polygonOffsetBias;
extern const dvar_t *r_polygonOffsetScale;
extern const dvar_t *r_textureMode;
extern int alwaysfails;
extern vidConfig_t vidConfig;
extern r_global_permanent_t rgp;
extern DxGlobals dx;

extern struct DxState dxState;
extern r_backEndGlobals_t backEnd;
#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
/* Mac 1.3 .data (file 0x329d5c/0x329d6c): alpha then color stage states, as
   {op, arg1, arg2, arg0}. Left zero-initialized, every DX7 stage change set
   texture stage state 0. */
static const DxTextureStageEnums texStageEnums = {
    D3DTSS_ALPHAOP, { D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_ALPHAARG0 }
};
static const DxTextureStageEnums texStageEnums_002f24ac = {
    D3DTSS_COLOROP, { D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_COLORARG0 }
};
#else
static const DxTextureStageEnums texStageEnums;
static const DxTextureStageEnums texStageEnums_002f24ac;
#endif
extern const byte defaultSamplerStateTable[];
extern const DWORD s_blendTable[];
extern const DWORD s_blendOpTable[];
extern const DWORD s_cullTable[];
extern const byte s_filterTable[];
extern const DWORD s_stencilOpTable[];
extern const DWORD s_stencilFuncTable[];
extern const DxStencilDecode s_stencilOpDecode[];
extern const DxStencilDecode s_stencilFuncDecode[];
extern const DxTextureOpDecode s_textureOpTable[];
extern const DWORD s_textureArgTable[];
extern const GfxViewportBehavior s_viewportBehaviorForRenderTarget[];

#define VTABLE(obj) (*(void ***)((void *)(obj)))

typedef HRESULT(D3DVTCC *SetIndicesFn)(void *device, IDirect3DIndexBuffer9 *ib);
typedef HRESULT(D3DVTCC *SetRenderStateFn)(void *device, DWORD state, DWORD value);
typedef HRESULT(D3DVTCC *SetRenderTargetFn)(void *device, DWORD index, IDirect3DSurface9 *surface);
typedef HRESULT(D3DVTCC *SetDepthStencilSurfaceFn)(void *device, IDirect3DSurface9 *surface);
typedef HRESULT(D3DVTCC *SetStreamSourceFn)(void *device, UINT streamIndex, IDirect3DVertexBuffer9 *vb, UINT vertexOffset, UINT vertexStride);
typedef HRESULT(D3DVTCC *SetSamplerStateFn)(void *device, DWORD samplerIndex, DWORD samplerState, DWORD value);
typedef HRESULT(D3DVTCC *SetTextureFn)(void *device, DWORD samplerIndex, IDirect3DBaseTexture9 *texture);
typedef HRESULT(D3DVTCC *SetTextureStageStateFn)(void *device, DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value);
typedef HRESULT(D3DVTCC *SetTransformFn)(void *device, D3DTRANSFORMSTATETYPE state, const D3DMATRIX *matrix);
typedef HRESULT(D3DVTCC *SetMaterialFn)(void *device, const D3DMATERIAL9 *material);
typedef HRESULT(D3DVTCC *SetViewportFn)(void *device, const D3DVIEWPORT9 *viewport);
typedef HRESULT(D3DVTCC *SetVertexDeclarationFn)(void *device, IDirect3DVertexDeclaration9 *vertexDecl);

typedef struct {
    IDirect3DVertexBuffer9 *vb;
    int offset;
    int stride;
} DxTrackedStreamState;

extern void MatrixInverse44(const float *mat, float *dst);
extern void MatrixIdentity44(float (*out)[4]);
extern void MatrixSet44(float (*out)[4], const vec_t *origin, vec3_t *axis, vec_t scale);
#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
extern int MacOpenGLUtils_GetSubPixelOffset(float *, float *);
#else
extern void MacOpenGLUtils_GetSubPixelOffset(float *xOffset, float *yOffset);
#endif
extern void RB_SetCodeConstant(int constant, vec_t x, vec_t y, vec_t z, vec_t w);

enum {
    RB_STENCIL_OP_DECODE_COUNT = 6,
    RB_STENCIL_FUNC_DECODE_COUNT = 2,
    RB_STATE0_SRC_BLEND_RGB_MASK = 0x0000000f,
    RB_STATE0_DST_BLEND_RGB_MASK = 0x000000f0,
    RB_STATE0_BLEND_OP_RGB_MASK = 0x00000700,
    RB_STATE0_BLEND_OP_MASKS = 0x07000700,
    RB_STATE0_ALPHA_TEST_DISABLE = 0x00000800,
    RB_STATE0_ALPHA_TEST_FUNC_MASK = 0x00003000,
    RB_STATE0_ALPHA_TEST_MASK = 0x00000f00,
    RB_STATE0_CULL_MASK = 0x0000c000,
    RB_STATE0_SRC_BLEND_ALPHA_MASK = 0x000f0000,
    RB_STATE0_DST_BLEND_ALPHA_MASK = 0x00f00000,
    RB_STATE0_BLEND_OP_ALPHA_MASK = 0x07000000,
    RB_STATE0_COLOR_WRITE_RGB = 0x08000000,
    RB_STATE0_COLOR_WRITE_ALPHA = 0x10000000,
    RB_STATE0_FOG_ENABLE = 0x20000000,
    RB_STATE0_NORMALIZE_NORMALS = 0x40000000,
    RB_STATE0_WIREFRAME = 0x80000000u,
    RB_STATE0_RGB_BLEND_BITS = 0x000007ff,
    RB_STATE0_ALPHA_BLEND_BITS = 0x07ff0000,
    RB_STATE1_DEPTH_WRITE = 0x00000001,
    RB_STATE1_DEPTH_TEST_DISABLE = 0x00000002,
    RB_STATE1_DEPTH_FUNC_MASK = 0x0000000c,
    RB_STATE1_POLYGON_OFFSET_MASK = 0x00000030,
    RB_STATE1_STENCIL_ENABLE = 0x00000040,
    RB_STATE1_STENCIL_TWO_SIDED = 0x00000080,
    RB_STATE1_STENCIL_DISABLED_MASK = 0x0000007f,
    RB_STATE1_FRONT_STENCIL_MASK = 0x000fffff,
    RB_STATE1_STENCIL_OP_MASK = 0x1ff1ff00,
    RB_STATE1_STENCIL_FUNC_MASK = 0xe00e0000
};

void RB_ChangeIndices(IDirect3DIndexBuffer9 *ib);
void RB_ChangeStreamSource(int streamIndex, IDirect3DVertexBuffer9 *vb, int vertexOffset, int vertexStride);
void RB_DecideDefaultSamplerState(void);
void RB_SetAnisotropy(void);
void RB_SetAlphaAntiAliasingState(int stateBits0);
static __attribute_regparm__(3) void RB_ChangeTextureStageState(int stageIndex, const DxTextureStageEnums *texStageEnums, int texStageBits, int *activeTexStageBits);
void RB_ChangeAlphaStageState(int stageIndex, int texStageBits);
void RB_ChangeColorStageState(int stageIndex, int texStageBits);
void RB_SetSamplerConstantDx7(unsigned int color);
void RB_ChangeGenTexCoords(int samplerIndex, int genTexCoords);
D3DMATRIX *RB_GetActiveWorldMatrix(void);
void RB_ChangedWorldMatrix(float worldScale);
void RB_SetViewMatrix(const D3DMATRIX *matrix);
void RB_SetViewMatrixForWDx7(float w);
void RB_SetDepthHackNearClip(float nearClip);
void RB_SetShadowLookupMatrix(const D3DMATRIX *matrix);
void RB_SetMatricesForView(const GfxViewParms *viewParms);
void RB_PushMatrixStack(void);
void RB_PopMatrixStack(void);
void RB_InitSceneViewport(void);
Bool RB_GetViewport(GfxViewport *outViewport);
void RB_SetDepthRange(float nearValue, float farValue);
void RB_SetViewport(const GfxViewport *viewport);
void RB_ReleaseVertexDecl(void);
void RB_ChangeState_1(int stateBits1);
void RB_SetSampler(int samplerIndex, int samplerState, GfxImage *image);
void RB_BindDefaultImages(void);
void RB_UnbindAllImages(void);
void RB_UnbindImage(const GfxImage *image);
void RB_UpdateViewportConstants(void);
void RB_InitImages(void);
void RB_SetRenderTarget(GfxRenderTargetId newTargetId);
void RB_ClearAllStreamSources(void);
void RB_ChangeState_0(int stateBits0);
void RB_SetProjectionMatrix(const D3DMATRIX *matrix);
void RB_UpdateViewport(void);
void RB_SetInitialState(void);
void RB_SetWorldMatrixForEntity(const GfxEntity *re);

#if defined(COD2_X64)
static void RB_SetTextureStageStateDx7(int samplerIndex, D3DTEXTURESTAGESTATETYPE state, DWORD value, const char *logCall)
#else
static void RB_SetTextureStageStateDx7(int samplerIndex, D3DTEXTURESTAGESTATETYPE state, DWORD value)
#endif
{
    void *device;

    device = dx.device;
    do {
#if defined(COD2_X64)
        if (logCall) R_LOG("%s", logCall);
#endif
        ((SetTextureStageStateFn)VTABLE(device)[0x10c / 4])(device, samplerIndex, state, value);
    } while (*(volatile int *)&alwaysfails != 0);
}

#if defined(COD2_X64)
static void RB_SetRenderStateDx7(DWORD state, DWORD value, const char *logCall)
#else
static void RB_SetRenderStateDx7(DWORD state, DWORD value)
#endif
{
    void *device;

#if COD2_MAC_D3D9
    {
        /* While effects are drawn into their layer, a few states are the layer's to set. */
        extern int RB_FxLayer_Active(void);
        extern int RB_FxLayer_RenderState(DWORD state, DWORD value);
        if (RB_FxLayer_Active() && RB_FxLayer_RenderState(state, value))
            return;
    }
#endif
    device = dx.device;
    do {
#if defined(COD2_X64)
        if (logCall) R_LOG("%s", logCall);
#endif
        ((SetRenderStateFn)VTABLE(device)[0xe4 / 4])(device, state, value);
    } while (*(volatile int *)&alwaysfails != 0);
}

#if defined(COD2_X64)
static inline __attribute__((always_inline)) void RB_SetTransformDx7(D3DTRANSFORMSTATETYPE state, const D3DMATRIX *matrix, const char *logCall)
#else
static inline __attribute__((always_inline)) void RB_SetTransformDx7(D3DTRANSFORMSTATETYPE state, const D3DMATRIX *matrix)
#endif
{
    void *device;

    device = dx.device;
    do {
#if defined(COD2_X64)
        if (logCall) R_LOG("%s", logCall);
#endif
        ((SetTransformFn)VTABLE(device)[0xb0 / 4])(device, state, matrix);
    } while (*(volatile int *)&alwaysfails != 0);
}

static inline __attribute__((always_inline)) void RB_SetViewportDx7(const D3DVIEWPORT9 *viewport)
{
    void *device;

#if COD2_MAC_D3D9
    D3DVIEWPORT9 layerViewport;
    {
        extern int RB_FxLayer_Active(void);
        extern void RB_FxLayer_Viewport(const void *requested, void *scaled);
        if (RB_FxLayer_Active()) {
            RB_FxLayer_Viewport(viewport, &layerViewport);
            viewport = &layerViewport;
        }
    }
#endif
    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetViewport( &dxState.viewport )\n");
#endif
        ((SetViewportFn)VTABLE(device)[0xbc / 4])(device, viewport);
    } while (*(volatile int *)&alwaysfails != 0);
}

static void RB_SetMaterialDx7(const D3DMATERIAL9 *material)
{
    void *device;

    device = dx.device;
    ((SetMaterialFn)VTABLE(device)[0xc4 / 4])(device, material);
}

static void RB_SetRenderTargetSurfaceDx7(IDirect3DSurface9 *surface)
{
    void *device;

    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetRenderTarget( 0, dx.renderTargets[newTargetId].colorSurface )\n");
#endif
        ((SetRenderTargetFn)VTABLE(device)[0x94 / 4])(device, 0, surface);
    } while (*(volatile int *)&alwaysfails != 0);
}

static void RB_SetDepthStencilSurfaceDx7(IDirect3DSurface9 *surface)
{
    void *device;

    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetDepthStencilSurface( dx.renderTargets[newTargetId].depthStencilSurface )\n");
#endif
        ((SetDepthStencilSurfaceFn)VTABLE(device)[0x9c / 4])(device, surface);
    } while (*(volatile int *)&alwaysfails != 0);
}

#if defined(COD2_X64)
static void RB_SetTextureDx7(int samplerIndex, IDirect3DBaseTexture9 *texture, const char *logCall)
#else
static void RB_SetTextureDx7(int samplerIndex, IDirect3DBaseTexture9 *texture)
#endif
{
    void *device;

    device = dx.device;
    do {
#if defined(COD2_X64)
        if (logCall) R_LOG("%s", logCall);
#endif
        ((SetTextureFn)VTABLE(device)[0x104 / 4])(device, samplerIndex, texture);
    } while (*(volatile int *)&alwaysfails != 0);
}

#if defined(COD2_X64)
static void RB_SetSamplerStateDx7(int samplerIndex, DWORD samplerState, DWORD value, const char *logCall)
#else
static void RB_SetSamplerStateDx7(int samplerIndex, DWORD samplerState, DWORD value)
#endif
{
    void *device;

    device = dx.device;
    do {
#if defined(COD2_X64)
        if (logCall) R_LOG("%s", logCall);
#endif
        ((SetSamplerStateFn)VTABLE(device)[0x114 / 4])(device, samplerIndex, samplerState, value);
    } while (*(volatile int *)&alwaysfails != 0);
}

#if defined(COD2_X64)
static void RB_SetRenderStateFloatDx7(DWORD state, float value, const char *logCall)
#else
static void RB_SetRenderStateFloatDx7(DWORD state, float value)
#endif
{
    union {
        float value;
        DWORD bits;
    } packedValue;

    packedValue.value = value;
#if defined(COD2_X64)
    RB_SetRenderStateDx7(state, packedValue.bits, logCall);
#else
    RB_SetRenderStateDx7(state, packedValue.bits);
#endif
}

static inline __attribute__((always_inline)) GfxCodeMatrices *RB_GetActiveCodeMatrices(void)
{
    r_backEndGlobals_t *be = &backEnd;
    return &be->codeMatrixStack[be->codeMatrixStackLevel];
}

static Bool RB_UsingDx7Renderer(void);

static inline __attribute__((always_inline)) void RB_InvalidateCodeMatrix(GfxCodeMatrix *matrix)
{
    matrix->valid[0] = 0;
    matrix->valid[1] = 0;
    matrix->valid[2] = 0;
    matrix->valid[3] = 0;
}

static inline __attribute__((always_inline)) void RB_ValidatePrimaryCodeMatrix(GfxCodeMatrix *matrix)
{
    matrix->valid[0] = 1;
    matrix->valid[1] = 0;
    matrix->valid[2] = 0;
    matrix->valid[3] = 0;
}

static inline __attribute__((always_inline)) void RB_SetPrimaryCodeMatrix(GfxCodeMatrix *matrix, const D3DMATRIX *src)
{
    matrix->matrix[0] = *src;
    RB_ValidatePrimaryCodeMatrix(matrix);
}

static inline __attribute__((always_inline)) void RB_FinalizeWorldMatrixChange(GfxCodeMatrices *activeMatrices, float worldScale)
{
    activeMatrices->worldScale = worldScale;
    RB_ValidatePrimaryCodeMatrix(&activeMatrices->world);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorld);
    RB_InvalidateCodeMatrix(&activeMatrices->worldView);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorldView);
    RB_InvalidateCodeMatrix(&activeMatrices->worldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->shadowLookupMatrix);
    RB_InvalidateCodeMatrix(&activeMatrices->lightGridLookupMatrix);
    RB_InvalidateCodeMatrix(&activeMatrices->worldOutdoorLookup);
    RB_InvalidateCodeMatrix(&activeMatrices->OGLworldViewProjection);

    if (RB_UsingDx7Renderer()) {
#if defined(COD2_X64)
        RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(0x100), &activeMatrices->world.matrix[0], "dx.device->SetTransform( (D3DTRANSFORMSTATETYPE)(0 + 256), &activeMatrices->world.matrix[0] )\n");
#else
        RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(0x100), &activeMatrices->world.matrix[0]);
#endif
    }
}

static Bool RB_UsingDx7Renderer(void)
{
    return r_rendererInUse->current.integer == 2;
}

static Bool RB_SupportsSlopeScaleDepthBias(void)
{
    return dx.slopeScaleDepthBias != 0;
}

static Bool RB_SupportsAlphaToCoverage(void)
{
    return dx.hasTransparencyMsaa != 0;
}

static int RB_NextPowerOfTwo(int value)
{
    int powerOfTwo;

    if (value <= 1) {
        return 1;
    }

    powerOfTwo = 1;
    while (powerOfTwo < value) {
        powerOfTwo <<= 1;
    }

    return powerOfTwo;
}

static DWORD RB_GetFilterTableValue(byte filterIndex)
{
    const byte *entry;

    filterIndex &= 3;
    entry = &s_filterTable[filterIndex * 4];
    return (DWORD)entry[0] | ((DWORD)entry[1] << 8) | ((DWORD)entry[2] << 16) | ((DWORD)entry[3] << 24);
}

static void RB_GetSamplerFilterModes(byte samplerState, DWORD *minFilter, DWORD *magFilter)
{
    DxGlobals *dx;

    dx = (DxGlobals *)imp_dx;
    *minFilter = RB_GetFilterTableValue(samplerState & 3);
    *magFilter = *minFilter;
    if (*minFilter == D3DTEXF_ANISOTROPIC) {
#if defined(COD2_X64)
        *minFilter = dx->anisotropicMinFilter;
        *magFilter = dx->anisotropicMagFilter;
#else
        if (dx->anisotropy > 0) {
            *magFilter = D3DTEXF_LINEAR;
        } else {
            *minFilter = D3DTEXF_LINEAR;
            *magFilter = D3DTEXF_LINEAR;
        }
#endif
    }
}

void RB_ChangeIndices(IDirect3DIndexBuffer9 *ib)
{
    void *device;

    dxState.indexBufferDeselecting = dxState.indexBuffer;
    dxState.indexBuffer = ib;

    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetIndices( ib )\n");
#endif
        ((SetIndicesFn)VTABLE(device)[0x1a0 / 4])(device, ib);
    } while (*(volatile int *)&alwaysfails != 0);

    dxState.indexBufferDeselecting = NULL;
}

void RB_ChangeStreamSource(int streamIndex, IDirect3DVertexBuffer9 *vb, int vertexOffset, int vertexStride)
{
    DxTrackedStreamState *streamState;
    void *device;

    streamState = (DxTrackedStreamState *)&dxState.streams[streamIndex];
    dxState.vertexBufferDeselecting = streamState->vb;
    streamState->vb = vb;
    streamState->offset = vertexOffset;
    streamState->stride = vertexStride;

    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetStreamSource( streamIndex, vb, vertexOffset, vertexStride )\n");
#endif
        ((SetStreamSourceFn)VTABLE(device)[0x190 / 4])(device, streamIndex, vb, vertexOffset, vertexStride);
    } while (*(volatile int *)&alwaysfails != 0);

    dxState.vertexBufferDeselecting = NULL;
}

static inline __attribute__((always_inline)) void RB_DecideDefaultSamplerState_core(void)
{
    int idx = (r_textureMode)->current.integer;
    backEnd.defaultSamplerState = defaultSamplerStateTable[idx];
}

static inline __attribute__((always_inline)) void RB_SetAnisotropy_core(void)
{
    const dvar_t *anisotropyDvar;
    DxGlobals *dx;
    void *device;
    int anisotropy;
    int samplerCount;
    int samplerIndex;

    anisotropyDvar = r_anisotropy;
    dx = (DxGlobals *)imp_dx;
    dx->anisotropy = anisotropyDvar->current.integer;
    if (dx->anisotropy > dx->maxAnisotropy) {
        dx->anisotropy = dx->maxAnisotropy;
    }
    if (dx->anisotropy <= 1) {
        dx->anisotropy = 0;
#if defined(COD2_X64)
        dx->anisotropicMinFilter = D3DTEXF_LINEAR;
        dx->anisotropicMagFilter = D3DTEXF_LINEAR;
#endif
    }
#if defined(COD2_X64)
    else {
        dx->anisotropicMagFilter = dx->anisotropicMagSupported ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR;
        dx->anisotropicMinFilter = dx->anisotropicMinSupported ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR;
    }
#endif

    anisotropy = dx->anisotropy;
    if (anisotropy < 1) {
        anisotropy = 1;
    }

    samplerCount = vidConfig.maxTextureMaps;
    if (samplerCount <= 0) {
        return;
    }

    device = dx->device;
    for (samplerIndex = 0; samplerIndex < samplerCount; ++samplerIndex) {
        do {
#if defined(COD2_X64)
            R_LOG("dx.device->SetSamplerState( samplerIndex, D3DSAMP_MAXANISOTROPY, anisotropy )\n");
#endif
            ((SetSamplerStateFn)VTABLE(device)[0x114 / 4])(device, samplerIndex, 0xa, anisotropy);
        } while (*(volatile int *)&alwaysfails != 0);
    }
}

void RB_DecideDefaultSamplerState(void)
{
    RB_DecideDefaultSamplerState_core();
}

void RB_SetAnisotropy(void)
{
    RB_SetAnisotropy_core();
}

void RB_SetAlphaAntiAliasingState(int stateBits0)
{
    void *device;
    DWORD aaAlphaFormat;

    if (stateBits0 & 0xf00) {
        aaAlphaFormat = 0;
    } else if ((r_aaAlpha)->current.integer == 2) {
        aaAlphaFormat = 0x41415353;
    } else {
        aaAlphaFormat = 0x434f5441;
    }

    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetRenderState( D3DRS_ADAPTIVETESS_Y, aaAlphaFormat )\n");
#endif
        ((SetRenderStateFn)VTABLE(device)[0xe4 / 4])(device, 0xb5, aaAlphaFormat);
    } while (*(volatile int *)&alwaysfails != 0);
}

static __attribute_regparm__(3) void RB_ChangeTextureStageState(int stageIndex, const DxTextureStageEnums *texStageEnums, int texStageBits, int *activeTexStageBits)
{
    int *activeTexStageState;
    int changedBits;
    const DxTextureOpDecode *texOp;
    int argIndex;
    int argShift;
    int argMask;

    activeTexStageState = &activeTexStageBits[stageIndex];
    changedBits = texStageBits ^ *activeTexStageState;
    texOp = &s_textureOpTable[texStageBits & 0x1f];

    if (changedBits & 0x1f) {
#if defined(COD2_X64)
        RB_SetTextureStageStateDx7(stageIndex, texStageEnums->op, texOp->enumerant, "dx.device->SetTextureStageState( stageIndex, texStageEnums->op, texOp->enumerant )\n");
#else
        RB_SetTextureStageStateDx7(stageIndex, texStageEnums->op, texOp->enumerant);
#endif
    }

    argShift = 10;
    argMask = 0x7c00;
    for (argIndex = 0; argIndex < 3; ++argIndex) {
        if (changedBits & argMask) {
            if (texOp->usedArgs & (1 << argIndex)) {
                unsigned int argStateBits;
                DWORD texArg;

                argStateBits = (unsigned int)texStageBits >> argShift;
                texArg = s_textureArgTable[argStateBits & 7];
                if (argStateBits & 8) {
                    texArg |= 0x10;
                }
                if (argStateBits & 0x10) {
                    texArg |= 0x20;
                }

#if defined(COD2_X64)
                RB_SetTextureStageStateDx7(stageIndex, texStageEnums->arg[argIndex], texArg, "dx.device->SetTextureStageState( stageIndex, texStageEnums->arg[argIndex], texArg )\n");
#else
                RB_SetTextureStageStateDx7(stageIndex, texStageEnums->arg[argIndex], texArg);
#endif
            } else {
                texStageBits = (texStageBits & ~argMask) | (*activeTexStageState & argMask);
            }
        }

        argShift += 5;
        argMask <<= 5;
    }

    *activeTexStageState = texStageBits;
}

void RB_ChangeAlphaStageState(int stageIndex, int texStageBits)
{
    RB_ChangeTextureStageState(stageIndex, &texStageEnums, texStageBits, dxState.activeAlphaStageBits);
}

void RB_ChangeColorStageState(int stageIndex, int texStageBits)
{

    RB_ChangeTextureStageState(stageIndex, &texStageEnums_002f24ac, texStageBits, dxState.activeColorStageBits);
}

void RB_SetSamplerConstantDx7(unsigned int color)
{
    void *device;

    if (color == dxState.textureFactor) {
        return;
    }

    dxState.textureFactor = color;
    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetRenderState( D3DRS_TEXTUREFACTOR, color )\n");
#endif
        ((SetRenderStateFn)VTABLE(device)[0xe4 / 4])(device, 0x3c, color);
    } while (*(volatile int *)&alwaysfails != 0);
}

void RB_ChangeGenTexCoords(int samplerIndex, int genTexCoords)
{
    D3DMATRIX transform;

    switch ((byte)genTexCoords) {
    case 0:
#if defined(COD2_X64)
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXCOORDINDEX, samplerIndex, "dx.device->SetTextureStageState( samplerIndex, D3DTSS_TEXCOORDINDEX, 0x00000000 | samplerIndex )\n");
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE, "dx.device->SetTextureStageState( samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE )\n");
#else
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXCOORDINDEX, samplerIndex);
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
#endif
        break;
    case 1:
        MatrixInverse44((const float *)&backEnd.viewParms->viewMatrix, (float *)&transform);
        transform._41 = 0.0f;
        transform._42 = 0.0f;
        transform._43 = 0.0f;
#if defined(COD2_X64)
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXCOORDINDEX, 0x20000, "dx.device->SetTextureStageState( samplerIndex, D3DTSS_TEXCOORDINDEX, 0x00020000 )\n");
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3, "dx.device->SetTextureStageState( samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3 )\n");
        RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + samplerIndex), &transform, "dx.device->SetTransform( static_cast< D3DTRANSFORMSTATETYPE >( D3DTS_TEXTURE0 + samplerIndex ), &transform )\n");
#else
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXCOORDINDEX, 0x20000);
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3);
        RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + samplerIndex), &transform);
#endif
        break;
    case 2:
        MatrixIdentity44(transform.m);
#if defined(COD2_X64)
        transform._32 = -backEnd.texScrollAmountDx7;
#else
        transform._32 = -backEnd.viewParms->depthHackNearClip;
#endif
#if defined(COD2_X64)
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXCOORDINDEX, samplerIndex, "dx.device->SetTextureStageState( samplerIndex, D3DTSS_TEXCOORDINDEX, 0x00000000 | samplerIndex)\n");
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3, "dx.device->SetTextureStageState( samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3 )\n");
        RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + samplerIndex), &transform, "dx.device->SetTransform( static_cast< D3DTRANSFORMSTATETYPE >( D3DTS_TEXTURE0 + samplerIndex ), &transform )\n");
#else
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXCOORDINDEX, samplerIndex);
        RB_SetTextureStageStateDx7(samplerIndex, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3);
        RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + samplerIndex), &transform);
#endif
        break;
    default:
        break;
    }

    dxState.genTexCoords[samplerIndex] = (byte)genTexCoords;
}

D3DMATRIX *RB_GetActiveWorldMatrix(void)
{
    return &RB_GetActiveCodeMatrices()->world.matrix[0];
}

void RB_ChangedWorldMatrix(float worldScale)
{
    GfxCodeMatrices *activeMatrices;

    activeMatrices = RB_GetActiveCodeMatrices();
    RB_FinalizeWorldMatrixChange(activeMatrices, worldScale);
}

void RB_SetViewMatrix(const D3DMATRIX *matrix)
{
    GfxCodeMatrices *activeMatrices;

    activeMatrices = RB_GetActiveCodeMatrices();
    RB_SetPrimaryCodeMatrix(&activeMatrices->view, matrix);
    RB_InvalidateCodeMatrix(&activeMatrices->worldView);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorldView);
    RB_InvalidateCodeMatrix(&activeMatrices->viewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->worldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->OGLworldViewProjection);

    if (RB_UsingDx7Renderer()) {
#if defined(COD2_X64)
        RB_SetTransformDx7(D3DTS_VIEW, matrix, "dx.device->SetTransform( D3DTS_VIEW, matrix )\n");
#else
        RB_SetTransformDx7(D3DTS_VIEW, matrix);
#endif
    }
}

void RB_SetViewMatrixForWDx7(float w)
{
    D3DMATRIX transform;

    transform = backEnd.viewParms->viewMatrix;
    transform._44 = w;
#if defined(COD2_X64)
    RB_SetTransformDx7(D3DTS_VIEW, &transform, "dx.device->SetTransform( D3DTS_VIEW, &transform )\n");
#else
    RB_SetTransformDx7(D3DTS_VIEW, &transform);
#endif
}

void RB_SetDepthHackNearClip(float nearClip)
{
    GfxCodeMatrices *activeMatrices;

    activeMatrices = RB_GetActiveCodeMatrices();
    activeMatrices->projection.matrix[0]._43 = -nearClip;
    RB_ValidatePrimaryCodeMatrix(&activeMatrices->projection);
    RB_InvalidateCodeMatrix(&activeMatrices->viewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->worldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->OGLworldViewProjection);

    if (RB_UsingDx7Renderer()) {
#if defined(COD2_X64)
        RB_SetTransformDx7(D3DTS_PROJECTION, &activeMatrices->projection.matrix[0], "dx.device->SetTransform( D3DTS_PROJECTION, &activeMatrices->projection.matrix[0] )\n");
#else
        RB_SetTransformDx7(D3DTS_PROJECTION, &activeMatrices->projection.matrix[0]);
#endif
    }
}

void RB_SetShadowLookupMatrix(const D3DMATRIX *matrix)
{
    r_backEndGlobals_t *be = &backEnd;
    be->shadowLookupMatrix = *matrix;
    RB_InvalidateCodeMatrix(&be->codeMatrixStack[0].shadowLookupMatrix);
}

void RB_SetMatricesForView(const GfxViewParms *viewParms)
{
    GfxCodeMatrices *activeMatrices;

    activeMatrices = RB_GetActiveCodeMatrices();
    RB_SetPrimaryCodeMatrix(&activeMatrices->view, &viewParms->viewMatrix);
    RB_SetPrimaryCodeMatrix(&activeMatrices->projection, &viewParms->projectionMatrix);
    activeMatrices->viewProjection.matrix[0] = viewParms->viewProjectionMatrix;
    activeMatrices->viewProjection.matrix[1] = viewParms->inverseViewProjectionMatrix;
    activeMatrices->viewProjection.valid[0] = 1;
    activeMatrices->viewProjection.valid[1] = 1;
    activeMatrices->viewProjection.valid[2] = 0;
    activeMatrices->viewProjection.valid[3] = 0;
    RB_InvalidateCodeMatrix(&activeMatrices->worldView);
    RB_InvalidateCodeMatrix(&activeMatrices->worldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->OGLworldViewProjection);

    if (RB_UsingDx7Renderer()) {
#if defined(COD2_X64)
        RB_SetTransformDx7(D3DTS_VIEW, &viewParms->viewMatrix, "dx.device->SetTransform( D3DTS_VIEW, &viewParms->viewMatrix )\n");
        RB_SetTransformDx7(D3DTS_PROJECTION, &viewParms->projectionMatrix, "dx.device->SetTransform( D3DTS_PROJECTION, &viewParms->projectionMatrix )\n");
#else
        RB_SetTransformDx7(D3DTS_VIEW, &viewParms->viewMatrix);
        RB_SetTransformDx7(D3DTS_PROJECTION, &viewParms->projectionMatrix);
#endif
    }
}

void RB_PushMatrixStack(void)
{
    r_backEndGlobals_t *be = &backEnd;

    be->codeMatrixStack[be->codeMatrixStackLevel + 1] = *RB_GetActiveCodeMatrices();
    be->codeMatrixStackLevel += 1;
}

void RB_PopMatrixStack(void)
{
    backEnd.codeMatrixStackLevel -= 1;
    if (!RB_UsingDx7Renderer()) {
        return;
    }

#if defined(COD2_X64)
    RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(0x100), &RB_GetActiveCodeMatrices()->world.matrix[0], "dx.device->SetTransform( (D3DTRANSFORMSTATETYPE)(0 + 256), &backEnd.codeMatrixStack[backEnd.codeMatrixStackLevel].world.matrix[0] )\n");
    RB_SetTransformDx7(D3DTS_VIEW, &RB_GetActiveCodeMatrices()->view.matrix[0], "dx.device->SetTransform( D3DTS_VIEW, &backEnd.codeMatrixStack[backEnd.codeMatrixStackLevel].view.matrix[0] )\n");
    RB_SetTransformDx7(D3DTS_PROJECTION, &RB_GetActiveCodeMatrices()->projection.matrix[0], "dx.device->SetTransform( D3DTS_PROJECTION, &backEnd.codeMatrixStack[backEnd.codeMatrixStackLevel].projection.matrix[0] )\n");
#else
    RB_SetTransformDx7( (D3DTRANSFORMSTATETYPE)(0x100), &RB_GetActiveCodeMatrices()->world.matrix[0]);
    RB_SetTransformDx7(D3DTS_VIEW, &RB_GetActiveCodeMatrices()->view.matrix[0]);
    RB_SetTransformDx7(D3DTS_PROJECTION, &RB_GetActiveCodeMatrices()->projection.matrix[0]);
#endif
}

void RB_InitSceneViewport(void)
{
    r_backEndGlobals_t *be = &backEnd;
    vidConfig_t *vc = (vidConfig_t *)imp_vidConfig;
    be->sceneViewport.width = vc->width;
    be->sceneViewport.height = vc->height;
}

#if COD2_MAC_D3D9
/* Render scale. The engine keeps the scene's viewport in display pixels. While the
 * target bound is one of the scene's own, made smaller than the display
 * (r_rendertarget.c: R_SceneWidth), the viewport is put onto it edge by edge, so that
 * one covering the display covers the target exactly and two that meet still meet.
 * The back buffer is the display's size and is left alone, and so is the shadow
 * cookie's target, whose viewport is its own. */
static void RB_SceneScaleViewport(GfxViewport *viewport)
{
    extern int R_SceneScaled(void);
    const vidConfig_t *vc = (const vidConfig_t *)imp_vidConfig;
    int targetWidth = dxState.renderTargetWidth, targetHeight = dxState.renderTargetHeight;
    int x0, y0, x1, y1;

    if (!R_SceneScaled() || (targetWidth == vc->width && targetHeight == vc->height))
        return;
    if (dxState.renderTargetId != R_RENDERTARGET_FRAME_BUFFER && dxState.renderTargetId != R_RENDERTARGET_DYNAMICSHADOWS &&
        dxState.renderTargetId != R_RENDERTARGET_FLOAT_Z)
        return;
    x0 = (viewport->x * targetWidth + vc->width / 2) / vc->width;
    y0 = (viewport->y * targetHeight + vc->height / 2) / vc->height;
    x1 = ((viewport->x + viewport->width) * targetWidth + vc->width / 2) / vc->width;
    y1 = ((viewport->y + viewport->height) * targetHeight + vc->height / 2) / vc->height;
    viewport->x = x0;
    viewport->y = y0;
    viewport->width = x1 > x0 ? x1 - x0 : 1;
    viewport->height = y1 > y0 ? y1 - y0 : 1;
}
#endif

Bool RB_GetViewport(GfxViewport *outViewport)
{
    if (dxState.viewportBehavior == GFX_USE_VIEWPORT_FULL) {
        outViewport->x = 0;
        outViewport->y = 0;
        outViewport->width = dxState.renderTargetWidth;
        outViewport->height = dxState.renderTargetHeight;
    } else {
        r_backEndGlobals_t *be = &backEnd;
        outViewport->x = be->sceneViewport.x;
        outViewport->y = be->sceneViewport.y;
        outViewport->width = be->sceneViewport.width;
        outViewport->height = be->sceneViewport.height;
#if COD2_MAC_D3D9
        RB_SceneScaleViewport(outViewport);
#endif
    }

    return 1;
}

void RB_SetDepthRange(float nearValue, float farValue)
{
    if (nearValue == dxState.viewport.MinZ && farValue == dxState.viewport.MaxZ) {
        return;
    }

    dxState.viewport.MinZ = nearValue;
    dxState.viewport.MaxZ = farValue;
    RB_SetViewportDx7(&dxState.viewport);
}

void RB_SetViewport(const GfxViewport *viewport)
{
#if defined(COD2_X64)
    R_LOG("Viewport at (%i, %i) with size %i x %i\n", viewport->x, viewport->y, viewport->width, viewport->height);
#endif
    if ((DWORD)viewport->x == dxState.viewport.X &&
        (DWORD)viewport->y == dxState.viewport.Y &&
        (DWORD)viewport->width == dxState.viewport.Width &&
        (DWORD)viewport->height == dxState.viewport.Height) {
        return;
    }

    dxState.viewport.X = viewport->x;
    dxState.viewport.Y = viewport->y;
    dxState.viewport.Width = viewport->width;
    dxState.viewport.Height = viewport->height;
    RB_SetViewportDx7(&dxState.viewport);
}

void RB_ReleaseVertexDecl(void)
{
    void *device;

    if (dxState.vertexDecl == NULL && dxState.fvf == 0) {
        return;
    }

    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetFVF( fvf )\n");
#endif
        ((SetVertexDeclarationFn)VTABLE(device)[0x164 / 4])(device, NULL);
    } while (*(volatile int *)&alwaysfails != 0);

    dxState.fvf = 0;
    dxState.vertexDecl = NULL;
}

void RB_ChangeState_1(int stateBits1)
{
    int changedBits;
    int decodeIndex;

    changedBits = stateBits1 ^ dxState.activeStateBits[1];
    if (!changedBits) {
        return;
    }

#if defined(COD2_X64)
    R_LOG_STATE(stateBits1, changedBits, 1);
#endif

    if (changedBits & RB_STATE1_DEPTH_WRITE) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_ZWRITEENABLE, stateBits1 & RB_STATE1_DEPTH_WRITE, "dx.device->SetRenderState( D3DRS_ZWRITEENABLE, (stateBits1 & DXS1_DEPTHWRITE) ? 1 : 0 )\n");
#else
        RB_SetRenderStateDx7(D3DRS_ZWRITEENABLE, stateBits1 & RB_STATE1_DEPTH_WRITE);
#endif
    }

    if (changedBits & RB_STATE1_DEPTH_TEST_DISABLE) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_ZENABLE, (((unsigned int)stateBits1 >> 1) & 1) ^ 1, "dx.device->SetRenderState( D3DRS_ZENABLE, (stateBits1 & DXS1_DEPTHTEST_DISABLE) ? D3DZB_FALSE : D3DZB_TRUE )\n");
#else
        RB_SetRenderStateDx7(D3DRS_ZENABLE, (((unsigned int)stateBits1 >> 1) & 1) ^ 1);
#endif
    }

    if (stateBits1 & RB_STATE1_DEPTH_TEST_DISABLE) {
        stateBits1 |= dxState.activeStateBits[1] & RB_STATE1_DEPTH_FUNC_MASK;
        changedBits &= ~RB_STATE1_DEPTH_FUNC_MASK;
    }

    if (changedBits & RB_STATE1_DEPTH_FUNC_MASK) {
        DWORD depthFunc;

        switch (stateBits1 & RB_STATE1_DEPTH_FUNC_MASK) {
        case 0x4:
            depthFunc = 4;
            break;
        case 0x8:
            depthFunc = 3;
            break;
        default:
            depthFunc = 8;
            break;
        }

#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_ZFUNC, depthFunc, "dx.device->SetRenderState( D3DRS_ZFUNC, function )\n");
#else
        RB_SetRenderStateDx7(D3DRS_ZFUNC, depthFunc);
#endif
    }

    if (changedBits & RB_STATE1_POLYGON_OFFSET_MASK) {
        const dvar_t *polygonOffsetBias;
        float offsetUnits;
        float depthBias;

        polygonOffsetBias = r_polygonOffsetBias;
        offsetUnits = (float)((stateBits1 & RB_STATE1_POLYGON_OFFSET_MASK) >> 4);
        depthBias = offsetUnits * polygonOffsetBias->current.value * 1.52587890625e-05f;
        if (RB_SupportsSlopeScaleDepthBias()) {
            const dvar_t *polygonOffsetScale;

            polygonOffsetScale = r_polygonOffsetScale;
#if defined(COD2_X64)
            RB_SetRenderStateFloatDx7(D3DRS_SLOPESCALEDEPTHBIAS, offsetUnits * polygonOffsetScale->current.value, "dx.device->SetRenderState( D3DRS_SLOPESCALEDEPTHBIAS, FloatAsInt( &scale ) )\n");
#else
            RB_SetRenderStateFloatDx7(D3DRS_SLOPESCALEDEPTHBIAS, offsetUnits * polygonOffsetScale->current.value);
#endif
        } else {
            depthBias *= 2.0f;
        }

#if defined(COD2_X64)
        RB_SetRenderStateFloatDx7(D3DRS_DEPTHBIAS, depthBias, "dx.device->SetRenderState( D3DRS_DEPTHBIAS, FloatAsInt( &bias ) )\n");
#else
        RB_SetRenderStateFloatDx7(D3DRS_DEPTHBIAS, depthBias);
#endif
    }

    if (stateBits1 & RB_STATE1_STENCIL_ENABLE) {
        if (changedBits & RB_STATE1_STENCIL_ENABLE) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_STENCILENABLE, 1, "dx.device->SetRenderState( D3DRS_STENCILENABLE, 1 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_STENCILENABLE, 1);
#endif
        }
    } else {
        if (changedBits & RB_STATE1_STENCIL_ENABLE) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_STENCILENABLE, 0, "dx.device->SetRenderState( D3DRS_STENCILENABLE, 0 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_STENCILENABLE, 0);
#endif
        }

        stateBits1 |= dxState.activeStateBits[1] & ~RB_STATE1_STENCIL_DISABLED_MASK;
        changedBits &= RB_STATE1_STENCIL_DISABLED_MASK;
    }

    if (stateBits1 & RB_STATE1_STENCIL_TWO_SIDED) {
        if (changedBits & RB_STATE1_STENCIL_TWO_SIDED) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_TWOSIDEDSTENCILMODE, 1, "dx.device->SetRenderState( D3DRS_TWOSIDEDSTENCILMODE, 1 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_TWOSIDEDSTENCILMODE, 1);
#endif
        }
    } else {
        if (changedBits & RB_STATE1_STENCIL_TWO_SIDED) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_TWOSIDEDSTENCILMODE, 0, "dx.device->SetRenderState( D3DRS_TWOSIDEDSTENCILMODE, 0 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_TWOSIDEDSTENCILMODE, 0);
#endif
        }

        stateBits1 |= dxState.activeStateBits[1] & ~RB_STATE1_FRONT_STENCIL_MASK;
        changedBits &= RB_STATE1_FRONT_STENCIL_MASK;
    }

    if (changedBits & RB_STATE1_STENCIL_OP_MASK) {
        for (decodeIndex = 0; decodeIndex < RB_STENCIL_OP_DECODE_COUNT; ++decodeIndex) {
            const DxStencilDecode *decode;

            decode = &s_stencilOpDecode[decodeIndex];
            if (((changedBits >> decode->shift) & 7) != 0) {
#if defined(COD2_X64)
                RB_SetRenderStateDx7(decode->renderState, s_stencilOpTable[(stateBits1 >> decode->shift) & 7], "dx.device->SetRenderState( s_stencilOpDecode[decodeIndex].renderState, s_stencilOpTable[stateNibble] )\n");
#else
                RB_SetRenderStateDx7(decode->renderState, s_stencilOpTable[(stateBits1 >> decode->shift) & 7]);
#endif
            }
        }
    }

    if (changedBits & RB_STATE1_STENCIL_FUNC_MASK) {
        for (decodeIndex = 0; decodeIndex < RB_STENCIL_FUNC_DECODE_COUNT; ++decodeIndex) {
            const DxStencilDecode *decode;

            decode = &s_stencilFuncDecode[decodeIndex];
            if (((changedBits >> decode->shift) & 7) != 0) {
#if defined(COD2_X64)
                RB_SetRenderStateDx7(decode->renderState, s_stencilFuncTable[(stateBits1 >> decode->shift) & 7], "dx.device->SetRenderState( s_stencilFuncDecode[decodeIndex].renderState, s_stencilFuncTable[stateNibble] )\n");
#else
                RB_SetRenderStateDx7(decode->renderState, s_stencilFuncTable[(stateBits1 >> decode->shift) & 7]);
#endif
            }
        }
    }

    dxState.activeStateBits[1] = stateBits1;
}

void RB_SetSampler(int samplerIndex, int samplerState, GfxImage *image)
{
    byte desiredSamplerState;
    byte currentSamplerState;
    byte diffSamplerState;
    DWORD minFilter;
    DWORD magFilter;
    DWORD prevMinFilter;
    DWORD prevMagFilter;

    desiredSamplerState = (byte)samplerState;
    if (dxState.samplerImage[samplerIndex] != image) {
#if defined(COD2_X64)
        if (image) R_LOG("---------- texture %i: %s\n", samplerIndex, image->name);
#endif
#if defined(COD2_X64)
        RB_SetTextureDx7(samplerIndex, image ? image->texture.basemap : NULL, image ? "dx.device->SetTexture( samplerIndex, image->texture.basemap )\n" : "dx.device->SetTexture( samplerIndex, 0 )\n");
#else
        RB_SetTextureDx7(samplerIndex, image ? image->texture.basemap : NULL);
#endif
        dxState.samplerImage[samplerIndex] = image;
    }

    if (image == NULL) {
        return;
    }

    if ((desiredSamplerState & 0xf) == 0) {
        desiredSamplerState |= (byte)backEnd.defaultSamplerState;
    }

    currentSamplerState = dxState.samplerState[samplerIndex];
    diffSamplerState = desiredSamplerState ^ currentSamplerState;
    if (!diffSamplerState) {
        return;
    }

    if (diffSamplerState & 3) {
        RB_GetSamplerFilterModes(desiredSamplerState, &minFilter, &magFilter);
        RB_GetSamplerFilterModes(currentSamplerState, &prevMinFilter, &prevMagFilter);
        if (minFilter != prevMinFilter) {
#if defined(COD2_X64)
            RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_MINFILTER, minFilter, "dx.device->SetSamplerState( samplerIndex, D3DSAMP_MINFILTER, minFilter )\n");
#else
            RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_MINFILTER, minFilter);
#endif
        }
        if (magFilter != prevMagFilter) {
#if defined(COD2_X64)
            RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_MAGFILTER, magFilter, "dx.device->SetSamplerState( samplerIndex, D3DSAMP_MAGFILTER, magFilter )\n");
#else
            RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_MAGFILTER, magFilter);
#endif
        }
    }

    if (diffSamplerState & 0xc) {
#if defined(COD2_X64)
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_MIPFILTER, RB_GetFilterTableValue((desiredSamplerState >> 2) & 3), "dx.device->SetSamplerState( samplerIndex, D3DSAMP_MIPFILTER, mipFilter )\n");
#else
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_MIPFILTER, RB_GetFilterTableValue((desiredSamplerState >> 2) & 3));
#endif
    }

    if (diffSamplerState & 0x10) {
#if defined(COD2_X64)
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_ADDRESSU, (desiredSamplerState & 0x10) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP, "dx.device->SetSamplerState( samplerIndex, D3DSAMP_ADDRESSU, address )\n");
#else
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_ADDRESSU, (desiredSamplerState & 0x10) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP);
#endif
    }

    if (diffSamplerState & 0x20) {
#if defined(COD2_X64)
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_ADDRESSV, (desiredSamplerState & 0x20) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP, "dx.device->SetSamplerState( samplerIndex, D3DSAMP_ADDRESSV, address )\n");
#else
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_ADDRESSV, (desiredSamplerState & 0x20) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP);
#endif
    }

    if (diffSamplerState & 0x40) {
#if defined(COD2_X64)
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_ADDRESSW, (desiredSamplerState & 0x40) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP, "dx.device->SetSamplerState( samplerIndex, D3DSAMP_ADDRESSW, address )\n");
#else
        RB_SetSamplerStateDx7(samplerIndex, D3DSAMP_ADDRESSW, (desiredSamplerState & 0x40) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP);
#endif
    }

    dxState.samplerState[samplerIndex] = desiredSamplerState;
}

void RB_BindDefaultImages(void)
{
    void *defaultImage = rgp.whiteImage;

    for (int i = 0; i < 16; i++) {
        RB_SetSampler(i, dxState.samplerState[i], (GfxImage *)(defaultImage));
    }
}

void RB_UnbindAllImages(void)
{
    if (dx.deviceLost)
        return;

    int count = vidConfig.maxTextureMaps;
    for (int i = 0; i < count; i++) {
        RB_SetSampler(i, 0, NULL);
    }
}

void RB_UnbindImage(const GfxImage *image)
{
    int count = vidConfig.maxTextureMaps;

    for (int i = 0; i < count; i++) {
        if (dxState.samplerImage[i] == image) {
            RB_SetSampler(i, 0, NULL);
        }
    }
}

void RB_UpdateViewportConstants(void)
{
    GfxViewport viewport;
    float invRenderTargetWidth;
    float invRenderTargetHeight;
    float halfViewportWidth;
    float halfViewportHeight;
    float viewportCenterX;
    float viewportCenterY;
    float horizontalScale;
    float verticalScale;
    float xOffset;
    float yOffset;
    int potWidth;
    int potHeight;

    backEnd.projection2D = 0;
    backEnd.viewportIsDirty = 1;

    invRenderTargetWidth = 1.0f / dxState.renderTargetWidth;
    invRenderTargetHeight = 1.0f / dxState.renderTargetHeight;
    if (dxState.viewportBehavior == GFX_USE_VIEWPORT_FULL) {
        viewport.x = 0;
        viewport.y = 0;
        viewport.width = dxState.renderTargetWidth;
        viewport.height = dxState.renderTargetHeight;
    } else {
        viewport = backEnd.sceneViewport;
#if COD2_MAC_D3D9
        RB_SceneScaleViewport(&viewport);
#endif
    }

#if defined(COD2_X64)
    halfViewportWidth = (invRenderTargetWidth * (float)viewport.width) * 0.5f;
    halfViewportHeight = (invRenderTargetHeight * (float)viewport.height) * 0.5f;
#else
    halfViewportWidth = 0.5f * viewport.width * invRenderTargetWidth;
    halfViewportHeight = 0.5f * viewport.height * invRenderTargetHeight;
#endif
    viewportCenterX = viewport.x * invRenderTargetWidth + halfViewportWidth;
    viewportCenterY = viewport.y * invRenderTargetHeight + halfViewportHeight;
#if COD2_APPLE_SDK || defined(__EMSCRIPTEN__)
    viewportCenterY = 1.0f - viewportCenterY;
#endif

#if COD2_WIN32_D3D9
    /* Direct3D: a texture's first row is the top of the picture, so clip-space y runs
     * against v, and a pixel's centre reads half a texel past the corner its position
     * maps to. The OpenGL values below made soft particles and distortion look up an
     * upside-down picture. */
    (void)xOffset;
    (void)yOffset;
    halfViewportHeight = -halfViewportHeight;
    viewportCenterX += invRenderTargetWidth * 0.5f;
    viewportCenterY += invRenderTargetHeight * 0.5f;
#else
    MacOpenGLUtils_GetSubPixelOffset(&xOffset, &yOffset);
    viewportCenterX += invRenderTargetWidth * xOffset;
    viewportCenterY += invRenderTargetHeight * yOffset;
#endif

#if COD2_APPLE_SDK || defined(__EMSCRIPTEN__)
    /* Screen textures use the target's exact extent without POT padding. */
    potWidth = dxState.renderTargetWidth;
    potHeight = dxState.renderTargetHeight;
    horizontalScale = 1.0f;
    verticalScale = 1.0f;
#else
    potWidth = RB_NextPowerOfTwo(viewport.width);
    potHeight = RB_NextPowerOfTwo(viewport.height);
    horizontalScale = (float)viewport.width / potWidth;
    verticalScale = (float)viewport.height / potHeight;
#endif

    RB_SetCodeConstant(0xab, ((float)viewport.width - 0.5f) / potWidth, ((float)viewport.height - 0.5f) / potHeight, invRenderTargetWidth, invRenderTargetHeight);
    RB_SetCodeConstant(0xae, halfViewportWidth * horizontalScale, halfViewportHeight * verticalScale, 0.0f, 1.0f);
    RB_SetCodeConstant(0xaf, viewportCenterX * horizontalScale, viewportCenterY * verticalScale, 0.0f, 0.0f);
}

void RB_InitImages(void)
{
    int samplerIndex;

    for (samplerIndex = 0; samplerIndex < 16; ++samplerIndex) {
        RB_SetSampler(samplerIndex, dxState.samplerState[samplerIndex], rgp.whiteImage);
    }
}

void RB_SetRenderTarget(GfxRenderTargetId newTargetId)
{
    DxGlobals *dx;
    const vidConfig_t *vidConfig;
    GfxRenderTarget *renderTarget;
    int samplerIndex;
#if defined(COD2_X64)
    GfxRenderTargetId oldTargetId = dxState.renderTargetId;
#elif defined(__EMSCRIPTEN__)
    int floatDepth = newTargetId == R_RENDERTARGET_FLOAT_Z;
    int wasFloatDepth = dxState.renderTargetId == R_RENDERTARGET_FLOAT_Z;
    int filterTarget = newTargetId >= R_RENDERTARGET_BLURRED_SCREEN && newTargetId <= R_RENDERTARGET_PINGPONG_1;
    int wasFilterTarget = dxState.renderTargetId >= R_RENDERTARGET_BLURRED_SCREEN &&
                          dxState.renderTargetId <= R_RENDERTARGET_PINGPONG_1;
#endif

    if (dxState.renderTargetId == newTargetId) {
        return;
    }

#if defined(COD2_X64)
    R_LOG("\n========== RB_SetRenderTarget( %i ) ==========\n\n", newTargetId);
#endif

#ifdef __EMSCRIPTEN__
    if (floatDepth || wasFloatDepth || filterTarget || wasFilterTarget) {
        extern int CDirect3DSurface_GetGLBlitInfo(const void *, unsigned *, unsigned *, unsigned *);
        extern void R_Error(errorParm_t level, const char *format, ...);
        unsigned texture = 0;
        dx = (DxGlobals *)imp_dx;
        renderTarget = &dx->renderTargets[newTargetId];
        if (((floatDepth || filterTarget) && !CDirect3DSurface_GetGLBlitInfo(renderTarget->colorSurface, &texture, NULL, NULL)) ||
            !(floatDepth ? webgl2_set_float_z_texture(texture, renderTarget->width, renderTarget->height) :
                           webgl2_set_filter_texture(texture))) {
            R_Error(ERR_DROP, "Could not bind WebGL render target %d", newTargetId);
            return;
        }
    }
#endif

    g_InhibitCopy = (newTargetId == R_RENDERTARGET_SHADOWCOOKIE && dxState.renderTargetId == R_RENDERTARGET_DYNAMICSHADOWS);
    dxState.renderTargetId = newTargetId;

    dx = (DxGlobals *)imp_dx;
    renderTarget = &dx->renderTargets[newTargetId];
    if (renderTarget->image != NULL) {
        vidConfig = (const vidConfig_t *)imp_vidConfig;
        for (samplerIndex = 0; samplerIndex < vidConfig->maxTextureMaps; ++samplerIndex) {
            if (dxState.samplerImage[samplerIndex] == renderTarget->image) {
                RB_SetSampler(samplerIndex, 0, NULL);
            }
        }
    }

    RB_SetRenderTargetSurfaceDx7(renderTarget->colorSurface);
    dxState.renderTargetSurface = renderTarget->colorSurface;

#if !COD2_WIN32_D3D9 && !defined(__EMSCRIPTEN__)
    /* The desktop OpenGL layer keeps these targets in the frame buffer's attachments. */
    switch (newTargetId) {
    case R_RENDERTARGET_FRAME_BUFFER:
        glDrawBuffer(0x405);
#if COD2_APPLE_SDK
        MacGL_SelectReadBuffer(0x405);
#else
        glReadBuffer(0x405);
#endif
        break;
    case R_RENDERTARGET_DYNAMICSHADOWS:
        glDrawBuffer(0x40A);
        glReadBuffer(0x40A);
        break;
    case R_RENDERTARGET_SHADOWCOOKIE:
    case R_RENDERTARGET_BLURRED_SCREEN:
    case R_RENDERTARGET_GLOW_0:
    case R_RENDERTARGET_PINGPONG_0:
    case R_RENDERTARGET_PINGPONG_1:
        glDrawBuffer(0x409);
        glReadBuffer(0x409);
        break;
    default:
        break;
    }
#endif

    g_RenderToShadowCookie = (newTargetId == R_RENDERTARGET_SHADOWCOOKIE);
    dxState.viewportBehavior = s_viewportBehaviorForRenderTarget[newTargetId];
    dxState.renderTargetWidth = renderTarget->width;
    dxState.renderTargetHeight = renderTarget->height;
    dxState.viewport.X = 0;
    dxState.viewport.Y = 0;
    dxState.viewport.Width = renderTarget->width;
    dxState.viewport.Height = renderTarget->height;
    dxState.viewport.MinZ = 0.0f;
    dxState.viewport.MaxZ = 1.0f;
#ifdef __EMSCRIPTEN__
    if (floatDepth || wasFloatDepth || filterTarget || wasFilterTarget)
        RB_SetViewportDx7(&dxState.viewport);
#endif

    if (dxState.depthStencilSurface != renderTarget->depthStencilSurface
#if defined(COD2_X64)
        /* The same shared depth can move between AUX and the float FBO. */
        || newTargetId == R_RENDERTARGET_FLOAT_Z || oldTargetId == R_RENDERTARGET_FLOAT_Z
#endif
    ) {
        RB_SetDepthStencilSurfaceDx7(renderTarget->depthStencilSurface);
        dxState.depthStencilSurface = renderTarget->depthStencilSurface;
    }

    RB_UpdateViewportConstants();
}

void RB_ClearAllStreamSources(void)
{
    void *device;

    if (dxState.streams[0].vb == NULL && dxState.streams[0].offset == 0 && dxState.streams[0].stride == 0) {
        return;
    }

    dxState.vertexBufferDeselecting = dxState.streams[0].vb;
    dxState.streams[0].vb = NULL;
    dxState.streams[0].offset = 0;
    dxState.streams[0].stride = 0;

    device = dx.device;
    do {
#if defined(COD2_X64)
        R_LOG("dx.device->SetStreamSource( streamIndex, vb, vertexOffset, vertexStride )\n");
#endif
        ((SetStreamSourceFn)VTABLE(device)[0x190 / 4])(device, 0, NULL, 0, 0);
    } while (*(volatile int *)&alwaysfails != 0);

    dxState.vertexBufferDeselecting = NULL;
}

void RB_ChangeState_0(int stateBits0)
{
    unsigned int changedBits;

    changedBits = stateBits0 ^ dxState.activeStateBits[0];
    if (!changedBits && (((unsigned int)(stateBits0 ^ dxState.refStateBits[0]) & RB_STATE0_BLEND_OP_MASKS) == 0)) {
        return;
    }

#if defined(COD2_X64)
    R_LOG_STATE(stateBits0, changedBits, 0);
#endif

    if (changedBits & RB_STATE0_ALPHA_TEST_DISABLE) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_ALPHATESTENABLE, (((unsigned int)stateBits0 >> 11) & 1) ^ 1, "dx.device->SetRenderState( D3DRS_ALPHATESTENABLE, (stateBits0 & DXS0_ATEST_DISABLE) ? 0 : 1 )\n");
#else
        RB_SetRenderStateDx7(D3DRS_ALPHATESTENABLE, (((unsigned int)stateBits0 >> 11) & 1) ^ 1);
#endif
    }

    if (stateBits0 & RB_STATE0_ALPHA_TEST_DISABLE) {
#if defined(COD2_X64)
        /* Mac 0xcf176 preserves requested bits as well as cached bits. */
        stateBits0 |= dxState.activeStateBits[0] & RB_STATE0_ALPHA_TEST_FUNC_MASK;
#else
        stateBits0 = (stateBits0 & ~RB_STATE0_ALPHA_TEST_FUNC_MASK) | (dxState.activeStateBits[0] & RB_STATE0_ALPHA_TEST_FUNC_MASK);
#endif
        changedBits &= ~RB_STATE0_ALPHA_TEST_FUNC_MASK;
#if defined(COD2_X64)
    } else if (changedBits & RB_STATE0_ALPHA_TEST_FUNC_MASK) {
#else
    } else {
#endif
        DWORD alphaFunc;
        byte alphaRef;

        switch (stateBits0 & RB_STATE0_ALPHA_TEST_FUNC_MASK) {
        case 0x1000:
            alphaFunc = 5;
            alphaRef = 0;
            break;
        case 0x2000:
            alphaFunc = 2;
            alphaRef = 0x80;
            break;
        default:
            alphaFunc = 7;
            alphaRef = 0x80;
            break;
        }

        if (changedBits & RB_STATE0_ALPHA_TEST_FUNC_MASK)
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_ALPHAFUNC, alphaFunc, "dx.device->SetRenderState( D3DRS_ALPHAFUNC, function )\n");
#else
            RB_SetRenderStateDx7(D3DRS_ALPHAFUNC, alphaFunc);
#endif

#if defined(COD2_X64)
        if (dxState.alphaRef != alphaRef) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_ALPHAREF, alphaRef, "dx.device->SetRenderState( D3DRS_ALPHAREF, ref )\n");
#else
            RB_SetRenderStateDx7(D3DRS_ALPHAREF, alphaRef);
#endif
            dxState.alphaRef = alphaRef;
        }
#else
        dxState.alphaRef = alphaRef;
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_ALPHAREF, alphaRef, "dx.device->SetRenderState( D3DRS_ALPHAREF, ref )\n");
#else
        RB_SetRenderStateDx7(D3DRS_ALPHAREF, alphaRef);
#endif
#endif
    }

    if (changedBits & (RB_STATE0_COLOR_WRITE_RGB | RB_STATE0_COLOR_WRITE_ALPHA)) {
        DWORD colorWriteMask;

        colorWriteMask = (stateBits0 & RB_STATE0_COLOR_WRITE_RGB) ? 7 : 0;
        if (stateBits0 & RB_STATE0_COLOR_WRITE_ALPHA) {
            colorWriteMask |= 8;
        }

#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_COLORWRITEENABLE, colorWriteMask, "dx.device->SetRenderState( D3DRS_COLORWRITEENABLE, mask )\n");
#else
        RB_SetRenderStateDx7(D3DRS_COLORWRITEENABLE, colorWriteMask);
#endif
    }

    if (changedBits & RB_STATE0_FOG_ENABLE) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_FOGENABLE, ((unsigned int)stateBits0 >> 29) & 1, "dx.device->SetRenderState( D3DRS_FOGENABLE, (stateBits0 & DXS0_FOG) ? 1 : 0 )\n");
#else
        RB_SetRenderStateDx7(D3DRS_FOGENABLE, ((unsigned int)stateBits0 >> 29) & 1);
#endif
    }

    if (changedBits & RB_STATE0_CULL_MASK) {
        DWORD cullVal = s_cullTable[((unsigned int)stateBits0 >> 14) & 3];
#ifdef GFX_REAL_D3D9

        if (COD2_DEBUG_ENV("REALD3D9_NOCULL"))
            cullVal = 1;
        else if (COD2_DEBUG_ENV("REALD3D9_FLIPCULL")) {
            if (cullVal == 2)
                cullVal = 3;
            else if (cullVal == 3)
                cullVal = 2;
        }
#endif
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_CULLMODE, cullVal, "dx.device->SetRenderState( D3DRS_CULLMODE, s_cullTable[(stateBits0 & DXS0_CULL_MASK) >> DXS0_CULL_SHIFT] )\n");
#else
        RB_SetRenderStateDx7(D3DRS_CULLMODE, cullVal);
#endif
    }

    if (changedBits & RB_STATE0_WIREFRAME) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_FILLMODE, (stateBits0 & RB_STATE0_WIREFRAME) ? 2 : 3, "dx.device->SetRenderState( D3DRS_FILLMODE, (stateBits0 & DXS0_POLYMODE_LINE) ? D3DFILL_WIREFRAME : D3DFILL_SOLID )\n");
#else
        RB_SetRenderStateDx7(D3DRS_FILLMODE, (stateBits0 & RB_STATE0_WIREFRAME) ? 2 : 3);
#endif
    }

    if ((stateBits0 & RB_STATE0_BLEND_OP_RGB_MASK) == 0) {
        if ((dxState.refStateBits[0] & RB_STATE0_BLEND_OP_RGB_MASK) != 0) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_ALPHABLENDENABLE, 0, "dx.device->SetRenderState( D3DRS_ALPHABLENDENABLE, disableBlendOpRgb ? 0 : 1 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_ALPHABLENDENABLE, 0);
#endif
        }

        stateBits0 = (stateBits0 & ~RB_STATE0_RGB_BLEND_BITS) | (dxState.activeStateBits[0] & RB_STATE0_RGB_BLEND_BITS);
        changedBits &= ~RB_STATE0_RGB_BLEND_BITS;
    } else {
        if ((dxState.refStateBits[0] & RB_STATE0_BLEND_OP_RGB_MASK) == 0) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_ALPHABLENDENABLE, 1, "dx.device->SetRenderState( D3DRS_ALPHABLENDENABLE, disableBlendOpRgb ? 0 : 1 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_ALPHABLENDENABLE, 1);
#endif
        }

        if (changedBits & RB_STATE0_BLEND_OP_RGB_MASK) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_BLENDOP, s_blendOpTable[((unsigned int)stateBits0 >> 8) & 7], "dx.device->SetRenderState( D3DRS_BLENDOP, s_blendOpTable[(stateBits0 >> DXS0_BLENDOP_RGB_SHIFT) & DXS_BLENDOP_MASK] )\n");
#else
            RB_SetRenderStateDx7(D3DRS_BLENDOP, s_blendOpTable[((unsigned int)stateBits0 >> 8) & 7]);
#endif
        }
    }

    if (changedBits & RB_STATE0_SRC_BLEND_RGB_MASK) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_SRCBLEND, s_blendTable[stateBits0 & RB_STATE0_SRC_BLEND_RGB_MASK], "dx.device->SetRenderState( D3DRS_SRCBLEND, s_blendTable[blend] )\n");
#else
        RB_SetRenderStateDx7(D3DRS_SRCBLEND, s_blendTable[stateBits0 & RB_STATE0_SRC_BLEND_RGB_MASK]);
#endif
    }

    if (changedBits & RB_STATE0_DST_BLEND_RGB_MASK) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_DESTBLEND, s_blendTable[((unsigned int)stateBits0 >> 4) & 0xf], "dx.device->SetRenderState( D3DRS_DESTBLEND, s_blendTable[blend] )\n");
#else
        RB_SetRenderStateDx7(D3DRS_DESTBLEND, s_blendTable[((unsigned int)stateBits0 >> 4) & 0xf]);
#endif
    }

    if ((stateBits0 & RB_STATE0_BLEND_OP_ALPHA_MASK) == 0) {
        if ((dxState.refStateBits[0] & RB_STATE0_BLEND_OP_ALPHA_MASK) != 0) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_SEPARATEALPHABLENDENABLE, 0, "dx.device->SetRenderState( D3DRS_SEPARATEALPHABLENDENABLE, disableSeparateAlphaBlend ? 0 : 1 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_SEPARATEALPHABLENDENABLE, 0);
#endif
        }

        stateBits0 = (stateBits0 & ~RB_STATE0_ALPHA_BLEND_BITS) | (dxState.activeStateBits[0] & RB_STATE0_ALPHA_BLEND_BITS);
        changedBits &= ~RB_STATE0_ALPHA_BLEND_BITS;
    } else {
        if ((dxState.refStateBits[0] & RB_STATE0_BLEND_OP_ALPHA_MASK) == 0) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_SEPARATEALPHABLENDENABLE, 1, "dx.device->SetRenderState( D3DRS_SEPARATEALPHABLENDENABLE, disableSeparateAlphaBlend ? 0 : 1 )\n");
#else
            RB_SetRenderStateDx7(D3DRS_SEPARATEALPHABLENDENABLE, 1);
#endif
        }

        if (changedBits & RB_STATE0_BLEND_OP_ALPHA_MASK) {
#if defined(COD2_X64)
            RB_SetRenderStateDx7(D3DRS_BLENDOPALPHA, s_blendOpTable[((unsigned int)stateBits0 >> 24) & 7], "dx.device->SetRenderState( D3DRS_BLENDOPALPHA, s_blendOpTable[(stateBits0 >> DXS0_BLENDOP_ALPHA_SHIFT) & DXS_BLENDOP_MASK] )\n");
#else
            RB_SetRenderStateDx7(D3DRS_BLENDOPALPHA, s_blendOpTable[((unsigned int)stateBits0 >> 24) & 7]);
#endif
        }
    }

    if (changedBits & RB_STATE0_SRC_BLEND_ALPHA_MASK) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_SRCBLENDALPHA, s_blendTable[((unsigned int)stateBits0 >> 16) & 0xf], "dx.device->SetRenderState( D3DRS_SRCBLENDALPHA, s_blendTable[blend] )\n");
#else
        RB_SetRenderStateDx7(D3DRS_SRCBLENDALPHA, s_blendTable[((unsigned int)stateBits0 >> 16) & 0xf]);
#endif
    }

    if (changedBits & RB_STATE0_DST_BLEND_ALPHA_MASK) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_DESTBLENDALPHA, s_blendTable[((unsigned int)stateBits0 >> 20) & 0xf], "dx.device->SetRenderState( D3DRS_DESTBLENDALPHA, s_blendTable[blend] )\n");
#else
        RB_SetRenderStateDx7(D3DRS_DESTBLENDALPHA, s_blendTable[((unsigned int)stateBits0 >> 20) & 0xf]);
#endif
    }

    if (changedBits & RB_STATE0_NORMALIZE_NORMALS) {
#if defined(COD2_X64)
        RB_SetRenderStateDx7(D3DRS_NORMALIZENORMALS, ((unsigned int)stateBits0 >> 30) & 1, "dx.device->SetRenderState( D3DRS_NORMALIZENORMALS, (stateBits0 & DXS0_RENORMALIZE) ? 1 : 0 )\n");
#else
        RB_SetRenderStateDx7(D3DRS_NORMALIZENORMALS, ((unsigned int)stateBits0 >> 30) & 1);
#endif
    }

    if (RB_SupportsAlphaToCoverage()) {
        const dvar_t *aaAlpha;

        aaAlpha = r_aaAlpha;
        if (aaAlpha->current.integer != 0 && (changedBits & RB_STATE0_ALPHA_TEST_MASK)) {
            RB_SetAlphaAntiAliasingState(stateBits0);
        }
    }

    dxState.activeStateBits[0] = stateBits0;
}

void RB_SetProjectionMatrix(const D3DMATRIX *matrix)
{
    GfxCodeMatrices *activeMatrices;

    activeMatrices = RB_GetActiveCodeMatrices();
    RB_SetPrimaryCodeMatrix(&activeMatrices->projection, matrix);
    RB_InvalidateCodeMatrix(&activeMatrices->viewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->worldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->normalizedWorldViewProjection);
    RB_InvalidateCodeMatrix(&activeMatrices->OGLworldViewProjection);

    if (RB_UsingDx7Renderer()) {
#if defined(COD2_X64)
        RB_SetTransformDx7(D3DTS_PROJECTION, &activeMatrices->projection.matrix[0], "dx.device->SetTransform( D3DTS_PROJECTION, &activeMatrices->projection.matrix[0] )\n");
#else
        RB_SetTransformDx7(D3DTS_PROJECTION, &activeMatrices->projection.matrix[0]);
#endif
    }
}

void RB_UpdateViewport(void)
{
    r_backEndGlobals_t *be = &backEnd;
    GfxViewport viewport;

    be->viewportIsDirty = 0;
    if (dxState.viewportBehavior == GFX_USE_VIEWPORT_FULL) {
        viewport.x = 0;
        viewport.y = 0;
        viewport.width = dxState.renderTargetWidth;
        viewport.height = dxState.renderTargetHeight;
    } else {
        viewport = be->sceneViewport;
#if COD2_MAC_D3D9
        RB_SceneScaleViewport(&viewport);
#endif
    }

    dxState.viewportIsNull = 0;

    if ((DWORD)viewport.x == dxState.viewport.X &&
        (DWORD)viewport.y == dxState.viewport.Y &&
        (DWORD)viewport.width == dxState.viewport.Width &&
        (DWORD)viewport.height == dxState.viewport.Height) {
        return;
    }

    dxState.viewport.X = viewport.x;
    dxState.viewport.Y = viewport.y;
    dxState.viewport.Width = viewport.width;
    dxState.viewport.Height = viewport.height;
    RB_SetViewportDx7(&dxState.viewport);
}

void COD2_FORCE_ALIGN_ARG_POINTER RB_SetInitialState(void)
{
    const vidConfig_t *vidConfig;
    D3DMATERIAL9 material;
    int stageIndex;

#if defined(COD2_X64)
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); extern int g_disableRendering; Com_Printf("[dr] SIS entry=%d sizeof(dxState)=%d\n", g_disableRendering, (int)sizeof(dxState)); }
#if defined(COD2_X64)
    )
#endif
    memset(&dxState, 0, sizeof(dxState));
#if defined(COD2_X64)
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); extern int g_disableRendering; Com_Printf("[dr] SIS after memset=%d\n", g_disableRendering); }
#if defined(COD2_X64)
    )
#endif
    RB_DecideDefaultSamplerState_core();
    RB_SetAnisotropy_core();
#if defined(COD2_X64)
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); extern int g_disableRendering; Com_Printf("[dr] SIS after sampler=%d\n", g_disableRendering); }
#if defined(COD2_X64)
    )
#endif

    vidConfig = (const vidConfig_t *)imp_vidConfig;
    dxState.refStateBits[0] = 0x18128812;
    dxState.refStateBits[1] = 0xe00e0007;
    dxState.activeStateBits[0] = 0x19128912;
    dxState.activeStateBits[1] = 0xe00e0007;
    dxState.stencilRefValue = 0;

    backEnd.sceneViewport.x = 0;
    backEnd.sceneViewport.y = 0;
    backEnd.sceneViewport.width = vidConfig->width;
    backEnd.sceneViewport.height = vidConfig->height;

    dxState.viewport.X = 0;
    dxState.viewport.Y = 0;
    dxState.viewport.Width = vidConfig->width;
    dxState.viewport.Height = vidConfig->height;
    dxState.viewport.MinZ = 0.0f;
    dxState.viewport.MaxZ = 1.0f;

    dxState.renderTargetId = R_RENDERTARGET_NONE;
    RB_SetRenderTarget(R_RENDERTARGET_FRAME_BUFFER);
#if defined(COD2_X64)
    COD2_NATIVE_TRACE_ONLY(
#endif
    { extern void Com_Printf(const char *, ...); extern int g_disableRendering; Com_Printf("[dr] SIS after setrendertarget=%d\n", g_disableRendering); }
#if defined(COD2_X64)
    )
#endif
    dxState.viewportIsNull = 0;

    dxState.fog.end = 1.0f;
    dxState.fog.density = 1.0f;

    for (stageIndex = 0; stageIndex < 8; ++stageIndex) {
        dxState.refColorStageBits[stageIndex] = 0;
        dxState.refAlphaStageBits[stageIndex] = 0;
        dxState.activeColorStageBits[stageIndex] = 0;
        dxState.activeAlphaStageBits[stageIndex] = 0;
    }

#if defined(COD2_X64)
    /* These two initial writes do not use Mac's alwaysfails retry loop. */
    ((SetRenderStateFn)VTABLE(dx.device)[0xe4 / 4])(dx.device, 0x89, 0);
    ((SetRenderStateFn)VTABLE(dx.device)[0xe4 / 4])(dx.device, 0x93, 1);
#else
#if defined(COD2_X64)
    RB_SetRenderStateDx7(0x89, 0, NULL);
    RB_SetRenderStateDx7(0x93, 1, NULL);
#else
    RB_SetRenderStateDx7(0x89, 0);
    RB_SetRenderStateDx7(0x93, 1);
#endif
#endif

    material.Diffuse.r = 1.0f;
    material.Diffuse.g = 1.0f;
    material.Diffuse.b = 1.0f;
    material.Diffuse.a = 1.0f;
    material.Ambient = material.Diffuse;
    material.Specular = material.Diffuse;
    material.Emissive.r = 0.0f;
    material.Emissive.g = 0.0f;
    material.Emissive.b = 0.0f;
    material.Emissive.a = 0.0f;
    material.Power = 32.0f;
    RB_SetMaterialDx7(&material);

    dxState.gridLighting = 0;
    dxState.genTexCoords[0] = 0;
    dxState.genTexCoords[1] = 0;

    for (stageIndex = 0; stageIndex < 16; ++stageIndex) {
        dxState.samplerImage[stageIndex] = NULL;
        dxState.samplerState[stageIndex] = 1;
    }

    dxState.textureColorArg = 1;
    dxState.textureFactor = 0xFFFFFFFF;
    memset(dxState.vertexShaderConsts, 0xFF, sizeof(dxState.vertexShaderConsts));
    memset(dxState.pixelShaderConsts, 0xFF, sizeof(dxState.pixelShaderConsts));
}

void RB_SetWorldMatrixForEntity(const GfxEntity *re)
{
    GfxCodeMatrices *activeMatrices;

    activeMatrices = RB_GetActiveCodeMatrices();
    MatrixSet44(activeMatrices->world.matrix[0].m, re->origin, (vec3_t (*))(re->axis), re->scale);
    RB_FinalizeWorldMatrixChange(activeMatrices, re->scale);
}

#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
/* Windows 1.3 table at 0x1019087c: depth uses the scene viewport;
 * all three ping-pong targets use their full extent. */
const GfxViewportBehavior s_viewportBehaviorForRenderTarget[13] = {
    (GfxViewportBehavior)0, (GfxViewportBehavior)1, (GfxViewportBehavior)1, (GfxViewportBehavior)0,
    (GfxViewportBehavior)0, (GfxViewportBehavior)1, (GfxViewportBehavior)0, (GfxViewportBehavior)1,
    (GfxViewportBehavior)1, (GfxViewportBehavior)1, (GfxViewportBehavior)1, (GfxViewportBehavior)1,
    (GfxViewportBehavior)1 };
#else
const GfxViewportBehavior s_viewportBehaviorForRenderTarget[12] = {
    (GfxViewportBehavior)0, (GfxViewportBehavior)1, (GfxViewportBehavior)1, (GfxViewportBehavior)0,
    (GfxViewportBehavior)0, (GfxViewportBehavior)1, (GfxViewportBehavior)1, (GfxViewportBehavior)1,
    (GfxViewportBehavior)1, (GfxViewportBehavior)1, (GfxViewportBehavior)1, (GfxViewportBehavior)1 };
#endif

const byte s_filterTable[16] = { 0, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0 };

const byte defaultSamplerStateTable[32] = { 1, 2, 6, 10, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

const DxTextureOpDecode s_textureOpTable[23] = { { 1, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 }, { 5, 3 }, { 6, 3 }, { 7, 3 }, { 8, 3 }, { 9, 3 }, { 10, 3 }, { 11, 3 }, { 12, 3 }, { 13, 3 }, { 14, 3 }, { 15, 3 }, { 16, 3 }, { 18, 3 }, { 19, 3 }, { 20, 3 }, { 21, 3 }, { 24, 3 }, { 25, 7 }, { 26, 7 } };

const DWORD s_textureArgTable[10] = { 0x00000006, 0x00000001, 0x00000000, 0x00000004, 0x00000005, 0x00000002, 0x00000003, 0x00000000, 0x00000000, 0x00000000 };

const DWORD s_stencilFuncTable[8] = { 0x00000001, 0x00000002, 0x00000003, 0x00000004, 0x00000005, 0x00000006, 0x00000007, 0x00000008 };

const DxStencilDecode s_stencilFuncDecode[4] = { { 17, (D3DRENDERSTATETYPE)56 }, { 29, (D3DRENDERSTATETYPE)189 }, { 0, (D3DRENDERSTATETYPE)0 }, { 0, (D3DRENDERSTATETYPE)0 } };

const DWORD s_stencilOpTable[8] = { 0x00000001, 0x00000002, 0x00000003, 0x00000004, 0x00000005, 0x00000006, 0x00000007, 0x00000008 };

const DxStencilDecode s_stencilOpDecode[8] = { { 8, (D3DRENDERSTATETYPE)55 }, { 11, (D3DRENDERSTATETYPE)53 }, { 14, (D3DRENDERSTATETYPE)54 }, { 20, (D3DRENDERSTATETYPE)188 }, { 23, (D3DRENDERSTATETYPE)186 }, { 26, (D3DRENDERSTATETYPE)187 }, { 0, (D3DRENDERSTATETYPE)0 }, { 0, (D3DRENDERSTATETYPE)0 } };

const DWORD s_blendTable[13] = { 0x00000000, 0x00000001, 0x00000002, 0x00000003, 0x00000004, 0x00000005, 0x00000006, 0x00000007, 0x00000008, 0x00000009, 0x0000000A, 0x0000000E, 0x0000000F };

const DWORD s_blendOpTable[6] = { 0x00000000, 0x00000001, 0x00000002, 0x00000003, 0x00000004, 0x00000005 };

const DWORD s_cullTable[4] = { 0x00000000, 0x00000001, 0x00000003, 0x00000002 };
