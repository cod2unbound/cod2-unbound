/* Render scale in the browser: the scene's size at each step, the engine's viewports on it, the
 * mouse's place on the menus, and a display larger than WebGL can draw. */
#include "common_types.h"
#include <emscripten.h>
static int webglLargest;
#undef EM_ASM_INT
#undef MAIN_THREAD_EM_ASM
#define EM_ASM_INT(...) (++probes, webglLargest)
#define MAIN_THREAD_EM_ASM(...) ((void)0)
static int probes;
#include "PC/gfx_d3d/r_rendertarget.c"
#undef VTABLE
#undef DX_RT_IMAGE
#define r_rendererInUse stateRenderer /* declared there without const */
#include "PC/gfx_d3d/rb_state.c"
#include "r_init/01.inc"
#include "platform/macos_input_policy.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>

refimport_t ri;
vidConfig_t vidConfig;
DxGlobals dx;
DxState dxState;
r_backEndGlobals_t backEnd;
r_global_permanent_t rgp;
void *imp_vidConfig = &vidConfig, *imp_dx = &dx;
const dvar_t *r_fullscreen;

static int percent, webglRefuses, lines;
static struct { int width, height, sceneWidth, sceneHeight, samples, alpha; } made;
static char line[256];

int Dvar_GetInt(const char *name)
{
    assert(!strcmp(name, "r_renderScale"));
    return percent;
}
void webgl2_set_scene(int samples, int width, int height, int sceneWidth, int sceneHeight, int alpha)
{
    made.samples = samples;
    made.width = width;
    made.height = height;
    made.sceneWidth = sceneWidth;
    made.sceneHeight = sceneHeight;
    made.alpha = alpha;
}
int webgl2_scene_scaled(void)
{
    return !webglRefuses && (made.sceneWidth != made.width || made.sceneHeight != made.height);
}
static void print(int channel, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    ++lines;
}

static void make(int width, int height, int scale)
{
    vidConfig.width = width;
    vidConfig.height = height;
    percent = scale;
    lines = 0;
    Web_MakeScene(4, 1);
    assert(made.width == width && made.height == height && made.samples == 4 && made.alpha == 1);
    /* The engine works the size out again when it makes its own targets. */
    R_ChooseSceneSize();
}

static void check_size(int width, int height, int scale, int sceneWidth, int sceneHeight)
{
    make(width, height, scale);
    if (made.sceneWidth != sceneWidth || made.sceneHeight != sceneHeight)
        printf("%dx%d at %d: %dx%d\n", width, height, scale, made.sceneWidth, made.sceneHeight);
    assert(made.sceneWidth == sceneWidth && made.sceneHeight == sceneHeight);
    assert(R_SceneWidth() == sceneWidth && R_SceneHeight() == sceneHeight);
    assert(R_SceneScaled() == (sceneWidth != width) && lines == R_SceneScaled());
    assert(vidConfig.width == width && vidConfig.height == height);
}

static GfxViewport on_scene(int x, int y, int width, int height)
{
    GfxViewport seen;
    backEnd.sceneViewport.x = x;
    backEnd.sceneViewport.y = y;
    backEnd.sceneViewport.width = width;
    backEnd.sceneViewport.height = height;
    dxState.viewportBehavior = GFX_USE_VIEWPORT_FOR_VIEW;
    dxState.renderTargetId = R_RENDERTARGET_FRAME_BUFFER;
    dxState.renderTargetWidth = R_SceneWidth();
    dxState.renderTargetHeight = R_SceneHeight();
    assert(RB_GetViewport(&seen));
    return seen;
}

int main(void)
{
    static const int steps[] = {100, 85, 75, 67, 50};
    static const int displays[][2] = {{640, 480}, {1280, 720}, {1366, 768}, {1921, 1081}, {2559, 1439}, {3840, 2160}, {5120, 2880}, {8191, 4607}};
    ri.Printf = print;

    /* The steps on a 5K display, and odd sizes: whole pixels, and an even number of them. */
    check_size(5120, 2880, 100, 5120, 2880);
    check_size(5120, 2880, 85, 4352, 2448);
    check_size(5120, 2880, 75, 3840, 2160);
    check_size(5120, 2880, 67, 3430, 1930);
    check_size(5120, 2880, 50, 2560, 1440);
    check_size(1367, 769, 50, 684, 384);
    check_size(1367, 769, 67, 916, 514);
    /* Below and above what the Mac offers: the engine's own bounds. */
    check_size(5120, 2880, 10, 2560, 1440);
    check_size(5120, 2880, 200, 5120, 2880);
    check_size(2, 2, 50, 2, 2);

    for (unsigned d = 0; d < sizeof(displays) / sizeof(*displays); ++d) {
        for (unsigned s = 0; s < sizeof(steps) / sizeof(*steps); ++s) {
            const int width = displays[d][0], height = displays[d][1];
            make(width, height, steps[s]);
            /* A view over the whole display covers the whole scene, and views that meet still meet. */
            GfxViewport all = on_scene(0, 0, width, height);
            assert(!all.x && !all.y && all.width == R_SceneWidth() && all.height == R_SceneHeight());
            for (int cut = 1; cut < width; cut += 97) {
                GfxViewport left = on_scene(0, 0, cut, height), right = on_scene(cut, 0, width - cut, height);
                assert(left.x == 0 && right.x + right.width == R_SceneWidth());
                assert(left.x + left.width == right.x || left.width == 1);
            }
            /* The menus are drawn over the display and the mouse is read off it: what is drawn at a place is hit there. */
            GfxViewport flat;
            dxState.renderTargetWidth = width;
            dxState.renderTargetHeight = height;
            backEnd.sceneViewport.x = backEnd.sceneViewport.y = 0;
            backEnd.sceneViewport.width = width;
            backEnd.sceneViewport.height = height;
            assert(RB_GetViewport(&flat));
            for (int x = 0; x < 640; x += 13) {
                int y = x * 3 / 4, uiX, uiY;
                int atX = (int)(((float)x + 0.5f) * (float)flat.width / 640.0f), atY = (int)(((float)y + 0.5f) * (float)flat.height / 480.0f);
                MacInput_RenderToUI(atX, atY, width, height, &uiX, &uiY);
                assert(uiX >= x - 1 && uiX <= x + 1 && uiY >= y - 1 && uiY <= y + 1);
            }
        }
    }

    /* WebGL refuses the smaller buffer: full size, said once, and asked again at the next start. */
    webglRefuses = 1;
    make(3840, 2160, 50);
    assert(!R_SceneScaled() && R_SceneWidth() == 3840 && R_SceneHeight() == 2160 && lines == 1 && strstr(line, "full size"));
    webglRefuses = 0;
    check_size(3840, 2160, 50, 1920, 1080);

    /* The largest picture that fits, in the display's proportions. */
    static const struct { int largest, width, height, fitWidth, fitHeight, asked; } fits[] = {
        {16384, 1920, 1080, 1920, 1080, 0}, {16384, 2048, 2048, 2048, 2048, 0}, {4096, 5120, 2880, 4096, 2304, 1},
        {8192, 15360, 8640, 8192, 4608, 1}, {8192, 4320, 15360, 2304, 8192, 1}, {8192, 8192, 8192, 8192, 8192, 1},
        {8192, 8193, 1, 8192, 1, 1}, {4096, 65535, 3, 4096, 1, 1}, {0, 9000, 5000, 9000, 5000, 1}};
    for (unsigned i = 0; i < sizeof(fits) / sizeof(*fits); ++i) {
        int width = fits[i].width, height = fits[i].height;
        webglLargest = fits[i].largest;
        probes = lines = 0;
        R_FitBrowserRenderSize(&width, &height);
        assert(width == fits[i].fitWidth && height == fits[i].fitHeight && probes == fits[i].asked);
        assert(lines == (width != fits[i].width));
    }
    return 0;
}
