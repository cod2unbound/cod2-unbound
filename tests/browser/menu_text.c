/* Capture physical positions from the two production menu text paths. */
#include "common_types.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static float drawnX, drawnY;
static int draws, mismatches;

#define diag_drawtext(...) ((void)0)
#define CL_NormalizedTextScale(font, scale) (scale)
#define CalcSplitScreenTextOffset(...) ((void)0)
#define CL_DrawTextPhysical(text, len, font, x, y, ...) recordDraw(x, y)
#define CL_DrawTextPhysicalWithCursor(text, len, font, x, y, ...) recordDraw(x, y)

static void recordDraw(float x, float y)
{
    drawnX = x;
    drawnY = y;
    ++draws;
}

static void CalcScreenPlacement(float *x, float *y, float *w, float *h, int ha, int va)
{
    assert(ha == 1 && va == 2);
    *x *= 2;
    *y *= 3;
}

#include "menu_text_source.h"

static void checkPlacement(float x, float y, float expectedX, float expectedY)
{
    draws = 0;
    UI_DrawText("text", 4, NULL, x, y, 1, 2, 1, NULL, 0);
    assert(draws == 1);
    if (drawnX != expectedX || drawnY != expectedY) ++mismatches;
    UI_DrawTextWithCursor("text", 4, NULL, x, y, 1, 2, 1, NULL, 0, 2, '|');
    assert(draws == 2);
    if (drawnX != expectedX || drawnY != expectedY) ++mismatches;
}

int main(void)
{
    /* After placement, round exact halves to the even physical pixel. */
    checkPlacement(110.25f, 15.5f, 220, 46);
    checkPlacement(110.75f, 16.5f, 222, 50);
    checkPlacement(-0.75f, -0.5f, -2, -2);
    checkPlacement(110.24f, 15.51f, 220, 47);
    checkPlacement(110.26f, 15.49f, 221, 46);
    if (mismatches) { printf("%d failed placements\n", mismatches); return 1; }
    puts("Menu labels and edit cursors agree at physical pixel boundaries.");
    return 0;
}
