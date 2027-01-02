/* Exercise the file loader, texture constructor and WebGL path using a synthetic
 * 8x8 IWI chain. Mips are stored smallest first. No game files are needed. */
#include "PC/gfx_d3d/r_image_load_obj.c"
#include "Mac/DirectX_9/CDirect3DTexture.c"
#include <emscripten.h>

static int skip, errors, copies;
void *vtbl_CDirect3DTexture_secondary[1];
static CDirect3DTextureClean texture;

void __ZdlPv(void *pointer) { free(pointer); }
int Image_CubemapFace(int face) { return face; }

void Image_Setup(GfxImage *im, int width, int height, int depth, int flags, int usage, int format)
{
    im->mapType = 3;
    im->picmip.platform[0] = skip;
    im->texture.map = (void *)&texture;
    CDirect3DTexture_CDirect3DTexture((void *)&texture, width >> skip, height >> skip,
                                     !!(flags & 2), usage, format);
}

void Image_UploadData(GfxImage *im, int format, int face, int level, byte *src)
{
    /* Control build takes the regular lock, copy and unlock path. */
    D3DLOCKED_RECT rect;
    if (CDirect3DTexture_LockRect((void *)&texture, level, &rect, NULL, 0) != 0) {
        ++errors;
        return;
    }
    int rows = ((texture.height >> level) + 3) / 4;
    memcpy(rect.pBits, src, rows * rect.Pitch);
    CDirect3DTexture_UnlockRect((void *)&texture, level);
    ++copies;
}

EM_JS(int, Context, (), {
    const handle = GL.createContext(document.querySelector('canvas'), {majorVersion:2});
    if (!handle || !GL.makeContextCurrent(handle)) throw Error('WebGL2 required');
    const gl = GLctx;
    const program = gl.createProgram();
    function attach(type, text) {
        const shader = gl.createShader(type);
        gl.shaderSource(shader, '#version 300 es\n' + text);
        gl.compileShader(shader);
        if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
        gl.attachShader(program, shader);
    }
    attach(gl.VERTEX_SHADER, 'void main(){ gl_Position=vec4(0,0,0,1); gl_PointSize=1.0; }');
    attach(gl.FRAGMENT_SHADER, 'precision highp float; uniform sampler2D img; uniform int mip; out vec4 c; void main(){ c=texelFetch(img,ivec2(0),mip); }');
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    gl.viewport(0,0,1,1);
    gl.calls = 0;
    gl.compressed = 0;
    for (const name of ['compressedTexImage2D','compressedTexSubImage2D','texImage2D','texSubImage2D']) {
        const original = gl[name].bind(gl);
        gl[name] = (...args) => {
            ++gl.calls;
            if (name.startsWith('compressed')) ++gl.compressed;
            return original(...args);
        };
    }
    const extension = 'WEBGL_compressed_texture_s3tc';
    const get = gl.getExtension.bind(gl);
    gl.getExtension = name => {
        if (name === extension) {
            ++gl.queries;
            if (!gl.allowS3TC) return null;
        }
        return get(name);
    };
    return !!get(extension);
});

EM_JS(int, CheckLevels, (int levels, int first, int backed), {
    const gl = GLctx;
    const location = gl.getUniformLocation(gl.getParameter(gl.CURRENT_PROGRAM),'mip');
    const pixels = new Uint8Array(4);
    let ok = gl.calls === (backed ? 2 : 1) * levels &&
        gl.compressed === (gl.allowS3TC ? gl.calls : 0) && gl.queries === 1;
    gl.calls = 0;
    gl.compressed = 0;
    for (let i=0;i<levels;i++) {
        gl.uniform1i(location,i);
        gl.drawArrays(gl.POINTS,0,1);
        gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
        const expected = [[255,0,0,255],[0,255,0,255],[0,0,255,255],[255,255,255,255]];
        if (!pixels.every((x,j)=>x===expected[first+i][j])) ok=false;
    }
    return ok && gl.getError() === gl.NO_ERROR;
});

static void CheckChain(int fmt, int oneLevel)
{
    const int block = fmt == D3DFMT_DXT1 ? 8 : 16;
    static const unsigned short colors[] = {0xf800,0x07e0,0x001f,0xffff};
    GfxImageFileHeader header = {.dimensions={8,8,1}, .flags=oneLevel ? 2 : 0};
    GfxImage image = {0};
    byte payload[7*16] = {0}, *p = payload;

    for (int level = oneLevel ? 0 : 3; level >= 0; --level) {
        for (int n = level ? 1 : 4; n; --n, p += block) {
            if (fmt == D3DFMT_DXT3) memset(p, 0xff, 8);
            if (fmt == D3DFMT_DXT5) p[0] = 255;
            memcpy(p + block - 8, &colors[level], 2);
        }
    }
    Image_LoadDxtc(&image, &header, payload, fmt, block);
    memset(payload, 0, sizeof(payload));
    int previous;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    if (previous || texture.levelCount != (oneLevel ? 1u : 4u - skip))
        ++errors;
    glBindTexture(GL_TEXTURE_2D, texture.texIDStorage);
    if (!CheckLevels(texture.levelCount, skip, !!texture.pixelData)) ++errors;
    if (texture.pixelData && !copies) ++errors;
    glBindTexture(GL_TEXTURE_2D, 0);
    ZN16CDirect3DTextureD1Ev(&texture);
}

int main(void)
{
    const int formats[] = {D3DFMT_DXT1, D3DFMT_DXT3, D3DFMT_DXT5};
    int hardware = Context();
    for (int mode = hardware; mode >= 0; --mode) {
        /* Let the first upload discover the capability. All following
         * levels and images on this context should reuse that answer. */
        EM_ASM({
            delete GLctx.cod2HasS3TC;
            GLctx.allowS3TC = !!$0;
            GLctx.queries = 0;
        }, mode);
        for (int i = 0; i < 3; ++i) {
            skip = 0;
            CheckChain(formats[i], 1);
            CheckChain(formats[i], 0);
            skip = 1;
            CheckChain(formats[i], 0);
        }
    }
    EM_ASM({ document.title = 'Static DXT errors ' + $0 + ' S3TC ' + $1 + ' copies ' + $2; }, errors, hardware, copies);
    return errors || copies;
}
