#include "common_types.h"
#include "bytematch.h"
extern dvar_t *r_rendererInUse;
#include "imports.h"
#if COD2_HOSTED
#include "cod2_host.h"
#endif
extern r_global_permanent_t rgp;

extern void Image_Setup(GfxImage *image, int width, int height, int depth, int semantic, int flags, int imageFormat);
extern int Image_CubemapFace(int face);
#if COD2_RECONCILED
extern void Image_GetPicmip(const GfxImage *image, Picmip *picmip);
#endif
extern void Image_UploadData(GfxImage *image, int imageFormat, int face, int mipLevel, byte *pixels);
extern void Image_Create2DTexture(GfxImage *image, int width, int height, int depth, int flags, int format, int unused);
extern const vec_t Vec3NormalizeTo(const vec_t *v, vec_t *out);
extern const vec_t Vec3Normalize(vec_t *v);
extern float floorf(float x);
extern float FresnelTerm(float ior0, float ior1, float cosIncident);
extern void AxisTransformVector(vec3_t *axes, const vec_t x, const vec_t y, const vec_t z,
                                vec_t *out);
extern int Vec3MajorAxis(const vec_t *v);
extern void *Hunk_AllocateTempMemoryInternal(int size);
extern void Hunk_FreeTempMemory(void *buf);
extern void R_LoadJpg(const char *filepath, byte **file, byte **pic, int *width, int *height, D3DFORMAT *imageFormat);
extern void R_GenerateOutdoorImage(GfxImage *image);
extern void Image_BuildSpecularityMap(float shift, byte *pic);

extern GfxImage *Image_Alloc(const char *name, int category, int semantic, int imageTrack);
#if COD2_RECONCILED
/* Mac 1.3 image-generator constants, distinct from the renderer's 4x4 matrix. */
static vec3_t lightGridLookupMatrix[3] = {
    {0.816496551f, -0.408248276f, -0.408248276f},
    {0.0f, 0.707106769f, -0.707106769f},
    {0.577350259f, 0.577350259f, 0.577350259f}
};
static const int faceAxis[6][3] = {{0, 5, 3}, {1, 4, 3}, {2, 0, 4}, {3, 0, 5}, {4, 0, 3}, {5, 1, 3}};
#else
static vec3_t lightGridLookupMatrix[3];
static const int faceAxis[6][3];
#endif

void Image_Generate2D(GfxImage *image, byte *pixels, int width, int height, int imageFormat);
void Image_Generate3D(GfxImage *image, byte *pixels, int width, int height, int depth, D3DFORMAT imageFormat);
void Image_BuildWaterMap(GfxImage *image);
static void __attribute_regparm__(3) Image_LoadBitmap(GfxImage *image, const GfxImageFileHeader *fileHeader, const byte *data, D3DFORMAT format, int bytesPerPixel);
static void __attribute_regparm__(3) Image_LoadDxtc(GfxImage *image, const GfxImageFileHeader *fileHeader, const byte *data, D3DFORMAT format, int bytesPerBlock);
static void __attribute_regparm__(3) Image_LoadWavelet(GfxImage *image, const byte *fileHeader, const byte *data, D3DFORMAT format, int bytesPerPixel);
void Image_LoadFromData(GfxImage *image, GfxImageFileHeader *fileHeader, const byte *srcData);
static void Image_GetSunHalfAngleForVector(const vec_t *facePos, int ignored, byte *pixel);
static void Image_GetWaterColorForVector(const vec_t *facePos, int packedColor, byte *pixel);
static void Image_GetLightGridWeightsForVector(const vec_t *facePos, int subMap, byte *pixel);
Bool Image_LoadFromFile(GfxImage *image);
GfxImage *R_CreateWaterMap(char *name, int imageWidth, int imageHeight);
typedef void (*CubemapPixelCallback)(const vec_t *facePos, int userData, byte *pixel);
static void Image_GenerateCubemapFunction(GfxImage *image, byte *pic, int res, int userData, CubemapPixelCallback Callback);
Bool Image_LoadRaw(GfxImage *image, const char *filepath, int imageTrack);
static void Image_LoadLightmapWeights(GfxImage *image);
GfxImage *Image_Load(const char *name, int semantic, int imageTrack);

static int Image_ComputeMipCount(int w, int h, int d)
{
    int mips = 1, size = 1;
    while (size < w || size < h || size < d) {
        size <<= 1;
        mips++;
    }
    return mips - 1;
}

void Image_Generate2D(GfxImage *image, byte *pixels, int width, int height, int imageFormat)
{
    int face;
    Image_Setup(image, width, height, 1, 3, 0, imageFormat);
    face = Image_CubemapFace(0);
    Image_UploadData(image, imageFormat, face, 0, pixels);
}

void Image_Generate3D(GfxImage *image, byte *pixels, int width, int height, int depth, D3DFORMAT imageFormat)
{
    int face;
    Image_Setup(image, width, height, depth, 0xb, 0, imageFormat);
    face = Image_CubemapFace(0);
    Image_UploadData(image, imageFormat, face, 0, pixels);
}

void Image_BuildWaterMap(GfxImage *image)
{
    int *dxCaps = (int *)r_rendererInUse;
#if defined(COD2_X64)
    if (r_rendererInUse->current.integer == 2) {
#else
    if (dxCaps[2] == 2) {
#endif
        Image_Create2DTexture(image, image->width, image->height, 1, 0x200, 0x16, 0);
    } else {
        Image_Create2DTexture(image, image->width, image->height, 0, 0x200, 0x32, 0);
    }
}

static void __attribute_regparm__(3) Image_LoadBitmap(GfxImage *image, const GfxImageFileHeader *fileHeader, const byte *data, D3DFORMAT format, int bytesPerPixel)
{
    int faceCount, mipLevel;
    int picmip;
    byte *expandedData = NULL;
    const byte *srcPtr = data;

    Image_Setup(image, fileHeader->dimensions[0], fileHeader->dimensions[1], fileHeader->dimensions[2],
                fileHeader->flags, 0, format);

    faceCount = (image->mapType == 5) ? 6 : 1;

    if (format == 0x16) {
        int pixelCount = image->width * image->height;
#if COD2_HOSTED
        if (image->mapType == 4)
            pixelCount *= image->depth;
#endif
        expandedData = (byte *)Hunk_AllocateTempMemoryInternal(pixelCount * 4);
    }

    if (fileHeader->flags & 2) {
        mipLevel = 0;
    } else {
        mipLevel = Image_ComputeMipCount(fileHeader->dimensions[0], fileHeader->dimensions[1], fileHeader->dimensions[2]);
    }

    picmip = image->picmip.platform[0];

    while (1) {
        if (mipLevel < picmip)
            break;

        {
            int mipW = fileHeader->dimensions[0] >> mipLevel;
            int mipH = fileHeader->dimensions[1] >> mipLevel;
            int face;
            int mipPixels, mipDataSize;

            if (mipW < 1)
                mipW = 1;
            if (mipH < 1)
                mipH = 1;
            mipPixels = mipW * mipH;
#if COD2_HOSTED
#include "r_image_load_obj/01.inc"
#endif
            mipDataSize = mipPixels * bytesPerPixel;

            for (face = 0; face < faceCount; face++) {
                int uploadMip = mipLevel - picmip;

                if (format == 0x16) {

                    int p;
                    byte *dst = expandedData;
                    const byte *src = srcPtr;
                    for (p = 0; p < mipPixels; p++) {
#if COD2_RECONCILED
                        /* IWI RGB bytes are BGR; the native X8R8G8B8 upload is BGRA. */
                        dst[0] = src[0];
                        dst[1] = src[1];
                        dst[2] = src[2];
                        dst[3] = 0xFF;
#else
                        dst[0] = 0xFF;
                        dst[1] = src[2];
                        dst[2] = src[1];
                        dst[3] = src[0];
#endif
                        dst += 4;
                        src += 3;
                    }
                    Image_UploadData(image, 0x16, Image_CubemapFace(face), uploadMip, expandedData);
                } else {
                    Image_UploadData(image, format, Image_CubemapFace(face), uploadMip, (byte *)srcPtr);
                }
                srcPtr += mipDataSize;
            }
        }
        mipLevel--;
    }

    if (expandedData)
        Hunk_FreeTempMemory(expandedData);
}

static void __attribute_regparm__(3) Image_LoadDxtc(GfxImage *image, const GfxImageFileHeader *fileHeader, const byte *data, D3DFORMAT format, int bytesPerBlock)
{
    const byte *hdr = (const byte *)fileHeader;
    int faceCount, mipLevel;
    int picmip;
    const byte *srcPtr = data;

#if COD2_HOSTED
#include "r_image_load_obj/05.inc"
#else
    Image_Setup(image, fileHeader->dimensions[0], fileHeader->dimensions[1], fileHeader->dimensions[2],
                fileHeader->flags, 0, format);
#endif

    faceCount = (image->mapType == 5) ? 6 : 1;

    if (fileHeader->flags & 2)
        mipLevel = 0;
    else
        mipLevel = Image_ComputeMipCount(fileHeader->dimensions[0], fileHeader->dimensions[1], fileHeader->dimensions[2]);

    picmip = image->picmip.platform[0];

    while (1) {
        int mipW, mipH, face, mipDataSize;
        int blocksW, blocksH;

        if (mipLevel < picmip)
            break;

        mipW = *(short *)(hdr + 6) >> mipLevel;
        mipH = *(short *)(hdr + 8) >> mipLevel;
        if (mipW < 1)
            mipW = 1;
        if (mipH < 1)
            mipH = 1;

        if (faceCount <= 0) {
            mipLevel--;
            continue;
        }

        blocksW = (mipW + 3) >> 2;
        blocksH = (mipH + 3) >> 2;
        mipDataSize = blocksW * blocksH * bytesPerBlock;
#if COD2_HOSTED
#include "r_image_load_obj/02.inc"
#endif

        for (face = 0; face < faceCount; face++) {
            int uploadMip = mipLevel - picmip;
            Image_UploadData(image, format, Image_CubemapFace(face), uploadMip, (byte *)srcPtr);
            srcPtr += mipDataSize;
        }
        mipLevel--;
    }
}

extern void Wavelet_DecompressLevel(byte *src, byte *dst, WaveletDecode *decode);   /* was int offset -> truncated dst on x64 */
extern int Image_CubemapFace(int faceIndex);
#if defined(COD2_X64)
extern void * __Znam(size_t);
#else
extern void *__Znam(unsigned int size);
#endif
extern void __ZdaPv(void *ptr);
extern void Com_Printf(const char *fmt, ...);
static void __attribute_regparm__(3) Image_LoadWavelet(GfxImage *image, const byte *fileHeader,
                                                       const byte *data, D3DFORMAT format, int bytesPerPixel)
{
    int width = *(short *)(fileHeader + 6);
    int height = *(short *)(fileHeader + 8);
    int depth = *(short *)(fileHeader + 10);
    int mipmapCount = *(byte *)(fileHeader + 5);
#if COD2_RECONCILED
    int isCubemap;
    int faceCount;
#else
    int isCubemap = (*(int *)image == 5);
    int faceCount = isCubemap ? 6 : 1;
#endif
    int pixelStride = (bytesPerPixel == 3) ? 4 : bytesPerPixel;
    int startLevel;
    int totalSize = width * height * pixelStride;
    byte *hunkBufs[6];
    byte *hunkAddrs[6];
    WaveletDecode decode;
    int i, level, face;

    Image_Setup(image, width, height, depth, mipmapCount, 0, format);

#if COD2_RECONCILED
    isCubemap = image->mapType == 5;
    faceCount = isCubemap ? 6 : 1;
#endif
    int picmip = image->picmip.platform[0];

    if (*(byte *)(fileHeader + 5) & 2) {
        startLevel = 0;
    } else {
        int maxDim = 1, levels = 1;
        while (maxDim < width || maxDim < height || maxDim < depth) {
            maxDim *= 2;
            levels++;
        }
        startLevel = levels - 1;
    }

    decode.value = 0;
    decode.bit = 0;
    decode.data = data;
    decode.width = width;
    decode.height = height;
    decode.channels = bytesPerPixel;
    decode.bpp = pixelStride;
    decode.mipLevel = startLevel;
    decode.dataInitialized = 0;
#if COD2_RECONCILED
    decode.end = NULL; /* Image_PackedFits has read the whole file before */
#endif

    for (i = 0; i < faceCount; i++) {
        hunkBufs[i] = (byte *)Hunk_AllocateTempMemoryInternal(totalSize);
        hunkAddrs[i] = 0;
    }

    for (level = startLevel; level >= picmip; level--, decode.mipLevel = level) {
        int mipW = width >> level;
        if (mipW < 1)
            mipW = 1;
        int mipH = height >> level;
        if (mipH < 1)
            mipH = 1;
        int sizeForLevel = mipW * mipH * pixelStride;

        if (faceCount <= 0)
            continue;

#if COD2_RECONCILED
        /* Mac rounds down before copying sizeForLevel bytes. Keep the native
           allocation defined for the one- and two-byte smallest mip levels. */
        int allocSize = sizeForLevel;
#else
        int allocSize = (sizeForLevel / 4) * 4;
#endif

        for (face = 0; face < faceCount; face++) {

            byte *oldAddr = hunkAddrs[face];
            byte *newAddr = hunkBufs[face] + totalSize - sizeForLevel;
            hunkAddrs[face] = newAddr;

            Wavelet_DecompressLevel((byte *)oldAddr, newAddr, &decode);

            void *pTemp = __Znam(allocSize);
            memcpy(pTemp, newAddr, sizeForLevel);

            /* Byte-order fixup for BIG-ENDIAN hosts only. The wavelet decoder already
               emits pixels in A8R8G8B8 memory order ([B,G,R,A]), which is what the
               texture upload expects on a little-endian machine. Running this swap
               unconditionally -- a leftover from the PowerPC original -- reversed every
               pixel to [A,R,G,B] and rotated the channels, so wavelet-coded art (the
               menu logo among it) came out tinted while DXT art, which never takes this
               path, looked correct. */
#if defined(__BIG_ENDIAN__) || \
    (defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
            {
                unsigned int swapCount = (unsigned int)allocSize / 4;
                unsigned int u;
                for (u = 0; u < swapCount; u++) {
                    DWORD v = ((DWORD *)pTemp)[u];
                    ((DWORD *)pTemp)[u] =
                        (v >> 24) | (v << 24) | ((v << 8) & 0xff0000) | ((v >> 8) & 0xff00);
                }
            }
#endif

            int cubeFace = Image_CubemapFace(face);
            Image_UploadData(image, format, cubeFace, level - picmip, (byte *)((const byte *)pTemp));

            if (pTemp)
                __ZdaPv(pTemp);
        }
    }

    for (i = faceCount - 1; i >= 0; i--)
        Hunk_FreeTempMemory(hunkBufs[i]);

    return;
}

void Image_LoadFromData(GfxImage *image, GfxImageFileHeader *fileHeader, const byte *srcData)
{
    byte *img = (byte *)image;
    const byte *hdr = (const byte *)fileHeader;
    int formatType;

#if defined(COD2_X64)
    image->texture.basemap = NULL;
#else
    *(int *)(img + 4) = 0;
#endif

    formatType = hdr[4];

    switch (formatType) {
    case 1:
        Image_LoadBitmap(image, fileHeader, srcData, (D3DFORMAT)(0x15), 4);
        break;
    case 2:
        Image_LoadBitmap(image, fileHeader, srcData, (D3DFORMAT)(0x16), 3);
        break;
    case 3:
        Image_LoadBitmap(image, fileHeader, srcData, (D3DFORMAT)(0x33), 2);
        break;
    case 4:
        Image_LoadBitmap(image, fileHeader, srcData, (D3DFORMAT)(0x32), 1);
        break;
    case 5:
        Image_LoadBitmap(image, fileHeader, srcData, (D3DFORMAT)(0x1c), 1);
        break;
    case 6:
        Image_LoadWavelet(image, (const byte *)fileHeader, srcData, (D3DFORMAT)(0x15), 4);
        break;
    case 7:
        Image_LoadWavelet(image, (const byte *)fileHeader, srcData, (D3DFORMAT)(0x16), 3);
        break;
    case 8:
        Image_LoadWavelet(image, (const byte *)fileHeader, srcData, (D3DFORMAT)(0x33), 2);
        break;
    case 9:
        Image_LoadWavelet(image, (const byte *)fileHeader, srcData, (D3DFORMAT)(0x32), 1);
        break;
    case 10:
        Image_LoadWavelet(image, (const byte *)fileHeader, srcData, (D3DFORMAT)(0x1c), 1);
        break;
    case 11:
        Image_LoadDxtc(image, fileHeader, srcData, (D3DFORMAT)(0x31545844), 8);
        break;
    case 12:
        Image_LoadDxtc(image, fileHeader, srcData, (D3DFORMAT)(0x33545844), 16);
        break;
    case 13:
        Image_LoadDxtc(image, fileHeader, srcData, (D3DFORMAT)(0x35545844), 16);
        break;
    default:
        break;
    }
}

static void Image_GetSunHalfAngleForVector(const vec_t *facePos, int ignored, byte *pixel)
{
    vec_t dirFromEye[3], halfAngle[3];
    char *drawSurfs;
    const vec_t *sunDir;

    (void)ignored;

    Vec3NormalizeTo(facePos, dirFromEye);

    {
        GfxWorld *world = rgp.world;
        sunDir = world->sunLight.position;
    }

    halfAngle[0] = sunDir[0] - dirFromEye[0];
    halfAngle[1] = sunDir[1] - dirFromEye[1];
    halfAngle[2] = sunDir[2] - dirFromEye[2];
    Vec3Normalize(halfAngle);

#if COD2_RECONCILED
    pixel[0] = (byte)(int)floorf((halfAngle[2] * 0.5f + 0.5f) * 255.0f + 0.5f);
    pixel[1] = (byte)(int)floorf((halfAngle[1] * 0.5f + 0.5f) * 255.0f + 0.5f);
    pixel[2] = (byte)(int)floorf((halfAngle[0] * 0.5f + 0.5f) * 255.0f + 0.5f);
    pixel[3] = 0x80;
#else
    pixel[3] = (byte)(int)floorf((halfAngle[2] * 0.5f + 0.5f) * 255.0f + 0.5f);
    pixel[2] = (byte)(int)floorf((halfAngle[1] * 0.5f + 0.5f) * 255.0f + 0.5f);
    pixel[1] = (byte)(int)floorf((halfAngle[0] * 0.5f + 0.5f) * 255.0f + 0.5f);
    pixel[0] = 0x80;
#endif
}

static void Image_GetWaterColorForVector(const vec_t *facePos, int packedColor, byte *pixel)
{
    vec_t dirFromEye[3];
    float fresnel;
    int color;

    Vec3NormalizeTo(facePos, dirFromEye);

#if COD2_RECONCILED
    fresnel = FresnelTerm(1.0f, BM_I2F(0x3faa9fbe), dirFromEye[2]);
#else
    fresnel = FresnelTerm(1.0f, BM_I2F(0x3faa9fbe), *(float *)&dirFromEye[1]);
#endif

    color = packedColor;

#if COD2_RECONCILED
    /* Windows 1.3 0x1001085a stores Fresnel in A8R8G8B8 alpha. */
    ((byte *)&color)[3] = (byte)(int)floorf(fresnel * 255.0f + 0.5f);
#else
    ((byte *)&color)[0] = (byte)(int)floorf(fresnel * 255.0f + 0.5f);
#endif
    *(int *)pixel = color;
}

static inline byte ClampByte(int v)
{
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (byte)v;
}

static inline float SmoothStep(float t)
{
    return t * t * (3.0f - 2.0f * t);
}

static void Image_GetLightGridWeightsForVector(const vec_t *facePos, int subMap, byte *pixel)
{
    vec_t transformedPos[3];
    float invMajor;
    int majorAxis;
    float u, v, w;
    float su, sv, sw;
    float w00, w01, w10, w11;

    AxisTransformVector((vec3_t *)lightGridLookupMatrix, facePos[0], facePos[1], facePos[2], transformedPos);

    majorAxis = Vec3MajorAxis(transformedPos);

    {
#if COD2_RECONCILED
        float majorVal = __builtin_fabsf(transformedPos[majorAxis]);
#else
        float majorVal = transformedPos[majorAxis];

        if (majorVal < 0.0f)
            majorVal = -majorVal;
#endif
        invMajor = 1.0f / majorVal;
    }
    transformedPos[0] *= invMajor;
    transformedPos[1] *= invMajor;
    transformedPos[2] *= invMajor;

    u = transformedPos[0] * 0.5f + 0.5f;
    v = transformedPos[1] * 0.5f + 0.5f;

    if (subMap == 0)
        w = transformedPos[2] * -0.5f + 0.5f;
    else
        w = transformedPos[2] * 0.5f + 0.5f;

    su = SmoothStep(u);
    sv = SmoothStep(v);
    sw = SmoothStep(w);

    w00 = (1.0f - sv) * sw * (1.0f - su);
    w01 = su * sv * sw;
    w10 = (1.0f - su) * sv * sw;
    w11 = (1.0f - su) * (1.0f - sv) * sw;

    {
        float oneMinusSu = 1.0f - su;
        float oneMinusSv = 1.0f - sv;

#if COD2_RECONCILED
        float lower = oneMinusSv * sw;
        float upper = sw * sv;
        float blend_00 = lower * oneMinusSu;
        float blend_10 = su * lower;
        float blend_01 = oneMinusSu * upper;
        float blend_11 = su * upper;
#else
        float blend_00 = oneMinusSu * oneMinusSv * sw;
        float blend_10 = su * oneMinusSv * sw;
        float blend_01 = oneMinusSu * sv * sw;
        float blend_11 = su * sv * sw;
#endif

        pixel[0] = ClampByte((int)floorf(blend_01 * 255.0f + 0.5f));
        pixel[1] = ClampByte((int)floorf(blend_10 * 255.0f + 0.5f));
        pixel[2] = ClampByte((int)floorf(blend_00 * 255.0f + 0.5f));
        pixel[3] = ClampByte((int)floorf(blend_11 * 255.0f + 0.5f));
    }
}

extern int FS_ReadFile(const char *path, void **buf);
extern void FS_FreeFile(void *buf);
extern void Com_Printf(const char *fmt, ...);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);

#if COD2_HOSTED
#include "r_image_load_obj/03.inc"
#endif
#if COD2_RECONCILED
/* A picture that lacks no more than this is still drawn, with zeroes there. */
#define IMAGE_FILL 16
/* What the reader of a packed file looks at past the end: two bytes it is
   ahead, one that marks the end, and the four it reads at once. */
#define IMAGE_LOOKAHEAD 7

/* What is wrong with a picture's format or size, or NULL. *need is then the
   length of its data: exact, or for a packed file the least it can be. */
static const char *Image_CheckHeader(const GfxImage *image, const GfxImageFileHeader *header, long long *need)
{
    static const byte unitBytes[14] = { 0, 4, 3, 2, 1, 1, 4, 3, 2, 1, 1, 8, 16, 16 };
    static const byte leastBlockBits[5] = { 0, 4, 14, 24, 28 };
    int format = header->format;
    int width = header->dimensions[0], height = header->dimensions[1], depth = header->dimensions[2];
    int packed = format >= 6 && format <= 10;
    int isCube = header->flags & 4;
    int isVolume = !isCube && (header->flags & 8);
    int faceCount = isCube ? 6 : 1;
    int maxSize = ((const vidConfig_t *)imp_vidConfig)->maxTextureSize;
    int topLevel, level, side, shift;
    long long offset = 0, bits = 0;
    Picmip picmip;

    if (format < 1 || format > 13)
        return "has an unknown format";
    if (width < 1 || height < 1 || (isVolume && depth < 1))
        return "has no size";
    if (isCube && width != height)
        return "is a cube map whose sides differ";
    /* The 24-bit and the packed formats have room for one slice only. */
    if (isVolume && depth > 1 && (format == 2 || packed))
        return "has more than one layer in a format without layers";

    /* The size that is created, as Image_Setup works it out. */
    Image_GetPicmip(image, &picmip);
    side = width < height ? width : height;
    shift = picmip.platform[0] < 3 ? picmip.platform[0] : 3;
    while (shift > 0 && (side >> shift) < (format >= 11 ? 4 : 1))
        shift--;
    side = width > height ? width : height;
    if (isVolume && depth > side)
        side = depth;
    if (maxSize > 0 && (side >> shift) > maxSize)
        return "is larger than the graphics card can take";
    /* A packed picture is unpacked whole, at any texture quality. */
    if (packed && (long long)width * height * (format == 7 ? 4 : unitBytes[format]) > 0x7fffffff)
        return "is larger than the graphics card can take";

    *need = 0;
    topLevel = (header->flags & 2) ? 0 : Image_ComputeMipCount(width, height, depth);
    for (level = topLevel; level >= 0; level--) {
        int mipW = width >> level > 1 ? width >> level : 1;
        int mipH = height >> level > 1 ? height >> level : 1;
        int mipD = isVolume && depth >> level > 1 ? depth >> level : 1;
        long long size;

        if (packed) {
            if (mipW == 1 || mipH == 1) {
                bits += (long long)(mipW + mipH - 1) * unitBytes[format] * 8 * faceCount;
            } else {
                /* Each level is unpacked from the smaller one, two by two pixels. */
                if (level == topLevel || (mipW & 1) || (mipH & 1))
                    return "has a size that cannot be packed";
                bits += ((long long)(mipW / 2) * (mipH / 2) * leastBlockBits[unitBytes[format]] + 1) * faceCount;
            }
            *need = (bits + 7) / 8;
            continue;
        }
        if (format >= 11)
            size = (long long)((mipW + 3) >> 2) * ((mipH + 3) >> 2) * unitBytes[format];
        else
            size = (long long)mipW * mipH * unitBytes[format];
        /* The loaders step over one slice for each level and read them all. */
        if (*need < offset + size * (faceCount - 1 + mipD))
            *need = offset + size * (faceCount - 1 + mipD);
        offset += size * faceCount;
    }
    return NULL;
}

/* Unpacks a whole file without keeping anything: does its data last? */
static Bool Image_PackedFits(const GfxImageFileHeader *header, const byte *data, int length)
{
    static const byte channels[5] = { 4, 3, 2, 1, 1 };
    WaveletDecode decode;
    byte *buffers[6], *previous[6] = { NULL };
    int faceCount = (header->flags & 4) ? 6 : 1;
    int totalSize, face;

    memset(&decode, 0, sizeof(decode));
    decode.data = data;
    decode.end = data + length + 2;
    decode.width = header->dimensions[0];
    decode.height = header->dimensions[1];
    decode.channels = channels[header->format - 6];
    decode.bpp = decode.channels == 3 ? 4 : decode.channels;
    decode.mipLevel = (header->flags & 2) ? 0 : Image_ComputeMipCount(header->dimensions[0], header->dimensions[1], header->dimensions[2]);
    totalSize = decode.width * decode.height * decode.bpp;

    for (face = 0; face < faceCount; face++)
        buffers[face] = (byte *)Hunk_AllocateTempMemoryInternal(totalSize);
    for (; decode.mipLevel >= 0; decode.mipLevel--) {
        int mipW = decode.width >> decode.mipLevel > 1 ? decode.width >> decode.mipLevel : 1;
        int mipH = decode.height >> decode.mipLevel > 1 ? decode.height >> decode.mipLevel : 1;

        for (face = 0; face < faceCount; face++) {
            byte *pixels = buffers[face] + totalSize - mipW * mipH * decode.bpp;
            Wavelet_DecompressLevel(previous[face], pixels, &decode);
            previous[face] = pixels;
        }
    }
    for (face = faceCount - 1; face >= 0; face--)
        Hunk_FreeTempMemory(buffers[face]);
    return decode.data <= decode.end;
}
#endif

Bool Image_LoadFromFile(GfxImage *image)
{
    byte *img = (byte *)image;
    char filepath[64];
    void *imageFile;
    const byte *fileData;
    int fileLen;
    int result;

    result = Com_sprintf(filepath, 0x40, "%s%s%s", "images/", image->name, ".iwi");
    if (result < 0) {
        Com_Printf("^1ERROR: filename '%s' too long\n", filepath);
        return 0;
    }

    fileLen = FS_ReadFile(filepath, &imageFile);
    if (fileLen < 0) {
        Com_Printf("^1ERROR: image '%s' is missing\n", filepath);
        return 0;
    }
    if (fileLen == 0) {
        Com_Printf("^1ERROR: image '%s' has 0 length\n", filepath);
        FS_FreeFile(imageFile);
        return 0;
    }

    fileData = (const byte *)imageFile;

#if COD2_RECONCILED
    if (fileLen < (int)sizeof(GfxImageFileHeader)) {
        Com_Printf("^1ERROR: image '%s' is cut short\n", filepath);
        FS_FreeFile(imageFile);
        return 0;
    }
    if (fileData[5] & 3)
        image->noPicmip = 1;
#else
    if (fileData[5] & 3)
        img[0xb] = 1;
#endif

    if ((*(int *)fileData & 0x00FFFFFF) != 0x695749) {
        Com_Printf("^1ERROR: image '%s' is not an IW image\n", filepath);
        FS_FreeFile(imageFile);
        return 0;
    }

    if (fileData[3] != 5) {
        Com_Printf("^1ERROR: image '%s' is version %i but should be version %i\n",
                   filepath, (int)fileData[3], 5);
        FS_FreeFile(imageFile);
        return 0;
    }

#if COD2_HOSTED
#include "r_image_load_obj/04.inc"
#endif
#if COD2_RECONCILED
    /* Nothing is created before the file is known to hold what its header says. */
    {
        int packed = fileData[4] >= 6 && fileData[4] <= 10;
        int length = fileLen - (int)sizeof(GfxImageFileHeader);
        long long need = 0;
        byte *padded = NULL;
        const char *problem = Image_CheckHeader(image, (const GfxImageFileHeader *)fileData, &need);

        if (!problem && need > (long long)length + IMAGE_FILL)
            problem = "is cut short";
        if (!problem && (packed || need > length)) {
            if (fileLen > 0x7fffffff - IMAGE_FILL - IMAGE_LOOKAHEAD) {
                problem = "is too long";
            } else {
                /* FS_ReadFile promises only one trailing NUL. */
                padded = Hunk_AllocateTempMemoryInternal(fileLen + IMAGE_FILL + IMAGE_LOOKAHEAD);
                memcpy(padded, fileData, fileLen);
                memset(padded + fileLen, 0, IMAGE_FILL + IMAGE_LOOKAHEAD);
                fileData = padded;
                if (packed && !Image_PackedFits((const GfxImageFileHeader *)fileData,
                                                fileData + sizeof(GfxImageFileHeader), length + IMAGE_FILL))
                    problem = "is cut short";
            }
        }
        if (problem)
            Com_Printf("^1ERROR: image '%s' %s\n", filepath, problem);
        else
            Image_LoadFromData(image, (GfxImageFileHeader *)fileData, fileData + sizeof(GfxImageFileHeader));
        if (padded)
            Hunk_FreeTempMemory(padded);
        FS_FreeFile(imageFile);
        return problem == NULL;
    }
#else
    Image_LoadFromData(image, (GfxImageFileHeader *)fileData, fileData + sizeof(GfxImageFileHeader));
    FS_FreeFile(imageFile);
    return 1;
#endif
}

GfxImage *R_CreateWaterMap(char *name, int imageWidth, int imageHeight)
{
    GfxImage *image = Image_Alloc(name, 5, 5, 9);
    image->width = (unsigned short)imageWidth;
    image->height = (unsigned short)imageHeight;

    int *dvar = (int *)r_rendererInUse;
#if defined(COD2_X64)
    if (r_rendererInUse->current.integer == 2)
#else
    if (*(int *)(dvar + 2) == 2)
#endif
        Image_Create2DTexture(image, image->width, imageHeight, 1, 0x200, 0x16, 0);
    else
        Image_Create2DTexture(image, image->width, imageHeight, 0, 0x200, 0x32, 0);

    return image;
}

static void Image_GenerateCubemapFunction(GfxImage *image, byte *pic, int res, int userData, CubemapPixelCallback Callback)
{
    CubemapPixelCallback cb = Callback;
    float invRes = 1.0f / (float)res;
    int pixelIndex = 0;
    int face;

    for (face = 0; face < 6; face++) {
        const int *axes = &faceAxis[face][0];
        vec_t faceOrigin[3] = { 0, 0, 0 };
        vec_t rightStep[3] = { 0, 0, 0 };
        vec_t upStep[3] = { 0, 0, 0 };
        int t, s;

        {
            int a = axes[0];
            int idx = a >> 1;
            faceOrigin[idx] = (a & 1) ? -1.0f : 1.0f;
        }

        {
            int a = axes[1];
            int idx = a >> 1;
            if (a & 1) {
                faceOrigin[idx] += 1.0f;
                rightStep[idx] = -2.0f;
            } else {
                faceOrigin[idx] += -1.0f;
                rightStep[idx] = 2.0f;
            }
        }

        {
            int a = axes[2];
            int idx = a >> 1;
            if (a & 1) {
                faceOrigin[idx] += 1.0f;
                upStep[idx] = -2.0f;
            } else {
                faceOrigin[idx] += -1.0f;
                upStep[idx] = 2.0f;
            }
        }

        rightStep[0] *= invRes;
        rightStep[1] *= invRes;
        rightStep[2] *= invRes;
        upStep[0] *= invRes;
        upStep[1] *= invRes;
        upStep[2] *= invRes;

        for (t = 0; t < res; t++) {

            vec_t facePos[3];
            facePos[0] = faceOrigin[0] + 0.5f * rightStep[0];
            facePos[1] = faceOrigin[1] + 0.5f * rightStep[1];
            facePos[2] = faceOrigin[2] + 0.5f * rightStep[2];

            {
                float tScale = (float)t + 0.5f;
                facePos[0] += tScale * upStep[0];
                facePos[1] += tScale * upStep[1];
                facePos[2] += tScale * upStep[2];
            }

            for (s = 0; s < res; s++) {
                cb(facePos, userData, pic + pixelIndex * 4);
                pixelIndex++;

                facePos[0] += rightStep[0];
                facePos[1] += rightStep[1];
                facePos[2] += rightStep[2];
            }
        }
    }

    {
        int faceStride = res * res * 4;
        byte *faceData = pic;

        Image_Setup(image, res, res, 1, 7, 0, 0x15);

        for (face = 0; face < 6; face++) {
            Image_UploadData(image, 0x15, Image_CubemapFace(face), 0, faceData);
            faceData += faceStride;
        }
    }
}

Bool Image_LoadRaw(GfxImage *image, const char *filepath, int imageTrack)
{
    byte *pic = NULL;
    void *file;
    int width, height, imageFormat;

    (void)imageTrack;

    R_LoadJpg(filepath, (byte **)(&file), &pic, &width, &height, (D3DFORMAT *)(&imageFormat));

    if (!pic)
        return 0;

    Image_Setup(image, width, height, 1, 3, 0, imageFormat);
    Image_UploadData(image, imageFormat, Image_CubemapFace(0), 0, pic);

    Hunk_FreeTempMemory(pic);
    FS_FreeFile(file);
    return 1;
}

extern float acosf(float x);
extern float floorf(float x);
extern double atan2(double y, double x);
extern float Vec2Normalize(float *v);

static void Image_LoadLightmapWeights(GfxImage *image)
{
    byte pic[32 * 32 * 4];
    int t, s;

#if COD2_RECONCILED
    /* Mac 1.3's four weights partition unity; its byte order is part of the
       shader interface (BGRA upload), rather than an ordinary color. */
    for (t = 0; t < 32; ++t) {
        float dir[2];
        dir[1] = (t + 0.5f) / 16.0f - 1.0f;
        for (s = 0; s < 32; ++s) {
            /* Both original clients retain normalized y for the rest of a row. */
            dir[0] = (s + 0.5f) / 16.0f - 1.0f;
            float zSq = 1.0f - (dir[0] * dir[0] + dir[1] * dir[1]);
            if (zSq < 0.0f) {
                Vec2Normalize(dir);
                zSq = 0.0f;
            }
            float angle = (float)(atan2(dir[1], dir[0]) * 0.477464829275686 - 0.75);
            if (angle < 0.0f) angle += 3.0f;
            if (angle > 3.0f) angle -= 3.0f;
            float first, second, third;
            if (angle < 1.0f) {
                first = 1.0f - angle;
                second = angle;
                third = 0.0f;
            } else if (angle < 2.0f) {
                first = 0.0f;
                third = angle - 1.0f;
                second = 1.0f - third;
            } else {
                first = angle - 2.0f;
                third = 1.0f - first;
                second = 0.0f;
            }
            float main = acosf(__builtin_sqrtf(zSq)) / -0.9553166031837463f + 1.0f;
            if (main < 0.0f) main = 0.0f;
            if (main > 1.0f) main = 1.0f;
            byte *pixel = &pic[(t * 32 + s) * 4];
            pixel[0] = (byte)(int)floorf(main * 255.0f + 0.5f);
            pixel[1] = (byte)(int)floorf(first * (1.0f - main) * 255.0f + 0.5f);
            pixel[2] = (byte)(int)floorf(second * (1.0f - main) * 255.0f + 0.5f);
            pixel[3] = (byte)(int)floorf(third * (1.0f - main) * 255.0f + 0.5f);
        }
    }
#else
    for (t = 0; t < 32; t++) {
        float tv = ((float)t + 0.5f) * (1.0f / 32.0f) * 2.0f - 1.0f;

        for (s = 0; s < 32; s++) {
            float sv = ((float)s + 0.5f) * (1.0f / 32.0f) * 2.0f - 1.0f;

            float zSq = 1.0f - sv * sv - tv * tv;
            float dir[2];
            dir[0] = sv;

            if (zSq < 0.0f) {

                Vec2Normalize(dir);
                zSq = 0.0f;
            }

            float z = __builtin_sqrtf(zSq);

            float angle = (float)(atan2((double)sv, (double)tv) * 0.477464829275686 - 0.75);

            if (angle < 0.0f)
                angle += 3.0f;
            if (angle > 3.0f)
                angle -= 3.0f;

            float w0, w1, w2;

            if (angle < 1.0f) {

                w2 = 1.0f - angle;
                w1 = 0.0f;
                w0 = 0.0f;
            } else if (angle < 2.0f) {

                w1 = angle - 1.0f;
                w0 = 1.0f - w1;
                w2 = 0.0f;
            } else {

                w2 = angle - 2.0f;
                w0 = 1.0f - w2;
                w1 = 0.0f;
            }

            float falloff = acosf(z) / -0.9553166031837463f + 1.0f;
            float complement, mainWeight;

            if (falloff < 0.0f) {

                mainWeight = 1.0f;
                falloff = 0.0f;
            } else if (falloff > 1.0f) {

                complement = 0.0f;
                mainWeight = 255.0f * falloff;
                goto write_pixel;
            } else {
                complement = 1.0f - falloff;
                mainWeight = 255.0f * falloff;
            }

        write_pixel:;
            byte *pixel = &pic[(t * 32 + s) * 4];
            byte r = (byte)(int)floorf(mainWeight + 0.5f);
            byte g = (byte)(int)floorf(w2 * complement * 255.0f + 0.5f);
            byte b = (byte)(int)floorf(w1 * complement * 255.0f + 0.5f);
            byte a = (byte)(int)floorf(complement * w0 * 255.0f + 0.5f);
            pixel[0] = b;
            pixel[1] = g;
            pixel[2] = r;
            pixel[3] = a;
        }
    }

#endif
    Image_Setup(image, 32, 32, 1, 3, 0, 0x15);
    int face = Image_CubemapFace(0);
    Image_UploadData(image, 0x15, face, 0, pic);
}

static GfxImage *Image_CreateSolidColor(const char *name, int semantic, int imageTrack,
                                        byte r, byte g, byte b, byte a)
{
    byte pic[4];
    GfxImage *image = Image_Alloc(name, 1, semantic, imageTrack);
    pic[0] = b;
    pic[1] = g;
    pic[2] = r;
    pic[3] = a;
    Image_Setup(image, 1, 1, 1, 3, 0, 0x15);
    Image_UploadData(image, 0x15, Image_CubemapFace(0), 0, pic);
    return image;
}

#if COD2_RECONCILED
/* Exact built-in image names; fixed-length memcmp read past shorter names. */
#define IMAGE_NAME_IS(name, lit, len) (strcmp(name, lit) == 0)
#else
#define IMAGE_NAME_IS(name, lit, len) !memcmp(name, lit, len)
#endif

#if defined(COD2_CODX_147) && COD2_CODX_147
/* Let the ordinary image table own these textures across renderer restarts.
   The UI uploads only after the picture or an adjustment changes. */
enum { PREVIEW_IMAGES = 34 };
static const char *const previewImages[PREVIEW_IMAGES] = {
    "$cod2xHudPreview", "$cod2xTeamPreview",
    "$cod2xPicture00", "$cod2xPicture01", "$cod2xPicture02", "$cod2xPicture03",
    "$cod2xPicture04", "$cod2xPicture05", "$cod2xPicture06", "$cod2xPicture07",
    "$cod2xPicture08", "$cod2xPicture09", "$cod2xPicture10", "$cod2xPicture11",
    "$cod2xPicture12", "$cod2xPicture13", "$cod2xPicture14", "$cod2xPicture15",
    "$cod2xPicture16", "$cod2xPicture17", "$cod2xPicture18", "$cod2xPicture19",
    "$cod2xPicture20", "$cod2xPicture21", "$cod2xPicture22", "$cod2xPicture23",
    "$cod2xPicture24", "$cod2xPicture25", "$cod2xPicture26", "$cod2xPicture27",
    "$cod2xPicture28", "$cod2xPicture29", "$cod2xPicture30", "$cod2xPicture31",
};

MaterialHandle R_Cod2xPreviewImage(int team, byte *pixels, int changed)
{
    extern MaterialHandle Material_RegisterHandle(const char *, int, int);
    extern GfxImage *Image_Register(const char *, int, int);
    extern void R_SyncRenderThread(void);
    static Material material[PREVIEW_IMAGES];
    static MaterialTextureDef texture[PREVIEW_IMAGES];
    if ((unsigned)team >= PREVIEW_IMAGES)
        return NULL;
    MaterialHandle white = Material_RegisterHandle("white", 3, 3);
    if (!white || white->textureCount != 1 || !white->textures)
        return NULL;
    GfxImage *image = Image_Register(previewImages[team], white->textures[0].semantic, 3);
    if (!image || image->width != 320 || image->height != 240)
        return NULL;
    if (changed || texture[team].u.image != image || material[team].techniqueSet != white->techniqueSet) {
        R_SyncRenderThread();
        Image_UploadData(image, 0x15, Image_CubemapFace(0), 0, pixels);
        material[team] = *white;
        texture[team] = white->textures[0];
        texture[team].u.image = image;
        material[team].textures = &texture[team];
        material[team].info.name = previewImages[team];
    }
    return &material[team];
}

#endif
GfxImage *Image_Load(const char *name, int semantic, int imageTrack)
{
    GfxImage *image;

    if (name[0] != '$') {
        image = Image_Alloc(name, 3, (byte)semantic, imageTrack);
        if (!Image_LoadFromFile(image))
            return NULL;
        return image;
    }

#if defined(COD2_CODX_147) && COD2_CODX_147
    for (int i = 0; i < PREVIEW_IMAGES; ++i) {
        if (strcmp(name, previewImages[i]))
            continue;
        image = Image_Alloc(name, 1, semantic, imageTrack);
        Image_Setup(image, 320, 240, 1, 3, 0, 0x15);
        return image;
    }
#endif
    if (IMAGE_NAME_IS(name, "$white", 7)) {
        return Image_CreateSolidColor(name, (byte)semantic, imageTrack, 0xFF, 0xFF, 0xFF, 0xFF);
    }
    if (IMAGE_NAME_IS(name, "$black", 7)) {
        return Image_CreateSolidColor(name, (byte)semantic, imageTrack, 0x00, 0x00, 0x00, 0xFF);
    }
    if (IMAGE_NAME_IS(name, "$identitynormalmap", 19)) {

        return Image_CreateSolidColor(name, (byte)semantic, imageTrack, 0x80, 0x80, 0xFF, 0x80);
    }
    if (IMAGE_NAME_IS(name, "$specularity", 13)) {
        byte pic[0x2000];
        image = Image_Alloc(name, 1, (byte)semantic, imageTrack);
        Image_BuildSpecularityMap(0, pic);
        Image_Setup(image, 0x20, 0x100, 1, 3, 0, 0x32);
        Image_UploadData(image, 0x32, Image_CubemapFace(0), 0, pic);
        return image;
    }
    if (IMAGE_NAME_IS(name, "$outdoor", 9)) {
        image = Image_Alloc(name, 1, (byte)semantic, imageTrack);
        R_GenerateOutdoorImage(image);
        return image;
    }
    if (IMAGE_NAME_IS(name, "$lightmapweights", 17)) {
        image = Image_Alloc(name, 1, (byte)semantic, imageTrack);
        Image_LoadLightmapWeights(image);
        return image;
    }
    if (IMAGE_NAME_IS(name, "$lightgridweights0", 19)) {
        byte pic[0x6000];
        image = Image_Alloc(name, 1, (byte)semantic, imageTrack);
        Image_GenerateCubemapFunction(image, pic, 0x20, 0, (CubemapPixelCallback)Image_GetLightGridWeightsForVector);
        return image;
    }
    if (IMAGE_NAME_IS(name, "$lightgridweights1", 19)) {
        byte pic[0x6000];
        image = Image_Alloc(name, 1, (byte)semantic, imageTrack);
        Image_GenerateCubemapFunction(image, pic, 0x20, 1, (CubemapPixelCallback)Image_GetLightGridWeightsForVector);
        return image;
    }
    if (IMAGE_NAME_IS(name, "$watercolor", 12)) {
        byte pic[0x1800];
        int waterColor;
        image = Image_Alloc(name, 1, (byte)semantic, imageTrack);

#if COD2_RECONCILED
        /* Windows 1.3 0x10010870: B=77, G=64, R=51, A=255. */
        waterColor = (int)0xFF33404Du;
#else
        waterColor = 0;
        ((byte *)&waterColor)[0] = 0xFF;
        ((byte *)&waterColor)[1] = 0x33;
        ((byte *)&waterColor)[2] = 0x40;
        waterColor = (waterColor & 0x00FFFFFF) | 0x4D000000;
#endif
        Image_GenerateCubemapFunction(image, pic, 0x10, waterColor,
                                      (CubemapPixelCallback)Image_GetWaterColorForVector);
        return image;
    }
    if (IMAGE_NAME_IS(name, "$sunhalfangle", 14)) {
        byte *pic;
        image = Image_Alloc(name, 1, (byte)semantic, imageTrack);
        pic = (byte *)Hunk_AllocateTempMemoryInternal(0x18000);
        Image_GenerateCubemapFunction(image, pic, 0x40, 0,
                                      (CubemapPixelCallback)Image_GetSunHalfAngleForVector);
        Hunk_FreeTempMemory(pic);
        return image;
    }

    Com_Printf("ERROR: Unknown built-in image '%s'", name);
    return NULL;
}
