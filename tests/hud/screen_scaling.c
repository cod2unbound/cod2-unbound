#include "PC/client_mp/screen_placement_mp.c"
#include <assert.h>

static clientStatic_t client;
byte *cls_ptr_195ecac = (byte *)&client;
unsigned char spGlob[sizeof(struct ScreenPlacementGlob)] __attribute__((aligned(16)));

int main(void)
{
    /* The Windows 1.3 vertical scale at 0x44bbfe multiplies by the
       single-precision reciprocal of 480. Check both HUD alignment modes. */
    const struct { int height; float scale; int row; } cases[] = {
        {480, 1.0f, 18}, {600, 0x1.400002p0f, 23}, {720, 0x1.800002p0f, 27},
        {768, 0x1.99999cp0f, 29}, {900, 0x1.e00002p0f, 34}, {1080, 2.25f, 40}
    };
    client.vidConfig.aspectRatioPixel = 1.0f;
    client.vidConfig.width = 1280;
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        client.vidConfig.height = cases[i].height;
        SetScreenScaling(1.0f, 1.0f, 0, 0, 1280, cases[i].height);
        assert(SP->scaleVirtualToReal[1] == cases[i].scale);
        assert(SP->scaleVirtualToFull[1] == cases[i].scale);
        assert(ScrPlace_RealViewportHeight() == cases[i].height);
        float y = GetRealHeightFromVirtualHeight(18.0f);
        assert((int)__builtin_rintf(y) == cases[i].row);
    }
    return 0;
}
