#include "PC/gfx_d3d/r_image.c"
#include <assert.h>

static int videoMB, systemMB;
static dvar_t rendererMode, manual, color, normal, specular;
dvar_t *r_rendererInUse = &rendererMode;
const dvar_t *r_picmip_manual = &manual, *r_picmip = &color;
const dvar_t *r_picmip_bump = &normal, *r_picmip_spec = &specular;

int R_AvailableTextureMemory(void) { return videoMB; }

static int getMemory(const char *name)
{
    assert(!strcmp(name, "sys_sysMB"));
    return systemMB;
}

static void setDetail(const dvar_t *dvar, int level)
{
    if (dvar == &color) {
        color.current.integer = level;
    } else if (dvar == &normal) {
        normal.current.integer = level;
    } else {
        assert(dvar == &specular);
        specular.current.integer = level;
    }
}

static void ignorePrint(int level, const char *format, ...) {}
refimport_t ri = { .Printf = ignorePrint, .Dvar_GetInt = getMemory, .Dvar_SetInt = setDetail };

static void checkTextureLevels(int renderer, int video, int ram, int c, int n, int s)
{
    rendererMode.current.integer = renderer;
    videoMB = video;
    systemMB = ram;
    R_SetPicmip();
    assert(color.current.integer == c && normal.current.integer == n && specular.current.integer == s);
    assert(IG_SCALAR(2048) == c && IG_SCALAR(2049) == n && IG_SCALAR(2050) == s);
}

int main(void)
{
    /* Upper and lower ends of every retail GPU memory tier. */
    const int dx9[][5] = {
        {0, 119, 2, 2, 2}, {120, 129, 1, 2, 2}, {130, 149, 1, 1, 2}, {150, 189, 1, 1, 1},
        {190, 239, 0, 1, 1}, {240, 299, 0, 0, 1}, {300, 1024, 0, 0, 0}
    };
    for (unsigned i = 0; i < sizeof(dx9) / sizeof(*dx9); ++i) {
        const int *row = dx9[i];
        checkTextureLevels(1, row[0], 512, row[2], row[3], row[4]);
        checkTextureLevels(1, row[1], 512, row[2], row[3], row[4]);
    }
    checkTextureLevels(2, 27, 512, 2, 2, 2);
    checkTextureLevels(2, 28, 512, 1, 1, 1);
    checkTextureLevels(2, 99, 512, 1, 1, 1);
    checkTextureLevels(2, 100, 512, 0, 0, 0);
    checkTextureLevels(2, 256, 383, 1, 1, 1);
    checkTextureLevels(2, 256, 384, 0, 0, 0);
    checkTextureLevels(1, 512, 383, 2, 2, 2);
    checkTextureLevels(1, 512, 384, 1, 1, 1);
    checkTextureLevels(1, 512, 479, 1, 1, 1);
    checkTextureLevels(1, 512, 480, 0, 0, 0);
    manual.current.enabled = 1;
    color.current.integer = 2;
    normal.current.integer = 1;
    specular.current.integer = 3;
    checkTextureLevels(1, 32, 128, 2, 1, 3);
    checkTextureLevels(2, 1024, 1024, 2, 1, 3);
    return 0;
}
