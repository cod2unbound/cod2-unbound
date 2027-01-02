#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <SDL2/SDL.h>
#include <d3d9.h>

extern "C" {
void Win_D3D9_PresentParameters(const int *words, void *window, void *out);
int Win_D3D9_ReadBackBuffer(void *device, int width, int height, unsigned char *rgba);

// Standalone shaders must not need the game's material include service.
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
    std::fprintf(stderr, "%s:%d failed %s\n", __FILE__, __LINE__, #expr); return false; \
} } while (0)
#define D3D(call) do { HRESULT hr = (call); if (FAILED(hr)) { \
    std::fprintf(stderr, "%s returned %#x\n", #call, unsigned(hr)); return false; \
} } while (0)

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
