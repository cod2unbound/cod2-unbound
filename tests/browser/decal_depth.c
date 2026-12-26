/* Check browser capabilities used by decals, cubemap uploads, blending and smooth edges. */
#include <math.h>
#include <stdio.h>

typedef struct { struct { int integer; } current; } dvar_t;
typedef struct { void *device; int hasSeparateAlphaBlend, slopeScaleDepthBias, canMipCubemaps, maxAnisotropy, hasBlendOp, hasTransparencyMsaa; } DxGlobals;
typedef struct { int width, height, maxTextureMaps, maxTextureSize; float aspectRatioWindow, aspectRatioPixel; } vidConfig_t;
static dvar_t samples;
const dvar_t *r_aaSamples = &samples, *r_rendererInUse;
DxGlobals dx;
vidConfig_t vidConfig;
static struct { void (*Printf)(int channel, const char *format, ...); } ri;
#define EM_ASM_INT(...) 1
#define MAIN_THREAD_EM_ASM(...) ((void)0)

void webgl2_set_samples(int count, int width, int height, int dx9) {}
int webgl2_scene_has_alpha(void) { return 1; }
int webgl2_scene_antialiased(void) { return samples.current.integer > 1; }
#include "../../src/web/seams/r_init/02.inc"

static int check(int renderer, int count)
{
    int width = 800, height = 600;
    samples.current.integer = count;
    dx.slopeScaleDepthBias = 0;
    dx.canMipCubemaps = 0;
#include "../../src/web/seams/r_init/06.inc"
    if (!dx.canMipCubemaps) {
        fprintf(stderr, "Missing cubemap mipmaps with renderer %d, AA %d\n", renderer, count);
        return 1;
    }
    if (!dx.hasBlendOp || dx.hasTransparencyMsaa != (count > 1)) {
        fprintf(stderr, "Blend operations %d, smooth edges %d with AA %d\n", dx.hasBlendOp, dx.hasTransparencyMsaa, count);
        return 1;
    }
    if (dx.slopeScaleDepthBias)
        return 0;
    fprintf(stderr, "Missing slope-scaled depth bias with renderer %d, AA %d\n", renderer, count);
    return 1;
}

int main(void)
{
    int failures = 0;
    for (int renderer = 1; renderer <= 2; ++renderer)
        for (int count = 1; count <= 4; count *= 2)
            failures += check(renderer, count);
    return failures != 0;
}
