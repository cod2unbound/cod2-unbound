#include "common_types.h"
#include "imports.h"
#if defined(COD2_X64)
#define CVAOPacketKey uintptr_t
#else
#define CVAOPacketKey UINT32
#endif

#if defined(COD2_X64)
#include "lp64_gl_state.h"
#else
typedef struct {
    void **vtable;
    bool mEnabled;
    bool mNeedsValidation;
    unsigned short padding;
    GLint mVSize;
    GLenum mVType;
    GLsizei mStride;
    const void *mpStream;
} CBaseVAImpl;
#endif

#if defined(COD2_X64)
typedef COpenGLVAONative CVAOPacketImpl;
#define mCode mpVAStart
#define mReserved0C mSize
#else
typedef struct {
    void **vtable;
    GLuint *mpVAOID;
    UINT32 mCode;
    UINT32 mReserved0C;
    CBaseVAImpl mColorArray;
    CBaseVAImpl mSecondaryColorArray;
    CBaseVAImpl mNormalArray;
    CBaseVAImpl mVertexArray;
    CBaseVAImpl mTexCoordArrays[8];
#if defined(COD2_X64)
    VertexProgramStreamStateNative mGenericArrays[16];
#else
    VertexProgramStreamState mGenericArrays[16];
#endif
} CVAOPacketImpl;
#endif

typedef struct CVAOPacketRbTreeNodeBase {
    int _M_color;
    struct CVAOPacketRbTreeNodeBase *_M_parent;
    struct CVAOPacketRbTreeNodeBase *_M_left;
    struct CVAOPacketRbTreeNodeBase *_M_right;
} CVAOPacketRbTreeNodeBase;

#if defined(COD2_X64)
typedef struct {
    CVAOPacketRbTreeNodeBase *_M_node;
} CVAOPacketRbTreeIterator;
#endif

typedef struct {
    CVAOPacketRbTreeNodeBase _M_base;
    CVAOPacketKey first;
    CVAOPacketImpl second;
} CVAOPacketRbTreeNode;

typedef struct {
    CVAOPacketKey first;
    CVAOPacketImpl second;
} CVAOPacketKeyValue;

typedef struct {
    int _M_key_compare_padding;
    CVAOPacketRbTreeNodeBase _M_header;
#if defined(COD2_X64)
    size_t _M_node_count;
#else
    UINT32 _M_node_count;
#endif
} CVAOPacketRbTree;

typedef struct {
    void (*deletingDtor)(void *);
    void (*completeDtor)(void *);
    bool (*isFixedFunction)(const CVAOPacket *);
} CVAOPacketVTable;

#if defined(COD2_X64)
extern void *imp__ZN7COpenGL7sOpenGLE;
#define COpenGL_sOpenGLE ((unsigned char *)imp__ZN7COpenGL7sOpenGLE)
#else
extern unsigned char COpenGL_sOpenGLE[];
#endif
extern VAOStatus CVAOPacket_sVAOStatus;
extern UINT32 CVAOPacket_sCurrentPacket;
#if defined(COD2_X64)
/* The current-packet selector wraps at one. Stub globals have ILP32 storage. */
static CVAOPacketImpl s_nativeGenericPacket[1];
/* Mac's load-time initializer installs the empty-tree sentinel. Native
 * buffer destruction can release cached ranges before any GL initialization. */
static CVAOPacketRbTree s_nativeAllPackets = {
    ._M_header = {
        ._M_color = 0,
        ._M_parent = NULL,
        ._M_left = &s_nativeAllPackets._M_header,
        ._M_right = &s_nativeAllPackets._M_header
    },
    ._M_node_count = 0
};
#define CVAOPacket_sGenericPacket ((unsigned char *)s_nativeGenericPacket)
#define CVAOPacket_sAllPackets ((unsigned char *)&s_nativeAllPackets)
#else
extern unsigned char CVAOPacket_sGenericPacket[];
extern unsigned char CVAOPacket_sAllPackets[];
#endif
typedef void (*fnptr_t)(void);
extern fnptr_t vtbl_CVAOPacket[];

extern void *imp_g_VAOID;

void __ZdlPv(void *ptr);
void CBaseVA_Reset(const CBaseVA *_this);
void COpenGLVAO_COpenGLVAO(const COpenGLVAO *_this);
void COpenGLVAO_CreateNewBinding(const COpenGLVAO *_this);
void ZN10COpenGLVAOD2Ev(const COpenGLVAO *_this);
unsigned int COpenGL_SetVAO(const COpenGL *_this, const COpenGLVAO *VAO, int IsFixedFunction, int ForceValidation);
UINT32 COpenGLVAO_GetCode(const COpenGLVAO *_this);
bool ZNK10COpenGLVAOeqERKS_(const COpenGLVAO *_this, const COpenGLVAO *v);
unsigned int COpenGL_ReleaseVAOBinding(const COpenGL *_this, const GLuint *TexID);

void *__Znwm(size_t size);
void __ZSt29_Rb_tree_insert_and_rebalancebPSt18_Rb_tree_node_baseS0_RS_(int insert_left, void *x, void *p, void *header);
void *__ZSt28_Rb_tree_rebalance_for_erasePSt18_Rb_tree_node_baseRS_(void *z, void *header);
void *__ZSt18_Rb_tree_incrementPSt18_Rb_tree_node_base(void *node);

static CVAOPacketImpl *CVAOPacket_GetGenericPacket(UINT32 index)
{
    return (CVAOPacketImpl *)(CVAOPacket_sGenericPacket + index * sizeof(CVAOPacketImpl));
}

static CVAOPacketRbTreeNode *CVAOPacket_GetTreeNode(CVAOPacketRbTreeNodeBase *node)
{
    return (CVAOPacketRbTreeNode *)node;
}

static const CVAOPacketRbTreeNode *CVAOPacket_GetConstTreeNode(const CVAOPacketRbTreeNodeBase *node)
{
    return (const CVAOPacketRbTreeNode *)node;
}

#if defined(COD2_X64)
COpenGLVAONative *CVAOPacket_GetCurrentGenericNative(void)
{
    return CVAOPacket_GetGenericPacket(CVAOPacket_sCurrentPacket);
}
#endif

static const CVAOPacketVTable *CVAOPacket_GetVTable(const CVAOPacket *packet)
{
    return *(const CVAOPacketVTable *const *)packet;
}

static void CVAOPacket_AdvanceCurrentPacket(void)
{
    UINT32 nextPacket;

    nextPacket = CVAOPacket_sCurrentPacket + 1;
    CVAOPacket_sCurrentPacket = (nextPacket == 1) ? 0 : nextPacket;
}

void CVAOPacket_CVAOPacket(const CVAOPacket *_this);
void ZN10CVAOPacketD2Ev(const CVAOPacket *_this);
void ZN10CVAOPacketD1Ev(const CVAOPacket *_this);
void ZN10CVAOPacketD0Ev(const CVAOPacket *_this);
void CVAOPacket_SetVAO(const CVAOPacket *_this, int bIsCached);
void CVAOPacket_SetGenericVAO(int IsFixedFunction, int ForceValidation);
void CVAOPacket_InitializeGenericVAO(void);
void CVAOPacket_ReleaseBuffer(const void *p, UINT32 Length);
bool CVAOPacket_IsCached(CVAOPacket *v);
void CVAOPacket_Cache(CVAOPacket *v);
void CVAOPacket_Shutdown(void);
static void __static_initialization_and_destruction_0(int __initialize_p, int __priority);
static void GLOBAL__D__ZN10CVAOPacket10sVAOStatusE(void);
static void GLOBAL__I__ZN10CVAOPacket10sVAOStatusE(void);
bool CVAOPacket_IsFixedFunction(const CVAOPacket *_this);
CVAOPacketRbTreeNodeBase *ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE11lower_boundERS1_(const CVAOPacketRbTree *tree, const CVAOPacketKey *key);
CVAOPacketRbTreeNodeBase *ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE11upper_boundERS1_(const CVAOPacketRbTree *tree, const CVAOPacketKey *key);
#if defined(COD2_X64)
CVAOPacketRbTreeIterator ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE9_M_insertEPSt18_Rb_tree_node_baseSB_RKS3_(CVAOPacketRbTree *tree, CVAOPacketRbTreeNodeBase *x, CVAOPacketRbTreeNodeBase *parent, const CVAOPacketKeyValue *kv);
#else
void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE9_M_insertEPSt18_Rb_tree_node_baseSB_RKS3_(void);
#endif
#if defined(COD2_X64)
CVAOPacketRbTreeIterator ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE12insert_equalERKS3_(CVAOPacketRbTree *tree, const CVAOPacketKeyValue *kv);
void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E(CVAOPacketRbTree *tree, CVAOPacketRbTreeNode *node);
#else
void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE12insert_equalERKS3_(void);
void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E(void);
#endif

void CVAOPacket_CVAOPacket(const CVAOPacket *_this)
{
    CVAOPacketImpl *packet;

    packet = (CVAOPacketImpl *)_this;
    COpenGLVAO_COpenGLVAO((const COpenGLVAO *)packet);
    packet->vtable = vtbl_CVAOPacket;
}

void ZN10CVAOPacketD2Ev(const CVAOPacket *_this)
{
    CVAOPacketImpl *packet;

    packet = (CVAOPacketImpl *)_this;
    packet->vtable = vtbl_CVAOPacket;
    ZN10COpenGLVAOD2Ev((const COpenGLVAO *)packet);
}

void ZN10CVAOPacketD1Ev(const CVAOPacket *_this)
{
    ZN10CVAOPacketD2Ev(_this);
}

void ZN10CVAOPacketD0Ev(const CVAOPacket *_this)
{
    ZN10CVAOPacketD2Ev(_this);
    __ZdlPv((void *)_this);
}

void CVAOPacket_SetVAO(const CVAOPacket *_this, int bIsCached)
{
    bool isFixedFunction;

    CVAOPacket_sVAOStatus = bIsCached ? USING_CACHED_VAO : USING_VIRGIN_VAO;
    isFixedFunction = CVAOPacket_GetVTable(_this)->isFixedFunction(_this);
    COpenGL_SetVAO((const COpenGL *)COpenGL_sOpenGLE,
                   (const COpenGLVAO *)_this,
                   isFixedFunction,
                   0);
}

void CVAOPacket_SetGenericVAO(int IsFixedFunction, int ForceValidation)
{
    CVAOPacket_sVAOStatus = USING_GENERIC_VAO;
    COpenGL_SetVAO((const COpenGL *)COpenGL_sOpenGLE,
                   (const COpenGLVAO *)CVAOPacket_GetGenericPacket(CVAOPacket_sCurrentPacket),
                   IsFixedFunction,
                   ForceValidation);
    CVAOPacket_AdvanceCurrentPacket();
}

void CVAOPacket_InitializeGenericVAO(void)
{
#if !defined(COD2_X64)
    CVAOPacketRbTree *allPackets;
#endif
    CVAOPacketImpl *genericPacket;
    int i;

#if !defined(COD2_X64)
    allPackets = (CVAOPacketRbTree *)CVAOPacket_sAllPackets;
#endif
    genericPacket = CVAOPacket_GetGenericPacket(0);

#if defined(COD2_X64)
    /* Native startup does not run the old C++ initializer. This constructor
     * only installs object metadata; the GL binding is created below. */
    if (genericPacket->vtable == NULL)
        CVAOPacket_CVAOPacket((const CVAOPacket *)genericPacket);
#endif

#if !defined(COD2_X64)
    allPackets->_M_node_count = 0;
    allPackets->_M_header._M_color = 0;
    allPackets->_M_header._M_parent = NULL;
    allPackets->_M_header._M_left = &allPackets->_M_header;
    allPackets->_M_header._M_right = &allPackets->_M_header;
#endif

    genericPacket->mpVAOID = NULL;
    genericPacket->mCode = 0;
    genericPacket->mReserved0C = 0;

    CBaseVA_Reset((const CBaseVA *)&genericPacket->mColorArray);
    CBaseVA_Reset((const CBaseVA *)&genericPacket->mSecondaryColorArray);
    CBaseVA_Reset((const CBaseVA *)&genericPacket->mNormalArray);
    CBaseVA_Reset((const CBaseVA *)&genericPacket->mVertexArray);
    for (i = 0; i < 8; ++i) {
        CBaseVA_Reset((const CBaseVA *)&genericPacket->mTexCoordArrays[i]);
    }

    for (i = 0; i < 16; ++i) {
        genericPacket->mGenericArrays[i].mNeedsValidation = 1;
        genericPacket->mGenericArrays[i].mEnabled = 0;
        genericPacket->mGenericArrays[i].mVSize = 4;
        genericPacket->mGenericArrays[i].mVType = 0x1406;
        genericPacket->mGenericArrays[i].mNormalized = 0;
        genericPacket->mGenericArrays[i].mStride = 0;
        genericPacket->mGenericArrays[i].mpStream = NULL;
    }

    COpenGLVAO_CreateNewBinding((const COpenGLVAO *)genericPacket);
    CVAOPacket_sVAOStatus = USING_GENERIC_VAO;
    COpenGL_SetVAO((const COpenGL *)COpenGL_sOpenGLE,
                   (const COpenGLVAO *)CVAOPacket_GetGenericPacket(CVAOPacket_sCurrentPacket),
                   1,
                   1);
    CVAOPacket_AdvanceCurrentPacket();
    glVertexArrayParameteriAPPLE(0x851f, 0x85bf);
}

static void CopyBaseVA(CBaseVAImpl *dst, const CBaseVAImpl *src)
{
    dst->mEnabled = src->mEnabled;
    dst->mNeedsValidation = src->mNeedsValidation;
    dst->mVSize = src->mVSize;
    dst->mVType = src->mVType;
    dst->mStride = src->mStride;
    dst->mpStream = src->mpStream;
}

#if defined(COD2_X64)
static void CopyGenericArray(VertexProgramStreamStateNative *dst, const VertexProgramStreamStateNative *src)
#else
static void CopyGenericArray(VertexProgramStreamState *dst, const VertexProgramStreamState *src)
#endif
{
    dst->mNeedsValidation = src->mNeedsValidation;
    dst->mEnabled = src->mEnabled;
    dst->mVSize = src->mVSize;
    dst->mVType = src->mVType;
    dst->mNormalized = src->mNormalized;
    dst->mStride = src->mStride;
#if defined(COD2_X64)
    dst->mpStream = src->mpStream;
#endif
}

#if defined(COD2_X64)
/* Mac copy constructor 0x2f10ce copies values but installs each base vtable. */
static void CVAOPacket_CopyConstruct(CVAOPacketImpl *dst, const CVAOPacketImpl *src)
{
    int i;
    CVAOPacket_CVAOPacket((const CVAOPacket *)dst);
    dst->mpVAOID = src->mpVAOID;
    dst->mCode = src->mCode;
    dst->mReserved0C = src->mReserved0C;
    CopyBaseVA(&dst->mColorArray, &src->mColorArray);
    CopyBaseVA(&dst->mSecondaryColorArray, &src->mSecondaryColorArray);
    CopyBaseVA(&dst->mNormalArray, &src->mNormalArray);
    CopyBaseVA(&dst->mVertexArray, &src->mVertexArray);
    for (i = 0; i < 8; ++i)
        CopyBaseVA(&dst->mTexCoordArrays[i], &src->mTexCoordArrays[i]);
    for (i = 0; i < 16; ++i)
        CopyGenericArray(&dst->mGenericArrays[i], &src->mGenericArrays[i]);
}
#endif

void CVAOPacket_ReleaseBuffer(const void *p, UINT32 Length)
{
    CVAOPacketRbTree *allPackets;
    CVAOPacketRbTreeNodeBase *header;
    CVAOPacketRbTreeNodeBase *iter;
    const unsigned char *pStart;
    const unsigned char *pEnd;

    pStart = (const unsigned char *)p;
    pEnd = pStart + Length;
    allPackets = (CVAOPacketRbTree *)CVAOPacket_sAllPackets;
    header = &allPackets->_M_header;
    iter = allPackets->_M_header._M_left;

    while (iter != header) {
        CVAOPacketRbTreeNode *treeNode;
        CVAOPacketImpl *packet;
        const unsigned char *packetStart;
        int found;
        int j;

        treeNode = CVAOPacket_GetTreeNode(iter);
        packet = &treeNode->second;
        packetStart = (const unsigned char *)packet->mVertexArray.mpStream;
        found = 0;

        if (packetStart >= pStart && packetStart < pEnd) {
            found = 1;
        }

        if (!found) {
            for (j = 0; j < 16; j++) {
                const unsigned char *streamPtr = (const unsigned char *)packet->mGenericArrays[j].mpStream;
                if (streamPtr >= pStart && streamPtr < pEnd) {
                    found = 1;
                    break;
                }
            }
        }

        if (found) {
            CVAOPacketRbTreeNodeBase *nextIter;
            GLuint *g_VAOID_ptr;
            GLuint *packetVAOID;

            g_VAOID_ptr = *(GLuint **)&imp_g_VAOID;
            packetVAOID = packet->mpVAOID;

            if (g_VAOID_ptr && packetVAOID && *g_VAOID_ptr == *packetVAOID) {
                *g_VAOID_ptr = 0xFFFFFFFF;
            }

            COpenGL_ReleaseVAOBinding(
                (const COpenGL *)COpenGL_sOpenGLE,
                (const GLuint *)packetVAOID);
            packet->mpVAOID = NULL;

            nextIter = (CVAOPacketRbTreeNodeBase *)__ZSt18_Rb_tree_incrementPSt18_Rb_tree_node_base(iter);

            {
                CVAOPacketRbTreeNodeBase *erased;
                erased = (CVAOPacketRbTreeNodeBase *)__ZSt28_Rb_tree_rebalance_for_erasePSt18_Rb_tree_node_baseRS_(iter, header);

#if defined(COD2_X64)
                (&((CVAOPacketRbTreeNode *)erased)->second)->vtable = vtbl_CVAOPacket;
#else
                ((CVAOPacketImpl *)((unsigned char *)erased + 0x14))->vtable = vtbl_CVAOPacket;
#endif
#if defined(COD2_X64)
                ZN10COpenGLVAOD2Ev((const COpenGLVAO *)&((CVAOPacketRbTreeNode *)erased)->second);
#else
                ZN10COpenGLVAOD2Ev((const COpenGLVAO *)((unsigned char *)erased + 0x14));
#endif

                __ZdlPv(erased);
            }

            allPackets->_M_node_count--;

            iter = nextIter;
        } else {
            iter = (CVAOPacketRbTreeNodeBase *)__ZSt18_Rb_tree_incrementPSt18_Rb_tree_node_base(iter);
        }
    }
}

bool CVAOPacket_IsCached(CVAOPacket *v)
{
    CVAOPacketKey Code;
    CVAOPacketRbTree *allPackets;
    CVAOPacketRbTreeNodeBase *lower;
    CVAOPacketRbTreeNodeBase *upper;
    CVAOPacketRbTreeNodeBase *iter;
    CVAOPacketRbTreeNodeBase *header;

    allPackets = (CVAOPacketRbTree *)CVAOPacket_sAllPackets;
    header = &allPackets->_M_header;

#if defined(COD2_X64)
    Code = (uintptr_t)((const CVAOPacketImpl *)v)->mpVAStart;
#else
    Code = COpenGLVAO_GetCode((const COpenGLVAO *)v);
#endif

    upper = ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE11upper_boundERS1_(allPackets, &Code);
    lower = ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE11lower_boundERS1_(allPackets, &Code);

    for (iter = lower; iter != upper; iter = (CVAOPacketRbTreeNodeBase *)__ZSt18_Rb_tree_incrementPSt18_Rb_tree_node_base(iter)) {
        CVAOPacketImpl *cachedPacket;

#if defined(COD2_X64)
        cachedPacket = (&((CVAOPacketRbTreeNode *)iter)->second);
#else
        cachedPacket = (CVAOPacketImpl *)((unsigned char *)iter + 0x14);
#endif

        if (ZNK10COpenGLVAOeqERKS_((const COpenGLVAO *)cachedPacket, (const COpenGLVAO *)v)) {
            CVAOPacketImpl *vPacket;
            int j;

            if (cachedPacket->mpVAOID == NULL) {
                return 0;
            }

            vPacket = (CVAOPacketImpl *)v;

            vPacket->mpVAOID = cachedPacket->mpVAOID;

            CopyBaseVA(&vPacket->mColorArray, &cachedPacket->mColorArray);

            CopyBaseVA(&vPacket->mSecondaryColorArray, &cachedPacket->mSecondaryColorArray);

            CopyBaseVA(&vPacket->mNormalArray, &cachedPacket->mNormalArray);

            CopyBaseVA(&vPacket->mVertexArray, &cachedPacket->mVertexArray);

            for (j = 0; j < 8; j++) {
                CopyBaseVA(&vPacket->mTexCoordArrays[j], &cachedPacket->mTexCoordArrays[j]);
            }

            for (j = 0; j < 16; j++) {
                CopyGenericArray(&vPacket->mGenericArrays[j], &cachedPacket->mGenericArrays[j]);
            }

            {
                CVAOPacketRbTreeNodeBase *erased;
                erased = (CVAOPacketRbTreeNodeBase *)__ZSt28_Rb_tree_rebalance_for_erasePSt18_Rb_tree_node_baseRS_(iter, header);

#if defined(COD2_X64)
                (&((CVAOPacketRbTreeNode *)erased)->second)->vtable = vtbl_CVAOPacket;
#else
                ((CVAOPacketImpl *)((unsigned char *)erased + 0x14))->vtable = vtbl_CVAOPacket;
#endif
#if defined(COD2_X64)
                ZN10COpenGLVAOD2Ev((const COpenGLVAO *)&((CVAOPacketRbTreeNode *)erased)->second);
#else
                ZN10COpenGLVAOD2Ev((const COpenGLVAO *)((unsigned char *)erased + 0x14));
#endif

                __ZdlPv(erased);
            }

            allPackets->_M_node_count--;

            return 1;
        }
    }

    return 0;
}

void CVAOPacket_Cache(CVAOPacket *v)
{

    CVAOPacketKey Code;
#if defined(COD2_X64)
    CVAOPacketKeyValue newValue, insertValue;
    unsigned char *NewPacketBuf = (unsigned char *)&newValue;
    unsigned char *InsertBuf = (unsigned char *)&insertValue;
#else
    unsigned char NewPacketBuf[sizeof(CVAOPacketImpl) + 4];
    unsigned char InsertBuf[sizeof(CVAOPacketImpl) + 4];
#endif
    CVAOPacketImpl *newPacket;
    CVAOPacketImpl *insertPacket;
    CVAOPacketKey *codePtr;

#if defined(COD2_X64)
    Code = (uintptr_t)((const CVAOPacketImpl *)v)->mpVAStart;
#else
    Code = COpenGLVAO_GetCode((const COpenGLVAO *)v);
#endif

#if defined(COD2_X64)
    newPacket = &newValue.second;
#else
    newPacket = (CVAOPacketImpl *)(NewPacketBuf + 4);
#endif
#if defined(COD2_X64)
    CVAOPacket_CopyConstruct(newPacket, (const CVAOPacketImpl *)v);
#else
    CVAOPacket_CVAOPacket((const CVAOPacket *)newPacket);
#endif

    codePtr = (CVAOPacketKey *)NewPacketBuf;
    *codePtr = Code;

#if defined(COD2_X64)
    insertPacket = &insertValue.second;
#else
    insertPacket = (CVAOPacketImpl *)(InsertBuf + 4);
#endif
#if defined(COD2_X64)
    CVAOPacket_CopyConstruct(insertPacket, newPacket);
#else
    CVAOPacket_CVAOPacket((const CVAOPacket *)insertPacket);
#endif

    *(CVAOPacketKey *)InsertBuf = Code;

    {

#if defined(COD2_X64)
        ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE12insert_equalERKS3_(&s_nativeAllPackets, &insertValue);
#else
        typedef void (*insert_equal_fn)(void *tree, void *kv);
        insert_equal_fn fn = (insert_equal_fn)ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE12insert_equalERKS3_;
        fn(CVAOPacket_sAllPackets, InsertBuf);
#endif
    }

    insertPacket->vtable = vtbl_CVAOPacket;
    ZN10COpenGLVAOD2Ev((const COpenGLVAO *)insertPacket);

    newPacket->vtable = vtbl_CVAOPacket;
    ZN10COpenGLVAOD2Ev((const COpenGLVAO *)newPacket);
}

void CVAOPacket_Shutdown(void)
{
    CVAOPacketRbTree *allPackets;
    CVAOPacketRbTreeNodeBase *root;
    CVAOPacketRbTreeNodeBase *header;

    allPackets = (CVAOPacketRbTree *)CVAOPacket_sAllPackets;
    header = &allPackets->_M_header;
    root = allPackets->_M_header._M_parent;

    while (root != NULL) {
        CVAOPacketRbTreeNodeBase *left;

        {
#if defined(COD2_X64)
            ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E(allPackets, (CVAOPacketRbTreeNode *)root->_M_right);
#else
            typedef void (*erase_fn)(void *tree, void *node);
            erase_fn fn = (erase_fn)ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E;
            fn(CVAOPacket_sAllPackets, root->_M_right);
#endif
        }

        left = root->_M_left;

        {
#if defined(COD2_X64)
            CVAOPacketImpl *packet = (&((CVAOPacketRbTreeNode *)root)->second);
#else
            CVAOPacketImpl *packet = (CVAOPacketImpl *)((unsigned char *)root + 0x14);
#endif
            packet->vtable = vtbl_CVAOPacket;
            ZN10COpenGLVAOD2Ev((const COpenGLVAO *)packet);
        }
        __ZdlPv(root);

        root = left;
    }

    allPackets->_M_header._M_left = header;
    allPackets->_M_header._M_parent = NULL;
    allPackets->_M_header._M_right = header;
    allPackets->_M_node_count = 0;

    CVAOPacket_sVAOStatus = UNINITIALIZED_VAO_STATUS;
}

static void __static_initialization_and_destruction_0(int __initialize_p, int __priority)
{
    CVAOPacketRbTree *allPackets;

    if (__priority != 0xffff) {
        return;
    }

    if (__initialize_p == 1) {
        allPackets = (CVAOPacketRbTree *)CVAOPacket_sAllPackets;
        allPackets->_M_node_count = 0;
        allPackets->_M_header._M_color = 0;
        allPackets->_M_header._M_parent = NULL;
        allPackets->_M_header._M_left = &allPackets->_M_header;
        allPackets->_M_header._M_right = &allPackets->_M_header;
        CVAOPacket_CVAOPacket((const CVAOPacket *)CVAOPacket_sGenericPacket);
        return;
    }

    if (__initialize_p == 0) {
#if defined(COD2_X64)
        CVAOPacketImpl *packet = CVAOPacket_GetGenericPacket(0);
        ((void (*)(void *))packet->vtable[0])(packet);
        allPackets = (CVAOPacketRbTree *)CVAOPacket_sAllPackets;
        ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E(
            allPackets, (CVAOPacketRbTreeNode *)allPackets->_M_header._M_parent);
#else
        ZN10CVAOPacketD2Ev((const CVAOPacket *)CVAOPacket_sGenericPacket);
        CVAOPacket_Shutdown();
#endif
    }
}

void GLOBAL__D__ZN10CVAOPacket10sVAOStatusE(void)
{
    __static_initialization_and_destruction_0(0, 0xffff);
}

void GLOBAL__I__ZN10CVAOPacket10sVAOStatusE(void)
{
    __static_initialization_and_destruction_0(1, 0xffff);
}

bool CVAOPacket_IsFixedFunction(const CVAOPacket *_this)
{
    (void)_this;
    return 1;
}

bool CVAOPacketFixedFunction_IsFixedFunction(const CVAOPacket *_this)
{
    (void)_this;
    return 1;
}

bool CVAOPacketProgrammable_IsFixedFunction(const CVAOPacket *_this)
{
    (void)_this;
    return 0;
}

#if defined(COD2_X64)
extern void *imp___ZTV23CVAOPacketFixedFunction;
extern void *imp___ZTV22CVAOPacketProgrammable;

void ZN23CVAOPacketFixedFunctionD1Ev(const CVAOPacket *_this)
{
    ((CVAOPacketImpl *)_this)->vtable =
        (void **)((char *)imp___ZTV23CVAOPacketFixedFunction + 2 * sizeof(void *));
    ZN10CVAOPacketD2Ev(_this);
}

void ZN23CVAOPacketFixedFunctionD0Ev(const CVAOPacket *_this)
{
    ZN23CVAOPacketFixedFunctionD1Ev(_this);
    __ZdlPv((void *)_this);
}

void ZN22CVAOPacketProgrammableD1Ev(const CVAOPacket *_this)
{
    ((CVAOPacketImpl *)_this)->vtable =
        (void **)((char *)imp___ZTV22CVAOPacketProgrammable + 2 * sizeof(void *));
    ZN10CVAOPacketD2Ev(_this);
}

void ZN22CVAOPacketProgrammableD0Ev(const CVAOPacket *_this)
{
    ZN22CVAOPacketProgrammableD1Ev(_this);
    __ZdlPv((void *)_this);
}
#else
void ZN23CVAOPacketFixedFunctionD1Ev(void) {}
void ZN23CVAOPacketFixedFunctionD0Ev(void) {}
void ZN22CVAOPacketProgrammableD1Ev(void) {}
void ZN22CVAOPacketProgrammableD0Ev(void) {}
#endif

CVAOPacketRbTreeNodeBase *ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE11lower_boundERS1_(const CVAOPacketRbTree *tree, const CVAOPacketKey *key)
{
    CVAOPacketRbTreeNodeBase *x;
    CVAOPacketRbTreeNodeBase *y;

    x = tree->_M_header._M_parent;
    y = (CVAOPacketRbTreeNodeBase *)&tree->_M_header;
    while (x) {
        if (CVAOPacket_GetConstTreeNode(x)->first >= *key) {
            y = x;
            x = x->_M_left;
        } else {
            x = x->_M_right;
        }
    }

    return y;
}

CVAOPacketRbTreeNodeBase *ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE11upper_boundERS1_(const CVAOPacketRbTree *tree, const CVAOPacketKey *key)
{
    CVAOPacketRbTreeNodeBase *x;
    CVAOPacketRbTreeNodeBase *y;

    x = tree->_M_header._M_parent;
    y = (CVAOPacketRbTreeNodeBase *)&tree->_M_header;
    while (x) {
        if (*key < CVAOPacket_GetConstTreeNode(x)->first) {
            y = x;
            x = x->_M_left;
        } else {
            x = x->_M_right;
        }
    }

    return y;
}

#if defined(COD2_X64)
CVAOPacketRbTreeIterator ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE9_M_insertEPSt18_Rb_tree_node_baseSB_RKS3_(CVAOPacketRbTree *tree, CVAOPacketRbTreeNodeBase *x, CVAOPacketRbTreeNodeBase *parent, const CVAOPacketKeyValue *kv)
{
    CVAOPacketRbTreeNode *node = __Znwm(sizeof(*node));
    node->first = kv->first;
    CVAOPacket_CopyConstruct(&node->second, &kv->second);
    int insertLeft = x != NULL || parent == &tree->_M_header ||
        kv->first < CVAOPacket_GetConstTreeNode(parent)->first;
    __ZSt29_Rb_tree_insert_and_rebalancebPSt18_Rb_tree_node_baseS0_RS_(
        insertLeft, node, parent, &tree->_M_header);
    ++tree->_M_node_count;
    return (CVAOPacketRbTreeIterator){ &node->_M_base };
}
#else
void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE9_M_insertEPSt18_Rb_tree_node_baseSB_RKS3_(void)
{

    return;
}

#endif

#if defined(COD2_X64)
CVAOPacketRbTreeIterator ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE12insert_equalERKS3_(CVAOPacketRbTree *tree, const CVAOPacketKeyValue *kv)
{
    CVAOPacketRbTreeNodeBase *parent = &tree->_M_header;
    CVAOPacketRbTreeNodeBase *node = tree->_M_header._M_parent;
    while (node) {
        parent = node;
        node = kv->first < CVAOPacket_GetConstTreeNode(node)->first
            ? node->_M_left : node->_M_right;
    }
    return ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE9_M_insertEPSt18_Rb_tree_node_baseSB_RKS3_(tree, NULL, parent, kv);
}

void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E(CVAOPacketRbTree *tree, CVAOPacketRbTreeNode *node)
{
    while (node) {
        ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E(tree, (CVAOPacketRbTreeNode *)node->_M_base._M_right);
        CVAOPacketRbTreeNode *left = (CVAOPacketRbTreeNode *)node->_M_base._M_left;
        node->second.vtable = vtbl_CVAOPacket;
        ZN10COpenGLVAOD2Ev((const COpenGLVAO *)&node->second);
        __ZdlPv(node);
        node = left;
    }
}
#else
void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE12insert_equalERKS3_(void)
{

    return;
}
void ZNSt8_Rb_treeIjSt4pairIKj10CVAOPacketESt10_Select1stIS3_ESt4lessIjESaIS3_EE8_M_eraseEPSt13_Rb_tree_nodeIS3_E(void)
{

    return;
}
#endif

fnptr_t vtbl_CVAOPacket[] = { (fnptr_t)ZN10CVAOPacketD1Ev, (fnptr_t)ZN10CVAOPacketD0Ev, (fnptr_t)CVAOPacket_IsFixedFunction };
