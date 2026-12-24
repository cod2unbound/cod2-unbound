/* Exercise the loader and real wavelet decoder, stopping at texture upload.
 * A one-pixel-wide chain stores literal samples, smallest mip first. */
#include "PC/gfx_d3d/r_image_load_obj.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int channelCount, faces, uploads, fileSize, hunkDepth;
static byte *file, *padded;
static size_t stageSize;
static vidConfig_t vidConfig = {.maxTextureSize = 2048};
void *imp_vidConfig = &vidConfig;
void Image_GetPicmip(const GfxImage *image, Picmip *picmip) { memset(picmip, 0, sizeof(*picmip)); }

int FS_ReadFile(const char *path, void **out)
{
    assert(!strcmp(path, "images/fixture.iwi"));
    GfxImageFileHeader header = {
        .format = channelCount == 1 ? 9 : channelCount == 2 ? 8 : 6,
        .flags = faces == 6 ? 4 : 0, .dimensions = {1, faces == 6 ? 1 : 2, 1}
    };
    fileSize = sizeof(header) + (faces == 6 ? 1 : 3) * faces * channelCount;
    file = calloc(1, fileSize + 1);
    memcpy(file, &header, sizeof(header));
    memcpy(file, "IWi\005", 4);
    for (int i = sizeof(header); i < fileSize; ++i) file[i] = (byte)i;
    *out = file;
    return fileSize;
}

void FS_FreeFile(void *data)
{
    assert(data == file && !hunkDepth && !padded);
    free(file);
    file = NULL;
}

int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = vsnprintf(dest, size, fmt, args);
    va_end(args);
    return result;
}

void Com_Printf(const char *fmt, ...) { (void)fmt; abort(); }

void *Hunk_AllocateTempMemoryInternal(int size)
{
    byte *data = malloc(size);
    memset(data, 0x55, size);
    if (!hunkDepth++) {
        assert(size == fileSize + IMAGE_FILL + IMAGE_LOOKAHEAD);
        padded = data;
    }
    return data;
}

void Hunk_FreeTempMemory(void *data)
{
    if (!--hunkDepth) {
        assert(data == padded);
        padded = NULL;
    }
    free(data);
}

#if __SIZEOF_POINTER__ == 8
void *__Znam(size_t size)
#else
void *__Znam(unsigned int size)
#endif
{ stageSize = size; return malloc(size); }
void __ZdaPv(void *data) { free(data); }

void Image_Setup(GfxImage *image, int w, int h, int d, int flags, int usage, int format)
{
    assert(w == 1 && h == (faces == 6 ? 1 : 2) && d == 1 && !usage);
    assert(padded && !memcmp(file, padded, fileSize));
    for (int i = 0; i < IMAGE_FILL + IMAGE_LOOKAHEAD; ++i) assert(!padded[fileSize + i]);
    image->mapType = flags & 4 ? 5 : 3;
}

void Host_UploadDxtLevel(void *texture, unsigned int level, const void *data, unsigned int bytes) { abort(); }

int Image_CubemapFace(int face) { return face; }

void Image_UploadData(GfxImage *image, int format, int face, int mip, byte *pixels)
{
    assert(face == uploads % faces && mip == (faces == 6 ? 0 : 1) - uploads / faces);
    assert(hunkDepth == faces + 1);
    size_t size = (mip || faces == 6 ? 1 : 2) * channelCount;
    size_t offset = sizeof(GfxImageFileHeader) + (mip || faces == 6 ? 0 : faces * channelCount) + face * size;
    assert(stageSize == size && !memcmp(pixels, file + offset, size));
    ++uploads;
}

int main(void)
{
    for (channelCount = 1; channelCount <= 4; channelCount *= 2) {
        faces = channelCount == 4 ? 6 : 1;
        uploads = 0;
        GfxImage image = {.name = "fixture"};
        assert(Image_LoadFromFile(&image));
        assert(!file && uploads == (faces == 6 ? 6 : 2));
        printf("PASS channels=%d faces=%d uploads=%d\n", channelCount, faces, uploads);
    }
    return 0;
}
