// Presentation gamma on a real SDL + DXVK device. No assets, config or monitor ramps.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <SDL2/SDL.h>
#include <d3d9.h>

extern "C" {
#include "platform/linux_gamma.h"
void Win_D3D9_PresentParameters(const int *words, void *window, void *out);
int Win_D3D9_ReadBackBuffer(void *device, int width, int height, unsigned char *rgba);

// The standalone gamma shader must not need the game's material include service.
int32_t IncludeClass_Open(const void *, int, const char *, const void *, const void **, void *)
{
    return -1;
}
}

template<class T> struct Ref {
    T *ptr = nullptr;
    T *operator->() const { return ptr; }
    ~Ref() { if (ptr) ptr->Release(); }
};

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "gamma.cpp:%d failed %s\n", __LINE__, #expr); return false; \
} } while (0)
#define D3D(call) do { HRESULT hr = (call); if (FAILED(hr)) { \
    std::fprintf(stderr, "%s returned %#x\n", #call, unsigned(hr)); return false; \
} } while (0)

// Every row covers all 256 codes in each channel. Different permutations detect
// channel swaps, a flipped scene and even a single misaligned texture sample.
static unsigned sample(unsigned x, unsigned y, unsigned channel)
{
    const unsigned step[] = {1, 17, 131};
    return (x * step[channel] + y * 7 + channel * 43) & 255;
}

static bool checkPixels(IDirect3DDevice9 *device, unsigned w, unsigned h, const unsigned short *ramp)
{
    std::vector<unsigned char> rgba(w * h * 4);
    CHECK(Win_D3D9_ReadBackBuffer(device, w, h, rgba.data()) == 1);
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x)
            for (unsigned c = 0; c < 3; ++c) {
                unsigned value = sample(x, y, c);
                unsigned expected = ramp ? (ramp[value] + 128u) / 257u : value;
                unsigned got = rgba[(y * w + x) * 4 + c];
                if (got != expected) {
                    std::fprintf(stderr, "%s (%u,%u) %c input %u expected %u got %u\n",
                                 ramp ? "post" : "pre", x, y, "RGB"[c], value, expected, got);
                    return false;
                }
            }
    return true;
}

static bool frame(IDirect3DDevice9 *device, unsigned w, unsigned h, const unsigned short *ramp,
                  const char *name)
{
    SDL_PumpEvents();
    LinuxGamma_SetRamp(ramp);
    Ref<IDirect3DSurface9> back, staging;
    D3D(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back.ptr));
    D3D(device->CreateOffscreenPlainSurface(w, h, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &staging.ptr, nullptr));
    D3DLOCKED_RECT lock = {};
    D3D(staging->LockRect(&lock, nullptr, 0));
    for (unsigned y = 0; y < h; ++y) {
        auto *row = static_cast<unsigned char *>(lock.pBits) + y * lock.Pitch;
        for (unsigned x = 0; x < w; ++x) {
            for (unsigned c = 0; c < 3; ++c)
                row[4 * x + 2 - c] = sample(x, y, c);
            row[4 * x + 3] = 255;
        }
    }
    D3D(staging->UnlockRect());
    D3D(device->UpdateSurface(staging.ptr, nullptr, back.ptr, nullptr));
    CHECK(checkPixels(device, w, h, nullptr));

    // The renderer caches these. A presentation pass that leaks state can
    // corrupt the next frame even when its own output is correct.
    D3DVIEWPORT9 viewport = {3, 5, w - 9, h - 11, 0.25f, 0.75f}, restored = {};
    D3D(device->SetViewport(&viewport));
    D3D(device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE));
    D3D(device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED));
    D3D(device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP));
    D3D(device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE));
    Ref<IDirect3DTexture9> savedTexture;
    Ref<IDirect3DVertexBuffer9> savedStream;
    D3D(device->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &savedTexture.ptr, nullptr));
    D3D(device->SetTexture(0, savedTexture.ptr));
    D3D(device->CreateVertexBuffer(128, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &savedStream.ptr, nullptr));
    D3D(device->SetStreamSource(0, savedStream.ptr, 0, 16));
    CHECK(LinuxGamma_Apply(device) == 1); // Called outside BeginScene, immediately before Present.
    D3D(device->GetViewport(&restored));
    CHECK(std::memcmp(&viewport, &restored, sizeof(viewport)) == 0);
    DWORD value;
    D3D(device->GetRenderState(D3DRS_ALPHABLENDENABLE, &value));
    CHECK(value == TRUE);
    D3D(device->GetRenderState(D3DRS_COLORWRITEENABLE, &value));
    CHECK(value == D3DCOLORWRITEENABLE_RED);
    D3D(device->GetSamplerState(0, D3DSAMP_ADDRESSU, &value));
    CHECK(value == D3DTADDRESS_WRAP);
    D3D(device->GetFVF(&value));
    CHECK(value == (D3DFVF_XYZ | D3DFVF_DIFFUSE));
    for (unsigned i = 0; i < 2; ++i) {
        Ref<IDirect3DBaseTexture9> texture;
        D3D(device->GetTexture(i, &texture.ptr));
        CHECK(texture.ptr == (i == 0 ? savedTexture.ptr : nullptr));
    }
    Ref<IDirect3DVertexBuffer9> stream;
    UINT offset, stride;
    D3D(device->GetStreamSource(0, &stream.ptr, &offset, &stride));
    CHECK(stream.ptr == savedStream.ptr && offset == 0 && stride == 16);
    D3D(device->SetStreamSource(0, nullptr, 0, 0));
    D3D(device->SetTexture(0, nullptr));
    CHECK(checkPixels(device, w, h, ramp));
    D3D(device->Present(nullptr, nullptr, nullptr, nullptr));
    std::printf("PASS %s %ux%u pre/post RGB 0..255 and restored device state\n", name, w, h);
    return true;
}

// R_InitRenderTargets supplies the depth buffer on creation and reset.
static bool bindDepth(IDirect3DDevice9 *device, const D3DPRESENT_PARAMETERS &params)
{
    Ref<IDirect3DSurface9> depth;
    CHECK(device->GetDepthStencilSurface(&depth.ptr) == D3DERR_NOTFOUND);
    D3D(device->CreateDepthStencilSurface(params.BackBufferWidth, params.BackBufferHeight,
        D3DFMT_D24S8, params.MultiSampleType, params.MultiSampleQuality, FALSE, &depth.ptr, nullptr));
    D3D(device->SetDepthStencilSurface(depth.ptr));
    D3D(device->Clear(0, nullptr, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0));
    return true;
}

static bool run(SDL_Window *window)
{
    Ref<IDirect3D9> api;
    api.ptr = Direct3DCreate9(D3D_SDK_VERSION);
    CHECK(api.ptr);
    D3DADAPTER_IDENTIFIER9 adapter = {};
    D3D(api->GetAdapterIdentifier(0, 0, &adapter));
    std::printf("SDL %s, adapter %.512s\n", SDL_GetCurrentVideoDriver(), adapter.Description);
    D3DPRESENT_PARAMETERS params = {};
    int words[14] = {256, 96, D3DFMT_A8R8G8B8, 1, 0, 0, D3DSWAPEFFECT_DISCARD, 0,
                     D3DFMT_D24S8, 0, 0, int(D3DPRESENT_INTERVAL_IMMEDIATE)};
    Win_D3D9_PresentParameters(words, window, &params);
    Ref<IDirect3DDevice9> device;
    D3D(api->CreateDevice(0, D3DDEVTYPE_HAL, params.hDeviceWindow,
                          D3DCREATE_HARDWARE_VERTEXPROCESSING, &params, &device.ptr));
    CHECK(bindDepth(device.ptr, params));
    struct Cleanup { ~Cleanup() { LinuxGamma_Release(); } } cleanup;

    unsigned short dark[256], identity[256], bright[256];
    for (unsigned i = 0; i < 256; ++i) {
        identity[i] = i * 257;
        dark[i] = (i * i * 257u + 127u) / 255u;
        bright[255 - i] = 65535 - dark[i];
    }
    CHECK(frame(device.ptr, 256, 96, dark, "quadratic"));
    CHECK(frame(device.ptr, 256, 96, identity, "identity"));
    CHECK(frame(device.ptr, 256, 96, bright, "changed ramp"));
    LinuxGamma_Release();
    words[0] = 272;
    words[1] = 79;
    Win_D3D9_PresentParameters(words, window, &params);
    D3D(device->Reset(&params));
    CHECK(bindDepth(device.ptr, params));
    return frame(device.ptr, 272, 79, bright, "same ramp after device reset");
}

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    auto *window = SDL_CreateWindow("Presentation gamma", 30, 30, 256, 96,
                                    SDL_WINDOW_VULKAN | SDL_WINDOW_SHOWN);
    if (!window) std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
    bool ok = window && run(window);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return ok ? 0 : 1;
}
