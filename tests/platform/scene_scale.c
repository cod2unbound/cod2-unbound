/* Exercise the Metal scene target's COM calls without a window or a GPU. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define COD2_MAC_D3D9 1
#include "../../src/PC/gfx_d3d/rb_scenetarget.c"

static unsigned writes, refs;
static float bias[16];
static int spatial, copies;
static void *source, *target;

int Dvar_GetInt(const char *name) { return !strcmp(name, "r_metalFX") ? spatial : !strcmp(name, "r_sceneTarget"); }
DWORD MacD3D9_SceneFilter(void) { return 123; }
static HRESULT stretch(void *device, void *from, const void *src, void *to, const void *dst, DWORD filter)
{
    assert(device == source && from == source && to == target);
    assert(!src && !dst && filter == 123);
    return ++copies == 1 ? 0 : -1;
}
static DWORD retain(void *obj) { (void)obj; return ++refs; }
static DWORD release(void *obj) { (void)obj; return --refs; }
static HRESULT sampler(void *device, DWORD index, DWORD state, DWORD bits)
{
    (void)device;
    assert(index < 16 && state == 8);
    memcpy(&bias[index], &bits, sizeof bits);
    ++writes;
    return 0;
}

static void check(int w, int h, float expected)
{
    void *ops[70] = { [1] = retain, [2] = release, [34] = stretch, [69] = sampler };
    void **vt = ops;
    void *back = &ops, *depth = &w, *color = back;
    int width = 1920, height = 1080;
    writes = 0;
    assert(RB_SceneTarget_Create(&vt, &color, &depth, &width, &height, w, h, 0, 1, 0, &vt));
    assert(refs == 1 && writes == 0);
    assert(RB_SceneTarget_Select(1) && !RB_SceneTarget_Select(1));
    assert(width == w && height == h && depth == &w && color == &vt);
    assert(writes == (w == 1920 ? 0 : 16));
    for (int i = 0; i < 16; ++i)
        assert(fabsf(bias[i] - expected) < 0.00001f);
    assert(RB_SceneTarget_Select(0) && !RB_SceneTarget_Select(0));
    assert(width == 1920 && height == 1080 && color == back);
    assert(writes == (w == 1920 ? 0 : 32));
    for (int i = 0; i < 16; ++i)
        assert(bias[i] == 0);
    source = &vt;
    target = back;
    spatial = copies = 0;
    assert(!RB_SceneTarget_Upscale() && copies == 0);
    spatial = 1;
    assert(RB_SceneTarget_Upscale() == (w != 1920));
    assert(!RB_SceneTarget_Upscale()); /* rejected copy falls back to the old draw */
    assert(copies == (w == 1920 ? 0 : 2));
    RB_SceneTarget_Release();
    assert(refs == 0 && depth == &w);
}

int main(void)
{
    check(1920, 1080, 0);
    check(960, 540, -1);
    check(1286, 724, log2f(1286.0f / 1920));
    check(1920, 1080, 0);
    puts("PASS scene mip bias, spatial scaling, fallback and native-size HUD");
}
