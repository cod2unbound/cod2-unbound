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
     * fullscreen. Once granted, the viewport gives the actual dimensions.
     * Touch games follow the tab throughout. The phone can report an
     * upright screen even when the visible page has turned sideways. */
    MAIN_THREAD_EM_ASM({
        var display = $2 && !Module['touchViewport'] && document.fullscreenEnabled && !document.fullscreenElement && window.screen;
        var pending = display && display.width > 0 && display.height > 0;
        var w = pending ? display.width : window.innerWidth;
        var h = pending ? display.height : window.innerHeight;
        var scale = window.devicePixelRatio || 1;
        HEAP32[$0 >> 2] = Math.max(1, Math.round(w * scale));
        HEAP32[$1 >> 2] = Math.max(1, Math.round(h * scale));
        /* The page compares this with the real display once it has it. */
        Module['toldWidth'] = pending ? HEAP32[$0 >> 2] : 0;
        Module['toldHeight'] = pending ? HEAP32[$1 >> 2] : 0;
    }, width, height, r_fullscreen && r_fullscreen->current.enabled);
}

#if COD2_HOSTED
/* A display can have more pixels each way than WebGL's largest texture, and every picture the
 * renderer makes of the whole display is one. The largest that fits is drawn then, in the
 * display's proportions; the page stretches the canvas over the display as it does with a
 * smaller r_mode. */
static void R_FitBrowserRenderSize(int *width, int *height)
{
    extern refimport_t ri;
    enum { ANY_WEBGL2 = 2048 };
    int longest = *width > *height ? *width : *height, largest;
    if (longest <= ANY_WEBGL2)
        return;
    largest = EM_ASM_INT({
        /* The game's own context is not made yet at the first start. */
        const probe = !GLctx;
        let gl = GLctx;
        if (probe) {
            try { gl = new OffscreenCanvas(1, 1).getContext('webgl2'); } catch { return 0; }
        }
        if (!gl) return 0;
        const most = Math.min(gl.getParameter(gl.MAX_TEXTURE_SIZE), gl.getParameter(gl.MAX_RENDERBUFFER_SIZE),
                              ...gl.getParameter(gl.MAX_VIEWPORT_DIMS));
        if (probe) gl.getExtension('WEBGL_lose_context')?.loseContext();
        return most;
    });
    if (largest <= 0 || longest <= largest)
        return;
    int fitWidth = (int)((double)*width * largest / longest + 0.5);
    int fitHeight = (int)((double)*height * largest / longest + 0.5);
    ri.Printf(0, "The display is %i x %i, more than WebGL can draw here: the picture is %i x %i\n",
              *width, *height, fitWidth, fitHeight);
    *width = fitWidth > 0 ? fitWidth : 1;
    *height = fitHeight > 0 ? fitHeight : 1;
}
#endif
