/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
#include <emscripten.h>

extern const dvar_t *r_fullscreen;
static void R_GetBrowserRenderSize(int *width, int *height)
{
    extern const dvar_t *r_mode;
    int index = r_mode ? r_mode->current.integer : 0;
    if (index > 0 && index < r_mode->domain.enumeration.stringCount &&
        sscanf(r_mode->domain.enumeration.strings[index], "%dx%d", width, height) == 2)
        return;
    /* Native allocates the render targets before the player can accept
     * fullscreen. Once granted, the viewport gives the actual dimensions. */
    MAIN_THREAD_EM_ASM({
        var display = $2 && document.fullscreenEnabled && !document.fullscreenElement && window.screen;
        var pending = display && display.width > 0 && display.height > 0;
        var w = pending ? display.width : window.innerWidth;
        var h = pending ? display.height : window.innerHeight;
        var scale = window.devicePixelRatio || 1;
        HEAP32[$0 >> 2] = Math.max(1, Math.round(w * scale));
        HEAP32[$1 >> 2] = Math.max(1, Math.round(h * scale));
    }, width, height, r_fullscreen && r_fullscreen->current.enabled);
}
