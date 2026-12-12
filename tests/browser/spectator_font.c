#include "common_types.h"
#include <assert.h>
#include <stdio.h>

extern FontHandle UI_GetFontHandle(int fontEnum, float scale);
struct sharedUiInfo_t sharedUiInfo;
static dvar_t small, big, extraBig;
const dvar_t *ui_smallFont = &small;
const dvar_t *ui_bigFont = &big;
const dvar_t *ui_extraBigFont = &extraBig;

float GetRealHeightFromVirtualHeight(float scale) { return scale; }

int main(void)
{
    static struct Font_s smallFont, textFont, boldFont;
    sharedUiInfo.assets.smallFont = &smallFont;
    sharedUiInfo.assets.textFont = &textFont;
    sharedUiInfo.assets.boldFont = &boldFont;
    small.current.value = 0.25f;
    big.current.value = 0.4f;

    /* The spectator heading asks for font 4, with scale 0.5 at 640x480. */
    assert(UI_GetFontHandle(4, 0.25f) == &smallFont);
    assert(UI_GetFontHandle(4, 0.3f) == &textFont);
    assert(UI_GetFontHandle(4, 0.4f) == &boldFont);
    assert(UI_GetFontHandle(4, 0.5f) == &boldFont);
    big.current.value = 0.6f;
    assert(UI_GetFontHandle(4, 0.5f) == &textFont);
    puts("PASS spectator font thresholds");
}
