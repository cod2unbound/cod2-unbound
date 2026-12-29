/* Capture bytes at the D3D9 vertex-buffer boundary. The tessellator, upload
 * dispatch, per-vertex flags and ARGB converter all come from the client. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common_types.h"
#include "PC/gfx_d3d/r_log.h"

#if !defined(__linux__) || !COD2_LINUX_D3D9 || !COD2_WIN32_D3D9 || COD2_WINDOWS_NATIVE
#error Use the Linux client compile database
#endif

extern void RB_BeginSurface(const Material *, MaterialTechniqueType, int);
extern void RB_MarkNativeVertexColors(int, int);
extern void RB_SetVertexData(unsigned int, const void *, int, int);
extern void RB_TessXModelSkinned(const surfaceType_t *);

DxGlobals dx;
DxState dxState;
GfxBackEndData *backEndData;
int alwaysfails;
static r_index_t indices[1];
static materialCommands_t batch = { .indices = indices };
void *imp_tess = &batch;
static dvar_t renderer;
dvar_t *r_rendererInUse = &renderer;

int R_LogEnabled(void) { return 0; }
void R_LogPrintf(const char *format, ...) { abort(); }
const char *R_LogTechniqueName(int technique) { return ""; }
void R_FatalLockError(HRESULT result) { abort(); }
void __wrap_RB_EndSurface(void) { abort(); }
void __wrap_RB_DrawTechnique(MaterialVertexDeclType type, const GfxDrawPrimArgs *args) { abort(); }
void RB_ChangeIndices(IDirect3DIndexBuffer9 *ib) { abort(); }
void RB_ChangeStreamSource(int index, IDirect3DVertexBuffer9 *vb, int offset, int stride)
{
    assert(index == 0 && offset == 0);
}
void Com_Memcpy(void *dst, const void *src, int count) { memcpy(dst, src, count); }
int XSurfaceGetNumVerts(const XSurface *surf) { return surf->vertCount; }
int XSurfaceGetNumTris(const XSurface *surf) { return surf->triCount; }
void XSurfaceGetTris(const XSurface *surf, r_index_t *dst, int offset)
{
    assert(!surf->triCount && offset == 1 && dst == indices);
}

/* Storage used by the production CColorConverter constructor. */
unsigned char sStdConverterARGB[16], sStdConverterABGR[16];
unsigned char sATI4CompsConverterARGB[16], sATI4CompsConverterABGR[16];
static void *baseVtable[10];
void *imp___ZTV15CColorConverter = baseVtable;
void *imp___ZN7COpenGL7sOpenGLE;
int MacDisplay_GetCardType(void) { return 0; }
Boolean MacFeatures_IsAltiVecAvailable(UInt8 *a, UInt8 *b, UInt8 *c) { return 0; }
void __ZdlPv(void *p) { free(p); }

enum { COUNT = 4, MAX_BYTES = COUNT * 0x44 };
static _Alignas(4) byte uploaded[MAX_BYTES];
static HRESULT Lock(IDirect3DVertexBuffer9 *vb, UINT offset, UINT size, void **data, DWORD flags)
{
    assert(offset == 0 && size <= sizeof(uploaded));
    *data = uploaded;
    return 0;
}
static HRESULT Unlock(IDirect3DVertexBuffer9 *vb) { return 0; }

static void CheckBatch(int stride, int colorOffset)
{
    void *methods[13] = { [11] = Lock, [12] = Unlock };
    void **buffer = methods;
    r_vb_state_t slot = { .total = MAX_BYTES, .buffer = (void (*)())&buffer };
    dx.dynamicVertexBuffer = &slot;
    const int size = COUNT * stride;
    _Alignas(4) byte input[MAX_BYTES], expected[MAX_BYTES];
    for (int i = 0; i < size; ++i)
        input[i] = (byte)(i * 13 + 19);

    /* Reuse the same indices in the next batch to catch stale native flags. */
    for (int mixed = 1; mixed >= 0; --mixed) {
        RB_BeginSurface(NULL, 0, 0);
        memcpy(&batch.verts, input, size);
        if (mixed && (stride == 0x24 || stride == 0x40)) {
            XSurface surface = { .vertCount = 2 };
            GfxModelSkinnedSurface skin = { .surf.xsurf = &surface, .skinnedCachedOffset = -1,
                                            .skinnedVert.variant = input + stride };
            renderer.current.integer = stride == 0x24 ? 2 : 1;
            batch.vertexCount = 1;
            memset((byte *)&batch.verts + stride, 0, 2 * stride);
            RB_TessXModelSkinned(&skin.surf.surfType);
            assert(batch.vertexCount == 3);
        } else if (mixed) {
            /* Exercise the same per-vertex decision in both mark layouts. */
            RB_MarkNativeVertexColors(1, 2);
        }

        memcpy(expected, input, size);
        for (int i = 0; i < COUNT; ++i) {
            if (mixed && (i == 1 || i == 2))
                continue;  /* Already BGRA. */
            int offset = i * stride + colorOffset;
            for (int c = 0; c < 4; ++c)
                expected[offset + c] = input[offset + 3 - c];
        }
        slot.used = 0;
        memset(uploaded, 0, size);
        RB_SetVertexData(0, &batch.verts, COUNT, stride);
        assert(slot.used == size);
        assert(memcmp(uploaded, expected, size) == 0);
    }
    printf("PASS Linux D3D9 stride %#x mixed and fresh batch colors\n", stride);
}

int main(void)
{
    CheckBatch(0x20, 0x0c);
    CheckBatch(0x44, 0x18);
    CheckBatch(0x24, 0x18);
    CheckBatch(0x40, 0x1c);
    return 0;
}
