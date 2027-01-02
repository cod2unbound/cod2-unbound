/* Exercise the overlay with a recording D3D9 device. No desktop or graphics
   device is needed. The device starts with a live colour and depth surface. */
#include "PC/gfx_d3d/r_cod2x_xray.c"
#include <assert.h>
#include <stdio.h>

r_backEndGlobals_t backEnd;
static void *methods[120], *surfaceMethods[24], *blockMethods[6], *blobMethods[5];
static void **device = methods, **frame = surfaceMethods, **depth = surfaceMethods;
static void **texture = surfaceMethods, **mask = surfaceMethods, **program = surfaceMethods;
static void **block = blockMethods, **blob = blobMethods;
static void *mock_bound = &frame;
static int refs, applied, captures, clears, draws, writes, composites, reject, rejectProgram, compiles;
static void *boundDepth = &depth;
static int passes, failPass, halfTargets;
static unsigned channel, mock_channels[16];
static unsigned drop(void *obj) { assert(obj && refs > 0); --refs; return 0; }
static void retain(void **out, void *obj) { *out = obj; ++refs; }
static HRESULT mock_current(void *dev, DWORD slot, void **out)
{
    assert(dev == &device && !slot && mock_bound == &frame);
    retain(out, mock_bound);
    return 0;
}
static HRESULT getDepth(void *dev, void **out) { retain(out, &depth); return 0; }
static HRESULT setDepth(void *dev, void *obj)
{
    assert(!obj || obj == &depth);
    boundDepth = obj;
    return 0;
}
static HRESULT viewport(void *dev, XrayViewport *v)
{
    *v = (XrayViewport){0,0,800,600,0,1};
    return 0;
}
static HRESULT desc(void *obj, D3DSURFACE_DESC *d)
{
    memset(d, 0, sizeof(*d)); d->Width = 800; d->Height = 600;
    return 0;
}
static HRESULT setTarget(void *dev, DWORD slot, void *obj)
{
    assert(!slot && (obj == &mask || obj == &frame));
    mock_bound = obj;
    return 0;
}
static HRESULT clear(void *dev, DWORD count, void *r, DWORD flags, DWORD color, float z, DWORD stencil)
{
    assert(mock_bound == &mask && flags == 1 && color == 0);
    ++clears;
    return reject ? -1 : 0;
}
static HRESULT state(void *dev, unsigned id, DWORD value)
{
    if (id == 14 || id == 52)
        writes += value != 0;
    if (id == 168)
        channel = value;
    return 0;
}
static HRESULT save(void *dev, int type, void **out)
{
    assert(type == 1);
    retain(out, &block);
    ++captures;
    return 0;
}
static HRESULT apply(void *obj)
{
    assert(obj == &block && mock_bound == &frame && boundDepth == &depth);
    ++applied;
    return 0;
}
static HRESULT createTexture(void *dev, UINT w, UINT h, UINT levels, DWORD usage, int format, int pool,
                             void **out, void *share)
{
    assert(levels == 1 && usage == 1 && format == 21);
    if (w == 400 && h == 300) ++halfTargets;
    else assert(w == 800 && h == 600);
    retain(out, &texture);
    return 0;
}
static HRESULT getSurface(void *obj, UINT index, void **out)
{
    assert(obj == &texture && !index);
    retain(out, &mask);
    return 0;
}
static void *mock_code(void *obj) { return &blob; }
HRESULT Win_D3D9_CompileShader(const char *source, int len, const char *name, const char *entry,
                              const char *profile, void **out, void **errors)
{
    ++compiles;
    if (rejectProgram) return -1;
    assert(len && !strcmp(profile, "ps_3_0"));
    retain(out, &blob);
    return 0;
}
static HRESULT shader(void *dev, const void *bytes, void **out)
{
    assert(bytes == &blob);
    retain(out, &program);
    return 0;
}
static HRESULT draw(void *dev, int type, int base, UINT first, UINT vertices, UINT index, UINT count)
{
    assert(mock_bound == &mask && type == 4 && base == -3 && first == 4 && vertices == 24 && index == 8 && count == 5);
    assert(draws < 16);
    mock_channels[draws++] = channel;
    return 0;
}
static HRESULT quad(void *dev, int type, UINT count, const void *vertices, UINT stride)
{
    const XrayVertex *v = vertices;
    assert(type == 5 && count == 2 && stride == sizeof(XrayVertex));
    if (mock_bound == &mask) {
        assert(!boundDepth && channel == 15 && v[3].x == 399.5f && v[3].y == 299.5f);
        return ++passes == failPass ? -1 : 0;
    }
    assert(boundDepth == &depth && channel == 7 && v[3].x == 799.5f && v[3].y == 599.5f);
    ++composites;
    return 0;
}
static HRESULT setObject(void *dev, void *obj) { return 0; }
static HRESULT setTexture(void *dev, DWORD s, void *obj) { return 0; }
static HRESULT filter(void *dev, DWORD s, unsigned key, DWORD value) { return 0; }
static HRESULT fvf(void *dev, DWORD format) { return 0; }
static HRESULT scissor(void *dev, XrayClip *clip) { return 0; }
static HRESULT constants(void *dev, UINT index, const float *values, UINT count)
{
    assert(!index);
    if (count == 6) {
        assert(values[20] == 4 && values[23] == 1);
        assert(values[16] == 640 && values[17] == 480);
    } else assert(count == 1);
    return 0;
}

int main(void)
{
    methods[XR_SET_DEPTH] = setDepth;
    methods[XR_CURRENT] = mock_current; methods[XR_DEPTH] = getDepth;
    methods[XR_GET_VIEW] = methods[XR_VIEW] = viewport;
    methods[XR_BIND] = setTarget; methods[XR_CLEAR] = clear;
    methods[XR_STATE] = state; methods[XR_SAVE] = save;
    methods[XR_TEXTURE] = createTexture; methods[XR_SHADER] = shader;
    methods[XR_DRAW] = draw; methods[XR_QUAD] = quad;
    methods[XR_PIXEL] = methods[XR_VERTEX] = setObject;
    methods[XR_SAMPLE] = setTexture; methods[XR_FILTER] = filter;
    methods[XR_FVF] = fvf; methods[XR_CONSTANT] = constants; methods[XR_SCISSOR] = scissor;
    surfaceMethods[2] = blockMethods[2] = blobMethods[2] = drop;
    surfaceMethods[12] = desc; surfaceMethods[18] = getSurface;
    blockMethods[5] = apply; blobMethods[3] = mock_code;
    static GfxViewParms view;
    static GfxEntity player;
    backEnd.viewParms = &view; backEnd.currentEntity = &player;
    GfxDrawPrimArgs args = {4,24,5,{.buf={-3,8}}};
    Cod2xXraySettings settings = {.mode=4, .health=1, .outline=1.5f};
    R_Cod2xXraySettings(&settings);
    R_Cod2xXrayBegin(NULL, 0, 6, 1);
    R_Cod2xXrayIndexed(&device, &args, 5);
    assert(!refs && !draws);
    player.renderFxFlags = COD2X_XRAY_TAG | (1 << COD2X_XRAY_TEAM_SHIFT);
    rejectProgram = 1;
    R_Cod2xXrayIndexed(&device, &args, 5);
    R_Cod2xXrayIndexed(&device, &args, 5);
    assert(!refs && !draws && compiles == 1);
    R_Cod2xXrayRelease();
    rejectProgram = 0; reject = 1;
    R_Cod2xXrayBegin(NULL, 0, 6, 1);
    R_Cod2xXrayIndexed(&device, &args, 5);
    assert(mock_bound == &frame && applied == 1 && !draws);
    reject = 0;
    R_Cod2xXrayIndexed(&device, &args, 5);
    player.renderFxFlags = COD2X_XRAY_TAG | (2 << COD2X_XRAY_TEAM_SHIFT);
    R_Cod2xXrayIndexed(&device, &args, 5);
    R_Cod2xXrayEnd();
    assert(draws == 4 && mock_channels[0] == 1 && mock_channels[1] == 4 && mock_channels[2] == 2 && mock_channels[3] == 4);
    assert(clears == 2 && composites == 1 && !writes && captures == applied);
    assert(halfTargets == 3 && passes == 7);
    failPass = passes + 3;
    R_Cod2xXrayBegin(NULL, 0, 6, 1);
    R_Cod2xXrayIndexed(&device, &args, 5);
    R_Cod2xXrayEnd();
    assert(passes == failPass && composites == 1 && captures == applied);
    assert(mock_bound == &frame && boundDepth == &depth);
    R_Cod2xXrayBegin(NULL, 0, 6, 1);
    R_Cod2xXrayIndexed(&device, &args, 5);
    R_Cod2xXrayEnd();
    assert(halfTargets == 3 && passes == failPass + 7 && composites == 2 && captures == applied);
    R_Cod2xXrayRelease();
    assert(!refs);
    puts("PASS D3D9 spectator mask, replay, state restoration, errors and release");
}
