/* WebGL2 integration check. Run the Emscripten build described in tools/web/README.md. */
#include "common_types.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern HRESULT CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                   IDirect3DVolumeTexture9 **, HANDLE *);
extern unsigned int CDirect3DVolumeTexture_GetGLName(const void *);
extern ULONG CDirect3DVolumeTexture_Release(const CDirect3DVolumeTexture *);
extern void Image_UploadData(GfxImage *, D3DFORMAT, int, int, const byte *);
DxGlobals dx;
int alwaysfails;
void __ZdlPv(void *pointer) { free(pointer); }

EM_JS(void, CreateContext, (), {
    const canvas = document.querySelector('canvas');
    const handle = GL.createContext(canvas, {majorVersion:2, minorVersion:0});
    if (!handle || !GL.makeContextCurrent(handle)) throw Error('Could not create WebGL2 context');
    GLctx.pixelStorei(GLctx.UNPACK_ALIGNMENT, 1);
});

EM_JS(int, CompareSlice, (unsigned id, int level, int layer, int size, const byte *expected), {
    const gl = GLctx;
    const framebuffer = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, GL.textures[id], level, layer);
    const complete = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
    const pixels = new Uint8Array(size*size*4);
    if (complete) gl.readPixels(0, 0, size, size, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    gl.deleteFramebuffer(framebuffer);
    return complete && gl.getError() === gl.NO_ERROR &&
           pixels.every((v,i) => v === HEAPU8[expected+(i%4)]);
});

static int CheckFormat(D3DFORMAT format)
{
    IDirect3DVolumeTexture9 *texture = NULL;
    if (CreateVolumeTexture(4,4,2,2,0,format,1,&texture,NULL) < 0 || !texture)
        return 0;
    GfxImage image = {0};
    image.width = image.height = 4;
    image.depth = 2;
    image.mapType = 4;
    image.texture.volmap = texture;
    unsigned name = CDirect3DVolumeTexture_GetGLName(texture);
    int ok = 1;
    for (int level = 0; level < 2; ++level) {
        int size = 4 >> level, depth = 2 >> level;
        byte source[128], expected[2][4];
        byte *dst = source;
        for (int z = 0; z < depth; ++z) {
            byte *rgba = expected[z];
            byte value = 35 + 60*z + 99*level;
            if (format == D3DFMT_DXT1 || format == D3DFMT_DXT3 || format == D3DFMT_DXT5) {
                if (format != D3DFMT_DXT1) {
                    memset(dst, 0xff, 8);
                    dst += 8;
                }
                /* Colour index zero selects the first RGB565 endpoint. */
                memset(dst, 0, 8);
                dst[1] = z ? 0x07 : 0xf8;
                dst[0] = z ? 0xe0 : 0;
                dst += 8;
                rgba[0] = z ? 0 : 255; rgba[1] = z ? 255 : 0; rgba[2] = 0; rgba[3] = 255;
            } else {
                for (int i = 0; i < size*size; ++i) {
                    if (format == D3DFMT_R5G6B5) {
                        unsigned packed = level ? 0x001f : z ? 0x07e0 : 0xf800;
                        *dst++ = packed & 255; *dst++ = packed >> 8;
                        rgba[0] = packed == 0xf800 ? 255 : 0;
                        rgba[1] = packed == 0x07e0 ? 255 : 0;
                        rgba[2] = packed == 0x001f ? 255 : 0;
                        rgba[3] = 255;
                    } else if (format == D3DFMT_A8R8G8B8 || format == D3DFMT_X8R8G8B8) {
                        *dst++ = 201; *dst++ = 99; *dst++ = value; *dst++ = format == D3DFMT_X8R8G8B8 ? 255 : 177;
                        rgba[0] = value; rgba[1] = 99; rgba[2] = 201; rgba[3] = format == D3DFMT_X8R8G8B8 ? 255 : 177;
                    } else {
                        if (format != D3DFMT_A8) *dst++ = value;
                        if (format != D3DFMT_L8) *dst++ = 210-value;
                        rgba[0] = rgba[1] = rgba[2] = format == D3DFMT_A8 ? 0 : value;
                        rgba[3] = format == D3DFMT_L8 ? 255 : 210-value;
                    }
                }
            }
        }
        Image_UploadData(&image, format, 0, level, source);
        for (int z = 0; z < depth; ++z)
            ok &= CompareSlice(name, level, z, size, expected[z]);
    }
    CDirect3DVolumeTexture_Release((const CDirect3DVolumeTexture *)texture);
    printf("format 0x%x: %s\n", (unsigned)format, ok ? "pass" : "fail");
    return ok;
}

int main(void)
{
    const D3DFORMAT formats[] = {D3DFMT_A8R8G8B8,D3DFMT_L8,D3DFMT_A8,D3DFMT_A8L8,
                                 D3DFMT_DXT1,D3DFMT_DXT3,D3DFMT_DXT5,D3DFMT_X8R8G8B8,D3DFMT_R5G6B5};
    int deviceVtable = 1;
    dx.device = (void *)&deviceVtable;
    CreateContext();
    int ok = 1;
    for (unsigned i = 0; i < sizeof(formats)/sizeof(formats[0]); ++i)
        ok &= CheckFormat(formats[i]);
    EM_ASM({ document.title = $0 ? 'Volume uploads passed' : 'Volume uploads failed'; }, ok);
    return !ok;
}
