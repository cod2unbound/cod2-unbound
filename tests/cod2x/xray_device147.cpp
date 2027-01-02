// Compare the two sides of one quad against a depth buffer that covers its left side.
// A visible edge must disappear completely, even on a partially covered MSAA pixel.
#include "../linux/d3d9_fixture.hpp"
extern "C" void TestXrayOverlay(void *, int, int, int);
extern "C" void R_Cod2xXrayRelease();

static bool probe(IDirect3DDevice9 *device, int samples)
{
    struct Vertex { float x, y, z, w; unsigned color; };
    const Vertex quad[] = {{64, 16, .5f, 1, ~0u}, {192, 16, .5f, 1, ~0u},
                           {64, 80, .5f, 1, ~0u}, {192, 80, .5f, 1, ~0u}};
    const unsigned short items[] = {0, 1, 2, 2, 1, 3};
    Ref<IDirect3DVertexBuffer9> vertices;
    Ref<IDirect3DIndexBuffer9> indices;
    const unsigned fvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;
    D3D(device->CreateVertexBuffer(sizeof(quad), D3DUSAGE_WRITEONLY, fvf, D3DPOOL_DEFAULT, &vertices.ptr, nullptr));
    D3D(device->CreateIndexBuffer(sizeof(items), D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &indices.ptr, nullptr));
    void *p = nullptr;
    D3D(indices->Lock(0, 0, &p, 0));
    std::memcpy(p, items, sizeof(items));
    D3D(indices->Unlock());
    D3D(vertices->Lock(0, 0, &p, 0));
    std::memcpy(p, quad, sizeof(quad));
    D3D(vertices->Unlock());
    D3D(device->SetIndices(indices.ptr));
    D3D(device->SetFVF(fvf));
    D3D(device->SetStreamSource(0, vertices.ptr, 0, sizeof(Vertex)));
    D3D(device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE));
    D3D(device->SetRenderState(D3DRS_LIGHTING, FALSE));
    D3D(device->SetRenderState(D3DRS_ZENABLE, TRUE));
    D3D(device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE));
    struct Cleanup { ~Cleanup() { R_Cod2xXrayRelease(); } } cleanup;
    for (int team : {1, 2}) for (int mode : {0, 2, 3, 4}) for (int show : {0, 1}) {
        D3D(device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff000000, 1, 0));
        // Six half-size blur passes can carry light 24 pixels past the wall.
        // Leave an additional margin for reduction and bilinear upsampling.
        D3DRECT wall = {0, 0, 108, 96};
        D3D(device->Clear(1, &wall, D3DCLEAR_ZBUFFER, 0, .2f, 0));
        D3D(device->BeginScene());
        TestXrayOverlay(device, mode, show, team);
        D3D(device->EndScene());
        DWORD writes = 0;
        D3D(device->GetRenderState(D3DRS_ZWRITEENABLE, &writes));
        CHECK(writes);
        std::vector<unsigned char> data(256 * 96 * 4);
        CHECK(Win_D3D9_ReadBackBuffer(device, 256, 96, data.data()) == 1);
        auto pixel = [&](int x, int y, int c) { return data[(256 * y + x) * 4 + c]; };
        int covered = 0, clear = 0;
        for (int y = 0; y < 96; ++y) for (int x = 0; x < 256; ++x) {
            CHECK(pixel(x, y, 2 - team) <= 10 && pixel(x, y, 2) <= 10);
            // Leave room for the halo at the edge of the wall.
            if (pixel(x, y, team - 1) <= 10) continue;
            if (x < 96) ++covered;
            if (x > 141) ++clear;
        }
        std::printf("MSAA %d team %d mode %d visible %d covered %d clear %d\n",
                    samples, team, mode, show, covered, clear);
        CHECK((covered > 0) == (mode != 0));
        CHECK((clear > 0) == (mode != 0 && show));
        if (mode == 4) {
            // The halo decays outside the model. The wall under it keeps its colour.
            int nearEdge = pixel(60, 40, team - 1), mid = pixel(56, 40, team - 1);
            int farEdge = pixel(52, 40, team - 1), inside = pixel(80, 40, team - 1);
            std::printf("Halo %d %d %d, interior %d\n", nearEdge, mid, farEdge, inside);
            CHECK(!inside && nearEdge > mid && mid > farEdge && farEdge > 0);
            CHECK(!pixel(66, 40, team - 1));
            if (!show) {
                // With no cover, even resolved edge pixels must be completely dark.
                D3D(device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff000000, 1, 0));
                D3D(device->BeginScene());
                TestXrayOverlay(device, mode, show, team);
                D3D(device->EndScene());
                CHECK(Win_D3D9_ReadBackBuffer(device, 256, 96, data.data()) == 1);
                for (int y = 0; y < 96; ++y) for (int x = 0; x < 256; ++x)
                    CHECK(!pixel(x, y, team - 1));
            }
        }
        if (mode == 2) {
            CHECK(pixel(80, 40, team - 1) > 230);
            CHECK((pixel(165, 40, team - 1) > 230) == !!show);
        }
    }
    return true;
}

static bool run(SDL_Window *window, D3DMULTISAMPLE_TYPE samples)
{
    Ref<IDirect3D9> api;
    api.ptr = Direct3DCreate9(D3D_SDK_VERSION);
    CHECK(api.ptr);
    if (samples != D3DMULTISAMPLE_NONE) {
        for (auto format : {D3DFMT_A8R8G8B8, D3DFMT_D24S8}) {
            if (api->CheckDeviceMultiSampleType(0, D3DDEVTYPE_HAL, format, TRUE, samples, nullptr) == D3DERR_NOTAVAILABLE) {
                std::puts("SKIP 4x MSAA unavailable on this device");
                return true;
            }
        }
    }
    D3DPRESENT_PARAMETERS params = {};
    int words[14] = {256, 96, D3DFMT_A8R8G8B8, 1, 0, 0, D3DSWAPEFFECT_DISCARD, 0,
                     D3DFMT_D24S8, 0, 0, int(D3DPRESENT_INTERVAL_IMMEDIATE)};
    Win_D3D9_PresentParameters(words, window, &params);
    params.MultiSampleType = samples;
    Ref<IDirect3DDevice9> device;
    D3D(api->CreateDevice(0, D3DDEVTYPE_HAL, params.hDeviceWindow,
                          D3DCREATE_HARDWARE_VERTEXPROCESSING, &params, &device.ptr));
    CHECK(bindDepth(device.ptr, params));
    return probe(device.ptr, samples);
}

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return 1;
    auto *window = SDL_CreateWindow("Spectator overlay", 30, 30, 256, 96, SDL_WINDOW_VULKAN | SDL_WINDOW_SHOWN);
    bool ok = window && run(window, D3DMULTISAMPLE_NONE) && run(window, D3DMULTISAMPLE_4_SAMPLES);
    if (!ok) std::fprintf(stderr, "Spectator overlay failed. %s\n", SDL_GetError());
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return ok ? 0 : 1;
}
