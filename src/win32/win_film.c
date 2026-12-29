#if COD2_LINUX_D3D9
#include "platform/linux_dxvk.h"
#else
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#endif
#include <stdint.h>

#include "win_film.h"

extern HRESULT Win_D3D9_CompileShader(const char *source, int length, const char *name, const char *entry,
                                     const char *target, void **shader, void **messages);

static const char filmSource[] =
    "sampler scene : register(s0);\n"
    "float4 grade : register(c0);\n"
    "float4 darkGain : register(c1);\n"
    "float4 gainRange : register(c2);\n"
    "float4 main(float2 uv : TEXCOORD0) : COLOR0\n"
    "{\n"
    "    float4 pixel = tex2D(scene, uv);\n"
    "    float3 rgb = pixel.rgb * grade.x + grade.y;\n"
    "    float grey = dot(rgb, float3(0.299, 0.587, 0.114));\n"
    "    rgb = grey + (rgb - grey) * grade.w;\n"
    "    rgb *= darkGain.rgb + gainRange.rgb * saturate(grey);\n"
    "    return float4(pow(saturate(rgb), grade.z), pixel.a);\n"
    "}\n";

static IDirect3DPixelShader9 *filmShader;
static IDirect3DTexture9 *filmCopy;
static D3DSURFACE_DESC copyFormat;

void Win_D3D9_ReleaseFilm(void)
{
    if (filmCopy) {
        IDirect3DTexture9_Release(filmCopy);
        filmCopy = NULL;
    }
    if (filmShader) {
        IDirect3DPixelShader9_Release(filmShader);
        filmShader = NULL;
    }
}

static HRESULT FilmCreateShader(IDirect3DDevice9 *device)
{
    void *bytecode;
    HRESULT hr = Win_D3D9_CompileShader(filmSource, sizeof(filmSource) - 1, "film color", "main",
                                       "ps_2_0", &bytecode, NULL);
    if (SUCCEEDED(hr)) {
#if COD2_LINUX_D3D9
        /* d3d9_shader_readback.c supplies the first five ID3DBlob methods. */
        const void *const *methods = *(const void *const **)bytecode;
        void *data = ((void *(*)(void *))methods[3])(bytecode);
        hr = IDirect3DDevice9_CreatePixelShader(device, data, &filmShader);
        ((uint32_t (*)(void *))methods[2])(bytecode);
#else
        ID3DBlob *code = bytecode;
        hr = IDirect3DDevice9_CreatePixelShader(device, ID3D10Blob_GetBufferPointer(code), &filmShader);
        ID3D10Blob_Release(code);
#endif
    }
    return hr;
}

static HRESULT FilmCopyScene(IDirect3DDevice9 *device, IDirect3DSurface9 *target, const D3DSURFACE_DESC *format)
{
    IDirect3DSurface9 *copySurface;
    HRESULT hr;
    if (filmCopy && (copyFormat.Width != format->Width || copyFormat.Height != format->Height ||
                     copyFormat.Format != format->Format)) {
        IDirect3DTexture9_Release(filmCopy);
        filmCopy = NULL;
    }
    if (!filmCopy) {
        hr = IDirect3DDevice9_CreateTexture(device, format->Width, format->Height, 1, D3DUSAGE_RENDERTARGET,
                                           format->Format, D3DPOOL_DEFAULT, &filmCopy, NULL);
        if (FAILED(hr))
            return hr;
        copyFormat = *format;
    }
    hr = IDirect3DTexture9_GetSurfaceLevel(filmCopy, 0, &copySurface);
    if (SUCCEEDED(hr)) {
        /* A full-size copy also resolves a multisampled back buffer. */
        hr = IDirect3DDevice9_StretchRect(device, target, NULL, copySurface, NULL, D3DTEXF_NONE);
        IDirect3DSurface9_Release(copySurface);
    }
    return hr;
}

typedef struct {
    float x, y, z, rhw, u, v;
} FilmVertex;

static HRESULT FilmDraw(IDirect3DDevice9 *device, const FilmVertex *vertices, const Cod2xFilmSettings *settings,
                        float saturation)
{
    float constants[3][4] = {
        { settings->contrast, settings->brightness + 0.5f - 0.5f * settings->contrast,
          1.0f / (settings->gamma < 0.5f ? 0.5f : settings->gamma), saturation },
        { 0 },
        { 0 }
    };
    for (int channel = 0; channel < 3; ++channel) {
        constants[1][channel] = settings->color[channel] * settings->darkTint[channel];
        constants[2][channel] = settings->color[channel] * (settings->lightTint[channel] - settings->darkTint[channel]);
    }
    HRESULT hr = IDirect3DDevice9_SetPixelShaderConstantF(device, 0, constants[0], 3);
    if (FAILED(hr))
        return hr;
    return IDirect3DDevice9_DrawPrimitiveUP(device, D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(*vertices));
}

static HRESULT FilmDrawScene(IDirect3DDevice9 *device, const FilmVertex *vertices,
                             const Cod2xFilmSettings *settings, const D3DSURFACE_DESC *format)
{
    static const struct { D3DRENDERSTATETYPE state; DWORD value; } renderStates[] = {
        { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE },
        { D3DRS_ALPHABLENDENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE },
        { D3DRS_STENCILENABLE, FALSE }, { D3DRS_SCISSORTESTENABLE, FALSE },
        { D3DRS_CLIPPLANEENABLE, 0 }, { D3DRS_CULLMODE, D3DCULL_NONE },
        { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_COLORWRITEENABLE, 0xf },
        { D3DRS_SRGBWRITEENABLE, FALSE }, { D3DRS_DEPTHBIAS, 0 },
        { D3DRS_SLOPESCALEDEPTHBIAS, 0 }, { D3DRS_MULTISAMPLEMASK, 0xffffffffu }
    };
    IDirect3DSurface9 *depth;
    const D3DVIEWPORT9 full = { 0, 0, format->Width, format->Height, 0.0f, 1.0f };
    BOOL separateSky = settings->skySaturation != settings->saturation &&
                       SUCCEEDED(IDirect3DDevice9_GetDepthStencilSurface(device, &depth));
    if (separateSky)
        IDirect3DSurface9_Release(depth);

    for (size_t i = 0; i < sizeof(renderStates) / sizeof(*renderStates); ++i)
        IDirect3DDevice9_SetRenderState(device, renderStates[i].state, renderStates[i].value);
    IDirect3DDevice9_SetRenderState(device, D3DRS_ZENABLE, separateSky ? D3DZB_TRUE : D3DZB_FALSE);
    IDirect3DDevice9_SetViewport(device, &full);
    IDirect3DDevice9_SetSamplerState(device, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice9_SetSamplerState(device, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    IDirect3DDevice9_SetSamplerState(device, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    IDirect3DDevice9_SetSamplerState(device, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    IDirect3DDevice9_SetSamplerState(device, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    IDirect3DDevice9_SetSamplerState(device, 0, D3DSAMP_SRGBTEXTURE, FALSE);
    IDirect3DDevice9_SetTexture(device, 0, (IDirect3DBaseTexture9 *)filmCopy);
    IDirect3DDevice9_SetTextureStageState(device, 0, D3DTSS_TEXCOORDINDEX, 0);
    IDirect3DDevice9_SetTextureStageState(device, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    IDirect3DDevice9_SetVertexShader(device, NULL);
    IDirect3DDevice9_SetFVF(device, D3DFVF_XYZRHW | D3DFVF_TEX1);
    IDirect3DDevice9_SetPixelShader(device, filmShader);

    if (separateSky) {
        /* The far plane passes only where no world depth was written. */
        IDirect3DDevice9_SetRenderState(device, D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        HRESULT hr = FilmDraw(device, vertices, settings, settings->skySaturation);
        if (FAILED(hr))
            return hr;
        IDirect3DDevice9_SetRenderState(device, D3DRS_ZFUNC, D3DCMP_GREATER);
    }
    return FilmDraw(device, vertices, settings, settings->saturation);
}

const char *Win_D3D9_ApplyFilm(void *devicePtr, const Cod2xFilmPass *pass)
{
    IDirect3DDevice9 *device = devicePtr;
    IDirect3DSurface9 *target;
    D3DSURFACE_DESC format;
    IDirect3DStateBlock9 *saved;
    HRESULT hr = IDirect3DDevice9_GetRenderTarget(device, 0, &target);
    if (FAILED(hr))
        return "the scene target is unavailable";
    hr = IDirect3DSurface9_GetDesc(target, &format);
    if (FAILED(hr)) {
        IDirect3DSurface9_Release(target);
        return "the scene target format is unavailable";
    }

    int64_t left = pass->x < 0 ? 0 : pass->x, top = pass->y < 0 ? 0 : pass->y;
    int64_t right = (int64_t)pass->x + pass->width, bottom = (int64_t)pass->y + pass->height;
    if (right > format.Width)
        right = format.Width;
    if (bottom > format.Height)
        bottom = format.Height;
    if (right <= left || bottom <= top) {
        IDirect3DSurface9_Release(target);
        return NULL;
    }
    hr = FilmCopyScene(device, target, &format);
    IDirect3DSurface9_Release(target);
    if (FAILED(hr))
        return "the picture could not be copied";
    if (!filmShader && FAILED(FilmCreateShader(device)))
        return "the film shader could not be created";

    /* Pretransformed Direct3D vertices put the pixel center at integer coordinates. */
    float x0 = left - 0.5f, x1 = right - 0.5f, y0 = top - 0.5f, y1 = bottom - 0.5f;
    float u0 = (float)left / format.Width, u1 = (float)right / format.Width;
    float v0 = (float)top / format.Height, v1 = (float)bottom / format.Height;
    const FilmVertex vertices[] = {
        { x0, y0, 1.0f, 1.0f, u0, v0 }, { x1, y0, 1.0f, 1.0f, u1, v0 },
        { x0, y1, 1.0f, 1.0f, u0, v1 }, { x1, y1, 1.0f, 1.0f, u1, v1 }
    };
    if (FAILED(IDirect3DDevice9_CreateStateBlock(device, D3DSBT_ALL, &saved)))
        return "the renderer state could not be saved";
    hr = FilmDrawScene(device, vertices, &pass->settings, &format);
    /* Restore shader constants, textures and streams as well as blend, depth and viewport state. */
    HRESULT restore = IDirect3DStateBlock9_Apply(saved);
    IDirect3DStateBlock9_Release(saved);
    if (FAILED(restore))
        return "the renderer state could not be restored";
    return FAILED(hr) ? "the color pass could not be drawn" : NULL;
}
