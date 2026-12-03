#if defined(COD2_X64) && !defined(DEDICATED)
#include "PC/qcommon/frame_activity.h"
#endif
#include "Mac/Metal/shim_dispatch.h"
#include "common_types.h"
#include "imports.h"
#include <stdlib.h>
#include <string.h>
#ifdef __EMSCRIPTEN__
/* WebGL2 accepts RGBA bytes for these D3D9 surfaces. The CPU backing
 * remains in its original BGRA layout for subsequent LockRect calls. */
static void WebUploadSurface(unsigned int target, int level, int internalFormat,
                             int width, int height, unsigned int format,
                             unsigned int type, const void *pixels, int allocate)
{
    unsigned char *converted = NULL;
    if (format == 0x80e1 && (type == 0x1401 || type == 0x8367)) {
        if (width <= 0 || height <= 0 || (size_t)width > SIZE_MAX / 4 / (size_t)height)
            return;
        size_t size = (size_t)width * height * 4;
        if (pixels) {
            converted = malloc(size);
            if (!converted) return;
            const unsigned char *source = pixels;
            for (size_t i = 0; i < size; i += 4) {
                converted[i] = source[i + 2];
                converted[i + 1] = source[i + 1];
                converted[i + 2] = source[i];
                converted[i + 3] = source[i + 3];
            }
        }
        pixels = converted;
        format = 0x1908;
        type = 0x1401;
    }
    if (format == 0x1909) { /* D3DFMT_L8: single-channel lookup/visibility */
        internalFormat = 0x8229; /* GL_R8 */
        format = 0x1903; /* GL_RED */
    }
    if (allocate)
        glTexImage2D(target, level, internalFormat, width, height, 0, format, type, pixels);
    else
        glTexSubImage2D(target, level, 0, 0, width, height, format, type, pixels);
    free(converted);
}
#endif

#if defined(COD2_X64)
#include "lp64_gl_state.h"
#include "lp64_surface.h"
#endif

#if defined(COD2_X64)
/* C++ bool flags: one byte in the Mac binary and in the typed native data. */
extern Bool g_NoTextureID;
extern Bool g_WarmOff;
#else
extern bool g_NoTextureID;
extern bool g_WarmOff;
#endif
typedef void (*fnptr_t)(void);
extern fnptr_t vtbl_CDirect3DSurface[];

void __ZdlPv(void *ptr);
bool MacOpenGLUtils_IsCompressed(const D3DFORMAT *f);
UINT32 MacOpenGLUtils_GetFormatSizeInBits(const D3DFORMAT *f);
int MacOpenGLUtils_GetOpenGLTextureType(bool *CreateOpenGLResources, GLenum *OpenGLInternalFormat, GLenum *OpenGLFormat, GLenum *OpenGLElementType, D3DFORMAT mFormat);
UINT32 MacOpenGLUtils_GetLevelSizeInBytes(UINT32 Width, UINT32 Height, UINT32 Depth, const D3DFORMAT *f);

#if defined(COD2_X64)
void *COpenGLTexture_CreateNative(UINT32 width, UINT32 height, UINT32 depth);
GLuint COpenGLTexture_GetGLNameNative(const void *info);
void ZN14COpenGLTextureD0Ev(void *info);
#endif
typedef struct {
    void *QueryInterface;
    ULONG (*AddRef)(void *object);
    ULONG (*Release)(void *object);
} IUnknownLikeVTable;

typedef struct {
    void **vtable;
    ULONG refCount;
    SurfaceType surfaceType;
    GLenum cubemapTarget;
    UINT32 level;
    UINT32 width;
    UINT32 height;
    D3DFORMAT format;
    byte *surfaceMemory;
    unsigned char isDirty;
    unsigned char pad0[3];
    void *owner;
    unsigned char releaseOwnerOnDestroy;
#if defined(COD2_X64)
    /* Reuses native padding; CPU uploads and framebuffer copies have opposite
     * row origins. This is live storage metadata, not an i386 class overlay. */
    unsigned char pixelsBottomUp;
    unsigned char pad1[2];
#else
    unsigned char pad1[3];
#endif
    GLenum openGLInternalFormat;
    GLenum openGLFormat;
    GLenum openGLElementType;
#if COD2_APPLE_SDK
    GLuint depthRenderbuffer;
    GLuint colorFramebuffer;
#endif
} CDirect3DSurfaceImpl;

#if COD2_APPLE_SDK
HRESULT CDirect3DSurface_BindFloatTarget(void *object)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &object };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_BindFloatTarget", object, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    CDirect3DSurfaceImpl *surface = object;
    if (!surface || surface->format != D3DFMT_R32F || !surface->owner)
        return (HRESULT)0x8876086c;
    if (!surface->colorFramebuffer)
        glGenFramebuffersEXT(1, &surface->colorFramebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, surface->colorFramebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT,
        GL_TEXTURE_2D, COpenGLTexture_GetGLNameNative(surface->owner), surface->level);
    glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
    glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
    return glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT ?
        0 : (HRESULT)0x8876086c;
}

HRESULT CDirect3DSurface_CreateDepthStorage(void *object, UINT32 width, UINT32 height, UINT32 samples)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &object, &width, &height, &samples };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_CreateDepthStorage", object, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    CDirect3DSurfaceImpl *surface = object;
    GLenum format;
    switch (surface->format) {
    case D3DFMT_D24S8: format = GL_DEPTH24_STENCIL8_EXT; break;
    case D3DFMT_D16: format = GL_DEPTH_COMPONENT16; break;
    case D3DFMT_D24X8: format = GL_DEPTH_COMPONENT24; break;
    case D3DFMT_D32: format = GL_DEPTH_COMPONENT32; break;
    default: return (HRESULT)0x8876086c;
    }
    GLint previous;
    glGetIntegerv(GL_RENDERBUFFER_BINDING_EXT, &previous);
    glGenRenderbuffersEXT(1, &surface->depthRenderbuffer);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, surface->depthRenderbuffer);
    if (samples > 1)
        glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, samples, format, width, height);
    else
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, format, width, height);
    GLint allocatedWidth = 0;
    glGetRenderbufferParameterivEXT(GL_RENDERBUFFER_EXT, GL_RENDERBUFFER_WIDTH_EXT, &allocatedWidth);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, previous);
    return allocatedWidth == (GLint)width ? 0 : (HRESULT)0x8876017c;
}

void CDirect3DSurface_BindDepthStorage(const void *object)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &object };
    if (MacShim_Dispatch("CDirect3DSurface_BindDepthStorage", object, macArguments, NULL, 0))
        return;
#endif

    const CDirect3DSurfaceImpl *surface = object;
    if (!surface || !surface->depthRenderbuffer)
        return;
    glFramebufferRenderbufferEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT,
        GL_RENDERBUFFER_EXT, surface->depthRenderbuffer);
    glFramebufferRenderbufferEXT(GL_DRAW_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT,
        GL_RENDERBUFFER_EXT, surface->format == D3DFMT_D24S8 ? surface->depthRenderbuffer : 0);
}

void CDirect3DSurface_SetNativeDimensions(void *surface, UINT32 width, UINT32 height)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &surface, &width, &height };
    if (MacShim_Dispatch("CDirect3DSurface_SetNativeDimensions", surface, macArguments, NULL, 0))
        return;
#endif

    if (surface) {
        ((CDirect3DSurfaceImpl *)surface)->width = width;
        ((CDirect3DSurfaceImpl *)surface)->height = height;
    }
}
#endif

#if defined(COD2_X64)
static GLuint CDirect3DSurface_GetOwnerGLName(const CDirect3DSurfaceImpl *surface)
{
    return COpenGLTexture_GetGLNameNative(surface->owner);
}

int CDirect3DSurface_GetNativeInfo(const void *object, CDirect3DSurfaceNativeInfo *info)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &object, &info };
    int macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetNativeInfo", object, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    const CDirect3DSurfaceImpl *surface = object;
    if (!surface || surface->vtable != (void **)vtbl_CDirect3DSurface || !surface->owner)
        return 0;
    info->owner = surface->owner;
    info->name = COpenGLTexture_GetGLNameNative(surface->owner);
    info->target = surface->surfaceType == 1 ? surface->cubemapTarget : 0x0de1;
    info->level = surface->level;
    info->width = surface->width;
    info->height = surface->height;
    info->pixelsBottomUp = surface->pixelsBottomUp;
    return info->name != 0;
}

void CDirect3DSurface_MarkGPUWritten(void *object)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &object };
    if (MacShim_Dispatch("CDirect3DSurface_MarkGPUWritten", object, macArguments, NULL, 0))
        return;
#endif

    CDirect3DSurfaceImpl *surface = object;
    surface->isDirty = 0;
    surface->pixelsBottomUp = 1;
}
#endif

/* Typed owner setter: CDirect3DTexture set surface->owner via a hardcoded x86
 * offset (surf+40), which on x64 is surfaceMemory (owner is at 56) -> corrupted
 * the pixel pointer. (x64 port Stage 4.) */
void CDirect3DSurface_SetOwner(void *surf, void *owner)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &surf, &owner };
    if (MacShim_Dispatch("CDirect3DSurface_SetOwner", surf, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    ((CDirect3DSurfaceImpl *)surf)->owner = owner ? (void **)owner + 1 : NULL;
#else

    ((CDirect3DSurfaceImpl *)surf)->owner = owner;
#endif
}

/* Blit source info for CDirect3DDevice_StretchRect: the GL texture backing this surface
   plus its dimensions. The texIDStorage offset matches CDirect3DTexture's layout
   (3 ptrs + 16 int fields + 2 ptrs), expressed portably rather than hardcoded to x86. */
int CDirect3DSurface_GetGLBlitInfo(const void *surf, unsigned int *texId, unsigned int *width, unsigned int *height)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &surf, &texId, &width, &height };
    int macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetGLBlitInfo", surf, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    const CDirect3DSurfaceImpl *s = (const CDirect3DSurfaceImpl *)surf;
    unsigned int id;

    if (!s || !s->owner)
        return 0;
#if defined(COD2_X64)
    id = CDirect3DSurface_GetOwnerGLName(s);
#else
    id = *(const unsigned int *)((const byte *)s->owner + 5 * sizeof(void *) + 64);
#endif
    if (!id)
        return 0;
    if (texId)
        *texId = id;
    if (width)
        *width = s->width;
    if (height)
        *height = s->height;
    return 1;
}

ULONG CDirect3DSurface_AddRef(const CDirect3DSurface *_this);
#if defined(COD2_X64)
void CDirect3DSurface_RecreateSurface(const CDirect3DSurface *_this);
void CDirect3DSurface_CreateOpenGLSurfaceObject(const CDirect3DSurface *_this);
#endif
void CDirect3DSurface_UpdateOpenGLSurfaceObject(const CDirect3DSurface *_this, int bRecreateSurface);
void ZN16CDirect3DSurfaceD0Ev(const CDirect3DSurface *_this);
void ZN16CDirect3DSurfaceD1Ev(const CDirect3DSurface *_this);

static IUnknownLikeVTable *CDirect3DSurface_GetIUnknownVTable(void *object)
{
    return *(IUnknownLikeVTable **)object;
}

static void CDirect3DSurface_Destroy(CDirect3DSurfaceImpl *surface)
{

#if COD2_APPLE_SDK
    if (surface->colorFramebuffer)
        glDeleteFramebuffersEXT(1, &surface->colorFramebuffer);
    if (surface->depthRenderbuffer)
        glDeleteRenderbuffersEXT(1, &surface->depthRenderbuffer);
#endif
#if defined(COD2_X64)
    surface->vtable = (void **)vtbl_CDirect3DSurface;
    if (surface->releaseOwnerOnDestroy && surface->owner)
        ((void (*)(void *))(*(void ***)surface->owner)[1])(surface->owner);
#else
    surface->vtable = vtbl_CDirect3DSurface;
    if (surface->releaseOwnerOnDestroy && surface->owner) {
        CDirect3DSurface_GetIUnknownVTable(surface->owner)->Release(surface->owner);
    }
#endif
}

ULONG CDirect3DSurface_AddRef(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    ULONG macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_AddRef", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;
    return ++surface->refCount;
}

void ZN16CDirect3DSurfaceD1Ev(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("ZN16CDirect3DSurfaceD1Ev", _this, macArguments, NULL, 0))
        return;
#endif

    CDirect3DSurface_Destroy((CDirect3DSurfaceImpl *)_this);
}

void ZN16CDirect3DSurfaceD0Ev(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("ZN16CDirect3DSurfaceD0Ev", _this, macArguments, NULL, 0))
        return;
#endif

    CDirect3DSurface_Destroy((CDirect3DSurfaceImpl *)_this);
#if defined(COD2_X64)
    free((void *)_this);
#else
    __ZdlPv((void *)_this);
#endif
}

HRESULT CDirect3DSurface_QueryInterface(const CDirect3DSurface *_this, const IID *iid, void **ppvObj)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &iid, &ppvObj };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_QueryInterface", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)iid;
    *ppvObj = (void *)_this;
    CDirect3DSurface_AddRef(_this);
    return 0;
}

ULONG CDirect3DSurface_Release(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    ULONG macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_Release", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;
    ULONG rc = --surface->refCount;
    if (!rc) {
        ZN16CDirect3DSurfaceD0Ev(_this);
    }
    return rc;
}

HRESULT CDirect3DSurface_GetDesc(const CDirect3DSurface *_this, D3DSURFACE_DESC *pDesc)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &pDesc };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetDesc", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    const CDirect3DSurfaceImpl *surface = (const CDirect3DSurfaceImpl *)_this;
    pDesc->Format = surface->format;
    pDesc->Width = surface->width;
    pDesc->Height = surface->height;
    return 0;
}

HRESULT CDirect3DSurface_LockRect(const CDirect3DSurface *_this, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &pLockedRect, &pRect, &Flags };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_LockRect", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;
    UINT32 formatBits;

    (void)Flags;

#if defined(COD2_X64)
    if (!surface->surfaceMemory) {
#else
    if (!surface->surfaceMemory || (unsigned int)surface->surfaceMemory >= 0xf0000000) {
#endif
        static byte scratch[4 * 1024 * 1024];
        pLockedRect->pBits = scratch;
    } else {
        pLockedRect->pBits = surface->surfaceMemory;
    }

    if (MacOpenGLUtils_IsCompressed(&surface->format)) {
        UINT32 blocksWide = surface->width ? surface->width + 3 : 4;
        UINT32 blockSize = surface->format == D3DFMT_DXT1 ? 8 : 16;
        pLockedRect->Pitch = (INT)(blockSize * (blocksWide >> 2));
    } else {
        formatBits = MacOpenGLUtils_GetFormatSizeInBits(&surface->format);
        pLockedRect->Pitch = (INT)((surface->width * formatBits) >> 3);
    }

    if (pRect) {
        byte *address = (byte *)pLockedRect->pBits;
        formatBits = MacOpenGLUtils_GetFormatSizeInBits(&surface->format);
        UINT32 byteOffset = ((UINT32)pRect->left * formatBits) >> 3;
        byteOffset += (UINT32)pRect->top * (UINT32)pLockedRect->Pitch;
        pLockedRect->pBits = address + byteOffset;
    }

    surface->isDirty = 1;
    return 0;
}

HRESULT CDirect3DSurface_UnlockRect(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_UnlockRect", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    CDirect3DSurfaceImpl *surface = (void *)_this;
    if (surface->isDirty && surface->surfaceMemory && surface->owner) {
        GLuint name = COpenGLTexture_GetGLNameNative(surface->owner);
        if (name) {
            GLenum target = surface->surfaceType == 1 ? 0x8513 : 0x0de1;
            GLenum query = surface->surfaceType == 1 ? 0x8514 : 0x8069;
            GLint previous;
            glGetIntegerv(query, &previous);
            glBindTexture(target, name);
            /* Keep native eager uploads, including small compressed mip levels,
             * without replacing the standalone surface's existing GL owner. */
            CDirect3DSurface_CreateOpenGLSurfaceObject(_this);
            surface->isDirty = 0;
            glBindTexture(target, previous);
        }
    }
    return 0;
#else

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;

    if (surface->isDirty && surface->surfaceMemory && surface->owner) {
#if defined(COD2_X64)
        unsigned int texID = CDirect3DSurface_GetOwnerGLName(surface);
#else
        unsigned int texID = *(unsigned int *)((byte *)surface->owner + 0x54);
#endif
        if (texID) {
            int prevTex = 0;
            glGetIntegerv(0x8069 , &prevTex);
            glBindTexture(0x0DE1 , texID);
            CDirect3DSurface_UpdateOpenGLSurfaceObject(_this, 1);
            glBindTexture(0x0DE1, prevTex);
        }
    }

    return 0;
#endif
}

void CDirect3DSurface_CreateOpenGLSurfaceObject(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("CDirect3DSurface_CreateOpenGLSurfaceObject", _this, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    CDirect3DSurfaceImpl *surface = (void *)_this;
    GLenum target = surface->surfaceType == 1 ? surface->cubemapTarget : 0x0de1;
    UINT32 width = surface->width ? surface->width : 1;
    UINT32 height = surface->height ? surface->height : 1;
    if (surface->format == D3DFMT_DXT1 || surface->format == D3DFMT_DXT2 ||
        surface->format == D3DFMT_DXT3 || surface->format == D3DFMT_DXT5) {
        UINT32 size = MacOpenGLUtils_GetLevelSizeInBytes(surface->width, surface->height, 1, &surface->format);
#if defined(COD2_X64) && !defined(DEDICATED)
        {
            FRAME_ACTIVITY_BEGIN(activityStart);
#endif
        glCompressedTexImage2DARB(target, surface->level, surface->openGLInternalFormat,
                                  surface->width, surface->height, 0, size, surface->surfaceMemory);
#if defined(COD2_X64) && !defined(DEDICATED)
            FRAME_ACTIVITY_END(FRAME_TEXTURE_UPLOAD, activityStart);
        }
#endif
        surface->pixelsBottomUp = 0;
    } else {
        /* Synchronous native uploads use proven logical extents. Mac's client
         * storage path rounds these up and requires a different backing contract. */
#if defined(COD2_X64) && !defined(DEDICATED)
        {
            FRAME_ACTIVITY_BEGIN(activityStart);
#endif
        glTexImage2D(target, surface->level, surface->openGLInternalFormat, width, height, 0,
                     surface->openGLFormat, surface->openGLElementType,
                     surface->openGLInternalFormat == 0x1902 ? NULL : surface->surfaceMemory);
#if defined(COD2_X64) && !defined(DEDICATED)
            FRAME_ACTIVITY_END(FRAME_TEXTURE_UPLOAD, activityStart);
        }
#endif
        surface->pixelsBottomUp = 0;
    }
#else

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;
    GLenum target;
    UINT32 w, h;

    if (!surface->surfaceMemory)
        return;

    if (surface->surfaceType == 1)
        target = surface->cubemapTarget;
    else
        target = 0x0DE1;

    w = surface->width ? surface->width : 1;
    h = surface->height ? surface->height : 1;

    if (MacOpenGLUtils_IsCompressed(&surface->format)) {
        UINT32 dataSize = MacOpenGLUtils_GetLevelSizeInBytes(w, h, 1, &surface->format);
#if defined(COD2_X64) && !defined(DEDICATED)
        {
            FRAME_ACTIVITY_BEGIN(activityStart);
#endif
        glCompressedTexImage2DARB(target, surface->level,
                                  surface->openGLInternalFormat, w, h, 0, dataSize, surface->surfaceMemory);
#if defined(COD2_X64) && !defined(DEDICATED)
            FRAME_ACTIVITY_END(FRAME_TEXTURE_UPLOAD, activityStart);
        }
#endif
    } else {
#if defined(COD2_X64) && !defined(DEDICATED)
        {
            FRAME_ACTIVITY_BEGIN(activityStart);
#endif
#ifdef __EMSCRIPTEN__
        WebUploadSurface(target, surface->level, surface->openGLInternalFormat, w, h,
                         surface->openGLFormat, surface->openGLElementType, surface->surfaceMemory, 1);
#else
        glTexImage2D(target, surface->level,
                     surface->openGLInternalFormat, w, h, 0,
                     surface->openGLFormat, surface->openGLElementType, surface->surfaceMemory);
#endif
#if defined(COD2_X64) && !defined(DEDICATED)
            FRAME_ACTIVITY_END(FRAME_TEXTURE_UPLOAD, activityStart);
        }
#endif
    }
#endif
}

void CDirect3DSurface_UpdateOpenGLSurfaceObject(const CDirect3DSurface *_this, int bRecreateSurface)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &bRecreateSurface };
    if (MacShim_Dispatch("CDirect3DSurface_UpdateOpenGLSurfaceObject", _this, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    CDirect3DSurfaceImpl *surface = (void *)_this;
    if (bRecreateSurface) {
        CDirect3DSurface_RecreateSurface(_this);
        return;
    }
    GLenum target = surface->surfaceType == 1 ? surface->cubemapTarget : 0x0de1;
    if (surface->format == D3DFMT_DXT1 || surface->format == D3DFMT_DXT2 ||
        surface->format == D3DFMT_DXT3 || surface->format == D3DFMT_DXT5) {
        UINT32 size = MacOpenGLUtils_GetLevelSizeInBytes(surface->width, surface->height, 1, &surface->format);
        if (surface->width > 3 && surface->height > 3) {
            FRAME_ACTIVITY_BEGIN(activityStart);
            glCompressedTexSubImage2D(target, surface->level, 0, 0, surface->width, surface->height,
                                      surface->openGLInternalFormat, size, surface->surfaceMemory);
            FRAME_ACTIVITY_END(FRAME_TEXTURE_UPLOAD, activityStart);
            surface->pixelsBottomUp = 0;
        }
    } else {
        FRAME_ACTIVITY_BEGIN(activityStart);
        glTexSubImage2D(target, surface->level, 0, 0, surface->width, surface->height,
                        surface->openGLFormat, surface->openGLElementType, surface->surfaceMemory);
        FRAME_ACTIVITY_END(FRAME_TEXTURE_UPLOAD, activityStart);
        surface->pixelsBottomUp = 0;
    }
#else

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;
    GLenum target;
    UINT32 w, h;

    if (!surface->surfaceMemory)
        return;

    if (surface->surfaceType == 1)
        target = surface->cubemapTarget;
    else
        target = 0x0DE1;

    w = surface->width ? surface->width : 1;
    h = surface->height ? surface->height : 1;

    if (bRecreateSurface) {
        CDirect3DSurface_CreateOpenGLSurfaceObject(_this);
    } else if (MacOpenGLUtils_IsCompressed(&surface->format)) {
        UINT32 dataSize = MacOpenGLUtils_GetLevelSizeInBytes(w, h, 1, &surface->format);
        glCompressedTexSubImage2D(target, surface->level, 0, 0,
                                  w, h, surface->openGLInternalFormat, dataSize, surface->surfaceMemory);
    } else {
#ifdef __EMSCRIPTEN__
        WebUploadSurface(target, surface->level, 0, w, h,
                         surface->openGLFormat, surface->openGLElementType, surface->surfaceMemory, 0);
#else
        glTexSubImage2D(target, surface->level, 0, 0,
                        w, h, surface->openGLFormat, surface->openGLElementType, surface->surfaceMemory);
#endif
    }

    surface->isDirty = 0;
#endif
}

bool CDirect3DSurface_IsDirty(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    bool macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_IsDirty", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    CDirect3DSurfaceImpl *surface = (void *)_this;
    return surface->isDirty || (surface->owner && !COpenGLTexture_GetGLNameNative(surface->owner));
#else

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;
    return surface->isDirty;
#endif
}

void CDirect3DSurface_RecreateSurface(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("CDirect3DSurface_RecreateSurface", _this, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    CDirect3DSurfaceImpl *surface = (void *)_this;
    if (surface->releaseOwnerOnDestroy) {
        if (surface->owner)
            ((void (*)(void *))(*(void ***)surface->owner)[1])(surface->owner);
        surface->owner = COpenGLTexture_CreateNative(surface->width, surface->height, 1);
        glBindTexture(surface->surfaceType == 0 ? 0x0de1 : 0x8513,
                      COpenGLTexture_GetGLNameNative(surface->owner));
    }
    bool createGL = 1;
    MacOpenGLUtils_GetOpenGLTextureType(&createGL, &surface->openGLInternalFormat,
                                       &surface->openGLFormat, &surface->openGLElementType, surface->format);
    if (createGL) {
        byte *memory = surface->surfaceMemory;
        if (surface->releaseOwnerOnDestroy)
            surface->surfaceMemory = NULL;
        CDirect3DSurface_CreateOpenGLSurfaceObject(_this);
        surface->surfaceMemory = memory;
    }
#else

    CDirect3DSurface_CreateOpenGLSurfaceObject(_this);
#endif
}

void CDirect3DSurface_CDirect3DSurface(const CDirect3DSurface *_this, SurfaceType s, GLenum CubemapID, UINT32 Level, UINT32 Width, UINT32 Height, D3DFORMAT Format, const void *pSurfaceMemory, COpenGLTexture *pOpenGLTextureInfo)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &s, &CubemapID, &Level, &Width, &Height, &Format, &pSurfaceMemory, &pOpenGLTextureInfo };
    if (MacShim_Dispatch("CDirect3DSurface_CDirect3DSurface", _this, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    CDirect3DSurfaceImpl *surface = (void *)_this;
    memset(surface, 0, sizeof(*surface));
    surface->vtable = (void **)vtbl_CDirect3DSurface;
    surface->surfaceType = s;
    surface->cubemapTarget = CubemapID;
    surface->level = Level;
    surface->width = Width;
    surface->height = Height;
    surface->format = Format;
    surface->surfaceMemory = (byte *)pSurfaceMemory;
    surface->releaseOwnerOnDestroy = pOpenGLTextureInfo == NULL;
    bool createGL = !g_NoTextureID;
    if (surface->releaseOwnerOnDestroy && !g_NoTextureID) {
        surface->owner = COpenGLTexture_CreateNative(Width, Height, 1);
        glBindTexture(s == 0 ? 0x0de1 : 0x8513, COpenGLTexture_GetGLNameNative(surface->owner));
    } else {
        surface->owner = pOpenGLTextureInfo;
    }
    MacOpenGLUtils_GetOpenGLTextureType(&createGL, &surface->openGLInternalFormat,
                                       &surface->openGLFormat, &surface->openGLElementType, Format);
    if (createGL && !g_NoTextureID) {
        byte *memory = surface->surfaceMemory;
        /* Native device-owned render/depth backing is malloc storage. Allocate
         * its initial GL image without reading bytes the caller has not written. */
        if (surface->releaseOwnerOnDestroy)
            surface->surfaceMemory = NULL;
        CDirect3DSurface_CreateOpenGLSurfaceObject(_this);
        surface->surfaceMemory = memory;
    }
    ++surface->refCount;
#else

    CDirect3DSurfaceImpl *surface = (CDirect3DSurfaceImpl *)_this;
    bool createGL = 0;

    (void)pOpenGLTextureInfo;

    surface->vtable = vtbl_CDirect3DSurface;
    surface->refCount = 1;
    surface->surfaceType = s;
    surface->cubemapTarget = CubemapID;
    surface->level = Level;
    surface->width = Width;
    surface->height = Height;
    surface->format = Format;
    surface->surfaceMemory = (byte *)pSurfaceMemory;
    surface->isDirty = 0;
    surface->owner = NULL;
    surface->releaseOwnerOnDestroy = 0;
    surface->openGLInternalFormat = 0;
    surface->openGLFormat = 0;
    surface->openGLElementType = 0;

    MacOpenGLUtils_GetOpenGLTextureType(&createGL,
                                        &surface->openGLInternalFormat,
                                        &surface->openGLFormat,
                                        &surface->openGLElementType,
                                        Format);

    (void)createGL;
    (void)g_NoTextureID;
    (void)pSurfaceMemory;
#endif
}

void CDirect3DSurface_IgnorePixelStorei(GLenum pname, GLint param)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &pname, &param };
    if (MacShim_Dispatch("CDirect3DSurface_IgnorePixelStorei", NULL, macArguments, NULL, 0))
        return;
#endif

    (void)pname;
    (void)param;
}
void CDirect3DSurface_IgnoreTexParameteri(GLenum target, GLenum pname, GLint param)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &target, &pname, &param };
    if (MacShim_Dispatch("CDirect3DSurface_IgnoreTexParameteri", NULL, macArguments, NULL, 0))
        return;
#endif

    (void)target;
    (void)pname;
    (void)param;
}

HRESULT CDirect3DSurface_GetDevice(const CDirect3DSurface *_this, IDirect3DDevice9 **ppDevice)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &ppDevice };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetDevice", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)ppDevice;
    return 0;
}
HRESULT CDirect3DSurface_SetPrivateData(const CDirect3DSurface *_this, const GUID *refguid, const void *pData, DWORD SizeOfData, DWORD Flags)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &refguid, &pData, &SizeOfData, &Flags };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_SetPrivateData", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)refguid;
    (void)pData;
    (void)SizeOfData;
    (void)Flags;
    return 0;
}
HRESULT CDirect3DSurface_GetPrivateData(const CDirect3DSurface *_this, const GUID *refguid, void *pData, DWORD *pSizeOfData)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &refguid, &pData, &pSizeOfData };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetPrivateData", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)refguid;
    (void)pData;
    (void)pSizeOfData;
    return 0;
}
HRESULT CDirect3DSurface_FreePrivateData(const CDirect3DSurface *_this, const GUID *refguid)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &refguid };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_FreePrivateData", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)refguid;
    return 0;
}
DWORD CDirect3DSurface_SetPriority(const CDirect3DSurface *_this, DWORD PriorityNew)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &PriorityNew };
    DWORD macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_SetPriority", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)PriorityNew;
    return 0;
}
DWORD CDirect3DSurface_GetPriority(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    DWORD macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetPriority", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    return 0;
}
void CDirect3DSurface_PreLoad(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("CDirect3DSurface_PreLoad", _this, macArguments, NULL, 0))
        return;
#endif

    (void)_this;
}
D3DRESOURCETYPE CDirect3DSurface_GetType(const CDirect3DSurface *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    D3DRESOURCETYPE macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetType", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    return D3DRTYPE_SURFACE;
}
HRESULT CDirect3DSurface_GetContainer(const CDirect3DSurface *_this, const IID *riid, void **ppContainer)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &riid, &ppContainer };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetContainer", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)riid;
    (void)ppContainer;
    return 0;
}
HRESULT CDirect3DSurface_GetDC(const CDirect3DSurface *_this, HDC *phdc)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &phdc };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_GetDC", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)phdc;
    return 0;
}
HRESULT CDirect3DSurface_ReleaseDC(const CDirect3DSurface *_this, HDC hdc)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &hdc };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DSurface_ReleaseDC", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)hdc;
    return 0;
}

fnptr_t vtbl_CDirect3DSurface[] = { (fnptr_t)CDirect3DSurface_QueryInterface, (fnptr_t)CDirect3DSurface_AddRef, (fnptr_t)CDirect3DSurface_Release, (fnptr_t)CDirect3DSurface_GetDevice, (fnptr_t)CDirect3DSurface_SetPrivateData, (fnptr_t)CDirect3DSurface_GetPrivateData, (fnptr_t)CDirect3DSurface_FreePrivateData, (fnptr_t)CDirect3DSurface_SetPriority, (fnptr_t)CDirect3DSurface_GetPriority, (fnptr_t)CDirect3DSurface_PreLoad, (fnptr_t)CDirect3DSurface_GetType, (fnptr_t)CDirect3DSurface_GetContainer, (fnptr_t)CDirect3DSurface_GetDesc, (fnptr_t)CDirect3DSurface_LockRect, (fnptr_t)CDirect3DSurface_UnlockRect, (fnptr_t)CDirect3DSurface_GetDC, (fnptr_t)CDirect3DSurface_ReleaseDC, (fnptr_t)ZN16CDirect3DSurfaceD1Ev, (fnptr_t)ZN16CDirect3DSurfaceD0Ev };

#if defined(COD2_X64)
    void CDirect3DSurface_SetDirty(void *surface, int dirty)
{
    ((CDirect3DSurfaceImpl *)surface)->isDirty = dirty != 0;
}
_Static_assert(sizeof(CDirect3DSurfaceImpl) <= 128, "native child surface allocation");
#endif
