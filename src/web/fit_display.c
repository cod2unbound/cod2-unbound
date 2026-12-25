/* Some browsers tell a page the real size of the screen only once full screen is on. The page says so then, and the
 * picture takes that size where it is: in the menu, in a match and while this tab runs a server, which a new start of
 * the renderer (vid_restart) is refused in. */
#include "common_types.h"
#include "imports.h"
#include <emscripten/emscripten.h>
#include <stdatomic.h>

extern clientStatic_t cls;
extern cgs_t *cgs;
extern uiInfo_t *uiInfo;
extern void *imp_g_console_field_width, *imp_g_consoleField;
extern vidConfig_t vidConfig;
extern int R_WebFitDisplay(void);
extern void SetScreenScaling(float safeAreaH, float safeAreaV, int x, int y, int width, int height);

static atomic_int askedForDisplay;

EMSCRIPTEN_KEEPALIVE void cod2_web_fit_display(void)
{
    atomic_store(&askedForDisplay, 1);
}

/* On the game's thread, between two frames: what CL_InitRenderer, UI_Init and CG_Init copy from the renderer. */
void Web_FitDisplay(void)
{
    /* A recording that went back to an earlier place has the match's copies of that time. */
    if (cgs && cgs->viewWidth && cgs->viewWidth != cls.vidConfig.width) {
        cgs->viewWidth = cls.vidConfig.width;
        cgs->viewHeight = cls.vidConfig.height;
        cgs->viewAspect = cls.vidConfig.aspectRatioWindow;
    }
    if (!atomic_load(&askedForDisplay) || !cls.rendererStarted)
        return;
    atomic_store(&askedForDisplay, 0);
    if (!R_WebFitDisplay())
        return;

    const int width = vidConfig.width, height = vidConfig.height;
    cls.vidConfig = vidConfig;
    SetScreenScaling(1.0f, 1.0f, 0, 0, width, height);
    *(int *)imp_g_console_field_width = width - 0x20;
    ((field_t *)imp_g_consoleField)->widthInPixels = width - 0x20;

    displayContextDef_t *menus = &uiInfo->uiDC;
    menus->screenWidth = width;
    menus->screenHeight = height;
    menus->screenAspect = vidConfig.aspectRatioWindow;
    menus->bias = width * 480 > height * 640 ? ((float)width - (float)height * (4.0f / 3.0f)) * 0.5f : 0.0f;

    if (cgs && cgs->viewWidth) {
        cgs->viewWidth = width;
        cgs->viewHeight = height;
        cgs->viewAspect = vidConfig.aspectRatioWindow;
    }
}
