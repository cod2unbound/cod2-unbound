/* Exercise the same aspect selection as browser renderer initialization. */
#include <math.h>
#include <stdio.h>

typedef struct { struct { int integer; } current; } dvar_t;
typedef struct { void *device; int hasSeparateAlphaBlend, hasTransparencyMsaa; } DxGlobals;
typedef struct { int width, height; float aspectRatioWindow, aspectRatioPixel; } vidConfig_t;
static dvar_t selection;
const dvar_t *r_aspectRatio = &selection, *r_rendererInUse;
vidConfig_t vidConfig;
static struct { void (*Printf)(int channel, const char *format, ...); } ri;

void Web_ApplyDisplayRate(void) {}
#define MAIN_THREAD_EM_ASM(...) ((void)0)
#include "../../src/web/seams/r_init/02.inc"

static int check(int width, int height, int setting, float expected)
{
    selection.current.integer = setting;
    vidConfig.aspectRatioWindow = 0;
#include "../../src/web/seams/r_init/07.inc"
    if (vidConfig.aspectRatioWindow == expected)
        return 0;
    fprintf(stderr, "%dx%d setting %d gave %f, expected %f\n",
            width, height, setting, vidConfig.aspectRatioWindow, expected);
    return 1;
}

int main(void)
{
    const float standard = 4.0f / 3.0f, wide = 16.0f / 10.0f, hd = 16.0f / 9.0f;
    int failures = 0;
    failures += check(1280, 634, 0, hd);
    failures += check(1920, 1080, 0, hd);
    failures += check(1280, 800, 0, wide);
    failures += check(1024, 768, 0, standard);
    failures += check(1280, 1024, 0, standard);
    failures += check(720, 1280, 0, standard);
    /* Native rounds 16 * height / width before choosing a mode. */
    failures += check(1600, 949, 0, hd);
    failures += check(1600, 950, 0, wide);
    failures += check(1600, 1049, 0, wide);
    failures += check(1600, 1050, 0, standard);
    failures += check(1280, 634, 1, standard);
    failures += check(1280, 634, 2, wide);
    failures += check(800, 600, 3, hd);
    return failures != 0;
}
