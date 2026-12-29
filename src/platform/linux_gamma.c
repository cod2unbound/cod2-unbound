/* Apply the game's 256-entry display ramp to the completed D3D9 frame.
 * SDL owns fullscreen. Neither windowed DXVK nor Wayland needs to alter
 * the desktop's color settings, and engine screenshots stay uncorrected. */
#include "platform/linux_dxvk.h"
#include "platform/linux_gamma.h"
#include <string.h>

extern HRESULT Win_D3D9_CompileShader(const char *, int, const char *, const char *, const char *,
                                     void **, void **);

static IDirect3DPixelShader9 *shader;
static IDirect3DTexture9 *picture, *lookup;
static D3DSURFACE_DESC size;
static uint32_t ramp[256];
static int enabled, dirty;

void LinuxGamma_SetRamp(const unsigned short *entries)
{
    enabled = 0;
    for (unsigned i = 0; i < 256; ++i) {
        unsigned gray = (entries[i] + 128u) / 257u;
        ramp[i] = 0xff000000u | gray * 0x010101u;
        enabled |= gray != i;
    }
    dirty = 1;
}

void LinuxGamma_Release(void)
{
    if (picture) IDirect3DTexture9_Release(picture);
    if (lookup) IDirect3DTexture9_Release(lookup);
    if (shader) IDirect3DPixelShader9_Release(shader);
    picture = lookup = NULL;
    shader = NULL;
    dirty = 1;
}

static int Prepare(IDirect3DDevice9 *device, const D3DSURFACE_DESC *desc)
{
    static const char source[] =
        "sampler2D image : register(s0); sampler2D ramp : register(s1);"
        "float4 main(float2 uv : TEXCOORD0) : COLOR0 {"
        "  float4 c = tex2D(image, uv);"
        "  float3 u = (c.rgb * 255.0 + 0.5) / 256.0;"
        "  return float4(tex2D(ramp, float2(u.r, 0.5)).r,"
        "                tex2D(ramp, float2(u.g, 0.5)).r,"
        "                tex2D(ramp, float2(u.b, 0.5)).r, c.a);"
        "}";
    if (!shader) {
        void *code = NULL;
        if (FAILED(Win_D3D9_CompileShader(source, sizeof(source) - 1, "brightness", "main",
                                          "ps_2_0", &code, NULL)))
            return 0;
        const void *const *methods = *(const void *const **)code;
        void *bytes = ((void *(*)(void *))methods[3])(code);
        HRESULT hr = IDirect3DDevice9_CreatePixelShader(device, bytes, &shader);
        ((uint32_t (*)(void *))methods[2])(code);
        if (FAILED(hr)) return 0;
    }
    if (!lookup && FAILED(IDirect3DDevice9_CreateTexture(device, 256, 1, 1, D3DUSAGE_DYNAMIC,
            D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &lookup, NULL)))
        return 0;
    if (dirty) {
        D3DLOCKED_RECT lock;
        if (FAILED(IDirect3DTexture9_LockRect(lookup, 0, &lock, NULL, D3DLOCK_DISCARD)))
            return 0;
        memcpy(lock.pBits, ramp, sizeof(ramp));
        if (FAILED(IDirect3DTexture9_UnlockRect(lookup, 0))) return 0;
        dirty = 0;
    }
    if (picture && (size.Width != desc->Width || size.Height != desc->Height || size.Format != desc->Format)) {
        IDirect3DTexture9_Release(picture);
        picture = NULL;
    }
    if (!picture && FAILED(IDirect3DDevice9_CreateTexture(device, desc->Width, desc->Height, 1,
            D3DUSAGE_RENDERTARGET, desc->Format, D3DPOOL_DEFAULT, &picture, NULL)))
        return 0;
    size = *desc;
    return 1;
}

static HRESULT Draw(IDirect3DDevice9 *device)
{
    static const struct { D3DRENDERSTATETYPE state; DWORD value; } states[] = {
        { D3DRS_ZENABLE, D3DZB_FALSE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE },
        { D3DRS_ALPHABLENDENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE },
        { D3DRS_SCISSORTESTENABLE, FALSE }, { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE },
        { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_COLORWRITEENABLE, 15 }, { D3DRS_SRGBWRITEENABLE, FALSE },
        { D3DRS_MULTISAMPLEMASK, 0xffffffffu }
    };
    float right = size.Width - 0.5f, bottom = size.Height - 0.5f;
    const float quad[4][6] = {
        { -0.5f, -0.5f, 0, 1, 0, 0 }, { right, -0.5f, 0, 1, 1, 0 },
        { -0.5f, bottom, 0, 1, 0, 1 }, { right, bottom, 0, 1, 1, 1 }
    };
    D3DVIEWPORT9 full = { 0, 0, size.Width, size.Height, 0, 1 };
    for (unsigned i = 0; i < sizeof(states) / sizeof(*states); ++i)
        IDirect3DDevice9_SetRenderState(device, states[i].state, states[i].value);
    IDirect3DDevice9_SetViewport(device, &full);
    for (unsigned i = 0; i < 2; ++i) {
        IDirect3DDevice9_SetSamplerState(device, i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        IDirect3DDevice9_SetSamplerState(device, i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        IDirect3DDevice9_SetSamplerState(device, i, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        IDirect3DDevice9_SetSamplerState(device, i, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        IDirect3DDevice9_SetSamplerState(device, i, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        IDirect3DDevice9_SetSamplerState(device, i, D3DSAMP_SRGBTEXTURE, FALSE);
        IDirect3DDevice9_SetTexture(device, i, (IDirect3DBaseTexture9 *)(i ? lookup : picture));
    }
    IDirect3DDevice9_SetTextureStageState(device, 0, D3DTSS_TEXCOORDINDEX, 0);
    IDirect3DDevice9_SetTextureStageState(device, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    IDirect3DDevice9_SetVertexShader(device, NULL);
    IDirect3DDevice9_SetFVF(device, D3DFVF_XYZRHW | D3DFVF_TEX1);
    IDirect3DDevice9_SetPixelShader(device, shader);
    return IDirect3DDevice9_DrawPrimitiveUP(device, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
}

int LinuxGamma_Apply(void *deviceObject)
{
    IDirect3DDevice9 *device = deviceObject;
    IDirect3DSurface9 *target = NULL, *copy = NULL;
    IDirect3DStateBlock9 *saved = NULL;
    D3DSURFACE_DESC desc;
    int ok = 0;
    if (!enabled) return 1;
    if (FAILED(IDirect3DDevice9_GetRenderTarget(device, 0, &target)) ||
        FAILED(IDirect3DSurface9_GetDesc(target, &desc)) || !Prepare(device, &desc) ||
        FAILED(IDirect3DTexture9_GetSurfaceLevel(picture, 0, &copy)) ||
        FAILED(IDirect3DDevice9_StretchRect(device, target, NULL, copy, NULL, D3DTEXF_NONE)) ||
        FAILED(IDirect3DDevice9_CreateStateBlock(device, D3DSBT_ALL, &saved)) ||
        FAILED(IDirect3DDevice9_BeginScene(device)))
        goto done;
    ok = SUCCEEDED(Draw(device));
    if (FAILED(IDirect3DDevice9_EndScene(device))) ok = 0;
    if (FAILED(IDirect3DStateBlock9_Apply(saved))) ok = 0;
done:
    if (saved) IDirect3DStateBlock9_Release(saved);
    if (copy) IDirect3DSurface9_Release(copy);
    if (target) IDirect3DSurface9_Release(target);
    return ok;
}
