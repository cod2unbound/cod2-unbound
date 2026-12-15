#include "Mac/Metal/shim_dispatch.h"
#include "common_types.h"
#include "imports.h"
#if COD2_HOSTED
#include "cod2_host.h"
#endif
#include <stdlib.h>
#include <string.h>
typedef void (*fnptr_t)(void);
extern fnptr_t vtbl_CDirect3DTexture[];
extern void *vtbl_CDirect3DTexture_secondary[];
extern void *vtbl_CDirect3DSurface[];

void __ZdlPv(void *ptr);
UINT32 MacOpenGLUtils_GetLevelSizeInBytes(UINT32 Width, UINT32 Height, UINT32 Depth, const D3DFORMAT *f);
UINT32 MacOpenGLUtils_GetNumTextureLevels(UINT32 Width, UINT32 Height, UINT32 Depth);
int MacOpenGLUtils_GetOpenGLTextureType(bool *CreateOpenGLResources, GLenum *OpenGLInternalFormat, GLenum *OpenGLFormat, GLenum *OpenGLElementType, D3DFORMAT mFormat);
void CDirect3DSurface_CDirect3DSurface(const CDirect3DSurface *_this, SurfaceType s, GLenum CubemapID, UINT32 Level, UINT32 Width, UINT32 Height, D3DFORMAT Format, const void *pSurfaceMemory, COpenGLTexture *pOpenGLTextureInfo);
void CDirect3DSurface_CreateOpenGLSurfaceObject(const CDirect3DSurface *_this);
ULONG CDirect3DSurface_AddRef(const CDirect3DSurface *_this);
ULONG CDirect3DSurface_Release(const CDirect3DSurface *_this);
void CDirect3DSurface_UpdateOpenGLSurfaceObject(const CDirect3DSurface *_this, int bRecreateSurface);
bool CDirect3DSurface_IsDirty(const CDirect3DSurface *_this);

#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_REPEAT 0x2901
#define GL_TEXTURE_BINDING_2D 0x8069
#define MAX_MIP_LEVELS 16

#if defined(COD2_X64)
void COpenGLTexture_InitNative(void *info, GLuint *name, UINT32 width, UINT32 height, UINT32 depth);
void ZN14COpenGLTextureD1Ev(void *info);
void CDirect3DSurface_SetDirty(void *surface, int dirty);
UINT32 MacOpenGLUtils_GetImageSizeInBytes(UINT32 width, UINT32 height, UINT32 depth, UINT32 levels, const D3DFORMAT *format);
#endif
typedef struct {
    void **primaryVtable;
    void **secondaryVtable;
    GLuint *mpTexID;
    GLenum mTexWrapS;
    GLenum mTexWrapT;
    GLenum mTexWrapR;
    GLuint mTexBorderColor;
    GLenum mTexMinFilter;
    GLenum mTexMagFilter;
#if defined(COD2_X64)
    GLint mTexLastLevel;
    GLfloat mTexAniso;
#else
    GLfloat mTexAniso;
    UINT32 reserved;
#endif
    GLint glWidth;
    GLint glHeight;
    GLint glDepth;
    ULONG refCount;
    UINT32 width;
    UINT32 height;
    UINT32 levelCount;
    D3DFORMAT format;
    void **surfaces;
    byte *pixelData;
    GLuint texIDStorage;
    UINT32 dirtyMask;
#if defined(COD2_X64)
    UINT32 surfaceCount;
#endif
} CDirect3DTextureClean;

#if defined(COD2_X64)
GLuint CDirect3DTexture_GetGLName(const void *texture)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &texture };
    GLuint macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetGLName", texture, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    return ((const CDirect3DTextureClean *)texture)->texIDStorage;
}
#endif

ULONG CDirect3DTexture_AddRef(const CDirect3DTexture *_this);
void ZN16CDirect3DTextureD0Ev(void *_this);
void ZN16CDirect3DTextureD1Ev(void *_this);

ULONG CDirect3DTexture_AddRef(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    ULONG macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_AddRef", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    return ++tex->refCount;
}

HRESULT CDirect3DTexture_QueryInterface(const CDirect3DTexture *_this, const IID *iid, void **ppvObj)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &iid, &ppvObj };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_QueryInterface", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    (void)iid;
    *ppvObj = (void *)_this;
    ((ULONG (*)(const void *))(*(void ***)_this)[1])(_this);
    return 0;
#else

    (void)iid;
    *ppvObj = (void *)_this;
    CDirect3DTexture_AddRef(_this);
    return 0;
#endif
}

ULONG CDirect3DTexture_Release(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    ULONG macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_Release", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    CDirect3DTextureClean *tex = (void *)_this;
    ULONG count = --tex->refCount;
    if (!count)
        ((void (*)(void *))tex->primaryVtable[23])(tex);
    return count;
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    ULONG rc = --tex->refCount;
    if (!rc) {
        ZN16CDirect3DTextureD0Ev((void *)_this);
    }
    return rc;
#endif
}

HRESULT CDirect3DTexture_GetLevelDesc(const CDirect3DTexture *_this, UINT Level, D3DSURFACE_DESC *pDesc)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &Level, &pDesc };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetLevelDesc", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    IDirect3DSurface9 *surface;
    HRESULT result = ((HRESULT (*)(const void *, UINT, IDirect3DSurface9 **))(*(void ***)_this)[18])(_this, Level, &surface);
    if (result < 0)
        return (HRESULT)0x8876086cu;
    result = ((HRESULT (*)(void *, D3DSURFACE_DESC *))(*(void ***)surface)[12])(surface, pDesc);
    ((ULONG (*)(void *))(*(void ***)surface)[2])(surface);
    return result;
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    HRESULT CDirect3DSurface_GetDesc(const CDirect3DSurface *_this, D3DSURFACE_DESC *pDesc);
    if (Level >= tex->levelCount)
        return -1;
    return CDirect3DSurface_GetDesc((CDirect3DSurface *)tex->surfaces[Level], pDesc);
#endif
}

HRESULT CDirect3DTexture_GetSurfaceLevel(const CDirect3DTexture *_this, UINT Level, IDirect3DSurface9 **ppSurfaceLevel)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &Level, &ppSurfaceLevel };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetSurfaceLevel", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    CDirect3DTextureClean *tex = (void *)_this;
    if (Level >= tex->surfaceCount)
        return (HRESULT)0x8876086cu;
    void *surface = tex->surfaces[Level];
    *ppSurfaceLevel = surface;
    ((ULONG (*)(void *))(*(void ***)surface)[1])(surface);
    return 0;
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    if (Level >= tex->levelCount)
        return -1;
    CDirect3DSurface *surface = (CDirect3DSurface *)tex->surfaces[Level];
    CDirect3DSurface_AddRef(surface);
    *ppSurfaceLevel = (IDirect3DSurface9 *)surface;
    return 0;
#endif
}

HRESULT CDirect3DTexture_LockRect(const CDirect3DTexture *_this, UINT Level, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &Level, &pLockedRect, &pRect, &Flags };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_LockRect", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    CDirect3DTextureClean *tex = (void *)_this;
    if (Level >= tex->surfaceCount)
        return (HRESULT)0x8876086cu;
    void *surface = tex->surfaces[Level];
    return ((HRESULT (*)(void *, D3DLOCKED_RECT *, const RECT *, DWORD))(*(void ***)surface)[13])(surface, pLockedRect, pRect, Flags);
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    HRESULT hr;
    HRESULT CDirect3DSurface_LockRect(const CDirect3DSurface *_this, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags);
    if (Level >= tex->levelCount)
        return -1;
    hr = CDirect3DSurface_LockRect((CDirect3DSurface *)tex->surfaces[Level], pLockedRect, pRect, Flags);
    if (hr == 0)
        tex->dirtyMask |= 1u << Level;
    return hr;
#endif
}

HRESULT CDirect3DTexture_UnlockRect(const CDirect3DTexture *_this, UINT Level)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &Level };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_UnlockRect", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    CDirect3DTextureClean *tex = (void *)_this;
    if (Level >= tex->surfaceCount)
        return (HRESULT)0x8876086cu;
    void *surface = tex->surfaces[Level];
    return ((HRESULT (*)(void *))(*(void ***)surface)[14])(surface);
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    CDirect3DSurface *surface;

    if (Level >= tex->levelCount)
        return -1;
    surface = (CDirect3DSurface *)tex->surfaces[Level];

    if (CDirect3DSurface_IsDirty(surface)) {
        int prevTex = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glBindTexture(GL_TEXTURE_2D, tex->texIDStorage);
        CDirect3DSurface_UpdateOpenGLSurfaceObject(surface, 0);
        glBindTexture(GL_TEXTURE_2D, prevTex);
    }

    tex->dirtyMask &= ~(1u << Level);

    return 0;
#endif
}

HRESULT CDirect3DTexture_AddDirtyRect(const CDirect3DTexture *_this, const RECT *pDirtyRect)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &pDirtyRect };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_AddDirtyRect", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

#if defined(COD2_X64)
    CDirect3DTextureClean *tex = (void *)_this;
    (void)pDirtyRect;
    for (UINT32 level = 0; level < tex->surfaceCount; ++level)
        CDirect3DSurface_SetDirty(tex->surfaces[level], 1);
    return 0;
#else

    (void)_this;
    (void)pDirtyRect;
    return 0;
#endif
}

DWORD CDirect3DTexture_SetLOD(const CDirect3DTexture *_this, DWORD LODNew)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &LODNew };
    DWORD macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_SetLOD", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)LODNew;
    return 0;
}
DWORD CDirect3DTexture_GetLOD(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    DWORD macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetLOD", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    return 0;
}

DWORD CDirect3DTexture_GetLevelCount(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    DWORD macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetLevelCount", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    return tex->levelCount;
}

D3DRESOURCETYPE CDirect3DTexture_GetType(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    D3DRESOURCETYPE macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetType", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    return D3DRTYPE_TEXTURE;
}
HRESULT CDirect3DTexture_SetAutoGenFilterType(const CDirect3DTexture *_this, D3DTEXTUREFILTERTYPE FilterType)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &FilterType };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_SetAutoGenFilterType", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)FilterType;
    return 0;
}
D3DTEXTUREFILTERTYPE CDirect3DTexture_GetAutoGenFilterType(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    D3DTEXTUREFILTERTYPE macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetAutoGenFilterType", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    return 0;
}
void CDirect3DTexture_GenerateMipSubLevels(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("CDirect3DTexture_GenerateMipSubLevels", _this, macArguments, NULL, 0))
        return;
#endif

    (void)_this;
}

void ZN16CDirect3DTextureD1Ev(void *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("ZN16CDirect3DTextureD1Ev", _this, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    CDirect3DTextureClean *tex = _this;
    tex->primaryVtable = (void **)vtbl_CDirect3DTexture;
    tex->secondaryVtable = vtbl_CDirect3DTexture_secondary;
    for (UINT32 level = 0; level < tex->surfaceCount; ++level) {
        void *surface = tex->surfaces[level];
        ((ULONG (*)(void *))(*(void ***)surface)[2])(surface);
    }
    free(tex->surfaces);
    free(tex->pixelData);
    ZN14COpenGLTextureD1Ev(&tex->secondaryVtable);
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    UINT32 i;

    tex->primaryVtable = vtbl_CDirect3DTexture;
    tex->secondaryVtable = vtbl_CDirect3DTexture_secondary;

    if (tex->surfaces) {
        for (i = 0; i < tex->levelCount; i++) {
            if (tex->surfaces[i])
                __ZdlPv(tex->surfaces[i]);
        }
        free(tex->surfaces);
        tex->surfaces = NULL;
    }

    if (tex->texIDStorage) {
#if COD2_HOSTED
        Host_ForgetTexture(tex->texIDStorage);
#endif
        glDeleteTextures(1, &tex->texIDStorage);
        tex->texIDStorage = 0;
    }

    free(tex->pixelData);
    tex->pixelData = NULL;
#endif
}

void ZN16CDirect3DTextureD0Ev(void *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("ZN16CDirect3DTextureD0Ev", _this, macArguments, NULL, 0))
        return;
#endif

    ZN16CDirect3DTextureD1Ev(_this);
    free(_this);
}

void ZN16CDirect3DTextureD2Ev(void *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("ZN16CDirect3DTextureD2Ev", _this, macArguments, NULL, 0))
        return;
#endif

    ZN16CDirect3DTextureD1Ev(_this);
}

void CDirect3DTexture_CDirect3DTexture(const CDirect3DTexture *_this, UINT32 Width, UINT32 Height, UINT32 Levels, DWORD Usage, D3DFORMAT Format)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &Width, &Height, &Levels, &Usage, &Format };
    if (MacShim_Dispatch("CDirect3DTexture_CDirect3DTexture", _this, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    CDirect3DTextureClean *tex = (void *)_this;
    UINT32 totalSize = 0, offset = 0, width = Width, height = Height;
    GLint previous;
    memset(tex, 0, sizeof(*tex));
    COpenGLTexture_InitNative(&tex->secondaryVtable, &tex->texIDStorage, Width, Height, 1);
    tex->primaryVtable = (void **)vtbl_CDirect3DTexture;
    tex->secondaryVtable = vtbl_CDirect3DTexture_secondary;
    tex->width = Width;
    tex->height = Height;
    tex->format = Format;
    tex->levelCount = Levels ? Levels : MacOpenGLUtils_GetNumTextureLevels(Width, Height, 1);
    tex->surfaceCount = Usage == 1 ? 1 : tex->levelCount;
    tex->surfaces = calloc(tex->surfaceCount, sizeof(*tex->surfaces));
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glBindTexture(GL_TEXTURE_2D, tex->texIDStorage);
    if (Usage == 1) {
        UINT32 allocationWidth = 1, allocationHeight = 1;
        for (UINT32 count = 0; allocationWidth < Width && count < 32; ++count)
            allocationWidth <<= 1;
        for (UINT32 count = 0; allocationHeight < Height && count < 32; ++count)
            allocationHeight <<= 1;
        totalSize = MacOpenGLUtils_GetImageSizeInBytes(allocationWidth, allocationHeight, 1, tex->levelCount, &Format);
    } else {
        for (UINT32 level = 0; level < tex->levelCount; ++level) {
            totalSize += (MacOpenGLUtils_GetImageSizeInBytes(width ? width : 1, height ? height : 1, 1, 1, &Format) + 31u) & ~31u;
            width >>= 1;
            height >>= 1;
        }
    }
    tex->pixelData = calloc(1, totalSize ? totalSize : 1);
    width = Width;
    height = Height;
    for (UINT32 level = 0; level < tex->surfaceCount; ++level) {
        UINT32 levelSize = (MacOpenGLUtils_GetImageSizeInBytes(width ? width : 1, height ? height : 1, 1, 1, &Format) + 31u) & ~31u;
        if (Usage != 1) {
            if (!width) width = 1;
            if (!height) height = 1;
        }
        void *surface = calloc(1, 128);
        CDirect3DSurface_CDirect3DSurface(surface, 0, 0, level, width, height, Format,
                                        tex->pixelData + offset, (void *)&tex->secondaryVtable);
        tex->surfaces[level] = surface;
        offset += levelSize;
        width >>= 1;
        height >>= 1;
    }
#if COD2_SYSTEM_SDK
    /* Native GL requires an explicit end for the engine's truncated chains. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, tex->surfaceCount - 1);
#endif
    glBindTexture(GL_TEXTURE_2D, previous);
    tex->refCount = 1;
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    UINT32 i, w, h, totalSize, offset;
    bool createGL = 0;
    GLenum internalFmt = 0, glFmt = 0, glType = 0;
    int prevTex = 0;

    (void)Usage;

    memset(tex, 0, sizeof(*tex));

    tex->primaryVtable = vtbl_CDirect3DTexture;
    tex->secondaryVtable = vtbl_CDirect3DTexture_secondary;
    tex->mpTexID = &tex->texIDStorage;
    tex->mTexWrapS = GL_REPEAT;
    tex->mTexWrapT = GL_REPEAT;
    tex->mTexMinFilter = GL_LINEAR;
    tex->mTexMagFilter = GL_LINEAR;
    tex->mTexAniso = 1.0f;
    tex->glWidth = Width;
    tex->glHeight = Height;
    tex->glDepth = 1;
    tex->refCount = 1;
    tex->width = Width;
    tex->height = Height;
    tex->format = Format;

    if (Levels == 0)
        tex->levelCount = MacOpenGLUtils_GetNumTextureLevels(Width, Height, 1);
    else
        tex->levelCount = Levels;

    if (tex->levelCount > MAX_MIP_LEVELS)
        tex->levelCount = MAX_MIP_LEVELS;

    MacOpenGLUtils_GetOpenGLTextureType(&createGL, &internalFmt, &glFmt, &glType, Format);

    glGenTextures(1, &tex->texIDStorage);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glBindTexture(GL_TEXTURE_2D, tex->texIDStorage);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
#if COD2_SYSTEM_SDK
    /* D3D allows a truncated mip chain; GL otherwise requires every level. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, tex->levelCount - 1);
#endif
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    totalSize = 0;
    w = Width;
    h = Height;
    for (i = 0; i < tex->levelCount; i++) {
        totalSize += MacOpenGLUtils_GetLevelSizeInBytes(w ? w : 1, h ? h : 1, 1, &Format);
        w >>= 1;
        h >>= 1;
    }
#if COD2_HOSTED
    if (Usage == HOST_STATIC_DXT)
        createGL = 0;
    else
#endif
        tex->pixelData = (byte *)calloc(1, totalSize ? totalSize : 1);

    tex->surfaces = (void **)calloc(tex->levelCount, sizeof(void *));
    offset = 0;
    w = Width;
    h = Height;
    for (i = 0; i < tex->levelCount; i++) {
        UINT32 levelW = w ? w : 1;
        UINT32 levelH = h ? h : 1;
        UINT32 levelSize = MacOpenGLUtils_GetLevelSizeInBytes(levelW, levelH, 1, &Format);
        void *surf = calloc(1, 128);
#if COD2_HOSTED
        CDirect3DSurface_CDirect3DSurface((CDirect3DSurface *)surf, 0, 0, i,
                                          levelW, levelH, Format, tex->pixelData ? tex->pixelData + offset : NULL, NULL);
#else
        CDirect3DSurface_CDirect3DSurface((CDirect3DSurface *)surf, 0, 0, i,
                                          levelW, levelH, Format, tex->pixelData + offset, NULL);
#endif

        {   /* set surface->owner = tex via typed setter (was surf+40, an x86
             * offset; on x64 that's surfaceMemory -> corrupted the pixel ptr). */
            extern void CDirect3DSurface_SetOwner(void *surf, void *owner);
            CDirect3DSurface_SetOwner(surf, tex);
        }
        tex->surfaces[i] = surf;

        if (createGL)
            CDirect3DSurface_CreateOpenGLSurfaceObject((CDirect3DSurface *)surf);

        offset += levelSize;
        w >>= 1;
        h >>= 1;
    }

    glBindTexture(GL_TEXTURE_2D, prevTex);
#endif
}

#if COD2_HOSTED
#include "CDirect3DTexture/01.inc"
#endif

void CDirect3DTexture_UpdateOpenGLSurfaces(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("CDirect3DTexture_UpdateOpenGLSurfaces", _this, macArguments, NULL, 0))
        return;
#endif

#if defined(COD2_X64)
    extern void CDirect3DTexture_UpdateOpenGLSurfacesNative(const CDirect3DTexture *, int);
    CDirect3DTextureClean *tex = (void *)_this;
    GLint previous;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glBindTexture(GL_TEXTURE_2D, tex->texIDStorage);
    CDirect3DTexture_UpdateOpenGLSurfacesNative(_this, 0);
    glBindTexture(GL_TEXTURE_2D, previous);
#else

    CDirect3DTextureClean *tex = (CDirect3DTextureClean *)_this;
    UINT32 dirtyMask;
#if defined(COD2_X64)
    UINT32 surfaceCount;
#endif
    unsigned int i;
    int prevTex = 0;

    dirtyMask = tex->dirtyMask;

    if (!dirtyMask || !tex->surfaces || !tex->texIDStorage)
        return;

    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glBindTexture(GL_TEXTURE_2D, tex->texIDStorage);

    for (i = 0; i < tex->levelCount; i++) {
        CDirect3DSurface *surf = (CDirect3DSurface *)tex->surfaces[i];
        if (!(dirtyMask & (1u << i)))
            continue;
        if (surf && CDirect3DSurface_IsDirty(surf))
            CDirect3DSurface_UpdateOpenGLSurfaceObject(surf, 0);
        tex->dirtyMask &= ~(1u << i);
    }

    glBindTexture(GL_TEXTURE_2D, prevTex);
#endif
}

HRESULT CDirect3DTexture_GetDevice(const CDirect3DTexture *_this, IDirect3DDevice9 **ppDevice)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &ppDevice };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetDevice", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)ppDevice;
    return 0;
}
HRESULT CDirect3DTexture_SetPrivateData(const CDirect3DTexture *_this, const GUID *refguid, const void *pData, DWORD SizeOfData, DWORD Flags)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &refguid, &pData, &SizeOfData, &Flags };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_SetPrivateData", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)refguid;
    (void)pData;
    (void)SizeOfData;
    (void)Flags;
    return 0;
}
HRESULT CDirect3DTexture_GetPrivateData(const CDirect3DTexture *_this, const GUID *refguid, void *pData, DWORD *pSizeOfData)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &refguid, &pData, &pSizeOfData };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetPrivateData", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)refguid;
    (void)pData;
    (void)pSizeOfData;
    return 0;
}
HRESULT CDirect3DTexture_FreePrivateData(const CDirect3DTexture *_this, const GUID *refguid)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &refguid };
    HRESULT macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_FreePrivateData", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)refguid;
    return 0;
}
DWORD CDirect3DTexture_SetPriority(const CDirect3DTexture *_this, DWORD PriorityNew)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &PriorityNew };
    DWORD macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_SetPriority", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    (void)PriorityNew;
    return 0;
}
DWORD CDirect3DTexture_GetPriority(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    DWORD macResult = { 0 };
    if (MacShim_Dispatch("CDirect3DTexture_GetPriority", _this, macArguments, &macResult, sizeof(macResult)))
        return macResult;
#endif

    (void)_this;
    return 0;
}
void CDirect3DTexture_PreLoad(const CDirect3DTexture *_this)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this };
    if (MacShim_Dispatch("CDirect3DTexture_PreLoad", _this, macArguments, NULL, 0))
        return;
#endif

    (void)_this;
}

fnptr_t vtbl_CDirect3DTexture[] = { (fnptr_t)CDirect3DTexture_QueryInterface, (fnptr_t)CDirect3DTexture_AddRef, (fnptr_t)CDirect3DTexture_Release, (fnptr_t)CDirect3DTexture_GetDevice, (fnptr_t)CDirect3DTexture_SetPrivateData, (fnptr_t)CDirect3DTexture_GetPrivateData, (fnptr_t)CDirect3DTexture_FreePrivateData, (fnptr_t)CDirect3DTexture_SetPriority, (fnptr_t)CDirect3DTexture_GetPriority, (fnptr_t)CDirect3DTexture_PreLoad, (fnptr_t)CDirect3DTexture_GetType, (fnptr_t)CDirect3DTexture_SetLOD, (fnptr_t)CDirect3DTexture_GetLOD, (fnptr_t)CDirect3DTexture_GetLevelCount, (fnptr_t)CDirect3DTexture_SetAutoGenFilterType, (fnptr_t)CDirect3DTexture_GetAutoGenFilterType, (fnptr_t)CDirect3DTexture_GenerateMipSubLevels, (fnptr_t)CDirect3DTexture_GetLevelDesc, (fnptr_t)CDirect3DTexture_GetSurfaceLevel, (fnptr_t)CDirect3DTexture_LockRect, (fnptr_t)CDirect3DTexture_UnlockRect, (fnptr_t)CDirect3DTexture_AddDirtyRect, (fnptr_t)ZN16CDirect3DTextureD1Ev, (fnptr_t)ZN16CDirect3DTextureD0Ev };

#if defined(COD2_X64)
void CDirect3DTexture_UpdateOpenGLSurfacesNative(const CDirect3DTexture *_this, int recreate)
{
#if MAC_METAL_NATIVE
    const void *macArguments[] = { &_this, &recreate };
    if (MacShim_Dispatch("CDirect3DTexture_UpdateOpenGLSurfacesNative", _this, macArguments, NULL, 0))
        return;
#endif

    CDirect3DTextureClean *tex = (void *)_this;
#if COD2_APPLE_SDK
    if (recreate)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, tex->surfaceCount - 1);
#endif
    for (UINT32 level = 0; level < tex->surfaceCount; ++level) {
        void *surface = tex->surfaces[level];
        int dirty = CDirect3DSurface_IsDirty(surface);
        if (dirty || recreate) {
            CDirect3DSurface_UpdateOpenGLSurfaceObject(surface, recreate != 0);
            CDirect3DSurface_SetDirty(surface, 0);
        }
    }
}
_Static_assert(sizeof(CDirect3DTextureClean) <= 0x168, "device texture allocation");
_Static_assert(__builtin_offsetof(CDirect3DTextureClean, refCount) == 3 * sizeof(void *) + 11 * sizeof(UINT32), "native texture prefix extent");
#endif
