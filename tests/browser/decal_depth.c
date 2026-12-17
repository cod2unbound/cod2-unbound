/* Exercise the browser capability used by RB_SupportsSlopeScaleDepthBias. */
#include <stdio.h>

typedef struct { struct { int integer; } current; } dvar_t;
static dvar_t samples;
const dvar_t *r_aaSamples = &samples;
static struct { int hasSeparateAlphaBlend, slopeScaleDepthBias, maxAnisotropy; } dx;
static struct { int maxTextureMaps; } vidConfig;
#define EM_ASM_INT(...) 1

void webgl2_set_samples(int count, int width, int height, int dx9) {}
int webgl2_scene_has_alpha(void) { return 1; }

static int check(int renderer, int count)
{
    int width = 800, height = 600;
    samples.current.integer = count;
    dx.slopeScaleDepthBias = 0;
#include "../../src/web/seams/r_init/06.inc"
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
