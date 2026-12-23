/* Included by src/PC/gfx_d3d/r_rendertarget.c in the browser build (COD2_HOSTED). */
static int s_sceneRefused; /* WebGL would not make the smaller scene */

int RB_SceneTarget_Wanted(void)
{
    return !s_sceneRefused;
}

/* Called when the device has been made and the display's size is known. */
void Web_MakeScene(int samples, int alpha)
{
    extern void webgl2_set_scene(int samples, int width, int height, int scene_width, int scene_height, int alpha);
    extern int webgl2_scene_scaled(void);
    const vidConfig_t *display = VIDCONFIG();

    s_sceneRefused = 0;
    R_ChooseSceneSize();
    webgl2_set_scene(samples, display->width, display->height, s_sceneWidth, s_sceneHeight, alpha);
    if (!R_SceneScaled())
        return;
    if (webgl2_scene_scaled()) {
        ri.Printf(0, "The 3D scene is drawn at %i x %i (r_renderScale)\n", s_sceneWidth, s_sceneHeight);
        return;
    }
    s_sceneRefused = 1;
    R_ChooseSceneSize();
    ri.Printf(0, "WebGL can't make a scene smaller than the display: it is drawn at full size\n");
}
