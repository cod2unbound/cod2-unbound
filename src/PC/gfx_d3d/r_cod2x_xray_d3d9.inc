/* CoD2x spectator overlays. Replay tagged geometry with its original vertex
   program into a private mask, sharing the scene's read-only depth. R/G mark
   the two teams, B excludes visible fragments, A marks the health fill. */
#include "imports.h"
#include <math.h>
#include <stdint.h>

extern HRESULT Win_D3D9_CompileShader(const char *, int, const char *, const char *, const char *, void **, void **);

#define XR_METHOD(obj, slot, result, ...) ((result (D3DVTCC *)(void *, ##__VA_ARGS__))(*(void ***)(obj))[slot])
#define XR_DEVICE(slot, ...) XR_METHOD(device, slot, HRESULT, __VA_ARGS__)
enum {
    XR_TEXTURE = 23, XR_TARGET = 28, XR_RESOLVE = 34, XR_BIND = 37, XR_CURRENT = 38,
    XR_DEPTH = 40, XR_CLEAR = 43, XR_VIEW = 47, XR_GET_VIEW = 48, XR_STATE = 57,
    XR_SAVE = 59, XR_SAMPLE = 65, XR_FILTER = 69, XR_SCISSOR = 75, XR_DRAW = 82,
    XR_QUAD = 83, XR_FVF = 89, XR_VERTEX = 92, XR_SHADER = 106, XR_PIXEL = 107, XR_CONSTANT = 109
};
typedef struct { unsigned x, y, w, h; float z0, z1; } XrayViewport;
typedef struct { int32_t left, top, right, bottom; } XrayClip;
typedef struct { float x, y, z, w, u, v; } XrayVertex;

static struct {
    void *device, *mark, *compose, *texture, *surface, *samples;
    unsigned width, height, sampleType, quality;
    int drawn, failed;
} xr;

static void XR_Drop(void **object)
{
    if (*object)
        XR_METHOD(*object, 2, unsigned)(*object);
    *object = NULL;
}

static void XR_Release(void)
{
    XR_Drop(&xr.mark);
    XR_Drop(&xr.compose);
    XR_Drop(&xr.samples);
    XR_Drop(&xr.surface);
    XR_Drop(&xr.texture);
    memset(&xr, 0, sizeof(xr));
}

static int XR_Program(void *device, const char *name, const char *source, void **shader)
{
    void *blob = NULL;
    if (Win_D3D9_CompileShader(source, (int)strlen(source), name, "main", "ps_3_0", &blob, NULL) < 0 || !blob)
        return 0;
    const void *bytes = XR_METHOD(blob, 3, void *)(blob);
    HRESULT hr = XR_DEVICE(XR_SHADER, const void *, void **)(device, bytes, shader);
    XR_Drop(&blob);
    return hr >= 0 && *shader;
}

/* Subtract the visible sample coverage after resolving MSAA. Multiplying
   by its complement leaves an outline on partially covered visible pixels. */
static const char xrCompose[] =
    "sampler2D image : register(s0);\n"
    "float4 stepSize : register(c0); float4 axisColor : register(c1); float4 alliesColor : register(c2);\n"
    "float4 health : register(c3); float4 fade : register(c4); float4 style : register(c5);\n"
#if defined(COD2_CODX_147) && COD2_CODX_147
    "float2 mark(float2 uv) { float3 m = tex2D(image, uv).rgb; return saturate(m.rg-m.b*style.w); }\n"
#else
    "float2 mark(float2 uv) { float3 m = tex2D(image, uv).rgb; return m.rg * (1-m.b*style.w); }\n"
#endif
    "float2 ring(float2 uv, float2 d) {\n"
    " return mark(uv+d)+mark(uv-d)+mark(uv+d*float2(1,-1))+mark(uv+d*float2(-1,1))"
    " +mark(uv+float2(d.x,0))+mark(uv-float2(d.x,0))+mark(uv+float2(0,d.y))+mark(uv-float2(0,d.y)); }\n"
    "float4 main(float2 uv:TEXCOORD0):COLOR0 {\n"
#if defined(COD2_CODX_147) && COD2_CODX_147
    " float4 m=tex2D(image,uv); float2 body=saturate(m.rg-m.b*style.w);\n"
#else
    " float4 m=tex2D(image,uv); float2 body=m.rg*(1-m.b*style.w);\n"
#endif
    " float2 edge=ring(uv,stepSize.xy); float2 halo=ring(uv,stepSize.zw);\n"
    " float2 v=style.x<2.5?body:saturate(edge)*(1-saturate(body));\n"
    " if(style.x>3.5) v=saturate(v*style.z+(edge+halo)*style.y*0.0625);\n"
    " float t=saturate(length((uv-0.5)*fade.xy)*fade.z);\n"
    " float f=lerp(fade.w,1,t*t*(3-2*t));\n"
    " float4 base=float4(axisColor.rgb*v.x+alliesColor.rgb*v.y,saturate(v.x+v.y));\n"
#if defined(COD2_CODX_147) && COD2_CODX_147
    " float4 fill=health*saturate(m.a-m.b*style.w);\n"
#else
    " float4 fill=health*m.a*(1-m.b*style.w);\n"
#endif
    " return (base*(1-fill.a)+fill)*f; }\n";

static int XR_Prepare(void *device, const D3DSURFACE_DESC *d)
{
    if (xr.device != device || xr.width != d->Width || xr.height != d->Height ||
        xr.sampleType != d->MultiSampleType || xr.quality != d->MultiSampleQuality)
        XR_Release();
    if (xr.failed || xr.texture)
        return !xr.failed;
    xr.device = device;
    xr.width = d->Width; xr.height = d->Height;
    xr.sampleType = d->MultiSampleType; xr.quality = d->MultiSampleQuality;
    xr.failed = 1;
    if (!XR_Program(device, "spectator mask", "float4 main():COLOR0{return float4(1,1,1,1);}", &xr.mark) ||
        !XR_Program(device, "spectator outline", xrCompose, &xr.compose))
        return 0;
    /* One A8R8G8B8 render texture, plus a matching multisample surface when required. */
    if (XR_DEVICE(XR_TEXTURE, UINT, UINT, UINT, DWORD, int, int, void **, void *)(
            device, xr.width, xr.height, 1, 1, 21, 0, &xr.texture, NULL) < 0 || !xr.texture)
        return 0;
    if (XR_METHOD(xr.texture, 18, HRESULT, UINT, void **)(xr.texture, 0, &xr.surface) < 0 || !xr.surface)
        return 0;
    if (xr.sampleType && (XR_DEVICE(XR_TARGET, UINT, UINT, int, int, DWORD, int, void **, void *)(
            device, xr.width, xr.height, 21, xr.sampleType, xr.quality, 0, &xr.samples, NULL) < 0 || !xr.samples))
        return 0;
    xr.failed = 0;
    return 1;
}

static void XR_State(void *device, unsigned state, unsigned value)
{
    XR_DEVICE(XR_STATE, unsigned, DWORD)(device, state, value);
}

static void XR_Restore(void **saved)
{
    if (*saved)
        XR_METHOD(*saved, 5, HRESULT)(*saved);
    XR_Drop(saved);
}

static void XR_Replay(void *device, const GfxDrawPrimArgs *args, unsigned count, unsigned channels)
{
    XR_State(device, 168, channels);
    XR_DEVICE(XR_DRAW, int, int, UINT, UINT, UINT, UINT)(device, 4, args->u.buf.baseVertex,
        args->firstVertexFromBase, args->vertexCount, args->u.buf.baseIndex, count);
}

static int XR_HealthCut(const GfxEntity *player, int level, const XrayViewport *view)
{
    const float *matrix = (const float *)&backEnd.viewParms->viewMatrix;
    const float *projection = (const float *)&backEnd.viewParms->projectionMatrix;
    float y = 0, w = 0;
    for (int i = 0; i < 4; ++i) {
        float c = matrix[12+i] + level * 2.5f * matrix[8+i];
        for (int j = 0; j < 3; ++j)
            c += player->origin[j] * matrix[j*4+i];
        y += c * projection[i*4+1];
        w += c * projection[i*4+3];
    }
    float t = w > 0 ? (1 - y / w) * .5f : 1;
    return view->y + (int)ceilf(fminf(1, fmaxf(0, t)) * view->h);
}

void R_Cod2xXrayIndexed(void *device, const GfxDrawPrimArgs *args, unsigned count)
{
    const GfxEntity *player = backEnd.currentEntity;
    if (!drawing || !player || !(player->renderFxFlags & COD2X_XRAY_TAG) || !backEnd.viewParms)
        return;
    void *target = NULL, *depth = NULL, *saved = NULL;
    D3DSURFACE_DESC d;
    XrayViewport view;
    if (XR_DEVICE(XR_CURRENT, DWORD, void **)(device, 0, &target) < 0 || !target ||
        XR_DEVICE(XR_DEPTH, void **)(device, &depth) < 0 || !depth ||
        XR_METHOD(target, 12, HRESULT, D3DSURFACE_DESC *)(target, &d) < 0 || !d.Width || !d.Height ||
        XR_DEVICE(XR_GET_VIEW, XrayViewport *)(device, &view) < 0 || !XR_Prepare(device, &d) ||
        XR_DEVICE(XR_SAVE, int, void **)(device, 1, &saved) < 0 || !saved)
        goto done;
    if (XR_DEVICE(XR_BIND, DWORD, void *)(device, 0, xr.samples ? xr.samples : xr.surface) < 0)
        goto done;
    if (!xr.drawn && XR_DEVICE(XR_CLEAR, DWORD, void *, DWORD, DWORD, float, DWORD)(
            device, 0, NULL, 1, 0, 1.f, 0) < 0)
        goto restore;
    if (XR_DEVICE(XR_VIEW, XrayViewport *)(device, &view) < 0 ||
        XR_DEVICE(XR_PIXEL, void *)(device, xr.mark) < 0)
        goto restore;
    XR_State(device, 14, 0); /* read-only depth */
    XR_State(device, 52, 0); /* preserve the game's shadow stencil */
    XR_State(device, 15, 0);
    XR_State(device, 27, 0);
    XR_State(device, 174, 0);
    XR_State(device, 7, 1);
    XR_State(device, 23, 8); /* all player fragments */
    unsigned flags = player->renderFxFlags;
    XR_Replay(device, args, count, ((flags >> 25) & 3) == 2 ? 2 : 1);
    XR_State(device, 23, 4); /* visible fragments */
    float dist2 = 0;
    for (int i = 0; i < 3; ++i) {
        float delta = player->origin[i] - xray.origin[i];
        dist2 += delta * delta;
    }
    float bias = dist2 > 1 ? -xray.nearPlane * xray.threshold / dist2 : 0;
    unsigned bits;
    memcpy(&bits, &bias, sizeof(bits));
    XR_State(device, 195, bits);
    XR_Replay(device, args, count, 4);
    int level = (flags >> 27) & 31;
    if (level && xray.health) {
        XrayClip clip = {view.x, XR_HealthCut(player, level, &view), view.x + view.w, view.y + view.h};
        if (clip.top < clip.bottom && XR_DEVICE(XR_SCISSOR, XrayClip *)(device, &clip) >= 0) {
            XR_State(device, 174, 1);
            XR_State(device, 23, 8);
            XR_Replay(device, args, count, 8);
        }
    }
    xr.drawn = 1;
restore:
    XR_DEVICE(XR_BIND, DWORD, void *)(device, 0, target);
done:
    XR_Restore(&saved);
    XR_Drop(&depth);
    XR_Drop(&target);
}

static void XR_Composite(void)
{
    if (!xr.drawn)
        return;
    xr.drawn = 0;
    void *device = xr.device, *saved = NULL;
    if (xr.samples && XR_DEVICE(XR_RESOLVE, void *, void *, void *, void *, int)(
            device, xr.samples, NULL, xr.surface, NULL, 0) < 0)
        return;
    if (XR_DEVICE(XR_SAVE, int, void **)(device, 1, &saved) < 0 || !saved)
        return;
    float w = xr.width, h = xr.height;
    float constants[6][4] = {
        {xray.outline/w, xray.outline/h, 4*xray.outline/w, 4*xray.outline/h},
        {0}, {0}, {0},
        {w, h, xray.fadeRadius > 0 ? 1/xray.fadeRadius : 0, xray.fadeRadius > 0 ? xray.fadeAlpha : 1},
        {xray.mode, xray.glow, xray.core, xray.visible ? 0 : 1}
    };
    memcpy(constants[1], xray.color[1], sizeof(constants[1]));
    memcpy(constants[2], xray.color[2], sizeof(constants[2]));
    if (xray.health)
        memcpy(constants[3], xray.healthColor, sizeof(constants[3]));
    XrayViewport full = {0, 0, xr.width, xr.height, 0, 1};
    XrayVertex quad[4] = {{-.5f,-.5f,0,1,0,0}, {w-.5f,-.5f,0,1,1,0},
                          {-.5f,h-.5f,0,1,0,1}, {w-.5f,h-.5f,0,1,1,1}};
    if (XR_DEVICE(XR_VIEW, XrayViewport *)(device, &full) < 0 ||
        XR_DEVICE(XR_VERTEX, void *)(device, NULL) < 0 ||
        XR_DEVICE(XR_FVF, DWORD)(device, 0x104) < 0 ||
        XR_DEVICE(XR_PIXEL, void *)(device, xr.compose) < 0 ||
        XR_DEVICE(XR_CONSTANT, UINT, const float *, UINT)(device, 0, &constants[0][0], 6) < 0 ||
        XR_DEVICE(XR_SAMPLE, DWORD, void *)(device, 0, xr.texture) < 0)
        goto done;
    for (unsigned setting = 1; setting <= 6; ++setting)
        XR_DEVICE(XR_FILTER, DWORD, unsigned, DWORD)(device, 0, setting, setting <= 3 ? 3 : setting == 4 ? 0 : 2);
    XR_State(device, 7, 0); XR_State(device, 14, 0); XR_State(device, 15, 0);
    XR_State(device, 22, 1); XR_State(device, 52, 0); XR_State(device, 174, 0);
    XR_State(device, 168, 7); XR_State(device, 27, 1); XR_State(device, 171, 1);
    XR_State(device, 19, 2); XR_State(device, 20, 6);
    XR_DEVICE(XR_QUAD, int, UINT, const void *, UINT)(device, 5, 2, quad, sizeof(quad[0]));
done:
    XR_Restore(&saved);
}

#undef XR_DEVICE
#undef XR_METHOD
