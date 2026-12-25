/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
/* The scene's own buffers for a display of this size, and what the renderer may ask of them. */
static void R_WebMakeScene(int width, int height, int dx7)
{
    extern DxGlobals dx;
    extern const dvar_t *r_aaSamples;
    extern void webgl2_set_samples(int, int, int, int);
    extern int webgl2_scene_has_alpha(void), webgl2_scene_antialiased(void);
#if COD2_HOSTED
    extern void Web_ChooseScene(int, int), Web_SceneMade(void);
    Web_ChooseScene(width, height);
#endif
    webgl2_set_samples(r_aaSamples->current.integer, width, height, !dx7);
#if COD2_HOSTED
    Web_SceneMade();
#endif
    dx.hasSeparateAlphaBlend = !dx7 && webgl2_scene_has_alpha();
    /* r_aaAlpha has edges to smooth when the scene has samples. */
    dx.hasTransparencyMsaa = webgl2_scene_antialiased();
}

static void R_WebSetAspect(int width, int height)
{
    extern vidConfig_t vidConfig;
    extern const dvar_t *r_aspectRatio;
    const float aspectRatios[] = {0, 4.0f / 3.0f, 16.0f / 10.0f, 16.0f / 9.0f};
    int aspect = r_aspectRatio->current.integer;
    vidConfig.aspectRatioWindow = (float)width / (float)height;
    if (!aspect) {
        /* Match R_SetNativeAspectRatio. The page preserves the canvas
         * proportions even when the document enters fullscreen. */
        int ratio = (int)floorf(((float)height * 16.0f) / (float)width + 0.5f);
        aspect = ratio == 10 ? 2 : ratio > 9 ? 1 : 3;
    }
    if (aspect >= 1 && aspect <= 3) vidConfig.aspectRatioWindow = aspectRatios[aspect];
}

/* Some browsers tell a page the real size of the screen only once full screen is on. The picture then takes it
 * without a new start of the renderer, which the game refuses while it runs a server: the window, the scene and the
 * renderer's targets are made again, between two frames, and everything that was loaded stays. Zero when the
 * size is right already. */
int R_WebFitDisplay(void)
{
    extern DxGlobals dx;
    extern vidConfig_t vidConfig;
    extern struct SDL_Window *sdl_gl_window;
    extern int sdl_gl_width, sdl_gl_height;
    extern void SDL_SetWindowSize(struct SDL_Window *window, int width, int height);
    extern void R_SyncRenderThread(void), RB_UnbindAllImages(void), R_ShutdownRenderTargets(void);
    extern void R_InitRenderTargets(void), RB_InitSceneViewport(void), RB_SetInitialState(void);
    extern void Web_SizeBackBuffer(int width, int height);
    int width = 0, height = 0;

    if (!dx.device)
        return 0;
    R_GetBrowserRenderSize(&width, &height);
#if COD2_HOSTED
    R_FitBrowserRenderSize(&width, &height);
#endif
    if (width == vidConfig.width && height == vidConfig.height)
        return 0;
    ri.Printf(0, "The picture takes the size of the display: %i x %i, was %i x %i\n",
              width, height, vidConfig.width, vidConfig.height);

    R_SyncRenderThread();
    RB_UnbindAllImages();
    R_ShutdownRenderTargets();
    sdl_gl_width = width;
    sdl_gl_height = height;
    SDL_SetWindowSize(sdl_gl_window, width, height);
    Web_SizeBackBuffer(width, height);
    vidConfig.width = width;
    vidConfig.height = height;
    R_WebSetAspect(width, height);
    vidConfig.aspectRatioPixel = (float)height * vidConfig.aspectRatioWindow / (float)width;
    R_WebMakeScene(width, height, r_rendererInUse->current.integer == 2);
    RB_InitSceneViewport();
    R_InitRenderTargets();
    RB_SetInitialState();
    MAIN_THREAD_EM_ASM({ Module['fitCanvas']?.($0, $1); }, width, height);
    return 1;
}
