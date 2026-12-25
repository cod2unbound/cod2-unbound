/* Included by src/PC/gfx_d3d/r_rendertarget.c in the browser build (COD2_HOSTED). */
extern int webgl2_scene_scaled(void);
static int s_sceneAsked; /* its size is being chosen for WebGL to make it */

/* Once WebGL has been asked, the scene is only smaller than the display if it could make it so. */
int RB_SceneTarget_Wanted(void)
{
    return s_sceneAsked || webgl2_scene_scaled();
}

/* The device has been made for this display and its scene comes next (webgl2_set_samples). */
void Web_ChooseScene(int width, int height)
{
    extern void webgl2_scale_scene(int width, int height);

    vidConfig.width = width;
    vidConfig.height = height;
    s_sceneAsked = 1;
    R_ChooseSceneSize();
    s_sceneAsked = 0;
    webgl2_scale_scene(s_sceneWidth, s_sceneHeight);
}

void Web_SceneMade(void)
{
    const int asked = R_SceneScaled();

    R_ChooseSceneSize();
    if (R_SceneScaled())
        ri.Printf(0, "The 3D scene is drawn at %i x %i (r_renderScale)\n", s_sceneWidth, s_sceneHeight);
    else if (asked)
        ri.Printf(0, "WebGL can't make a scene smaller than the display: it is drawn at full size\n");
}
