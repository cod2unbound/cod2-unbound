#include "common_types.h"
#include "imports.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    void **vtablePrimary;
    void **vtableSecondary;
    unsigned char baseState[0x18c];
    ULONG refCount;
    unsigned char isBound;
} CDirect3DVertexShaderImpl;
typedef void (*fnptr_t)(void);
extern fnptr_t vtbl_CDirect3DVertexShader[];
extern fnptr_t vtbl_CDirect3DVertexShader_secondary[];

ULONG CDirect3DVertexShader_AddRef(const CDirect3DVertexShader *_this);
void ZN21CDirect3DVertexShaderD1Ev(const CDirect3DVertexShader *_this);
void ZN21CDirect3DVertexShaderD0Ev(const CDirect3DVertexShader *_this);
HRESULT CDirect3DVertexShader_QueryInterface(const CDirect3DVertexShader *_this, const IID *iid, unsigned char **ppvObj);
ULONG CDirect3DVertexShader_Release(const CDirect3DVertexShader *_this);
HRESULT CDirect3DVertexShader_GetDevice(const CDirect3DVertexShader *_this, IDirect3DDevice9 **ppDevice);
unsigned char CDirect3DVertexShader_CDirect3DVertexShader(const CDirect3DVertexShader *_this, const char *pSrcData);
#if defined(COD2_X64)
HRESULT CDirect3DVertexShader_GetFunction(const CDirect3DVertexShader *_this, void *pDstData, UINT *pSizeOfData);
#else
HRESULT CDirect3DVertexShader_GetFunction(const CDirect3DVertexShader *_this, UINT *pSizeOfData);
#endif

extern unsigned int COpenGLVertexProgram_COpenGLVertexProgram(const COpenGLVertexProgram *_this, const char *pSrcData);
#if defined(COD2_X64)
extern void ZN20COpenGLVertexProgramD2Ev(void *_this);
#else
extern void ZN20COpenGLVertexProgramD2Ev(void);
#endif

#if defined(COD2_X64)
/* DrawIndexedPrimitive reads the original secondary program base (+4) and
 * trailing byte (+0x198). Expose their native owners without i386 offsets. */
const COpenGLVertexProgram *CDirect3DVertexShader_GetProgramInfo(const CDirect3DVertexShader *_this)
{
    return (const COpenGLVertexProgram *)((const CDirect3DVertexShaderImpl *)_this)->baseState;
}

Bool CDirect3DVertexShader_GetDrawPointFlag(const CDirect3DVertexShader *_this)
{
    return ((const CDirect3DVertexShaderImpl *)_this)->isBound;
}

GLuint CDirect3DVertexShader_GetProgramId(const CDirect3DVertexShader *_this)
{
    return *(const GLuint *)((const CDirect3DVertexShaderImpl *)_this)->baseState;
}
#else
#if COD2_SYSTEM_SDK
GLuint CDirect3DVertexShader_GetProgramId(const CDirect3DVertexShader *_this)
{
    return *(const GLuint *)((const CDirect3DVertexShaderImpl *)_this)->baseState;
}
#endif
#endif

ULONG CDirect3DVertexShader_AddRef(const CDirect3DVertexShader *_this)
{
    CDirect3DVertexShaderImpl *shader;

    shader = (CDirect3DVertexShaderImpl *)_this;
    ++shader->refCount;
    return shader->refCount;
}

HRESULT CDirect3DVertexShader_QueryInterface(const CDirect3DVertexShader *_this, const IID *iid, unsigned char **ppvObj)
{
    (void)iid;

    *ppvObj = (unsigned char *)_this;
#if defined(COD2_X64)
    ((ULONG (*)(const void *))(*(void ***)_this)[1])(_this);
#else
    CDirect3DVertexShader_AddRef(_this);
#endif
    return 0;
}

ULONG CDirect3DVertexShader_Release(const CDirect3DVertexShader *_this)
{
    CDirect3DVertexShaderImpl *shader;
    ULONG refCount;

    shader = (CDirect3DVertexShaderImpl *)_this;
    refCount = --shader->refCount;
    if (!refCount) {
#if defined(COD2_X64)
        ((void (*)(const void *))shader->vtablePrimary[6])(_this);
#else
        ZN21CDirect3DVertexShaderD0Ev(_this);
#endif
    }

    return refCount;
}

void ZN21CDirect3DVertexShaderD1Ev(const CDirect3DVertexShader *_this)
{
    CDirect3DVertexShaderImpl *shader;

    shader = (CDirect3DVertexShaderImpl *)_this;
    shader->vtablePrimary = vtbl_CDirect3DVertexShader;
    shader->vtableSecondary = vtbl_CDirect3DVertexShader_secondary;
#if defined(COD2_X64)
    ZN20COpenGLVertexProgramD2Ev(shader->baseState);
#endif

}

void ZN21CDirect3DVertexShaderD0Ev(const CDirect3DVertexShader *_this)
{
    ZN21CDirect3DVertexShaderD1Ev(_this);
    free((void *)_this);
}

unsigned char CDirect3DVertexShader_CDirect3DVertexShader(const CDirect3DVertexShader *_this, const char *pSrcData)
{
    CDirect3DVertexShaderImpl *shader;

    shader = (CDirect3DVertexShaderImpl *)_this;
    memset(shader->baseState, 0, sizeof(shader->baseState));

    COpenGLVertexProgram_COpenGLVertexProgram(
        (const COpenGLVertexProgram *)shader->baseState, pSrcData);
    shader->vtablePrimary = vtbl_CDirect3DVertexShader;
    shader->vtableSecondary = vtbl_CDirect3DVertexShader_secondary;
    shader->isBound = 0;
    shader->refCount = 1;
    return 0;
}

HRESULT CDirect3DVertexShader_GetDevice(const CDirect3DVertexShader *_this, IDirect3DDevice9 **ppDevice)
{
    (void)_this;
    (void)ppDevice;
    return 0;
}

#if defined(COD2_X64)
HRESULT CDirect3DVertexShader_GetFunction(const CDirect3DVertexShader *_this, void *pDstData, UINT *pSizeOfData)
{
    (void)_this;
    (void)pDstData;
    (void)pSizeOfData;
    return 0;
}
#else
HRESULT CDirect3DVertexShader_GetFunction(const CDirect3DVertexShader *_this, UINT *pSizeOfData)
{
    (void)_this;
    (void)pSizeOfData;
    return 0;
}
#endif

#if defined(COD2_X64)
void ZThn4_N21CDirect3DVertexShaderD0Ev(void *p) {
 ZN21CDirect3DVertexShaderD0Ev((char *)p - offsetof(CDirect3DVertexShaderImpl, vtableSecondary)); }
void ZThn4_N21CDirect3DVertexShaderD1Ev(void *p) {
 ZN21CDirect3DVertexShaderD1Ev((char *)p - offsetof(CDirect3DVertexShaderImpl, vtableSecondary)); }
#else
void ZThn4_N21CDirect3DVertexShaderD0Ev(void *p) {
 ZN21CDirect3DVertexShaderD0Ev((char *)p - 4); }
void ZThn4_N21CDirect3DVertexShaderD1Ev(void *p) {
 ZN21CDirect3DVertexShaderD1Ev((char *)p - 4); }
#endif
fnptr_t vtbl_CDirect3DVertexShader[] = { (fnptr_t)CDirect3DVertexShader_QueryInterface, (fnptr_t)CDirect3DVertexShader_AddRef, (fnptr_t)CDirect3DVertexShader_Release, (fnptr_t)CDirect3DVertexShader_GetDevice, (fnptr_t)CDirect3DVertexShader_GetFunction, (fnptr_t)ZN21CDirect3DVertexShaderD1Ev, (fnptr_t)ZN21CDirect3DVertexShaderD0Ev };
fnptr_t vtbl_CDirect3DVertexShader_secondary[] = { (fnptr_t)ZThn4_N21CDirect3DVertexShaderD1Ev, (fnptr_t)ZThn4_N21CDirect3DVertexShaderD0Ev };
