/* Compile with the browser material pass and the engine's argument layout.
 * The on-screen mask is valid but must not be sampled by static probes. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DxGlobals dx;
static r_global_permanent_t rgp;
static r_backEndGlobals_t backend;
static GfxImage shadows, white;
static unsigned channel, requested, enabled;

void webgl2_set_material_shaders(const char *v, const char *p, const float (*c)[4]) { channel = 0; }
void webgl2_set_material_pass(int a, int b, int c, int d) {}
void webgl2_set_gaussian_pass(int count, const float *taps) { assert(0); }
void webgl2_set_point_pass(unsigned image, int blend) { assert(0); }
void webgl2_set_caster_mvp(const float *m) { assert(0); }
void webgl2_set_feather_pass(unsigned a, unsigned b, float c, unsigned d, const float *m, float e, int f) { assert(0); }
void webgl2_set_shadow_pass(unsigned texture, const float *matrix) { channel = texture; }
unsigned Web_GetImageTexture(GfxImage *image) { assert(image == &shadows); return 42; }

static void RB_GetTextureFromCode_impl(int code, void **image, byte *state)
{
    assert(code == TEXTURE_SRC_CODE_DYNAMIC_SHADOWS);
    ++requested;
    *image = enabled ? &shadows : &white;
}
static const float *RB_GetCodeMatrix_impl(int a, int b) { assert(0); return NULL; }
static void *RB_TessBase(void) { assert(0); return NULL; }
static GfxImage *RB_PrepareMaterialTexture(const MaterialTextureDef *t, byte *state) { assert(0); return NULL; }

static void apply(const MaterialPassDx9 *pass, int present)
{
    int isDx7 = 0, detailSampler = 0, techType = 0;
    r_backEndGlobals_t *backEnd = &backend;
    requested = 0;
#include "rb_shade/05.inc"
    if (requested != present || channel != (present && enabled ? 42 : 0)) {
        fprintf(stderr, "%s requested %u mask %u, expected %d request(s)\n",
                pass->pixelShader->name, requested, channel, present);
        exit(1);
    }
}

int main(void)
{
    dx.renderTargets[R_RENDERTARGET_DYNAMICSHADOWS].image = &shadows;
    MaterialShader pixel = {.name = "lmap_a.hlsl"};
    MaterialShaderArgument args[] = {
        {.type = 4, .dest = 1, .u.codeSampler = TEXTURE_SRC_CODE_DYNAMIC_SHADOWS},
        {.type = 3, .dest = 0, .u.codeSampler = 5},
        {.type = 3, .dest = 6, .u.codeSampler = TEXTURE_SRC_CODE_DYNAMIC_SHADOWS}
    };
    MaterialPassDx9 pass = {.pixelShader = &pixel, .pixelArgs = args, .pixelArgCount = 3};
    enabled = 1;
    apply(&pass, 1);
    pixel.name = "lprobe_smc_a.hlsl";
    pass.pixelArgCount = 2;
    apply(&pass, 0);
    pixel.name = "lprobe_a";
    args[2].dest = 3;
    pass.pixelArgCount = 3;
    apply(&pass, 1);
    enabled = 0;
    apply(&pass, 1);
    puts("PASS material shadow requests");
}
