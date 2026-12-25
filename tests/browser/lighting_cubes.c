/* Check the browser generator against the six native BGRA upload buffers
 * for each built-in. The sun direction is fixed in main. */
#include "PC/gfx_d3d/r_image_load_obj.c"
#include <stdio.h>
#include <stdlib.h>

r_global_permanent_t rgp;
static GfxWorld scene;
static GfxImage image;
static const struct {
    const char *name;
    uint32_t faceHash[6];
} reference[] = {
    {"$lightgridweights0",
     {0x86d571fau, 0x54763a68u, 0xa286b7a5u, 0xa093ceb7u, 0x136e3e5fu, 0xfceafca7u}},
    {"$lightgridweights1",
     {0x67c50cc2u, 0xa001c228u, 0x6ee3e2dfu, 0xa99b8ed1u, 0x46ef4e53u, 0x3554d1fbu}},
    {"$watercolor",
     {0x997230f5u, 0x997230f5u, 0x9d716b45u, 0x9d716b45u, 0x71b78705u, 0x71b78705u}},
    {"$sunhalfangle",
     {0x1102f32fu, 0x32b5893cu, 0xd9c5daecu, 0x78b02725u, 0x99233152u, 0xc819479au}},
};
static unsigned cubeIndex, faces;
static int errors;

GfxImage *Image_Alloc(const char *name, int category, int semantic, int track) { return &image; }
void Image_Setup(GfxImage *im, int width, int height, int depth, int flags, int usage, int format)
{
    im->width = width;
    im->height = height;
}
int Image_CubemapFace(int face) { return face; }
void Image_UploadData(GfxImage *im, int format, int face, int mip, byte *pixels)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < (size_t)im->width * im->height * 4; ++i)
        hash = (hash ^ pixels[i]) * 16777619u;
    if (face < 0 || face >= 6 || (faces & (1u << face)) || mip || format != D3DFMT_A8R8G8B8 ||
        hash != reference[cubeIndex].faceHash[face]) {
        fprintf(stderr, "%s face %d unexpected upload (hash %08x)\n", reference[cubeIndex].name, face, hash);
        errors++;
        return;
    }
    faces |= 1u << face;
}
void *Hunk_AllocateTempMemoryInternal(int bytes) { return malloc(bytes); }
void Hunk_FreeTempMemory(void *buffer) { free(buffer); }

/* Built-in lookup must complete without falling through to the filesystem. */
int FS_ReadFile(const char *path, void **buffer) { abort(); }
void FS_FreeFile(void *buffer) { abort(); }
int Com_sprintf(char *dst, int size, const char *format, ...) { abort(); }
void Com_Printf(const char *format, ...) {}
void R_GenerateOutdoorImage(GfxImage *im) { abort(); }
void Image_BuildSpecularityMap(float shift, byte *pixels) { abort(); }

int main(void)
{
    rgp.world = &scene;
    scene.sunLight.position[0] = 0.36f;
    scene.sunLight.position[1] = -0.48f;
    scene.sunLight.position[2] = 0.80f;
    for (cubeIndex = 0; cubeIndex < sizeof(reference)/sizeof(reference[0]); ++cubeIndex) {
        faces = 0;
        if (!Image_Load(reference[cubeIndex].name, 1, 1) || faces != 0x3f) return 1;
    }
    return errors != 0;
}
