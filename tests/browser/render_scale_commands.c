/* Where the smaller 3D scene begins and ends in a frame's commands (render scale). Everything
 * flat has to find the canvas, in the display's pixels, and a frame draws one scene. */
#include "PC/gfx_d3d/rb_backend.c"
#include <assert.h>
#include <stdio.h>

r_backEndGlobals_t backEnd;
materialCommands_t tess;
DxState dxState;
DxGlobals dx;
vidConfig_t vidConfig = {.width = 1920, .height = 1080};
r_global_permanent_t rgp;
int alwaysfails, rb_wholeViewportBatch;
refimport_t ri;
void *imp_vidConfig = &vidConfig, *imp_dx = &dx, *imp_rgp = &rgp;

static Material picture;
static GfxImage target[16];
static dvar_t renderer, glow, zero;
dvar_t *r_rendererInUse = &renderer;
const dvar_t *r_glow = &glow, *r_fullbright = &zero, *r_showFbColorDebug = &zero, *r_blur = &zero, *sc_showDebug = &zero,
             *r_glowBloomCutoff = &zero, *r_glowBloomDesaturation = &zero;
static const dvar_t *two[2] = {&zero, &zero};
void *imp_r_glowBloomIntensity = two, *imp_r_glowSkyBleedIntensity = two, *imp_r_glowRadius = two;
static int passes;
void *imp_g_TotalFilterPasses = &passes;

static int scaled, open, begun, ended, drawn, viewports, copied, filtered;

int R_SceneScaled(void) { return scaled; }
int R_SceneWidth(void) { return scaled ? 1440 : 1920; }
int R_SceneHeight(void) { return scaled ? 810 : 1080; }
int webgl2_scene_is_open(void) { return open; }
void webgl2_scene_begin(void) { assert(scaled && !open); open = 1; ++begun; }
void webgl2_scene_end(void) { assert(open); open = 0; ++ended; }

#if COD2X_FILM
static int depths, films;
void webgl2_scene_depth_to_canvas(void)
{
    assert(scaled && !open && !films);
    ++depths;
}
void R_Cod2xFilm_Apply(const Cod2xFilmPass *pass)
{
    assert(!open && dxState.renderTargetWidth == 1920);
    ++films;
}
#endif

static void check_target(void)
{
    const GfxRenderTarget *frame = &dx.renderTargets[R_RENDERTARGET_FRAME_BUFFER];
    assert(frame->width == (open ? 1440 : 1920) && frame->height == (open ? 810 : 1080));
}
void RB_SetRenderTarget(int id)
{
    if (dxState.renderTargetId == id)
        return;
    dxState.renderTargetId = id;
    if (id == R_RENDERTARGET_FRAME_BUFFER) {
        check_target();
        dxState.renderTargetWidth = dx.renderTargets[id].width;
        dxState.renderTargetHeight = dx.renderTargets[id].height;
        dxState.viewport.Width = dx.renderTargets[id].width;
        backEnd.projection2D = 0;
    }
}
void RB_SetViewport(const GfxViewport *whole)
{
    assert(!dxState.viewport.Width); /* else the engine takes WebGL's for set already */
    assert(!whole->x && !whole->y && whole->width == dxState.renderTargetWidth && whole->height == dxState.renderTargetHeight);
    dxState.viewport.Width = whole->width;
    ++viewports;
}
Bool RB_GetViewport(GfxViewport *viewport) { return 0; }
void RB_EndSurface(void) { tess.indexCount = tess.vertexCount = 0; }
void RB_BeginSurface(const Material *material, MaterialTechniqueType type, int lightmap)
{
    assert(!open && dxState.renderTargetWidth == 1920);
    tess.material = material;
    tess.techType = type;
    ++drawn;
}
static ULONG release(void *surface) { return 0; }
IDirect3DSurface9 *Image_GetSurface(GfxImage *image)
{
    static ULONG (*const methods[3])(void *) = {0, 0, release};
    static const void *surface = methods;
    return (IDirect3DSurface9 *)&surface;
}
static int stretch(void *device, void *from, void *fromRect, void *to, void *toRect, int filter)
{
    assert(open == scaled); /* the scene is copied before it ends */
    ++copied;
    return 0;
}
static int stretch_canvas(void *device, void *from, void *fromRect, void *to, void *toRect, int filter)
{
    assert(!open);
    ++copied;
    return 0;
}
void RB_GlowFilterImage(float *radius)
{
    assert(!open);
    ++filtered;
}

Glyph *R_GetCharacterGlyph(FontHandle font, int letter)
{
    static Glyph glyph;
    return &glyph;
}
static int milliseconds(void) { return 0; }
static void frame_begins(void)
{
    begun = ended = drawn = viewports = copied = filtered = 0;
    tess.material = NULL;
    check_target();
    assert(!open);
}
static void run(void (*command)(GfxRenderCommandExecState *), GfxCmdHeader *cmd, int size)
{
    GfxRenderCommandExecState state = {.cmd = cmd};
    cmd->byteCount = size;
    command(&state);
    assert(state.cmd == (const byte *)cmd + size);
    check_target();
}
static void select_target(GfxRenderTargetId id)
{
    GfxCmdSetRenderTarget cmd = {.renderTargetId = id};
    run(RB_SetRenderTargetCmd, &cmd.header, sizeof(cmd));
}
static void draw_picture(void)
{
    GfxCmdStretchPic cmd = {.material = &picture, .w = 10, .h = 10};
    run(RB_StretchPicCmd, &cmd.header, sizeof(cmd));
}

int main(void)
{
    static r_index_t indices[64];
    static void *methods[64];
    tess.indices = indices;
    static void **device = methods;
    methods[0x88 / 4] = (void *)stretch;
    dx.device = (void *)&device;
    for (int i = 0; i < 16; ++i)
        if (i < (int)(sizeof(dx.renderTargets) / sizeof(*dx.renderTargets)))
            dx.renderTargets[i].image = &target[i];
    dx.renderTargets[R_RENDERTARGET_FRAME_BUFFER].width = 1920;
    dx.renderTargets[R_RENDERTARGET_FRAME_BUFFER].height = 1080;
    dxState.renderTargetId = (GfxRenderTargetId)-1;
    RB_SetRenderTarget(R_RENDERTARGET_FRAME_BUFFER);
    dx.hasSeparateAlphaBlend = 1;
    ri.Milliseconds = milliseconds;

    for (scaled = 0; scaled <= 1; ++scaled) {
        for (int kind = 0; kind < 3; ++kind) { /* DirectX 7; Direct3D 9; Direct3D 9 with glow */
            GfxCmdApplyLatePostEffects late = {0};
            renderer.current.integer = kind ? 1 : 2;
            glow.current.enabled = kind == 2;
            /* A frame with a scene: its depth first, the scene, glow, the HUD, and a second view after it. */
            frame_begins();
            if (kind) select_target(R_RENDERTARGET_FLOAT_Z);
            assert(!open);
            select_target(R_RENDERTARGET_FRAME_BUFFER);
            assert(open == scaled && dxState.renderTargetWidth == R_SceneWidth());
            if (kind) {
                run(RB_ApplyLatePostEffectsCmd, &late.header, sizeof(late));
                assert(!open && ended == scaled && copied == (kind == 2) && filtered == (kind == 2));
            }
            draw_picture();
            assert(!open && drawn == 1 && ended == scaled && dxState.renderTargetWidth == 1920);
            select_target(R_RENDERTARGET_FRAME_BUFFER);
            draw_picture();
            assert(begun == scaled);
            RB_SceneFrameEnd();
            assert(ended == scaled && !open);
            assert(viewports == scaled * (kind ? 1 : 2)); /* leaving another target sets it by itself */
        }

        /* A menu: nothing begins. */
        frame_begins();
        draw_picture();
        RB_SceneFrameEnd();
        assert(!begun && !ended);

        /* A scene with nothing flat after it still reaches the canvas, and the next frame has its own. */
        for (int i = 0; i < 2; ++i) {
            frame_begins();
            select_target(R_RENDERTARGET_FRAME_BUFFER);
            RB_SceneFrameEnd();
            assert(begun == scaled && ended == scaled);
        }

        /* Whatever flat command comes first ends the scene. */
        for (int i = 0; i < 4; ++i) {
            GfxCmdStretchPicRotate turned = {.material = &picture};
            GfxCmdDrawQuadPic quad = {.material = &picture};
            static Font letters = {.material = &picture};
            GfxCmdDrawText text = {.font = &letters};
            struct { GfxCmdHeader header; } saved = {{0}};
            frame_begins();
            select_target(R_RENDERTARGET_FRAME_BUFFER);
            if (i == 0) run(RB_StretchPicRotateCmd, &turned.header, sizeof(turned));
            if (i == 1) run(RB_DrawQuadPicCmd, &quad.header, sizeof(quad));
            if (i == 2) run(RB_DrawTextCmd, &text.header, sizeof(text));
            if (i == 3) {
                methods[0x88 / 4] = (void *)stretch_canvas;
                run(RB_SaveScreenCmd, &saved.header, sizeof(saved));
                methods[0x88 / 4] = (void *)stretch;
                assert(copied == 1);
            }
            assert(!open && ended == scaled);
            RB_SceneFrameEnd();
        }

#if COD2X_FILM
        /* CoD2x's film colors: on the canvas, with the scene's depth if the sky is treated apart. */
        for (int apart = 0; apart <= 1; ++apart) {
            GfxCmdCod2xFilm film = {.pass.settings = {.saturation = 0.5f, .skySaturation = apart ? 1 : 0.5f}};
            depths = films = 0;
            frame_begins();
            select_target(R_RENDERTARGET_FRAME_BUFFER);
            run(RB_Cod2xFilmCmd, &film.header, sizeof(film));
            assert(films == 1 && depths == (scaled && apart) && ended == scaled);
            RB_SceneFrameEnd();
        }
#endif
    }
    return 0;
}
