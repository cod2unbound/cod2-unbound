/* The radar background uses physical edges. Player positions stay virtual. */
#include <assert.h>
#include <stdio.h>
typedef struct { struct { int integer; } current; } dvar_t;
static dvar_t renderer = {{2}};
const dvar_t *r_rendererInUse = &renderer;
typedef float vec_t;
typedef void *MaterialHandle;
#include "../../src/web/seams/cg_cod2x_radar/01.inc"

static float actualY, actualAngle, scale;
static const float white[4] = {1, 1, 1, 1};

void CalcScreenPlacement(float *x, float *y, float *w, float *h, int ha, int va)
{
    assert(ha == 1 && va == 1);
    *x *= 1.5f;
    *y *= scale;
    *w *= 1.5f;
    *h *= scale;
}

void CG_DrawRotatedPicPhysical(float x, float y, float w, float h, float angle,
                               const vec_t *color, MaterialHandle material)
{
    assert(x == 586.5f && w > 0 && h > 0 && color == white && material == &scale);
    actualY = y;
    actualAngle = angle;
}

static void check(float y, float size, int angle, int tie)
{
    actualY = -1;
    CG_DrawRadarMap(391, y, size, angle, white, &scale);
    assert(actualAngle == angle);
    assert(actualY == y * scale - (tie ? 1.0f / 256 : 0));
}

int main(void)
{
    scale = 720 * (1.0f / 480);
    check(64, 200, 0, 0);
    check(64.75f, 200, 0, 0);
    check(65, 200, 0, 1);
    check(65.25f, 200, 0, 0);
    check(66, 200, 0, 0);
    check(165, 150, 90, 1);
    check(165, 150, -90, 1);
    check(65, 200, 180, 1);
    check(65, 200, 45, 0);
    check(65, 201, 0, 0);
    renderer.current.integer = 3;
    check(65, 200, 0, 0);
    check(165, 150, 90, 0);
    scale = 1;
    check(65, 200, 0, 0);
    puts("PASS radar placement");
    return 0;
}
