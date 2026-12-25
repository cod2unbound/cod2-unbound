/* Included by cg_cod2x_radar.c for the map image only. */
#include <math.h>

extern void CalcScreenPlacement(float *, float *, float *, float *, int, int);
extern void CG_DrawRotatedPicPhysical(float, float, float, float, float, const vec_t *, MaterialHandle);

static void CG_DrawRadarMap(float x, float y, float size, int angle,
                            const vec_t *color, MaterialHandle material)
{
    float w = size, h = size;
    CalcScreenPlacement(&x, &y, &w, &h, 1, 1);

    /* With Y pointing down, WebGL includes the lower edge at a pixel
     * center where the native renderer includes the upper one. Move
     * both horizontal edges together by one 8-bit subpixel only on ties.
     * Allow for rounding in the virtual-to-display scale and rotation. */
    /* DX9 already applies this step to the whole HUD projection. */
    extern const dvar_t *r_rendererInUse;
    if (r_rendererInUse && r_rendererInUse->current.integer == 2 && angle % 90 == 0) {
        const float step = 1.0f / 256.0f;
        float halfHeight = (angle % 180 == 0 ? h : w) * 0.5f;
        float center = y + h * 0.5f;
        float top = center - halfHeight, bottom = center + halfHeight;
        if (fabsf(top - floorf(top) - 0.5f) < step * 0.5f &&
            fabsf(bottom - floorf(bottom) - 0.5f) < step * 0.5f)
            y -= step;
    }
    CG_DrawRotatedPicPhysical(x, y, w, h, (float)angle, color, material);
}
