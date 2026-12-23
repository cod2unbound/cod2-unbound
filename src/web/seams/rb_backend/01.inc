/* Included by src/PC/gfx_d3d/rb_backend.c in the browser build (COD2_HOSTED). */
/* Render scale. The scene is drawn into a buffer of its own that is smaller than the
 * canvas (webgl2_compat.c). It is stretched over the canvas where the scene ends, and
 * everything after it (glow, the HUD, menus, text) is drawn there in the display's
 * pixels. The scene ends at its late post effects, or at the first flat command. */
extern int R_SceneScaled(void);
extern int R_SceneWidth(void);
extern int R_SceneHeight(void);
static int rb_sceneDone; /* this frame's scene is on the canvas already */

static void RB_SceneBind(int scene)
{
    extern void webgl2_scene_begin(void), webgl2_scene_end(void);
    GfxRenderTarget *frame = &dx.renderTargets[R_RENDERTARGET_FRAME_BUFFER];
    const vidConfig_t *display = (const vidConfig_t *)imp_vidConfig;

    if (tess.indexCount || tess.optimizedIndexCount)
        RB_EndSurface();
    if (scene)
        webgl2_scene_begin();
    else
        webgl2_scene_end();
    frame->width = scene ? R_SceneWidth() : display->width;
    frame->height = scene ? R_SceneHeight() : display->height;
    if (dxState.renderTargetId == R_RENDERTARGET_FRAME_BUFFER) {
        GfxViewport whole = {0, 0, frame->width, frame->height};
        dxState.renderTargetId = (GfxRenderTargetId)-1;
        RB_SetRenderTarget(R_RENDERTARGET_FRAME_BUFFER);
        dxState.viewport.Width = 0; /* the engine's record is new, WebGL's viewport is not yet */
        RB_SetViewport(&whole);
    }
}

static void RB_SceneEndBefore2D(void)
{
    extern int webgl2_scene_is_open(void);
    if (!webgl2_scene_is_open())
        return;
    RB_SceneBind(0);
    rb_sceneDone = 1;
}

/* Only the scene's own commands select the frame buffer. Anything more after the scene
 * has ended goes onto the canvas. */
static void RB_SceneStart(GfxRenderTargetId target)
{
    if (target == R_RENDERTARGET_FRAME_BUFFER && !rb_sceneDone && R_SceneScaled())
        RB_SceneBind(1);
}

static void RB_SceneFrameEnd(void)
{
    RB_SceneEndBefore2D();
    rb_sceneDone = 0;
}

#if COD2X_FILM
/* The film colors are drawn in the display's pixels, and find the sky by its depth. */
static void RB_SceneEndForFilm(const Cod2xFilmPass *pass)
{
    extern void webgl2_scene_depth_to_canvas(void);
    RB_SceneEndBefore2D();
    if (R_SceneScaled() && pass->settings.skySaturation != pass->settings.saturation)
        webgl2_scene_depth_to_canvas();
}
#endif
