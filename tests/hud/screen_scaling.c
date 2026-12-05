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
    /* Non-square pixels also exercise the retail horizontal operation order. */
    client.vidConfig.width = 640;
    client.vidConfig.height = 480;
    client.vidConfig.aspectRatioPixel = 0.9f;
    SetScreenScaling(0.9f, 0.93f, 0, 0, 640, 480);
    assert(SP->virtualViewableMin[0] == 0x1.ccccdp4f);
    assert(SP->virtualViewableMax[0] == 0x1.119996p9f);
    float x = 26.5f, y = 18.0f, width = 132.25f, height = 41.25f;
    CalcScreenPlacement(&x, &y, &width, &height, 0, 0);
    assert(x == -0x1.871d28p2f && width == 0x1.25e392p7f);
    return 0;
}
