/* Shared Direct3D 9 shader compilation, constant tables and screenshots.
 * The renderer uses the same Win_D3D9_ entry points with either device. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <vkd3d_shader.h>

typedef int32_t HRESULT;
#define S_OK 0
#define E_NOTIMPL ((HRESULT)0x80004001)
#define E_NOINTERFACE ((HRESULT)0x80004002)
#define E_FAIL ((HRESULT)0x80004005)
#define E_OUTOFMEMORY ((HRESULT)0x8007000e)
#define D3DERR_INVALIDCALL ((HRESULT)0x8876086c)

/* A reference-counted block with ID3DBlob's and ID3DXConstantTable's first five
 * methods: QueryInterface, AddRef, Release, GetBufferPointer, GetBufferSize. */
typedef struct {
    const void *const *vtable;
    int32_t references;
    uint32_t size;
    uint8_t data[];
} Blob;

static HRESULT Blob_QueryInterface(Blob *self, const void *iid, void **out)
{
    (void)self;
    (void)iid;
    *out = NULL;
    return E_NOINTERFACE;
}
static uint32_t Blob_AddRef(Blob *self)
{
    return (uint32_t)__sync_add_and_fetch(&self->references, 1);
}
static uint32_t Blob_Release(Blob *self)
{
    int32_t references = __sync_sub_and_fetch(&self->references, 1);
    if (!references)
        free(self);
    return (uint32_t)references;
}
static void *Blob_GetBufferPointer(Blob *self)
{
    return self->data;
}
static uint32_t Blob_GetBufferSize(Blob *self)
{
    return self->size;
}
static const void *const blobVtable[] = {
    (void *)Blob_QueryInterface, (void *)Blob_AddRef,        (void *)Blob_Release,
    (void *)Blob_GetBufferPointer, (void *)Blob_GetBufferSize,
};

static Blob *Blob_Make(const void *data, size_t size)
{
    Blob *blob = malloc(sizeof *blob + size + 1);
    if (!blob)
        return NULL;
    blob->vtable = blobVtable;
    blob->references = 1;
    blob->size = (uint32_t)size;
    memcpy(blob->data, data, size);
    blob->data[size] = 0;
    return blob;
}

/* Shaders. The Windows game compiles the HLSL in materials/shaders as each
 * material loads; so does this, with vkd3d-shader, using the game's settings:
 * the macro PC, half-precision globals allowed, and the engine's own include
 * handler (the preloaded shader text, then lib/). */
extern HRESULT IncludeClass_Open(const void *self, int type, const char *name, const void *parent, const void **data,
                                 void *bytes);

static int Shader_OpenInclude(const char *filename, bool local, const char *parent_data, void *context,
                              struct vkd3d_shader_code *out)
{
    const void *data = NULL;
    int bytes = 0;
    (void)local;
    (void)context;
    if (IncludeClass_Open(NULL, 0, filename, parent_data, &data, &bytes) != 0 || !data)
        return VKD3D_ERROR;
    out->code = data;
    out->size = (size_t)bytes;
    return VKD3D_OK;
}

static void Shader_CloseInclude(const struct vkd3d_shader_code *code, void *context)
{
    (void)code;
    (void)context;
}

HRESULT Win_D3D9_CompileShader(const char *source, int length, const char *name, const char *entry, const char *target,
                               void **shader, void **messages)
{
    static const struct vkd3d_shader_macro macros[] = { { "PC", "" } };
    static const struct vkd3d_shader_compile_option options[] = {
        { VKD3D_SHADER_COMPILE_OPTION_BACKWARD_COMPATIBILITY, VKD3D_SHADER_COMPILE_OPTION_BACKCOMPAT_ALLOW_HALF_GLOBALS },
    };
    struct vkd3d_shader_preprocess_info preprocess = {
        .type = VKD3D_SHADER_STRUCTURE_TYPE_PREPROCESS_INFO,
        .macros = macros,
        .macro_count = 1,
        .pfn_open_include = Shader_OpenInclude,
        .pfn_close_include = Shader_CloseInclude,
    };
    struct vkd3d_shader_hlsl_source_info hlsl = {
        .type = VKD3D_SHADER_STRUCTURE_TYPE_HLSL_SOURCE_INFO,
        .next = &preprocess,
        .entry_point = entry,
        .profile = target,
    };
    struct vkd3d_shader_compile_info info = {
        .type = VKD3D_SHADER_STRUCTURE_TYPE_COMPILE_INFO,
        .next = &hlsl,
        .source = { source, (size_t)length },
        .source_type = VKD3D_SHADER_SOURCE_HLSL,
        .target_type = VKD3D_SHADER_TARGET_D3D_BYTECODE,
        .options = options,
        .option_count = 1,
        .log_level = VKD3D_SHADER_LOG_ERROR,
        .source_name = name,
    };
    struct vkd3d_shader_code code = { 0 };
    char *text = NULL;
    int result;

    *shader = NULL;
    if (messages)
        *messages = NULL;
    result = vkd3d_shader_compile(&info, &code, &text);
    if (result == VKD3D_OK) {
        *shader = Blob_Make(code.code, code.size);
        vkd3d_shader_free_shader_code(&code);
        vkd3d_shader_free_messages(text);
        return *shader ? S_OK : E_OUTOFMEMORY;
    }
    if (messages && text)
        *messages = Blob_Make(text, strlen(text));
    vkd3d_shader_free_messages(text);
    return E_FAIL;
}

#define CTAB_FOURCC 0x42415443u /* "CTAB" */

HRESULT Win_D3D9_GetShaderConstantTable(const void *function, void **table)
{
    const uint32_t *token = function;
    const uint32_t *data = NULL;
    uint32_t size = 0;

    *table = NULL;
    if (!token || (*token & 0xfffe0000u) != 0xfffe0000u)
        return D3DERR_INVALIDCALL;
    /* Walk the token stream to the CTAB comment, which compilers put first. */
    for (++token; *token != 0x0000ffffu;) {
        uint32_t opcode = *token & 0xffffu;
        if (opcode == 0xfffeu) {
            uint32_t length = (*token >> 16) & 0x7fffu;
            if (length >= 1 && token[1] == CTAB_FOURCC) {
                data = token + 2;
                size = (length - 1) * 4;
                break;
            }
            token += length + 1;
        } else {
            token += ((*token >> 24) & 0xfu) + 1;
        }
    }
    if (!data || size < 28)
        return (HRESULT)0x88760b59; /* D3DXERR_INVALIDDATA */
    *table = Blob_Make(data, size);
    return *table ? S_OK : E_OUTOFMEMORY;
}

/* Screenshots: the back buffer's top left width x height pixels as rows of red,
 * green, blue and alpha bytes, top row first, before Present. The calls go
 * through the device's and the surfaces' vtables by their Direct3D 9 slots. */
typedef struct {
    uint32_t Format, Type, Usage, Pool, MultiSampleType, MultiSampleQuality, Width, Height;
} SurfaceDesc;
typedef struct {
    int32_t Pitch;
    void *pBits;
} LockedRect;

#define METHOD(object, slot, type) ((type)(*(void ***)(object))[slot])
enum { D3DFMT_A8R8G8B8 = 21, D3DFMT_X8R8G8B8 = 22, D3DPOOL_SYSTEMMEM = 2, D3DLOCK_READONLY = 0x10 };

static void Surface_Release(void *surface)
{
    if (surface)
        METHOD(surface, 2, uint32_t (*)(void *))(surface);
}

int Win_D3D9_ReadBackBuffer(void *device, int width, int height, unsigned char *rgba)
{
    void *backBuffer = NULL, *resolved = NULL, *copy = NULL;
    SurfaceDesc desc;
    LockedRect locked;
    int ok = 0;

    if (METHOD(device, 18, HRESULT (*)(void *, uint32_t, uint32_t, int, void **))(device, 0, 0, 0, &backBuffer) < 0)
        return 0;
    METHOD(backBuffer, 12, HRESULT (*)(void *, SurfaceDesc *))(backBuffer, &desc);
    if ((desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8) || (uint32_t)width > desc.Width ||
        (uint32_t)height > desc.Height)
        goto done;
    if (desc.MultiSampleType) {
        if (METHOD(device, 28, HRESULT (*)(void *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, int, void **, void *))(
                device, desc.Width, desc.Height, desc.Format, 0, 0, 0, &resolved, NULL) < 0 ||
            METHOD(device, 34, HRESULT (*)(void *, void *, const void *, void *, const void *, uint32_t))(
                device, backBuffer, NULL, resolved, NULL, 0) < 0)
            goto done;
    } else {
        resolved = backBuffer;
        METHOD(resolved, 1, uint32_t (*)(void *))(resolved);
    }
    if (METHOD(device, 36, HRESULT (*)(void *, uint32_t, uint32_t, uint32_t, uint32_t, void **, void *))(
            device, desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &copy, NULL) < 0 ||
        METHOD(device, 32, HRESULT (*)(void *, void *, void *))(device, resolved, copy) < 0 ||
        METHOD(copy, 13, HRESULT (*)(void *, LockedRect *, const void *, uint32_t))(copy, &locked, NULL, D3DLOCK_READONLY) < 0)
        goto done;
    for (int y = 0; y < height; ++y) {
        const unsigned char *src = (const unsigned char *)locked.pBits + (size_t)y * (size_t)locked.Pitch;
        unsigned char *dst = rgba + (size_t)y * (size_t)width * 4;
        for (int x = 0; x < width; ++x, src += 4, dst += 4) {
            dst[0] = src[2];
            dst[1] = src[1];
            dst[2] = src[0];
            dst[3] = desc.Format == D3DFMT_X8R8G8B8 ? 0xff : src[3];
        }
    }
    METHOD(copy, 14, HRESULT (*)(void *))(copy);
    ok = 1;
done:
    Surface_Release(copy);
    Surface_Release(resolved);
    Surface_Release(backBuffer);
    return ok;
}
