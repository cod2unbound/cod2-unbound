/* Bridge the engine's own geometry types to the test's native D3D9 headers. */
#include "common_types.h"
#include "PC/gfx_d3d/r_cod2x_xray.h"

r_backEndGlobals_t backEnd;

void TestXrayOverlay(void *device, int mode, int visible, int team)
{
    static GfxViewParms view;
    static GfxEntity player;
    backEnd.viewParms = &view;
    backEnd.currentEntity = &player;
    GfxDrawPrimArgs args = {0, 4, 2, {.buf = {0, 0}}};
    Cod2xXraySettings settings = {.mode = mode, .visible = visible, .outline = 2, .glow = 1, .core = 1};
    settings.color[1][0] = 1;
    settings.color[2][1] = 1;
    player.renderFxFlags = COD2X_XRAY_TAG | (team << COD2X_XRAY_TEAM_SHIFT);
    R_Cod2xXraySettings(&settings);
    R_Cod2xXrayBegin(NULL, 0, 6, 1);
    R_Cod2xXrayIndexed(device, &args, 2);
    R_Cod2xXrayEnd();
}
