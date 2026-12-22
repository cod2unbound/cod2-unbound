#include "PC/gfx_d3d/r_log.h"
/* This isolated renderer fixture does not start the diagnostic log. */
int R_LogEnabled(void) { return 0; }
void R_LogPrintf(const char *format, ...) { (void)format; }
void R_LogFrameEnd(void) {}
void R_LogState(unsigned int state, unsigned int changed, int word)
{ (void)state; (void)changed; (void)word; }
const char *R_LogTechniqueName(int technique) { (void)technique; return ""; }

#include "common_types.h"
#include "imports.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

DxGlobals dx;
static DxGlobals *const dx_g = &dx;
DxState dxState;
r_backEndGlobals_t backEnd;
materialCommands_t tess;
r_global_permanent_t rgp;
int alwaysfails;
static dvar_t renderer, blur, disabled, fbDebug, shadowDebug, glow, cutoff;
dvar_t *r_rendererInUse = &renderer;
const dvar_t *r_blur = &blur, *r_glow = &glow, *r_fullbright = &disabled;
const dvar_t *r_showFbColorDebug = &fbDebug, *sc_showDebug = &shadowDebug;
const dvar_t *r_glowBloomCutoff = &cutoff, *r_glowBloomDesaturation = &disabled;
void *imp_dx = &dx, *imp_rgp = &rgp;
static int passes;
void *imp_g_TotalFilterPasses = &passes;
static const dvar_t *glowDvars[] = { &disabled, &disabled };
void *imp_r_glowBloomIntensity = glowDvars, *imp_r_glowRadius = glowDvars;
void *imp_r_glowSkyBleedIntensity = glowDvars;
static void *surfaceMethods[13], *deviceMethods[35];
static void **surface = surfaceMethods, **device = deviceMethods;
static Material feedback;
static GfxImage image;
static float filteredRadius, uv[4];
static D3DCOLOR drawnColor;
static int draws, copies, diagnostic;
static D3DCOLOR colors[4];

static HRESULT Copy(void *dev, void *source, void *sourceRect, void *dest, void *destRect, int filter)
{
    assert(dev == &device && dest == &surface && !sourceRect && !destRect && filter == 2);
    ++copies;
    return 0;
}
static HRESULT Release(void *value) { assert(value == &surface); return 0; }
IDirect3DSurface9 *Image_GetSurface(GfxImage *value)
{
    return (IDirect3DSurface9 *)&surface;
}
void RB_EndSurface(void) {}
static int glowFilters;
void RB_GlowFilterImage(float *radius) { assert(glow.current.enabled && radius[0] == 0 && radius[1] == 0); ++glowFilters; }
void RB_GaussianFilterImage(float radius, GfxRenderTargetId id)
{
    assert(id == R_RENDERTARGET_BLURRED_SCREEN);
    filteredRadius = radius;
}
void RB_SetRenderTarget(GfxRenderTargetId id)
{
    assert(id == R_RENDERTARGET_FRAME_BUFFER);
    dxState.renderTargetWidth = 1280;
    dxState.renderTargetHeight = 720;
}
float GetVirtualWidthFromRealWidth(float width) { assert(width == 3); return 3; }
void RB_DrawStretchPic(const Material *material, float x, float y, float w, float h,
                      float s0, float t0, float s1, float t1, D3DCOLOR color, GfxPrimStatsTarget stats)
{
    assert(material == &feedback && stats == 10);
    if (!diagnostic) assert(x == 0 && y == 0 && w == 1280 && h == 720);
    if (diagnostic) colors[draws] = color;
    uv[0] = s0; uv[1] = t0; uv[2] = s1; uv[3] = t1;
    drawnColor = color;
    ++draws;
}
#include "post_effects_source.h"

int main(int argc, char **argv)
{
    assert(argc == 2);
    GfxCmdApplyLatePostEffects command = {0};
    ((unsigned short *)&command)[1] = sizeof(command);
    GfxRenderCommandExecState exec = {0};
    exec.cmd = (const byte *)&command;
    dx.device = (IDirect3DDevice9 *)&device;
    deviceMethods[34] = Copy;
    surfaceMethods[2] = Release;
    dx.renderTargets[R_RENDERTARGET_BLURRED_SCREEN].image = &image;
    rgp.feedbackBlendMaterial = &feedback;
    if (!strcmp(argv[1], "channels") || !strcmp(argv[1], "shadow-restore")) {
        diagnostic = 1;
        rgp.frameColorDebugMaterial = rgp.frameAlphaDebugMaterial = rgp.colorChannelMixerMaterial = &feedback;
        const float initial[4] = {1, .2f, .7f, .9f};
        memcpy(backEnd.codeConsts[27], initial, sizeof(initial));
        fbDebug.current.integer = !strcmp(argv[1], "channels");
        shadowDebug.current.enabled = !fbDebug.current.integer;
        RB_ApplyLatePostEffectsCmd(&exec);
        if (fbDebug.current.integer) {
            assert(draws == 4 && colors[0] == 0x0000ffff && colors[1] == 0x00ff00ff && colors[2] == 0xff0000ff);
        } else {
            assert(draws == 1 && !memcmp(backEnd.codeConsts[27], initial, sizeof(initial)));
        }
        return 0;
    }
    if (!strcmp(argv[1], "bloom-cutoff")) {
        const float cutoffs[] = {0, 0.5f, 0.9f, 0.99999994f, 1};
        dx.hasSeparateAlphaBlend = 1;
        glow.current.enabled = 1;
        for (int i = 0; i < 5; ++i) {
            exec.cmd = (const byte *)&command;
            cutoff.current.value = cutoffs[i];
            RB_ApplyLatePostEffectsCmd(&exec);
            const float *setup = backEnd.codeConsts[32];
            assert(setup[0] == cutoffs[i] && isfinite(setup[1]));
            if (cutoffs[i] < 1) assert(setup[1] == 1.0f / (1.0f - cutoffs[i]));
            assert(1 + (1.0f - 1) * setup[1] == 1); /* what the shader makes of pure white */
        }
        assert(glowFilters == 5 && copies == 5);
        return 0;
    }
    blur.current.value = !strcmp(argv[1], "below-threshold") ? 1.5f : 4;
    RB_ApplyLatePostEffectsCmd(&exec);
    assert(copies == 1 && draws == 1 && backEnd.currentFeedbackImage == &image);
    assert(exec.cmd == (const byte *)&command + sizeof(command));
    if (!strcmp(argv[1], "native-extent")) {
        assert(uv[0] == 0 && uv[1] == 0 && uv[2] == 1 && uv[3] == 1);
    } else if (!strcmp(argv[1], "below-threshold")) {
        assert(filteredRadius == 3 && drawnColor == 0xffffff80);
    } else {
        assert(!strcmp(argv[1], "above-threshold"));
        assert(filteredRadius == 4 && drawnColor == 0xffffffff);
    }
    printf("post effects %s: passed\n", argv[1]);
}
