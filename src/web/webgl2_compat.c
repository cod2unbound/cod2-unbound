#ifdef __EMSCRIPTEN__

#include <GLES3/gl3.h>
#include <emscripten.h>
#include "arb_program.h"
#define WEBGL2_COMPAT_IMPLEMENTATION
#include "webgl2_compat.h"
#include "texture_state.h"
#include "s3tc_decode.h"
#include "uniform_cache.h"
#include "vertex_remap.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WEBGL2_WEAK __attribute__((weak))

#ifndef GL_ALPHA_TEST
#define GL_ALPHA_TEST 0x0BC0
#endif
#ifndef GL_MODELVIEW
#define GL_MODELVIEW 0x1700
#endif
#ifndef GL_PROJECTION
#define GL_PROJECTION 0x1701
#endif
#ifndef GL_TEXTURE
#define GL_TEXTURE 0x1702
#endif
#ifndef GL_TEXTURE_ENV
#define GL_TEXTURE_ENV 0x2300
#endif
#ifndef GL_TEXTURE_ENV_MODE
#define GL_TEXTURE_ENV_MODE 0x2200
#endif
#ifndef GL_MODULATE
#define GL_MODULATE 0x2100
#endif
#ifndef GL_REPLACE
#define GL_REPLACE 0x1E01
#endif
#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
#ifndef GL_VERTEX_ARRAY
#define GL_VERTEX_ARRAY 0x8074
#endif
#ifndef GL_NORMAL_ARRAY
#define GL_NORMAL_ARRAY 0x8075
#endif
#ifndef GL_COLOR_ARRAY
#define GL_COLOR_ARRAY 0x8076
#endif
#ifndef GL_TEXTURE_COORD_ARRAY
#define GL_TEXTURE_COORD_ARRAY 0x8078
#endif
#ifndef GL_TEXTURE_2D
#define GL_TEXTURE_2D 0x0DE1
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_QUADS
#define GL_QUADS 0x0007
#endif
#ifndef GL_QUAD_STRIP
#define GL_QUAD_STRIP 0x0008
#endif
#ifndef GL_POLYGON
#define GL_POLYGON 0x0009
#endif

typedef struct {
    int enabled;
    int size;
    GLenum type;
    int stride;
    const unsigned char *pointer;
    int normalized;
    int bgra;
} WebGL2ClientArray;

typedef struct {
    float xyzw[4];
    float normal[3];
    float color[4];
    float tex0[2];
    float tex1[2];
} WebGL2Vertex;

typedef struct {
    WebGL2Vertex vertex;
    float tangent[3];
    float binormal[3];
} WebGL2TangentVertex;

typedef struct {
    GLuint vbo;
    GLuint ibo;
    GLuint vao[3];
    GLuint position_vao[2];
    GLuint depth_sampler, lookup_sampler, wave_sampler;
    GLuint material_samplers[64];
    int material_anisotropy[64];
    GLuint bound_material_samplers[3];
    GLuint bound_material_textures[8];
    GLenum matrix_mode;
    float texture_matrix[2][16];
    float view_origin[3];
    float texture_stack[2][32][16];
    int texture_depth[2];
    float modelview[16];
    float projection[16];
    float modelview_stack[32][16];
    float projection_stack[32][16];
    int modelview_depth;
    int projection_depth;
    float color[4];
    float texcoord[2][2];
    int active_tex_unit;
    int client_tex_unit;
    int texture_2d_enabled[2];
    int cube_enabled[2];
    int rgb_scale[2];
    int tex_env_mode[2];
    int alpha_test;
    GLenum alpha_func;
    float alpha_ref;
    int coverage;
    GLenum blend_equation[2];
    WebGL2ClientArray vertex_array;
    WebGL2ClientArray color_array;
    WebGL2ClientArray texcoord_array[2];
    WebGL2ClientArray normal_array;
    int in_begin;
    GLenum begin_mode;
    WebGL2Vertex *immediate;
    int immediate_count;
    int immediate_capacity;
} WebGL2CompatState;

static WebGL2CompatState gl2;

/* Emscripten asks for the index buffer after every change of the vertex layout, so change it only
 * when another one is wanted. A layout stays bound after its draw. That disturbs nobody: every draw
 * here binds its own, and the full-screen passes read no arrays. */
static GLuint bound_layout;

static void bind_layout(GLuint layout)
{
    if (layout == bound_layout) return;
    glBindVertexArray(layout);
    bound_layout = layout;
}

/* Deleting the bound one binds none. */
static void delete_layout(GLuint layout)
{
    if (!layout) return;
    glDeleteVertexArrays(1, &layout);
    if (layout == bound_layout) bound_layout = 0;
}

/* The engine binds none before each draw, for its own arrays, which are not used here. */
void webgl2_glBindVertexArray(unsigned layout)
{
    if (layout) bind_layout(layout);
}

/* The engine goes to texture unit 1 and back several times a draw, mostly to note what it wants
 * there. Tell WebGL of the engine's unit only when something is bound or changed on it. */
static GLenum wanted_unit = GL_TEXTURE0, current_unit = GL_TEXTURE0;

static void want_unit(GLenum unit)
{
    wanted_unit = unit;
}

static void settle_unit(void)
{
    if (current_unit == wanted_unit) return;
    glActiveTexture(wanted_unit);
    current_unit = wanted_unit;
}

static void use_unit(GLenum unit)
{
    want_unit(unit);
    settle_unit();
}

/* Only the water samples these two. A page may use 32 units, 16 of them in one program. */
enum { WAVES_UNIT = 16, REFLECTION_UNIT = 17 };

void webgl2_set_view_origin(const float origin[3])
{
    memcpy(gl2.view_origin, origin, sizeof(gl2.view_origin));
}

static void mat_identity(float *m)
{
    memset(m, 0, sizeof(float) * 16);
    m[0] = 1.0f;
    m[5] = 1.0f;
    m[10] = 1.0f;
    m[15] = 1.0f;
}

static void mat_mul(float *out, const float *a, const float *b)
{
    float r[16];
    int row;
    int col;

    for (col = 0; col < 4; col++) {
        for (row = 0; row < 4; row++) {
            r[col * 4 + row] =
                a[0 * 4 + row] * b[col * 4 + 0] +
                a[1 * 4 + row] * b[col * 4 + 1] +
                a[2 * 4 + row] * b[col * 4 + 2] +
                a[3 * 4 + row] * b[col * 4 + 3];
        }
    }

    memcpy(out, r, sizeof(r));
}

static float *current_matrix(void)
{
    if (gl2.matrix_mode == GL_TEXTURE) return gl2.texture_matrix[gl2.active_tex_unit];
    return gl2.matrix_mode == GL_PROJECTION ? gl2.projection : gl2.modelview;
}

static void mat_postmul_current(const float *rhs)
{
    float *cur = current_matrix();
    mat_mul(cur, cur, rhs);
}

static void gl2_init_state(void)
{
    static int initialized;

    if (initialized)
        return;

    initialized = 1;
    gl2.rgb_scale[0] = gl2.rgb_scale[1] = 1;
    gl2.matrix_mode = GL_MODELVIEW;
    mat_identity(gl2.texture_matrix[0]);
    mat_identity(gl2.texture_matrix[1]);
    mat_identity(gl2.modelview);
    mat_identity(gl2.projection);
    gl2.color[0] = 1.0f;
    gl2.color[1] = 1.0f;
    gl2.color[2] = 1.0f;
    gl2.color[3] = 1.0f;
    gl2.active_tex_unit = 0;
    gl2.client_tex_unit = 0;
    gl2.tex_env_mode[0] = GL_MODULATE;
    gl2.tex_env_mode[1] = GL_MODULATE;
    gl2.alpha_func = GL_ALWAYS;
    gl2.alpha_ref = 0.0f;
}

/* Program names index the same compatibility shaders across material lifetimes. */
struct ArbSlot { unsigned char used; enum WebArbProgram kind; };
static struct ArbSlot *arb_slots;
static unsigned arb_capacity;
static GLuint bound_vertex, bound_fragment;
static int fragment_enabled, arb_error = -1;
typedef struct {
    GLuint name;
    GLint seconds, spread, tint, factor, water_color, reflects, rough, light, light_color;
    GLint linked, feather, tap_count, taps, glow_params, near_plane, sample_step, debug_weights, probe_colors;
    WebIntUniform receive_shadows, depth_mode, directional, multiply, alpha_source;
    WebIntUniform cached_probe, volume_probe, cube_probe, probe, tangent_frame;
    WebIntUniform tex0, tex1, alpha_test, alpha_func;
    WebInt3Uniform maps;
    WebVectorUniform shadow_fade, depth_scroll, fog, fog_color, volume_base, volume_scale;
    WebVectorUniform ambient_probe, probe_visibility, detail_scale, sun, sun_color;
    WebVectorUniform stage_scale, view_origin, alpha_ref, point_position, point_color;
    WebMatrixUniform shadow_matrix, outdoor_matrix, view, probe_matrix, texture_matrix, mvp;
} CompatProgram;
enum SurfaceProgramKind { PROGRAM_SURFACE, PROGRAM_SKY, PROGRAM_EYE_OFFSET, PROGRAM_GAUSSIAN, PROGRAM_GLOW_SETUP, PROGRAM_GLOW_BLOOM, PROGRAM_GLOW_SKY, PROGRAM_FLOAT_Z, PROGRAM_FEATHER, PROGRAM_DEBUG_NORMALS,
    PROGRAM_CASTER, PROGRAM_RECEIVER, PROGRAM_COOKIE_BLUR, PROGRAM_COOKIE_DISPLAY, PROGRAM_NULL, PROGRAM_POINT, PROGRAM_OPAQUE_WORLD,
    PROGRAM_FLAG, PROGRAM_SHELL_SHOCK, PROGRAM_POINT_FLAG, PROGRAM_PARTICLE_CLOUD, PROGRAM_OBJECTIVE, PROGRAM_WATER,
    PROGRAM_WATER_DX7,
    PROGRAM_COUNT };
static CompatProgram surface_programs[PROGRAM_COUNT];

static struct {
    unsigned maps[8];
    float scale[2], sun[3], color[4], fog[4], fog_color[3];
} world_material;

static struct {
    const unsigned char *normals, *tangents, *binormals;
    unsigned stride;
    float matrix[16];
} vertex_frame;

static struct {
    int active;
    struct WebModelLightingTextures lighting;
    float colors[24], visibility, ambient[4];
} model_probe;

static int multiply_pass, detail_pass, eye_offset_pass, opaque_lighting_pass;
static int coverage_pass;
static int plain_vertcol_pass, vertex_alpha_pass, texture_alpha_pass, flag_pass;

/* Valid until the current material pass finishes submitting its geometry. */
static const float *gaussian_taps;
static int gaussian_count;

static enum SurfaceProgramKind pixel_program;
enum FloatDepthMode { DEPTH_OPAQUE, DEPTH_CLEAR, DEPTH_CUTOUT };
static enum FloatDepthMode depth_mode;
static float depth_scroll, texture_scroll;
static int water_program(void) { return pixel_program == PROGRAM_WATER || pixel_program == PROGRAM_WATER_DX7; }
static float constant_color[4]; /* below zero in the fourth: none */

static GLuint shadow_texture;
static const float *shadow_matrix;
static const float *caster_mvp;
static GLuint bound_lookup;

void webgl2_set_caster_mvp(const float *matrix)
{
    caster_mvp = matrix;
}

void webgl2_set_shadow_pass(unsigned texture, const float *matrix)
{
    shadow_texture = texture;
    shadow_matrix = matrix;
}

/* Shadow, particle and light falloff passes share a clamped,
 * bilinear texture on unit 14. Keep this binding out of the D3D stage cache. */
static void bind_lookup(GLuint texture)
{
    if (bound_lookup == texture) return;
    use_unit(GL_TEXTURE14);
    glBindTexture(GL_TEXTURE_2D, texture);
    use_unit(GL_TEXTURE0);
    bound_lookup = texture;
}

static struct {
    GLuint depth, diffuse, outdoor;
    float scale, outdoor_scale;
    const float *matrix;
    int fogged;
} particle_feather;

void webgl2_set_feather_pass(unsigned depth, unsigned diffuse, float scale,
    unsigned outdoor, const float *matrix, float outdoor_scale, int fogged)
{
    particle_feather.depth = depth;
    particle_feather.diffuse = diffuse;
    particle_feather.scale = scale;
    particle_feather.outdoor = outdoor;
    particle_feather.matrix = matrix;
    particle_feather.outdoor_scale = outdoor_scale;
    particle_feather.fogged = fogged;
    pixel_program = PROGRAM_FEATHER;
}

static int shader_named(const char *name, const char *base)
{
    size_t length = strlen(base);
    return name && !strncmp(name, base, length) &&
        (!name[length] || !strcmp(name + length, ".hlsl"));
}

#if COD2_NAME_SHADERS
/* A material whose shader has no program here is drawn as a plain picture. Name it once,
 * so that a difference from the original game is found without looking for it. */
static int shader_known(const char *name)
{
    static const char *const known[] = {
        "null", "sky", "textured_simple", "transform_only", "debug_normals", "vertcol_simple", "vertcol_shaded",
        "vertcol_notexalpha", "vertcol_eyeofs", "lmap", "lprobe", "l_point", "mul", "zfeather", "distortion",
        "shell_shock", "objective_base", "particle_cloud", "water_l_sun", "floatz_build", "floatz_build_atest", "floatz_clear",
        "glow_setup", "glow_apply_bloom", "glow_apply_sky_bleed", "shadowcookie_blur", "shadowcookie_caster",
        "shadowcookie_display", "shadowcookie_receiver"};
    static const char *const variants[] = {"a", "s", "sm", "smc", "amb", "dtl", "flag", "blend", "outdoor", "floatz",
                                           "scroll", "pfog", "lfog", "efog"};
    if (!strncmp(name, "filter_symmetric_", 17)) return 1;
    size_t length = strcspn(name, ".");
    for (unsigned i = 0; i < sizeof(known) / sizeof(*known); ++i) {
        size_t base = strlen(known[i]);
        if (length < base || strncmp(name, known[i], base) || (length > base && name[base] != '_')) continue;
        const char *part = name + base;
        while (*part == '_') {
            size_t size = strcspn(++part, "_.");
            unsigned j = 0;
            while (j < sizeof(variants) / sizeof(*variants) &&
                   (strlen(variants[j]) != size || strncmp(variants[j], part, size))) ++j;
            if (j == sizeof(variants) / sizeof(*variants)) break;
            part += size;
        }
        if (part == name + length) return 1;
    }
    return 0;
}

static void name_unknown_shader(const char *kind, const char *name)
{
    static char named[32][64];
    if (!name || shader_known(name)) return;
    for (int i = 0; i < 32; ++i) {
        if (!strncmp(named[i], name, sizeof(named[i]) - 1)) return;
        if (named[i][0]) continue;
        snprintf(named[i], sizeof(named[i]), "%s", name);
        fprintf(stderr, "[shader] no program for the %s shader %s, drawn as a plain picture\n", kind, name);
        return;
    }
}
#endif

static const float (*material_constants)[4];
static GLuint point_attenuation;
static int point_blend;

void webgl2_set_point_pass(unsigned attenuation, int blend)
{
    point_attenuation = attenuation;
    point_blend = blend;
    pixel_program = PROGRAM_POINT;
}

void webgl2_set_material_shaders(const char *vertex, const char *shader, const float (*constants)[4])
{
    pixel_program = PROGRAM_SURFACE;
    material_constants = constants;
    webgl2_set_shadow_pass(0, NULL);
    caster_mvp = NULL;
    /* Even a fogged technique can bind the plain vertex-color pair for
     * particles. Only its fog variants supply a fog coordinate. */
    plain_vertcol_pass = shader_named(vertex, "vertcol_simple") && shader_named(shader, "vertcol_simple");
    vertex_alpha_pass = shader_named(shader, "vertcol_notexalpha");
    texture_alpha_pass = 0;
    flag_pass = vertex && strstr(vertex, "_flag") != NULL;
    /* The time's fraction of a second: a tread or a belt moves by whole pictures each second. */
    texture_scroll = constants && vertex && strstr(vertex, "_scroll") ? constants[2][2] : 0.0f;
#if COD2_NAME_SHADERS
    name_unknown_shader("vertex", vertex);
    name_unknown_shader("pixel", shader);
#endif
    if (!shader) return;
    constant_color[3] = -1.0f;
    if (shader_named(shader, "objective_base") && constants) {
        pixel_program = PROGRAM_OBJECTIVE;
        return;
    }
    if (shader_named(shader, "shell_shock")) {
        pixel_program = PROGRAM_SHELL_SHOCK;
        return;
    }
    if (shader_named(shader, "null")) {
        pixel_program = PROGRAM_NULL;
        return;
    }
    if (!strncmp(shader, "shadowcookie_", 13)) {
        const char *name = shader + 13;
        if (shader_named(name, "caster")) pixel_program = PROGRAM_CASTER;
        else if (shader_named(name, "receiver")) pixel_program = PROGRAM_RECEIVER;
        else if (shader_named(name, "blur")) pixel_program = PROGRAM_COOKIE_BLUR;
        else if (shader_named(name, "display")) pixel_program = PROGRAM_COOKIE_DISPLAY;
        return;
    }
    if (shader_named(shader, "debug_normals") && constants) {
        pixel_program = PROGRAM_DEBUG_NORMALS;
        return;
    }
    if (!strncmp(shader, "floatz_", 7)) {
        const char *name = shader + 7;
        depth_scroll = 0.0f;
        if (shader_named(name, "clear")) {
            depth_mode = DEPTH_CLEAR;
        } else if (shader_named(name, "build")) {
            depth_mode = DEPTH_OPAQUE;
        } else if (shader_named(name, "build_atest")) {
            depth_mode = DEPTH_CUTOUT;
            if (constants && shader_named(vertex, "floatz_build_atest_scroll"))
                depth_scroll = constants[2][2];
        } else {
            return;
        }
        pixel_program = PROGRAM_FLOAT_Z;
        return;
    }
    if (strncmp(shader, "glow_", 5)) return;
    const char *name = shader + 5;
    size_t len = strcspn(name, ".");
    if (name[len] && strcmp(name + len, ".hlsl")) return;
    if (len == 5 && !strncmp(name, "setup", len)) pixel_program = PROGRAM_GLOW_SETUP;
    else if (len == 11 && !strncmp(name, "apply_bloom", len)) pixel_program = PROGRAM_GLOW_BLOOM;
    else if (len == 15 && !strncmp(name, "apply_sky_bleed", len)) pixel_program = PROGRAM_GLOW_SKY;
}

static struct {
    GLuint outdoor;
    const float *matrix;
} particle_cloud;

/* Falling snow: one static cloud of flakes for each effect, drawn with material_constants 48 and 49. */
void webgl2_set_cloud_pass(unsigned outdoor, const float *matrix)
{
    particle_cloud.outdoor = matrix ? outdoor : 0;
    particle_cloud.matrix = matrix;
    pixel_program = PROGRAM_PARTICLE_CLOUD;
}

static struct {
    GLuint waves, reflection;
    float color[3];
} water;

void webgl2_set_water_pass(unsigned waves, unsigned reflection, const float *color)
{
    water.waves = waves;
    water.reflection = reflection;
    for (int i = 0; i < 3; ++i) water.color[i] = color ? color[i] : 0.0f;
    pixel_program = PROGRAM_WATER;
}

/* DX7 draws the sea twice, both times with a cube looked up along the view: the light of the sun on
 * the waves, then the water's color over it. The second pass has no waves. */
void webgl2_set_dx7_water_pass(unsigned waves, unsigned around)
{
    water.waves = waves;
    water.reflection = around;
    pixel_program = PROGRAM_WATER_DX7;
}

/* A DX7 stage that multiplies the picture by a constant: the glow of an objective. */
void webgl2_set_constant_color(unsigned argb)
{
    for (int i = 0; i < 3; ++i) constant_color[i] = ((argb >> (16 - 8 * i)) & 255) / 255.0f;
    constant_color[3] = 1.0f;
    pixel_program = PROGRAM_OBJECTIVE;
}

/* A DX7 pass whose only alpha stage selects the picture leaves the vertex opacity out. */
void webgl2_set_texture_alpha(int texture_only)
{
    texture_alpha_pass = texture_only;
}

int webgl2_glow_uses_second_sampler(void)
{
    return pixel_program == PROGRAM_GLOW_SETUP || pixel_program == PROGRAM_GLOW_SKY;
}

void webgl2_set_gaussian_pass(int count, const float *taps)
{
    gaussian_count = count;
    gaussian_taps = taps;
}

void webgl2_set_material_pass(int multiply, int detail, int eyeOffset, int opaqueLighting)
{
    multiply_pass = multiply;
    detail_pass = detail;
    eye_offset_pass = eyeOffset;
    opaque_lighting_pass = opaqueLighting;
}

int webgl2_uses_multiply_fog(void)
{
    return multiply_pass == 2;
}

void webgl2_set_model_probe(const float *colors, float visibility, int ambient, const float *matrix,
                            const void *normals, unsigned stride, const void *tangents, const void *binormals,
                            const struct WebModelLightingTextures *lighting)
{
    model_probe.active = normals && (colors || (lighting && lighting->volume));
    vertex_frame.normals = model_probe.active ? normals : NULL;
    vertex_frame.tangents = tangents;
    vertex_frame.binormals = binormals;
    if (!model_probe.active)
        return;
    model_probe.lighting = lighting ? *lighting : (struct WebModelLightingTextures){0};
    model_probe.ambient[3] = ambient ? visibility : -1.0f;
    if (ambient && colors && !model_probe.lighting.volume) {
        for (int c = 0; c < 3; ++c) {
            float sum = 0.0f;
            for (int corner = 0; corner < 8; ++corner)
                sum += colors[c * 8 + corner];
            model_probe.ambient[c] = sum * 0.125f;
        }
    }
    vertex_frame.stride = stride;
    model_probe.visibility = visibility;
    if (colors && !model_probe.lighting.volume)
        memcpy(model_probe.colors, colors, sizeof(model_probe.colors));
    memcpy(vertex_frame.matrix, matrix, sizeof(vertex_frame.matrix));
}

void webgl2_set_world_frame(const float *normal, const float *tangent, const float *binormal,
                            unsigned stride, const float *matrix)
{
    model_probe.active = 0;
    vertex_frame.normals = (const unsigned char *)normal;
    vertex_frame.tangents = (const unsigned char *)tangent;
    vertex_frame.binormals = (const unsigned char *)binormal;
    vertex_frame.stride = stride;
    memcpy(vertex_frame.matrix, matrix, sizeof(vertex_frame.matrix));
}

void webgl2_bind_material_sampler(int stage, unsigned state, unsigned min_filter, unsigned mag_filter, int anisotropy)
{
    /* Units 2–4 sample normal, specular and detail images. A sampler object
     * keeps two materials sharing an image independent of each other's filters. */
    unsigned key = state & 0x3f;
    GLuint sampler = gl2.material_samplers[key];
    if (!sampler) {
        glGenSamplers(1, &sampler);
        gl2.material_samplers[key] = sampler;
        glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, min_filter);
        glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, mag_filter);
        glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, (key & 0x10) ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, (key & 0x20) ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    }
    if (anisotropy > 0 && gl2.material_anisotropy[key] != anisotropy) {
        glSamplerParameteri(sampler, 0x84fe /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, anisotropy);
        gl2.material_anisotropy[key] = anisotropy;
    }
    if (gl2.bound_material_samplers[stage] != sampler) {
        glBindSampler(2 + stage, sampler);
        gl2.bound_material_samplers[stage] = sampler;
    }
}

/* Filter and copy framebuffers have fixed attachment layouts. A successful
 * level-zero check holds until color or depth storage changes. Keep this
 * list small and fall back to checking any extra combinations normally. */
static struct { GLuint texture, depth; } complete_targets[16];
static unsigned complete_count;

static int target_complete(GLenum target, GLuint texture, GLuint depth)
{
    for (unsigned i = 0; i < complete_count; ++i)
        if (complete_targets[i].texture == texture && complete_targets[i].depth == depth)
            return 1;

    if (glCheckFramebufferStatus(target) != GL_FRAMEBUFFER_COMPLETE)
        return 0;
    if (complete_count < sizeof(complete_targets) / sizeof(complete_targets[0])) {
        complete_targets[complete_count].texture = texture;
        complete_targets[complete_count].depth = depth;
        ++complete_count;
    }
    return 1;
}

static WebTextureCache texture_cache;

void webgl2_glBindTexture(unsigned target, unsigned texture)
{
    settle_unit();
    glBindTexture(target, texture);
    texture_cache.bound = target == GL_TEXTURE_2D ? texture : 0;
}

void webgl2_glTexParameteri(unsigned target, unsigned pname, int param)
{
    if (target != GL_TEXTURE_2D || Web_TextureParameterChanged(&texture_cache, pname, param)) {
        settle_unit();
        glTexParameteri(target, pname, param);
    }
}

void webgl2_forget_material_texture(unsigned texture)
{
    Web_ForgetTexture(&texture_cache, texture);
    complete_count = 0;
    if (bound_lookup == texture) bound_lookup = 0;
    if (shadow_texture == texture) shadow_texture = 0;
    /* Deleting a bound GL texture restores the zero binding on every unit. */
    for (int i = 0; i < 8; ++i) {
        if (gl2.bound_material_textures[i] == texture)
            gl2.bound_material_textures[i] = 0;
    }
}

void webgl2_set_world_material(const unsigned maps[8], const float scale[2], const float sun[3],
                              const float color[3], float specular_scale, const float fog[4],
                              const float fog_color[3])
{
    memcpy(world_material.fog, fog, sizeof(world_material.fog));
    if (plain_vertcol_pass)
        world_material.fog[0] = 0.0f;
    memcpy(world_material.fog_color, fog_color, sizeof(world_material.fog_color));
    memcpy(world_material.maps, maps, sizeof(world_material.maps));
    memcpy(world_material.scale, scale, sizeof(world_material.scale));
    memcpy(world_material.sun, sun, sizeof(world_material.sun));
    memcpy(world_material.color, color, 3 * sizeof(float));
    world_material.color[3] = specular_scale;
}

void webgl2_glGetIntegerv(GLenum name, GLint *value)
{
    if (name == 0x864B)
        *value = arb_error;
    else {
        settle_unit();
        glGetIntegerv(name, value);
    }
}

static GLuint compile_shader(GLenum type, const char *src, const char *defines)
{
    GLuint shader = glCreateShader(type);
    const char *parts[] = {"#version 300 es\n", defines, src};
    glShaderSource(shader, 3, parts, NULL);
    glCompileShader(shader);
    return shader;
}

static void report_shader_error(GLuint shader)
{
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        GLsizei len = 0;
        glGetShaderInfoLog(shader, sizeof(log), &len, log);
        fprintf(stderr, "webgl2 compat shader compile failed: %.*s\n", (int)len, log);
    }
}

typedef struct { GLuint name, vert, frag; } PendingProgram;

/* Keep the native position instruction order. Reassociation can move
 * interpolated texture coordinates across the retail foliage alpha cutoff. */
#define COMPAT_POSITION "(((a_pos.x*u_mvp[0] + a_pos.y*u_mvp[1]) + a_pos.z*u_mvp[2]) + a_pos.w*u_mvp[3])"

static PendingProgram submit_program(enum SurfaceProgramKind kind)
{
    static const char *vs =
        "invariant gl_Position;\n"
        "layout(location=0) in vec4 a_pos;\n"
        "uniform bool u_cached_probe; uniform highp vec3 u_volume_base; out highp vec3 v_volume_base, v_ambient_sun;\n"
        "layout(location=4) in vec3 a_normal; uniform mat4 u_probe_matrix; uniform bool u_probe; uniform vec4 u_ambient_probe, u_sun_color; out vec3 v_probe_normal;\n"
        "layout(location=5) in vec3 a_tangent; layout(location=6) in vec3 a_binormal;\n"
        "uniform bool u_tangent_frame; out vec3 v_tangent, v_binormal;\n"
        "layout(location=1) in vec4 a_color;\n"
        "layout(location=2) in vec2 a_tex0;\n"
        "layout(location=3) in vec2 a_tex1;\n"
        "uniform mat4 u_mvp;\n"
        "uniform mat4 u_tex_matrix[2];\n"
        "uniform mat4 u_view;\n"
        "uniform vec4 u_fog; out highp float v_visibility;\n"
        "uniform highp vec3 u_view_origin, u_sun; uniform bvec3 u_maps; out highp vec3 v_half_angle;\n"
        "out highp vec3 v_world;\n"
        "out vec4 v_color;\n"
        "out vec2 v_tex0;\n"
        "out vec2 v_tex1;\n"
        "#ifdef FLAG\n"
        /* Three waves run along the cloth: length, direction, turns in a second and height. */
        "uniform highp float u_seconds;\n"
        "const float TURN = 6.2831853;\n"
        "const vec4 WAVES[3] = vec4[3](vec4(1.73,0.06981317,0.9,1.5), vec4(0.75,-0.17453293,1.5,0.6),"
        " vec4(0.31,0.26179939,1.2,0.34));\n"
        "#endif\n"
        "void main() {\n"
        "#ifdef FLAG\n"
        "  float lift = 0.0; vec2 slope = vec2(0.0);\n"
        "  for (int i = 0; i < 3; ++i) {\n"
        "    vec2 run = TURN/WAVES[i].x*vec2(cos(WAVES[i].y),sin(WAVES[i].y));\n"
        "    float phase = dot(run,1.0-a_tex0) + TURN*fract(WAVES[i].z*u_seconds);\n"
        "    lift += WAVES[i].w*sin(phase); slope += WAVES[i].w*cos(phase)*run;\n"
        "  }\n"
        /* The stored opacity says how loose the cloth is. The normal leans with the waves. */
        "  vec2 lean = a_color.a*atan(slope/TURN);\n"
        "  vec4 waving = vec4(a_pos.xyz + 5.0*a_color.a*lift*a_normal, a_pos.w);\n"
        "  vec3 leaning = lean.x*a_tangent + lean.y*a_binormal + sqrt(abs(1.0-dot(lean,lean)))*a_normal;\n"
        "#define a_pos waving\n"
        "#define a_normal leaning\n"
        "#endif\n"
        "  gl_Position = " COMPAT_POSITION ";\n"
        "#ifdef EYE_OFFSET\n"
        "    float w = gl_Position.w;\n"
        "    gl_Position.zw -= vec2(10.0);\n"
        "    if (w != 0.0) gl_Position.xy *= gl_Position.w / w;\n"
        "#endif\n"
        "  vec3 eye = (u_view*a_pos).xyz;\n"
        "  float dist = u_fog.x < 0.0 ? abs(eye.z) : length(eye);\n"
        "  float range = u_fog.z-u_fog.y;\n"
        "  if (u_fog.x == -1.0) v_visibility = range == 0.0 ? 1.0 : clamp((u_fog.z-dist)/range,0.0,1.0);\n"
        /* DX9 linear fog programs export an unsaturated coordinate for interpolation. */
        "  else if (u_fog.x == 1.0) v_visibility = (u_fog.z-dist)/max(range,0.001);\n"
        "  else v_visibility = abs(u_fog.x) == 2.0 ? exp(-dist*u_fog.w) : 1.0;\n"
        "  v_world = (u_probe || u_tangent_frame) ? (u_probe_matrix*a_pos).xyz : a_pos.xyz;\n"
        "  if (u_maps.y) v_half_angle = normalize(u_sun + normalize(u_view_origin - v_world));\n"
        "  v_probe_normal = mat3(u_probe_matrix)*a_normal;\n"
        "  if (u_tangent_frame) {\n"
        "    v_tangent = mat3(u_probe_matrix)*a_tangent;\n"
        "    v_binormal = mat3(u_probe_matrix)*a_binormal;\n"
        "  }\n"
        "  v_color = a_color;\n"
        "#ifdef FLAG\n"
        /* Not a slip: the game's flags swap green and blue of the vertex color, whose alpha only
         * says how far the cloth moves. */
        "  v_color = vec4(a_color.rbg,1.0);\n"
        "#endif\n"
        "  v_volume_base=u_cached_probe ? vec3(a_tex1*(1.0/32768.0),0.5) : u_volume_base;\n"
        "  v_ambient_sun=clamp(a_color.rgb*u_sun_color.rgb,0.0,1.0);\n"
        "  v_tex0 = (u_tex_matrix[0]*vec4(a_tex0,0.0,1.0)).xy;\n"
        "  v_tex1 = (u_tex_matrix[1]*vec4(a_tex1,0.0,1.0)).xy;\n"
        "}\n";
    static const char *fs =
        "precision highp float;\n"
        "in highp float v_visibility;\n"
        "in highp vec3 v_world;\n"
        "in highp vec3 v_half_angle; uniform vec3 u_sun; uniform vec4 u_sun_color;\n"
        "uniform bvec3 u_maps;\n"
        "uniform bool u_tangent_frame; in vec3 v_tangent, v_binormal;\n"
        "uniform bool u_volume_probe; uniform highp sampler3D u_volume; uniform highp vec3 u_volume_scale; in highp vec3 v_volume_base, v_ambient_sun;\n"
        "uniform bool u_cube_probe; uniform samplerCube u_weight0, u_weight1;\n"
        "in vec3 v_probe_normal; uniform bool u_probe; uniform vec4 u_ambient_probe; uniform vec4 u_probe_colors[6]; uniform float u_probe_visibility;\n"
        "uniform int u_multiply; uniform int u_alpha_source;\n"
        "uniform bool u_directional;\n"
        "uniform vec3 u_fog_color;\n"
        "uniform highp sampler2D u_shadow; uniform bool u_receive_shadows;\n"
        "highp float sunlightMask() {\n"
        "  if (!u_receive_shadows) return 1.0;\n"
        /* Match RB_UpdateViewportConstants' projected lookup in the bottom-up mask.
         * The clamped linear sampler blends across both half-texel offsets. */
        "  vec2 uv = (gl_FragCoord.xy + vec2(0.5,-0.5)) / vec2(textureSize(u_shadow,0));\n"
        "  return texture(u_shadow,uv).r;\n"
        "}\n"
        "uniform sampler2D u_coeff_g, u_coeff_b, u_visibility, u_weights, u_gloss;\n"
        "uniform vec2 u_detail_scale;\n"
        "uniform sampler2D u_normal, u_specular, u_detail;\n"
        "in vec4 v_color;\n"
        "in vec2 v_tex0;\n"
        "in vec2 v_tex1;\n"
        "uniform sampler2D u_tex0;\n"
        "uniform sampler2D u_tex1;\n"
        "uniform int u_use_tex0;\n"
        "uniform vec2 u_stage_scale;\n"
        "uniform int u_use_tex1;\n"
        "uniform int u_alpha_test;\n"
        "uniform int u_alpha_func;\n"
        "uniform float u_alpha_ref;\n"
        "out vec4 fragColor;\n"
        "bool alphaPass(float a) {\n"
        "  if (u_alpha_func == 512) return false;\n"
        "  if (u_alpha_func == 513) return a < u_alpha_ref;\n"
        "  if (u_alpha_func == 514) return abs(a - u_alpha_ref) < 0.0001;\n"
        "  if (u_alpha_func == 515) return a <= u_alpha_ref;\n"
        "  if (u_alpha_func == 516) return a > u_alpha_ref;\n"
        "  if (u_alpha_func == 517) return abs(a - u_alpha_ref) >= 0.0001;\n"
        "  if (u_alpha_func == 518) return a >= u_alpha_ref;\n"
        "  return true;\n"
        "}\n"
        "vec3 surfaceNormal(vec3 N,vec2 sampleXY) {\n"
        "  vec3 dx=dFdx(v_world), dy=dFdy(v_world); vec2 ux=dFdx(v_tex0), uy=dFdy(v_tex0);\n"
        "  vec3 T=cross(dy,N)*ux.x+cross(N,dx)*uy.x; vec3 B=cross(dy,N)*ux.y+cross(N,dx)*uy.y;\n"
        "  float inv=inversesqrt(max(max(dot(T,T),dot(B,B)),1e-20)); vec2 slope=sampleXY*2.0-1.0;\n"
        "  return normalize(N+inv*(T*slope.x+B*slope.y));\n"
        "}\n"
        "void main() {\n"
        /* Fold the otherwise uniform branches for opaque directional
         * lightmaps without duplicating any lighting or fog equations. */
        "#ifdef OPAQUE_WORLD\n"
        "#define u_probe false\n"
        "#define u_tangent_frame true\n"
        "#define u_use_tex1 1\n"
        "#define u_directional true\n"
        "#endif\n"
        "  vec4 c = v_color;\n"
        "  if (u_probe && u_ambient_probe.a >= 0.0) {\n"
        "    vec4 lighting=u_volume_probe ? texture(u_volume,v_volume_base) : u_ambient_probe;\n"
        "    c.rgb=c.rgb*lighting.rgb + v_ambient_sun*lighting.a;\n"
        "  }\n"
        "  if (u_use_tex0 != 0) {\n"
        "    vec4 diffuse=texture(u_tex0,v_tex0);\n"
        "    if (u_probe && u_maps.z) {\n"
        "      diffuse.rgb += texture(u_detail,v_tex0*u_detail_scale).rgb-0.5;\n"
        "      c *= diffuse;\n"
        "    } else { c *= diffuse; c.rgb=min(vec3(1),c.rgb*u_stage_scale.x); }\n"
        "  }\n"
        "  if (u_use_tex1 != 0) {\n"
        "    vec4 bake = texture(u_tex1, v_tex1);\n"
        "    if (!u_probe && u_maps.z) c.rgb += texture(u_detail, v_tex0 * u_detail_scale).rgb - 0.5;\n"
        "    if (u_directional) {\n"
        "      vec2 uv = u_maps.x ? texture(u_normal,v_tex0).ag : vec2(0.5);\n"
        "      vec4 weights = texture(u_weights,uv);\n"
        "      vec3 indirect = vec3(dot(bake,weights),dot(texture(u_coeff_g,v_tex1),weights),dot(texture(u_coeff_b,v_tex1),weights));\n"
        "      float visibility = texture(u_visibility,v_tex1).r * sunlightMask();\n"
        "      vec3 N = normalize(cross(dFdx(v_world),dFdy(v_world)));\n"
        "      vec2 slope = uv*2.0-1.0;\n"
        "      vec3 bump = u_tangent_frame ? normalize(v_probe_normal + slope.x*v_tangent + slope.y*v_binormal) : surfaceNormal(N,uv);\n"
        "      vec3 L = u_sun * inversesqrt(max(dot(u_sun,u_sun),1e-20));\n"
        "      c.rgb *= indirect + u_sun_color.rgb*visibility*max(dot(bump,L),0.0);\n"
        "      if (u_maps.y) {\n"
        "        vec4 mask = texture(u_specular,v_tex0);\n"
        "        vec3 H = normalize(v_half_angle);\n"
        "        float highlight = texture(u_gloss,clamp(vec2(mask.a,dot(bump,H)),0.0,1.0)).r;\n"
        "        c.rgb += mix(0.3,1.0,visibility)*mask.rgb*highlight*u_sun_color.rgb*u_sun_color.a;\n"
        "      }\n"
        /* The second fixed-function texture stage also saturates before fog. */
        "    } else c.rgb = min(vec3(1),c.rgb*(bake.rgb*u_stage_scale.y));\n"
        "  }\n"
        "  if (u_probe && u_ambient_probe.a < 0.0) {\n"
        "    vec3 n=normalize(v_probe_normal);\n"
        "    if (u_maps.x) {\n"
        "      vec2 uv=texture(u_normal,v_tex0).ag;\n"
        "      vec2 slope=2.0*uv-1.0;\n"
        "      n=u_tangent_frame ? normalize(v_probe_normal+slope.x*v_tangent+slope.y*v_binormal) : surfaceNormal(n,uv);\n"
        "    }\n"
        "    vec3 d=mat3(0.81649658,-0.40824829,-0.40824829,0.0,0.70710678,-0.70710678,0.57735027,0.57735027,0.57735027)*n;\n"
        "    float visibility=u_probe_visibility; vec3 indirect;\n"
        "    if (u_volume_probe) {\n"
        "      float major=max(max(abs(d.x),abs(d.y)),max(abs(d.z),1e-8));\n"
        "      vec4 lighting=texture(u_volume,v_volume_base+u_volume_scale*d/major);\n"
        "      indirect=lighting.rgb; visibility=lighting.a;\n"
        "    } else {\n"
        "      vec4 lo, hi;\n"
        "      if (u_cube_probe) { lo=texture(u_weight0,n); hi=texture(u_weight1,n); } else {\n"
        "        vec3 q=smoothstep(vec3(0),vec3(1),0.5+0.5*d/max(max(abs(d.x),abs(d.y)),max(abs(d.z),1e-8)));\n"
        "        vec4 xy=vec4((1.0-q.x)*(1.0-q.y),q.x*(1.0-q.y),(1.0-q.x)*q.y,q.x*q.y);\n"
        "        lo=xy*(1.0-q.z); hi=xy*q.z;\n"
        "      }\n"
        "      indirect=vec3(dot(lo,u_probe_colors[0])+dot(hi,u_probe_colors[1]),dot(lo,u_probe_colors[2])+dot(hi,u_probe_colors[3]),dot(lo,u_probe_colors[4])+dot(hi,u_probe_colors[5]));\n"
        "    }\n"
        "    visibility *= sunlightMask();\n"
        "    float facing=dot(n,u_sun);\n"
        /* The sun shines through the cloth: both sides take it alike. */
        "#ifdef FLAG\n"
        "    facing=abs(facing);\n"
        "#endif\n"
        "    c.rgb *= indirect + u_sun_color.rgb*visibility*max(facing,0.0);\n"
        "    if (u_maps.y) {\n"
        "      vec4 mask=texture(u_specular,v_tex0); vec3 H=normalize(v_half_angle);\n"
        "      float gloss=texture(u_gloss,clamp(vec2(mask.a,dot(n,H)),0.0,1.0)).r;\n"
        "      c.rgb += mix(0.3,1.0,visibility)*u_sun_color.rgb*mask.rgb*gloss*u_sun_color.a;\n"
        "    }\n"
        "  }\n"
        /* D3DTOP_BLENDCURRENTALPHA uses both texture and vertex opacity. */
        "  if (u_multiply==3) c.rgb=mix(vec3(1.0),c.rgb,c.a);\n"
        /* Feedback blends use vertex opacity even where the scene texture is translucent. */
        "  if (u_alpha_source == 1) c.a = 1.0;\n"
        "  else if (u_alpha_source == 2) c.a = v_color.a;\n"
        "  else if (u_alpha_source == 3) c.a = u_use_tex0 != 0 ? texture(u_tex0,v_tex0).a : 1.0;\n"
        "#ifndef OPAQUE_WORLD\n"
        "  if (u_alpha_test != 0 && !alphaPass(c.a)) discard;\n"
        "#endif\n"
        "  float fogVisibility = clamp(v_visibility,0.0,1.0);\n"
        "  if (u_multiply==1) fragColor=vec4(mix(vec3(1.0),c.rgb,v_color.a),1.0);\n"
        "  else if (u_multiply==2) fragColor=vec4((1.0-c.rgb)*v_color.a*u_fog_color*(1.0-fogVisibility),1.0);\n"
        "  else fragColor = vec4(mix(u_fog_color,c.rgb,fogVisibility),c.a);\n"
        "}\n";
    /* The retail prepass stores D3D clip-space Z before the perspective divide.
     * Undo the projection's D3D-to-GL depth conversion at each vertex. */
    static const char *float_z_vs =
        "invariant gl_Position;\n"
        "layout(location=0) in vec4 a_pos; uniform mat4 u_mvp; out highp float v_depth;\n"
        "layout(location=1) in vec4 a_color; layout(location=2) in vec2 a_tex0; uniform float u_depth_scroll;"
        "out vec2 v_uv; out float v_alpha;\n"
        "void main() { gl_Position = " COMPAT_POSITION ";"
        " v_uv = a_tex0 - vec2(0.0, u_depth_scroll); v_alpha = a_color.a;"
        " v_depth = 0.5 * (gl_Position.z + gl_Position.w); }\n";
    /* The stencil clear must leave zero destination alpha for the first
     * inverse-destination-alpha blend, independent of the last texture. */
    static const char *null_fs =
        "precision highp float; out vec4 fragColor; void main() { fragColor=vec4(0.0); }\n";
    /* The saved screen fades with the opacity of its rectangle alone, a quarter of its color drained. */
    static const char *shell_shock_fs =
        "precision highp float; in vec4 v_color; in vec2 v_tex0; uniform sampler2D u_tex0; out vec4 fragColor;\n"
        "void main() { vec3 seen = v_color.rgb*texture(u_tex0,v_tex0).rgb;\n"
        "  float gray = dot(seen, vec3(0.299,0.587,0.114)); fragColor = vec4(0.75*seen + 0.25*gray, v_color.a); }\n";
    static const char *cloud_vs =
        "layout(location=0) in vec4 a_pos; layout(location=2) in vec2 a_tex0;\n"
        "uniform mat4 u_mvp, u_outdoor_matrix; uniform vec4 u_spread[2]; out vec2 v_uv; out vec3 v_outdoor;\n"
        /* The four corners of a flake share one point and spread across the view from it. */
        "void main() { vec2 corner = a_tex0 - 0.5; v_uv = a_tex0; v_outdoor = (u_outdoor_matrix*a_pos).xyz;\n"
        "  gl_Position = u_mvp*a_pos + corner.x*u_spread[0] + corner.y*u_spread[1]; }\n";
    static const char *cloud_fs =
        "precision highp float; in vec2 v_uv; in vec3 v_outdoor; uniform sampler2D u_tex0, u_outdoor;\n"
        "uniform vec4 u_tint; uniform vec4 u_feather; out vec4 fragColor;\n"
        "void main() { fragColor = u_tint*texture(u_tex0,v_uv);\n"
        /* No snow below the height at which the sky ends: indoors and under roofs. */
        "  if (u_feather.z != 0.0 && v_outdoor.z < texture(u_outdoor,v_outdoor.xy).r) fragColor.a = 0.0; }\n";
    static const char *objective_vs =
        "invariant gl_Position;\n"
        "layout(location=0) in vec4 a_pos; layout(location=1) in vec4 a_color; layout(location=2) in vec2 a_tex0;\n"
        "layout(location=4) in vec3 a_normal; uniform mat4 u_mvp, u_view; out vec2 v_uv; out vec3 v_facing; out float v_alpha;\n"
        "void main() { gl_Position = " COMPAT_POSITION "; v_uv = a_tex0; v_alpha = a_color.a;"
        " v_facing = mat3(u_view)*a_normal; }\n";
    /* The planted bomb glows from brown to yellow once a second, and the glow runs over its curves. */
    static const char *objective_fs =
        "precision highp float; in vec2 v_uv; in vec3 v_facing; in float v_alpha; uniform sampler2D u_tex0;\n"
        "uniform vec4 u_factor; uniform highp float u_seconds; out vec4 fragColor;\n"
        "void main() { vec4 paint = texture(u_tex0,v_uv);\n"
        "  if (u_factor.a >= 0.0) { fragColor = vec4(paint.rgb*u_factor.rgb, paint.a*v_alpha); return; }\n"
        "  float facing = v_facing.z*inversesqrt(max(dot(v_facing,v_facing),1e-12));\n"
        "  float beat = 0.5 - 0.5*sin(6.2831853*(0.5*facing + u_seconds));\n"
        "  vec3 glow = vec3(0.25 + 0.75*beat, 0.15 + 0.85*beat, 0.5*beat);\n"
        "  fragColor = vec4(glow*(0.5 + 0.333*(paint.r + paint.g + paint.b)), paint.a); }\n";
    static const char *water_fs =
        "precision highp float; in vec4 v_color; in vec2 v_tex0; in vec3 v_world; in float v_visibility;\n"
        "uniform sampler2D u_waves; uniform samplerCube u_reflection; uniform bool u_reflects;\n"
        "uniform vec3 u_view_origin, u_water_color, u_light, u_light_color, u_fog_color; out vec4 fragColor;\n"
        /* The wave picture at three sizes, each 3.7 times finer and 0.6 times as high. */
        "float height(vec2 at) { return texture(u_waves,at).r + 0.6*texture(u_waves,3.7*at).r"
        " + 0.36*texture(u_waves,13.69*at).r; }\n"
        "void main() {\n"
        "  vec3 ray = normalize(v_world - u_view_origin);\n"
        /* A crest hides the water behind it: look up the waves a little along the view. */
        "  vec2 at = v_tex0 + (0.5 - texture(u_waves,0.5*v_tex0).r)*0.0234375*ray.xy;\n"
        "  float here = height(at);\n"
        "  vec3 up = normalize(vec3(height(at + vec2(0.00390625,0.0)) - here,"
        " height(at + vec2(0.0,0.00390625)) - here, 1.0));\n"
        "  vec3 bounce = reflect(ray,up);\n"
        "  float glint = pow(max(dot(bounce,u_light),0.0),64.0);\n"
        /* A flat picture in place of a cube reads as opaque black, as in the original game. */
        "  vec4 seen = u_reflects ? texture(u_reflection,vec3(bounce.xy,abs(bounce.z))) : vec4(0.0,0.0,0.0,1.0);\n"
        "  vec3 c = mix(up.z*u_water_color,seen.rgb,seen.a) + glint*u_light_color;\n"
        "  fragColor = vec4(mix(u_fog_color,c,clamp(v_visibility,0.0,1.0)), v_color.a);\n"
        "}\n";
    static const char *dx7_water_fs =
        "precision highp float; in vec2 v_tex0; in vec3 v_world; in float v_visibility; uniform sampler2D u_waves;\n"
        "uniform samplerCube u_reflection; uniform bool u_rough; uniform vec3 u_view_origin, u_fog_color; out vec4 fragColor;\n"
        "void main() { vec4 c = texture(u_reflection,v_world - u_view_origin);\n"
        "  if (u_rough) c = vec4(clamp(4.0*dot(texture(u_waves,v_tex0).rgb - 0.5, c.rgb - 0.5),0.0,1.0));\n"
        "  fragColor = vec4(mix(u_fog_color,c.rgb,clamp(v_visibility,0.0,1.0)), c.a); }\n";
    static const char *point_fs =
        "precision highp float; in vec4 v_color; in vec2 v_tex0; in vec3 v_world; in float v_visibility;\n"
        "in vec3 v_probe_normal, v_tangent, v_binormal; uniform bool u_tangent_frame;\n"
        "uniform sampler2D u_tex0, u_normal, u_detail, u_attenuation; uniform bvec3 u_maps;\n"
        "uniform vec4 u_point_position, u_point_color; uniform vec2 u_detail_scale; out vec4 fragColor;\n"
        "void main() {\n"
        "  vec4 diffuse=texture(u_tex0,v_tex0);\n"
        "  if (u_maps.z) diffuse.rgb+=texture(u_detail,v_tex0*u_detail_scale).rgb-0.5;\n"
        "  diffuse*=v_color;\n"
        "  vec2 slope=u_maps.x ? texture(u_normal,v_tex0).ag*2.0-1.0 : vec2(0.0);\n"
        "  vec3 n=u_tangent_frame ? normalize(v_probe_normal+slope.x*v_tangent+slope.y*v_binormal)"
        " : normalize(cross(dFdx(v_world),dFdy(v_world)));\n"
        "  vec3 delta=(u_point_position.xyz-v_world)/u_point_position.w;\n"
        "  float distanceToLight=length(delta);\n"
        "  vec3 falloff=texture(u_attenuation,vec2(min(distanceToLight,1.0))).rgb;\n"
        "  float strength=max(0.0,dot(n,delta)/max(distanceToLight,1e-8))*clamp(v_visibility,0.0,1.0);\n"
        "  float alpha=u_maps.y ? diffuse.a : 1.0;\n"
        "  fragColor=vec4(diffuse.rgb*u_point_color.rgb*strength*falloff*alpha,alpha);\n"
        "}\n";
    static const char *debug_normals_fs =
        "precision highp float; in vec2 v_tex0; in vec3 v_probe_normal, v_tangent, v_binormal;\n"
        "uniform highp sampler2D u_normal; uniform bvec3 u_maps; uniform vec4 u_debug_weights; out vec4 fragColor;\n"
        "void main() { vec2 slope = u_maps.x ? texture(u_normal, v_tex0).ag * 2.0 - 1.0 : vec2(0.0);\n"
        "  vec3 bump = normalize(v_probe_normal + slope.x*v_tangent + slope.y*v_binormal);\n"
        "  vec3 axis = u_debug_weights.x*v_tangent + u_debug_weights.y*v_binormal"
        " + u_debug_weights.z*v_probe_normal + u_debug_weights.w*bump;\n"
        "  fragColor = vec4(axis*0.5 + 0.5, 1.0); }\n";
    static const char *float_z_fs =
        "precision highp float; in highp float v_depth; uniform int u_depth_mode; out vec4 fragColor;\n"
        "in vec2 v_uv; in float v_alpha; uniform sampler2D u_tex0;\n"
        "void main() { if (u_depth_mode == 2 && texture(u_tex0,v_uv).a * v_alpha < 128.0/255.0) discard;"
        " fragColor = vec4(u_depth_mode == 1 ? 524288.0 * 1.732 : v_depth); }\n";
    static const char *feather_vs =
        "layout(location=0) in vec4 a_pos; layout(location=1) in vec4 a_color; layout(location=2) in vec2 a_tex0;\n"
        "uniform mat4 u_mvp, u_view, u_outdoor_matrix; uniform vec4 u_feather, u_fog;\n"
        "out vec2 v_uv; out vec4 v_color; out vec3 v_outdoor; out highp float v_depth, v_visibility;\n"
        "void main() { gl_Position=u_mvp*a_pos; v_uv=a_tex0; v_color=a_color;\n"
        " v_depth=0.5*(gl_Position.z+gl_Position.w)*u_feather.x; v_color.a*=clamp(v_depth,0.0,1.0);\n"
        " v_outdoor=(u_outdoor_matrix*a_pos).xyz; float d=length((u_view*a_pos).xyz);\n"
        " v_visibility=u_fog.x==1.0 ? clamp((u_fog.z-d)/max(u_fog.z-u_fog.y,0.001),0.0,1.0)"
        " : u_fog.x==2.0 ? exp(-d*u_fog.w) : 1.0; }\n";
    static const char *feather_fs =
        "precision highp float; in vec2 v_uv; in vec4 v_color; in vec3 v_outdoor; in highp float v_depth, v_visibility;\n"
        "uniform highp sampler2D u_scene_depth; uniform sampler2D u_particle_color, u_outdoor;"
        " uniform vec4 u_feather; uniform vec3 u_fog_color; out vec4 fragColor;\n"
        "void main() { vec4 c=v_color*texture(u_particle_color,v_uv);"
        " float depth=texelFetch(u_scene_depth,ivec2(gl_FragCoord.xy),0).r;\n"
        " c.a*=clamp(abs(depth*u_feather.x-v_depth),0.0,1.0);"
        " if(u_feather.z!=0.0) c.a*=clamp((v_outdoor.z-texture(u_outdoor,v_outdoor.xy).r)*u_feather.y,0.0,1.0);\n"
        " fragColor=vec4(mix(u_fog_color,c.rgb,v_visibility),c.a); }\n";
    static const char *sky_vs =
        "invariant gl_Position;\n"
        "layout(location=0) in vec4 a_pos; uniform mat4 u_mvp; uniform vec3 u_view_origin; out vec3 direction;"
        "void main(){ direction=a_pos.xyz-u_view_origin; gl_Position=" COMPAT_POSITION "; }";
    static const char *sky_fs =
        "precision mediump float;\n"
        "uniform samplerCube u_tex0; in vec3 direction; out vec4 fragColor;"
        "void main(){ fragColor=vec4(texture(u_tex0,direction).rgb,0.0); }";
    static const char *gaussian_vs =
        "invariant gl_Position;\n"
        "layout(location=0) in vec4 a_pos; layout(location=2) in vec2 a_tex0;\n"
        "uniform mat4 u_mvp; out vec2 v_tex0;\n"
        "void main() { gl_Position = " COMPAT_POSITION "; v_tex0 = a_tex0; }\n";
    /* The caster stores projected depth in RGB and coverage in alpha. The
     * receiver statemap multiplies the white target by one minus this mask. */
    static const char *cookie_vs =
        "invariant gl_Position;\n"
        "layout(location=0) in vec4 a_pos; uniform mat4 u_mvp, u_shadow_matrix; out vec3 v_cookie;\n"
        "void main() { gl_Position = " COMPAT_POSITION "; v_cookie = (u_shadow_matrix*a_pos).xyz; }\n";
    static const char *caster_fs =
        "precision highp float; in vec3 v_cookie; out vec4 fragColor;\n"
        "void main() { fragColor = vec4(v_cookie.zzz, 1.0); }\n";
    static const char *receiver_fs =
        "precision highp float; in vec3 v_cookie; out vec4 fragColor;\n"
        "uniform highp sampler2D u_shadow; uniform float u_shadow_fade;\n"
        "void main() { vec4 caster = texture(u_shadow, v_cookie.xy);\n"
        "  float clip = clamp((v_cookie.z - caster.b)*64.0 + 0.5, 0.0, 1.0);\n"
        "  fragColor = vec4(caster.a * u_shadow_fade * clip); }\n";
    static const char *cookie_blur_fs =
        "precision highp float; in vec2 v_tex0; out vec4 fragColor; uniform highp sampler2D u_shadow;\n"
        "void main() { fragColor = 0.25 * (textureOffset(u_shadow,v_tex0,ivec2(-1,0))\n"
        "  + textureOffset(u_shadow,v_tex0,ivec2(1,0)) + textureOffset(u_shadow,v_tex0,ivec2(0,-1))\n"
        "  + textureOffset(u_shadow,v_tex0,ivec2(0,1))); }\n";
    static const char *cookie_display_fs =
        "precision highp float; in vec2 v_tex0; out vec4 fragColor; uniform highp sampler2D u_shadow;\n"
        "void main() { fragColor = vec4(texture(u_shadow, v_tex0).rgb, 1.0); }\n";
    static const char *gaussian_fs =
        "precision highp float; in vec2 v_tex0; out vec4 fragColor;\n"
        "uniform sampler2D u_tex0; uniform int u_tap_count; uniform vec4 u_taps[8];\n"
        "void main() {\n"
        "  vec4 sum = vec4(0.0);\n"
        "  for (int i = 0; i < u_tap_count; ++i) {\n"
        "    vec4 tap = u_taps[i];\n"
        "    sum += tap.w * (texture(u_tex0, v_tex0 + tap.xy) + texture(u_tex0, v_tex0 - tap.xy));\n"
        "  }\n"
        "  fragColor = sum;\n"
        "}\n";
    static const char *glow_setup_fs =
        "precision highp float; in vec2 v_tex0; out vec4 fragColor;\n"
        "uniform sampler2D u_tex0, u_tex1; uniform vec4 u_glow; uniform vec2 u_step;\n"
        "const vec3 luma = vec3(.299, .587, .114);\n"
        "vec4 bright(vec2 uv) {\n"
        "  vec4 scene = texture(u_tex0, uv);\n"
        "  float coverage = clamp(4.0 * max(scene.a, texture(u_tex1, uv).a), 0.0, 1.0);\n"
        "  vec3 rgb = dot(scene.rgb, luma) >= u_glow.x ? 1.0 + (scene.rgb - 1.0) * u_glow.y : vec3(0);\n"
        "  return vec4(rgb * coverage, 1.0 - coverage);\n"
        "}\n"
        "void main() {\n"
        "  vec2 d = 0.5 * u_step;\n"
        "  vec4 c = 0.25 * (bright(v_tex0-d) + bright(v_tex0+vec2(-d.x,d.y)) +\n"
        "                   bright(v_tex0+d) + bright(v_tex0+vec2(d.x,-d.y)));\n"
        "  fragColor = vec4(mix(c.rgb, vec3(dot(c.rgb,luma)), u_glow.w), c.a);\n"
        "}\n";
    static const char *glow_apply_fs =
        "precision highp float; in vec2 v_tex0; out vec4 fragColor;\n"
        "uniform sampler2D u_tex0; uniform vec4 u_glow;\n"
        "#ifdef SKY_BLEED\n"
        "uniform samplerCube u_tex1; uniform vec4 u_plane[3];\n"
        "#endif\n"
        "void main() {\n"
        "  vec4 glow = texture(u_tex0, v_tex0);\n"
        "  vec3 rgb = glow.rgb * u_glow.w;\n"
        "#ifdef SKY_BLEED\n"
        "  vec3 ray = u_plane[0].xyz + (v_tex0.x-.5)*u_plane[1].xyz + (v_tex0.y-.5)*u_plane[2].xyz;\n"
        "  float sky = clamp(glow.a*2.0,0.0,1.0) * u_glow.x;\n"
        "  fragColor = vec4(rgb + texture(u_tex1,ray).rgb*sky, sky);\n"
        "#else\n"
        "  fragColor = vec4(rgb, glow.a);\n"
        "#endif\n"
        "}\n";
    int sky = kind == PROGRAM_SKY;
    const char *vertex_source = sky ? sky_vs : vs;
    const char *fragment_source = sky ? sky_fs : fs;
    if (kind == PROGRAM_NULL) {
        fragment_source = null_fs;
    } else if (kind == PROGRAM_SHELL_SHOCK) {
        fragment_source = shell_shock_fs;
    } else if (kind == PROGRAM_PARTICLE_CLOUD) {
        vertex_source = cloud_vs;
        fragment_source = cloud_fs;
    } else if (kind == PROGRAM_OBJECTIVE) {
        vertex_source = objective_vs;
        fragment_source = objective_fs;
    } else if (kind == PROGRAM_WATER) {
        fragment_source = water_fs;
    } else if (kind == PROGRAM_WATER_DX7) {
        fragment_source = dx7_water_fs;
    } else if (kind == PROGRAM_POINT || kind == PROGRAM_POINT_FLAG) {
        fragment_source = point_fs;
    } else if (kind == PROGRAM_DEBUG_NORMALS) {
        fragment_source = debug_normals_fs;
    } else if (kind == PROGRAM_FEATHER) {
        vertex_source = feather_vs;
        fragment_source = feather_fs;
    } else if (kind == PROGRAM_FLOAT_Z) {
        vertex_source = float_z_vs;
        fragment_source = float_z_fs;
    } else if (kind == PROGRAM_CASTER || kind == PROGRAM_RECEIVER) {
        vertex_source = cookie_vs;
        fragment_source = kind == PROGRAM_CASTER ? caster_fs : receiver_fs;
    } else if (kind == PROGRAM_COOKIE_BLUR || kind == PROGRAM_COOKIE_DISPLAY) {
        vertex_source = gaussian_vs;
        fragment_source = kind == PROGRAM_COOKIE_BLUR ? cookie_blur_fs : cookie_display_fs;
    } else if (kind >= PROGRAM_GAUSSIAN && kind <= PROGRAM_GLOW_SKY) {
        vertex_source = gaussian_vs;
        fragment_source = kind == PROGRAM_GAUSSIAN ? gaussian_fs :
                          kind == PROGRAM_GLOW_SETUP ? glow_setup_fs : glow_apply_fs;
    }
    GLuint vert = compile_shader(GL_VERTEX_SHADER, vertex_source,
                                 kind == PROGRAM_EYE_OFFSET ? "#define EYE_OFFSET\n" :
                                 kind == PROGRAM_FLAG || kind == PROGRAM_POINT_FLAG ? "#define FLAG\n" : "");
    GLuint frag = compile_shader(GL_FRAGMENT_SHADER, fragment_source,
                                 kind == PROGRAM_OPAQUE_WORLD ? "#define OPAQUE_WORLD\n" :
                                 kind == PROGRAM_FLAG ? "#define FLAG\n" :
                                 kind == PROGRAM_GLOW_SKY ? "#define SKY_BLEED\n" : "");
    GLuint name = glCreateProgram();
    glAttachShader(name, vert);
    glAttachShader(name, frag);
    glLinkProgram(name);
    return (PendingProgram){name, vert, frag};
}

static CompatProgram *finish_program(enum SurfaceProgramKind kind, PendingProgram pending)
{
    CompatProgram *program = &surface_programs[kind];
    program->name = pending.name;
    GLint ok = 0;
    glGetProgramiv(program->name, GL_LINK_STATUS, &ok);
    program->linked = ok;
    MAIN_THREAD_EM_ASM({ Module['gpuProgramResult']?.(["surface", "sky", "eye-offset effects", "Gaussian filter", "glow setup", "bloom", "sky bleed", "scene depth", "soft particles", "debug normals", "shadow caster", "shadow receiver", "shadow blur", "shadow display", "alpha clear", "point light", "opaque lightmap", "flag", "shell shock", "point light on a flag", "snow", "objective", "water", "DX7 water"][$0], !!$1, $2); }, kind, ok, PROGRAM_COUNT);
    if (!ok) {
        char log[1024];
        GLsizei len = 0;
        report_shader_error(pending.vert);
        report_shader_error(pending.frag);
        glGetProgramInfoLog(program->name, sizeof(log), &len, log);
        fprintf(stderr, "webgl2 compat program link failed: %.*s\n", (int)len, log);
    }
    glDeleteShader(pending.vert);
    glDeleteShader(pending.frag);
    if (!ok) return program;

    program->shadow_matrix.location = glGetUniformLocation(program->name, "u_shadow_matrix");
    program->shadow_fade.location = glGetUniformLocation(program->name, "u_shadow_fade");
    program->receive_shadows.location = glGetUniformLocation(program->name, "u_receive_shadows");
    program->debug_weights = glGetUniformLocation(program->name, "u_debug_weights");
    program->seconds = glGetUniformLocation(program->name, "u_seconds");
    program->spread = glGetUniformLocation(program->name, "u_spread[0]");
    program->tint = glGetUniformLocation(program->name, "u_tint");
    program->factor = glGetUniformLocation(program->name, "u_factor");
    program->water_color = glGetUniformLocation(program->name, "u_water_color");
    program->reflects = glGetUniformLocation(program->name, "u_reflects");
    program->rough = glGetUniformLocation(program->name, "u_rough");
    program->light = glGetUniformLocation(program->name, "u_light");
    program->light_color = glGetUniformLocation(program->name, "u_light_color");
    program->feather = glGetUniformLocation(program->name, "u_feather");
    program->outdoor_matrix.location = glGetUniformLocation(program->name, "u_outdoor_matrix");
    program->depth_mode.location = glGetUniformLocation(program->name, "u_depth_mode");
    program->depth_scroll.location = glGetUniformLocation(program->name, "u_depth_scroll");
    program->glow_params = glGetUniformLocation(program->name, "u_glow");
    program->near_plane = glGetUniformLocation(program->name, "u_plane[0]");
    program->sample_step = glGetUniformLocation(program->name, "u_step");
    program->taps = glGetUniformLocation(program->name, "u_taps[0]");
    program->tap_count = glGetUniformLocation(program->name, "u_tap_count");
    program->view.location = glGetUniformLocation(program->name, "u_view");
    program->fog.location = glGetUniformLocation(program->name, "u_fog");
    program->fog_color.location = glGetUniformLocation(program->name, "u_fog_color");
    program->ambient_probe.location = glGetUniformLocation(program->name, "u_ambient_probe");
    program->cached_probe.location = glGetUniformLocation(program->name, "u_cached_probe");
    program->volume_probe.location = glGetUniformLocation(program->name, "u_volume_probe");
    program->volume_base.location = glGetUniformLocation(program->name, "u_volume_base");
    program->volume_scale.location = glGetUniformLocation(program->name, "u_volume_scale");
    program->cube_probe.location = glGetUniformLocation(program->name, "u_cube_probe");
    program->probe.location = glGetUniformLocation(program->name, "u_probe");
    program->tangent_frame.location = glGetUniformLocation(program->name, "u_tangent_frame");
    program->probe_colors = glGetUniformLocation(program->name, "u_probe_colors[0]");
    program->probe_matrix.location = glGetUniformLocation(program->name, "u_probe_matrix");
    program->probe_visibility.location = glGetUniformLocation(program->name, "u_probe_visibility");
    program->alpha_source.location = glGetUniformLocation(program->name, "u_alpha_source");
    program->multiply.location = glGetUniformLocation(program->name, "u_multiply");
    program->directional.location = glGetUniformLocation(program->name, "u_directional");
    program->maps.location = glGetUniformLocation(program->name, "u_maps");
    program->detail_scale.location = glGetUniformLocation(program->name, "u_detail_scale");
    program->point_position.location = glGetUniformLocation(program->name, "u_point_position");
    program->sun.location = glGetUniformLocation(program->name, "u_sun");
    program->point_color.location = glGetUniformLocation(program->name, "u_point_color");
    program->sun_color.location = glGetUniformLocation(program->name, "u_sun_color");
    program->view_origin.location = glGetUniformLocation(program->name, "u_view_origin");
    program->stage_scale.location = glGetUniformLocation(program->name, "u_stage_scale");
    program->texture_matrix.location = glGetUniformLocation(program->name, "u_tex_matrix[0]");
    program->mvp.location = glGetUniformLocation(program->name, "u_mvp");
    program->tex0.location = glGetUniformLocation(program->name, "u_use_tex0");
    program->tex1.location = glGetUniformLocation(program->name, "u_use_tex1");
    program->alpha_test.location = glGetUniformLocation(program->name, "u_alpha_test");
    program->alpha_func.location = glGetUniformLocation(program->name, "u_alpha_func");
    program->alpha_ref.location = glGetUniformLocation(program->name, "u_alpha_ref");

    if (!gl2.vao[0]) {
        /* Lightmap weights and gloss use native sampler state 0x32:
         * linear filtering, no mipmaps, and clamp on both texture axes. */
        glGenSamplers(1, &gl2.depth_sampler);
        glSamplerParameteri(gl2.depth_sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glSamplerParameteri(gl2.depth_sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindSampler(13, gl2.depth_sampler);
        glGenSamplers(1, &gl2.lookup_sampler);
        glSamplerParameteri(gl2.lookup_sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glSamplerParameteri(gl2.lookup_sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glSamplerParameteri(gl2.lookup_sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(gl2.lookup_sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(gl2.lookup_sampler, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindSampler(10, gl2.lookup_sampler);
        glBindSampler(11, gl2.lookup_sampler);
        glBindSampler(12, gl2.lookup_sampler);
        glBindSampler(14, gl2.lookup_sampler);
        glBindSampler(8, gl2.lookup_sampler);
        glBindSampler(9, gl2.lookup_sampler);
        /* The wave picture repeats and uses its nearest smaller copy, whatever a stage last set on it. */
        glGenSamplers(1, &gl2.wave_sampler);
        glSamplerParameteri(gl2.wave_sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
        glSamplerParameteri(gl2.wave_sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindSampler(WAVES_UNIT, gl2.wave_sampler);
        glGenVertexArrays(3, gl2.vao);
        glGenBuffers(1, &gl2.vbo);
        glGenBuffers(1, &gl2.ibo);
        glBindBuffer(GL_ARRAY_BUFFER, gl2.vbo);
        for (int layout = 0; layout < 3; ++layout) {
            GLsizei stride = layout == 2 ? sizeof(WebGL2TangentVertex) : sizeof(WebGL2Vertex);
            bind_layout(gl2.vao[layout]);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl2.ibo);
            glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(WebGL2Vertex, xyzw));
            glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(WebGL2Vertex, color));
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(WebGL2Vertex, tex0));
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(WebGL2Vertex, tex1));
            if (layout >= 1)
                glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(WebGL2Vertex, normal));
            if (layout == 2) {
                glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(WebGL2TangentVertex, tangent));
                glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(WebGL2TangentVertex, binormal));
            }
            int attributes = layout == 2 ? 7 : 4 + layout;
            for (int i = 0; i < attributes; ++i)
                glEnableVertexAttribArray(i);
        }
        glGenVertexArrays(2, gl2.position_vao);
        for (int i = 0; i < 2; ++i) {
            bind_layout(gl2.position_vao[i]);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl2.ibo);
            glVertexAttribPointer(0, 3 + i, GL_FLOAT, GL_FALSE, 0, NULL);
            glEnableVertexAttribArray(0);
        }
        bind_layout(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    glUseProgram(program->name);
    glUniform1i(glGetUniformLocation(program->name, "u_scene_depth"), 13);
    glUniform1i(glGetUniformLocation(program->name, "u_outdoor"), 14);
    glUniform1i(glGetUniformLocation(program->name, "u_shadow"), 14);
    glUniform1i(glGetUniformLocation(program->name, "u_attenuation"), 14);
    glUniform1i(glGetUniformLocation(program->name, "u_particle_color"), 15);
    glUniform1i(glGetUniformLocation(program->name, "u_waves"), WAVES_UNIT);
    glUniform1i(glGetUniformLocation(program->name, "u_reflection"), REFLECTION_UNIT);
    glUniform1i(glGetUniformLocation(program->name, "u_tex0"), 0);
    glUniform1i(glGetUniformLocation(program->name, "u_tex1"), 1);
    glUniform1i(glGetUniformLocation(program->name, "u_normal"), 2);
    glUniform1i(glGetUniformLocation(program->name, "u_specular"), 3);
    glUniform1i(glGetUniformLocation(program->name, "u_volume"), 12);
    glUniform1i(glGetUniformLocation(program->name, "u_weight0"), 10);
    glUniform1i(glGetUniformLocation(program->name, "u_weight1"), 11);
    glUniform1i(glGetUniformLocation(program->name, "u_detail"), 4);
    const char *lookup[] = {"u_coeff_g","u_coeff_b","u_visibility","u_weights","u_gloss"};
    for (int i = 0; i < 5; ++i) glUniform1i(glGetUniformLocation(program->name, lookup[i]), 5+i);
    return program;
}

static CompatProgram *ensure_program(enum SurfaceProgramKind kind)
{
    CompatProgram *program = &surface_programs[kind];
    if (program->name) return program;
    gl2_init_state();
    return finish_program(kind, submit_program(kind));
}

static GLuint scene_target, scene_color, scene_depth;
static int scene_width, scene_height;
static GLuint resolved_target, resolved_color;
static int scene_samples, scene_rgba;
/* Render scale: the scene's buffer is smaller than the canvas and holds the scene alone.
 * Outside the scene the canvas itself is bound. */
static int scene_scaled, scene_open;
static int canvas_width, canvas_height;
static GLuint scene_copy_framebuffer;
static GLuint sky_depth, sky_framebuffer, depth_program; /* the scaled scene's depth as a texture */
static GLuint filter_framebuffer;
static GLint filter_previous_read, filter_previous_draw;
static GLuint filter_texture, attached_depth;
static GLuint float_z_depth, cookie_depth;
static int float_z_width, float_z_height;

static int bind_target_texture(GLuint texture, GLuint depth)
{
    if (!texture) {
        if (filter_texture) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, filter_framebuffer);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
            glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, filter_previous_read);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, filter_previous_draw);
            filter_texture = 0;
            attached_depth = 0;
        }
        return 1;
    }

    if (!filter_framebuffer) glGenFramebuffers(1, &filter_framebuffer);
    if (!filter_framebuffer) return 0;
    if (!filter_texture) {
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &filter_previous_read);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &filter_previous_draw);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, filter_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
    if (!target_complete(GL_FRAMEBUFFER, texture, depth)) {
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, attached_depth);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, filter_texture, 0);
        if (!filter_texture) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, filter_previous_read);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, filter_previous_draw);
        }
        return 0;
    }
    attached_depth = depth;
    filter_texture = texture;
    return 1;
}


int webgl2_set_filter_texture(unsigned texture)
{
    return bind_target_texture(texture, 0);
}

int webgl2_supports_float_target(void)
{
    return EM_ASM_INT({
        return !!GLctx.getExtension('EXT_color_buffer_float');
    });
}

/* A caster clear must never discard the receiver prepass, even for a
 * 128 by 128 scene. Only the float-Z and dynamic-shadow targets share depth. */
int webgl2_set_cookie_texture(unsigned texture)
{
    if (!texture) return 0;
    if (!cookie_depth) {
        GLint previous;
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &previous);
        glGenRenderbuffers(1, &cookie_depth);
        if (!cookie_depth) return 0;
        glBindRenderbuffer(GL_RENDERBUFFER, cookie_depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, 128, 128);
        glBindRenderbuffer(GL_RENDERBUFFER, previous);
    }
    return bind_target_texture(texture, cookie_depth);
}

int webgl2_set_float_z_texture(unsigned texture, int width, int height)
{
    if (!texture || width <= 0 || height <= 0) return 0;
    /* Share depth with the single-sample DX9 scene. A multisampled or canvas
     * depth attachment cannot be paired with the single-sample R32F image. */
    if (scene_target && !scene_samples && width == scene_width && height == scene_height)
        return bind_target_texture(texture, scene_depth);
    if (float_z_depth && width == float_z_width && height == float_z_height)
        return bind_target_texture(texture, float_z_depth);

    GLint previous;
    GLuint depth = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &previous);
    glGenRenderbuffers(1, &depth);
    if (!depth) return 0;
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, previous);
    if (!bind_target_texture(texture, depth)) {
        glDeleteRenderbuffers(1, &depth);
        return 0;
    }
    complete_count = 0;
    glDeleteRenderbuffers(1, &float_z_depth);
    float_z_depth = depth;
    float_z_width = width;
    float_z_height = height;
    return 1;
}

/* The scene's buffers, scene_width by scene_height. Smaller than the canvas, the scene
 * always has a buffer of its own; else only for alpha or anti-aliasing. */
static void set_scene(int requested, int full_width, int full_height, int width, int height, int scene_alpha)
{
    const int scaled = width > 0 && height > 0 && (width != full_width || height != full_height);
    webgl2_set_filter_texture(0);
    complete_count = 0;
    glDeleteRenderbuffers(1, &cookie_depth);
    cookie_depth = 0;
    if (float_z_depth) {
        glDeleteRenderbuffers(1, &float_z_depth);
        float_z_depth = 0;
    }
    if (filter_framebuffer) {
        glDeleteFramebuffers(1, &filter_framebuffer);
        filter_framebuffer = 0;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (scene_copy_framebuffer) {
        glDeleteFramebuffers(1, &scene_copy_framebuffer);
        scene_copy_framebuffer = 0;
    }
    if (scene_target) {
        glDeleteFramebuffers(1, &scene_target);
        glDeleteRenderbuffers(1, &scene_color);
        glDeleteRenderbuffers(1, &scene_depth);
        scene_target = 0;
    }
    if (resolved_target) {
        glDeleteFramebuffers(1, &resolved_target);
        glDeleteRenderbuffers(1, &resolved_color);
        resolved_target = 0;
    }
    if (sky_framebuffer) {
        glDeleteFramebuffers(1, &sky_framebuffer);
        glDeleteTextures(1, &sky_depth);
        sky_framebuffer = sky_depth = 0;
    }
    scene_samples = scene_rgba = scene_scaled = scene_open = 0;
    canvas_width = full_width;
    canvas_height = full_height;
    if (width <= 0 || height <= 0 || (!scene_alpha && !scaled && requested <= 1)) return;

    GLint alpha_bits;
    glGetIntegerv(GL_ALPHA_BITS, &alpha_bits);
    GLenum color_format = (scene_alpha || alpha_bits) ? GL_RGBA8 : GL_RGB8;
    /* GL may round up a request. D3D tries lower supported counts, and
     * color and depth must have the same count for a complete framebuffer. */
    int samples = 0;
    if (requested > 1) {
        samples = EM_ASM_INT({
            const color = GLctx.getInternalformatParameter(GLctx.RENDERBUFFER, $1, GLctx.SAMPLES);
            const depth = GLctx.getInternalformatParameter(GLctx.RENDERBUFFER, GLctx.DEPTH24_STENCIL8, GLctx.SAMPLES);
            let best = 0;
            for (const count of color) {
                if (count > best && count > 1 && count <= $0 && !(count & (count - 1)) && depth.includes(count))
                    best = count;
            }
            return best;
        }, requested, color_format);
    }
    if (!scene_alpha && !scaled && !samples) return;

    /* WebGL requires a matching format and size for an MSAA resolve. Keep
     * the DX9 resolve in RGBA until the final copy to the opaque canvas.
     * A smaller scene is resolved first and stretched after. */
    if ((scene_alpha || scaled) && samples) {
        glGenFramebuffers(1, &resolved_target);
        glBindFramebuffer(GL_FRAMEBUFFER, resolved_target);
        glGenRenderbuffers(1, &resolved_color);
        glBindRenderbuffer(GL_RENDERBUFFER, resolved_color);
        glRenderbufferStorage(GL_RENDERBUFFER, color_format, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, resolved_color);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            set_scene(1, full_width, full_height, width, height, scene_alpha);
            return;
        }
    }
    glGenFramebuffers(1, &scene_target);
    glBindFramebuffer(GL_FRAMEBUFFER, scene_target);
    glGenRenderbuffers(1, &scene_color);
    glBindRenderbuffer(GL_RENDERBUFFER, scene_color);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, color_format, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, scene_color);
    glGenRenderbuffers(1, &scene_depth);
    glBindRenderbuffer(GL_RENDERBUFFER, scene_depth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, scene_depth);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "Could not allocate the scene framebuffer at %dx%d (%d samples).\n", width, height, samples);
        if (samples)
            set_scene(1, full_width, full_height, width, height, scene_alpha);
        else
            set_scene(1, full_width, full_height, full_width, full_height, 0);
        return;
    }
    scene_samples = samples;
    scene_width = width;
    scene_height = height;
    scene_rgba = color_format == GL_RGBA8;
    scene_scaled = scaled;
    if (scaled) glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static int next_width, next_height;

/* The next webgl2_set_samples makes the scene this size. */
void webgl2_scale_scene(int width, int height)
{
    next_width = width;
    next_height = height;
}

void webgl2_set_samples(int requested, int width, int height, int scene_alpha)
{
    const int own = next_width > 0 && next_height > 0;
    set_scene(requested, width, height, own ? next_width : width, own ? next_height : height, scene_alpha);
    next_width = next_height = 0;
}

int webgl2_scene_scaled(void)
{
    return scene_scaled;
}

int webgl2_scene_is_open(void)
{
    return scene_open;
}

int webgl2_scene_has_alpha(void)
{
    GLint bits = 0;
    if (scene_scaled) return scene_rgba;
    glGetIntegerv(GL_ALPHA_BITS, &bits);
    return scene_target && bits >= 8;
}

int webgl2_scene_antialiased(void)
{
    return scene_samples > 1;
}

/* r_aaAlpha: the edges of an alpha-tested picture (leaves, fences, wire) follow the scene's
 * anti-aliasing. WebGL 2 cannot run the alpha test for each sample, so "supersample" is drawn
 * as "dither": the picture's alpha says how many of the pixel's samples it covers. */
void webgl2_set_coverage_pass(int wanted)
{
    coverage_pass = wanted;
}

static int use_coverage(enum SurfaceProgramKind kind)
{
    int wanted = coverage_pass && gl2.alpha_test && !multiply_pass &&
                 (kind == PROGRAM_SURFACE || kind == PROGRAM_EYE_OFFSET || kind == PROGRAM_FLAG) &&
                 webgl2_scene_antialiased() && !filter_texture && (!scene_scaled || scene_open);
    if (gl2.coverage != wanted) {
        if (wanted) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        else glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        gl2.coverage = wanted;
    }
    return wanted;
}

/* D3DBLENDOP values, for color and alpha. */
void webgl2_set_blend_operation(unsigned color, unsigned alpha)
{
    static const GLenum equations[] = {GL_FUNC_ADD, GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT,
                                       GL_MIN, GL_MAX};
    gl2_init_state();
    GLenum rgb = equations[color < 6 ? color : 1], a = equations[alpha < 6 ? alpha : 1];
    if (gl2.blend_equation[0] == rgb && gl2.blend_equation[1] == a) return;
    glBlendEquationSeparate(rgb, a);
    gl2.blend_equation[0] = rgb;
    gl2.blend_equation[1] = a;
}

/* Caller disables scissoring during the resolve. */
static GLuint resolved_scene(void)
{
    if (!scene_samples) return scene_target;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene_target);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolved_target);
    glBlitFramebuffer(0, 0, scene_width, scene_height, 0, 0, scene_width, scene_height,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    return resolved_target;
}

/* What is drawn from here on goes to this framebuffer. While one of the engine's
 * textures is the target, it takes effect when that is left. */
static void bind_frame(GLuint framebuffer)
{
    if (filter_texture) {
        glBindFramebuffer(GL_FRAMEBUFFER, filter_framebuffer);
        filter_previous_read = filter_previous_draw = framebuffer;
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    }
}

void webgl2_scene_begin(void)
{
    if (!scene_scaled || scene_open) return;
    scene_open = 1;
    bind_frame(scene_target);
}

/* Stretch the scene over the canvas. Its depth doesn't fit there, so what follows
 * finds none in its way. */
void webgl2_scene_end(void)
{
    if (!scene_open) return;
    scene_open = 0;
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST), depth_mask;
    GLint stencil_mask;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
    glGetIntegerv(GL_STENCIL_WRITEMASK, &stencil_mask);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, resolved_scene());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, scene_width, scene_height, 0, 0, canvas_width, canvas_height,
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glDepthMask(GL_TRUE);
    glStencilMask(0xffffffffu);
    glClearBufferfi(GL_DEPTH_STENCIL, 0, 1.0f, 0);
    glDepthMask(depth_mask);
    glStencilMask((GLuint)stencil_mask);
    bind_frame(0);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

/* The smaller scene's depth, copied into a texture of its size: neither the scene's buffer nor
 * its samples can be read by a shader. */
static void copy_scene_depth(void)
{
    if (!sky_framebuffer) {
        GLint texture;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glGenTextures(1, &sky_depth);
        glBindTexture(GL_TEXTURE_2D, sky_depth);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH24_STENCIL8, scene_width, scene_height);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, texture);
        glGenFramebuffers(1, &sky_framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sky_framebuffer);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, sky_depth, 0);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene_target);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sky_framebuffer);
    glBlitFramebuffer(0, 0, scene_width, scene_height, 0, 0, scene_width, scene_height,
                      GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}

static int prepare_depth_program(void)
{
    static const char *vertex =
        "#version 300 es\n"
        "void main(){ vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);"
        "gl_Position=vec4(p*2.0-1.0,0.0,1.0); }";
    static const char *fragment =
        "#version 300 es\nprecision highp float;\n"
        "uniform highp sampler2D depth; uniform vec2 share;"
        "void main(){ gl_FragDepth=texelFetch(depth,min(ivec2(gl_FragCoord.xy*share),"
        "textureSize(depth,0)-1),0).r; }";
    if (depth_program) return 1;
    GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    GLint linked = 0;
    glShaderSource(vs, 1, &vertex, NULL);
    glShaderSource(fs, 1, &fragment, NULL);
    glCompileShader(vs);
    glCompileShader(fs);
    depth_program = glCreateProgram();
    glAttachShader(depth_program, vs);
    glAttachShader(depth_program, fs);
    glLinkProgram(depth_program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    glGetProgramiv(depth_program, GL_LINK_STATUS, &linked);
    if (linked) return 1;
    glDeleteProgram(depth_program);
    depth_program = 0;
    return 0;
}

/* Once the scene is on the canvas: give the canvas the scene's depth too, for a pass that has
 * to tell the sky from the world (CoD2x's film). Nothing to do when the scene was drawn at
 * the canvas's size, with its depth. */
void webgl2_scene_depth_to_canvas(void)
{
    static const GLenum caps[] = {GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_BLEND, GL_CULL_FACE, GL_POLYGON_OFFSET_FILL};
    GLboolean enabled[sizeof(caps) / sizeof(caps[0])], depth_test, depth_mask, color_mask[4];
    GLint read, draw, program, active, texture, sampler, depth_func, viewport[4];
    if (!scene_scaled || scene_open || !prepare_depth_program()) return;
    for (unsigned i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i) {
        enabled[i] = glIsEnabled(caps[i]);
        if (enabled[i]) glDisable(caps[i]);
    }
    depth_test = glIsEnabled(GL_DEPTH_TEST);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
    glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    active = wanted_unit;
    glGetIntegerv(GL_DEPTH_FUNC, &depth_func);
    glGetIntegerv(GL_VIEWPORT, viewport);
    use_unit(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glGetIntegerv(GL_SAMPLER_BINDING, &sampler);

    copy_scene_depth();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(depth_program);
    glBindTexture(GL_TEXTURE_2D, sky_depth);
    glBindSampler(0, 0);
    glUniform2f(glGetUniformLocation(depth_program, "share"), (float)scene_width / canvas_width,
                (float)scene_height / canvas_height);
    glViewport(0, 0, canvas_width, canvas_height);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindTexture(GL_TEXTURE_2D, texture);
    glBindSampler(0, sampler);
    use_unit(active);
    glUseProgram(program);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glColorMask(color_mask[0], color_mask[1], color_mask[2], color_mask[3]);
    glDepthMask(depth_mask);
    glDepthFunc(depth_func);
    if (!depth_test) glDisable(GL_DEPTH_TEST);
    for (unsigned i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i)
        if (enabled[i]) glEnable(caps[i]);
}

void webgl2_resolve_for_present(void)
{
    if (!scene_target) return;
    if (scene_scaled) { /* the canvas has the picture already */
        webgl2_scene_end();
        return;
    }
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    GLuint source = resolved_scene();
    if (source) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, scene_width, scene_height, 0, 0, scene_width, scene_height,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

void webgl2_resume_after_present(void)
{
    if (scene_target && !scene_scaled) glBindFramebuffer(GL_FRAMEBUFFER, scene_target);
}

/* StretchRect receives top-to-bottom D3D surfaces. A full GPU-to-GPU
 * copy retains the framebuffer row order for the post-processing pass. */
int webgl2_copy_backbuffer(unsigned texture, int level, int rgba8,
                           int srcWidth, int srcHeight, int width, int height, int linear)
{
    if (!scene_copy_framebuffer) glGenFramebuffers(1, &scene_copy_framebuffer);
    if (!scene_copy_framebuffer) return 0;
    GLint draw, read;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);

    const int caster = cookie_depth && attached_depth == cookie_depth;
    if (scene_scaled && scene_open && !caster) { /* the engine names the back buffer's size */
        srcWidth = scene_width;
        srcHeight = scene_height;
    }
    /* Both blur passes copy the currently bound caster, even with MSAA. */
    GLuint source;
    if (caster) {
        source = filter_framebuffer;
    } else if (scene_scaled && !scene_open) {
        source = 0;
    } else if (resolved_target && scene_rgba && rgba8 && level == 0 &&
               srcWidth == scene_width && srcHeight == scene_height &&
               width == srcWidth && height == srcHeight) {
        /* DX9 MSAA and the full-size RGBA8 texture match. Resolve into it
         * directly. WebGL requires NEAREST and identical rectangles here. */
        source = scene_target;
        linear = 0;
    } else {
        source = resolved_scene();
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, scene_copy_framebuffer);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, level);
    int complete = level == 0 ? target_complete(GL_DRAW_FRAMEBUFFER, texture, 0)
                              : glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (complete)
        glBlitFramebuffer(0, 0, srcWidth, srcHeight, 0, 0, width, height,
                          GL_COLOR_BUFFER_BIT, linear ? GL_LINEAR : GL_NEAREST);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, level);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    return complete;
}

void webgl2_read_pixels_rgba(int x, int y, int width, int height, void *pixels)
{
    GLint read_target = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_target);
    if (!scene_samples || (GLuint)read_target != scene_target) {
        glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        return;
    }
    GLint draw;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    GLuint source = resolved_scene();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
    glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read_target);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

/* A status query can wait for compilation. Give the driver all the work
 * before checking the first link, including on browsers without KHR polling. */
int webgl2_prepare_programs(void)
{
    PendingProgram pending[PROGRAM_COUNT];
    GLint previous;
    gl2_init_state();
    glGetIntegerv(GL_CURRENT_PROGRAM, &previous);
    for (int kind = PROGRAM_SURFACE; kind < PROGRAM_COUNT; ++kind)
        if (!surface_programs[kind].name) pending[kind] = submit_program(kind);
    int ready = 1;
    for (int kind = PROGRAM_SURFACE; kind < PROGRAM_COUNT; ++kind) {
        CompatProgram *program = &surface_programs[kind];
        if (!program->name) finish_program(kind, pending[kind]);
        if (!program->linked) ready = 0;
    }
    glUseProgram(previous);
    return ready;
}

static int tangent_frame_enabled(void)
{
    if (!vertex_frame.normals || !vertex_frame.tangents || !vertex_frame.binormals)
        return 0;
    if (pixel_program == PROGRAM_DEBUG_NORMALS || pixel_program == PROGRAM_POINT) return 1;
    if (water_program()) return 0;
    if (model_probe.active)
        return world_material.maps[0] != 0 || flag_pass;
    /* Only directional lightmaps consume the world vertex frame. */
    const unsigned *maps = world_material.maps;
    return maps[3] && maps[4] && maps[5] && maps[6];
}

static void bind_compat_program(int use_tex0, int use_tex1, int tangent_frame)
{
    float mvp[16];

    int sky = gl2.cube_enabled[0] || (fragment_enabled && bound_fragment && arb_slots[bound_fragment].kind == WEB_ARB_SKY_FRAGMENT);
    enum SurfaceProgramKind kind = eye_offset_pass ? PROGRAM_EYE_OFFSET : PROGRAM_SURFACE;
    if (sky) kind = PROGRAM_SKY;
    if (flag_pass) kind = PROGRAM_FLAG;
    if (gaussian_count) kind = PROGRAM_GAUSSIAN;
    if (pixel_program) kind = pixel_program;
    if (kind == PROGRAM_POINT && flag_pass) kind = PROGRAM_POINT_FLAG;
    const unsigned *lightmaps = world_material.maps;
    int directional = use_tex1 && lightmaps[3] && lightmaps[4] && lightmaps[5] && lightmaps[6];
    if (kind == PROGRAM_SURFACE && directional && tangent_frame && !model_probe.active && !gl2.alpha_test)
        kind = PROGRAM_OPAQUE_WORLD;
    CompatProgram *program = ensure_program(kind);
    int coverage = use_coverage(kind);

    const float *transform = kind == PROGRAM_CASTER ? caster_mvp : NULL;
    if (!transform) {
        mat_mul(mvp, gl2.projection, gl2.modelview);
        transform = mvp;
    }
    glUseProgram(program->name);
    if (texture_scroll != 0.0f) {
        float moved[2][16];
        memcpy(moved, gl2.texture_matrix, sizeof(moved));
        moved[0][13] -= texture_scroll;
        Web_SetTextureMatrices(&program->texture_matrix, moved);
    } else {
        Web_SetTextureMatrices(&program->texture_matrix, gl2.texture_matrix);
    }
    Web_SetMatrix(&program->mvp, transform);
    /* The compatibility shader consumes the sampler stages that the D3D
     * material actually bound. Some model techniques share the same ARB
     * approximation while sourcing their color from different stages. */
    if (pixel_program == PROGRAM_NULL || pixel_program == PROGRAM_SHELL_SHOCK) return;
    if (flag_pass && program->seconds >= 0)
        glUniform1f(program->seconds, material_constants ? material_constants[2][3] : 0.0f);
    if (pixel_program == PROGRAM_PARTICLE_CLOUD) {
        const float *axes = material_constants[49], *p = gl2.projection;
        float spread[2][4];
        for (int i = 0; i < 2; ++i)
            for (int c = 0; c < 4; ++c) spread[i][c] = axes[2 * i] * p[c] + axes[2 * i + 1] * p[4 + c];
        glUniform4fv(program->spread, 2, spread[0]);
        glUniform4fv(program->tint, 1, material_constants[48]);
        glUniform4f(program->feather, 0, 0, particle_cloud.outdoor != 0, 0);
        if (particle_cloud.outdoor) {
            bind_lookup(particle_cloud.outdoor);
            Web_SetMatrix(&program->outdoor_matrix, particle_cloud.matrix);
        }
        return;
    }
    if (pixel_program == PROGRAM_OBJECTIVE) {
        glUniform4fv(program->factor, 1, constant_color);
        if (constant_color[3] < 0.0f) glUniform1f(program->seconds, material_constants[2][2]);
        Web_SetMatrix(&program->view, gl2.modelview);
        return;
    }
    if (water_program()) {
        use_unit(GL_TEXTURE0 + WAVES_UNIT);
        glBindTexture(GL_TEXTURE_2D, water.waves);
        if (water.reflection) {
            use_unit(GL_TEXTURE0 + REFLECTION_UNIT);
            glBindTexture(GL_TEXTURE_CUBE_MAP, water.reflection);
        }
        use_unit(GL_TEXTURE0);
        if (pixel_program == PROGRAM_WATER) {
            glUniform1i(program->reflects, water.reflection != 0);
            glUniform3fv(program->water_color, 1, water.color);
            glUniform3fv(program->light, 1, material_constants[3]);
            glUniform3fv(program->light_color, 1, material_constants[5]);
        } else {
            glUniform1i(program->rough, water.waves != 0);
        }
        Web_SetVec3(&program->view_origin, gl2.view_origin);
        Web_SetInt(&program->probe, 0);
        Web_SetInt(&program->tangent_frame, 0);
        Web_SetMatrix(&program->view, gl2.modelview);
        Web_SetVec4(&program->fog, world_material.fog);
        Web_SetVec3(&program->fog_color, world_material.fog_color);
        return;
    }
    if (pixel_program == PROGRAM_POINT) {
        const unsigned *maps = world_material.maps;
        bind_lookup(point_attenuation);
        for (int i = 0; i <= 2; i += 2) {
            if (gl2.bound_material_textures[i] == maps[i]) continue;
            use_unit(GL_TEXTURE2 + i);
            glBindTexture(GL_TEXTURE_2D, maps[i]);
            gl2.bound_material_textures[i] = maps[i];
        }
        use_unit(GL_TEXTURE0);
        Web_SetInt3(&program->maps, maps[0] != 0, point_blend, detail_pass && maps[2]);
        Web_SetVec2(&program->detail_scale, world_material.scale);
        Web_SetVec4(&program->point_position, material_constants[3]);
        Web_SetVec4(&program->point_color, material_constants[5]);
        Web_SetMatrix(&program->view, gl2.modelview);
        Web_SetVec4(&program->fog, world_material.fog);
        Web_SetInt(&program->tangent_frame, tangent_frame);
        if (tangent_frame) Web_SetMatrix(&program->probe_matrix, vertex_frame.matrix);
    } else if (pixel_program == PROGRAM_DEBUG_NORMALS) {
        GLuint normal = world_material.maps[0];
        if (gl2.bound_material_textures[0] != normal) {
            use_unit(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, normal);
            gl2.bound_material_textures[0] = normal;
            use_unit(GL_TEXTURE0);
        }
        Web_SetInt3(&program->maps, normal != 0, 0, 0);
        glUniform4fv(program->debug_weights, 1, material_constants[26]);
        Web_SetInt(&program->tangent_frame, tangent_frame);
        Web_SetMatrix(&program->probe_matrix, vertex_frame.matrix);
    } else if (pixel_program == PROGRAM_FEATHER) {
        use_unit(GL_TEXTURE13);
        glBindTexture(GL_TEXTURE_2D, particle_feather.depth);
        bind_lookup(particle_feather.outdoor);
        use_unit(GL_TEXTURE15);
        glBindTexture(GL_TEXTURE_2D, particle_feather.diffuse);
        use_unit(GL_TEXTURE0);
        glUniform4f(program->feather, particle_feather.scale, particle_feather.outdoor_scale,
            particle_feather.outdoor != 0, 0);
        if (particle_feather.matrix)
            Web_SetMatrix(&program->outdoor_matrix, particle_feather.matrix);
        Web_SetMatrix(&program->view, gl2.modelview);
        if (particle_feather.fogged)
            Web_SetVec4(&program->fog, world_material.fog);
        else
            Web_SetVec4(&program->fog, (const float[4]){0});
        Web_SetVec3(&program->fog_color, world_material.fog_color);
    } else if (pixel_program >= PROGRAM_CASTER) {
        if (shadow_matrix)
            Web_SetMatrix(&program->shadow_matrix, shadow_matrix);
        if (pixel_program == PROGRAM_RECEIVER)
            Web_SetFloat(&program->shadow_fade, material_constants[45][3]);
        if (pixel_program != PROGRAM_CASTER)
            bind_lookup(shadow_texture);
    } else if (pixel_program == PROGRAM_FLOAT_Z) {
        Web_SetInt(&program->depth_mode, depth_mode);
        Web_SetFloat(&program->depth_scroll, depth_scroll);
    } else if (pixel_program) {
        if (pixel_program == PROGRAM_GLOW_SETUP) {
            glUniform4fv(program->glow_params, 1, material_constants[32]);
            glUniform2fv(program->sample_step, 1, material_constants[43]+2);
        } else {
            glUniform4fv(program->glow_params, 1, material_constants[33]);
            if (pixel_program == PROGRAM_GLOW_SKY)
                glUniform4fv(program->near_plane, 3, material_constants[15]);
        }
    } else if (gaussian_count) {
        glUniform1i(program->tap_count, gaussian_count);
        glUniform4fv(program->taps, gaussian_count, gaussian_taps);
    } else if (!sky) {
        const unsigned *maps = world_material.maps;
        int lit = use_tex1 || model_probe.active;
        GLuint mask = lit ? shadow_texture : 0;
        bind_lookup(mask);
        Web_SetInt(&program->receive_shadows, mask != 0);
        int model_detail = detail_pass && model_probe.active && model_probe.ambient[3] < 0.0f;
        Web_SetInt3(&program->maps, lit && maps[0], lit && maps[1] && maps[7], maps[2] && (use_tex1 || model_detail));
        Web_SetInt(&program->alpha_source, vertex_alpha_pass ? 2 : texture_alpha_pass ? 3 : !!opaque_lighting_pass);
        Web_SetInt(&program->multiply, multiply_pass);
        Web_SetInt(&program->directional, directional);
        Web_SetMatrix(&program->view, gl2.modelview);
        Web_SetVec4(&program->fog, world_material.fog);
        Web_SetVec3(&program->fog_color, world_material.fog_color);
        Web_SetInt(&program->tangent_frame, tangent_frame);
        Web_SetInt(&program->probe, model_probe.active);
        int volume_probe = model_probe.active && model_probe.lighting.volume;
        Web_SetInt(&program->volume_probe, volume_probe);
        Web_SetInt(&program->cached_probe, volume_probe && model_probe.lighting.vertex_base);
        if (volume_probe) {
            use_unit(GL_TEXTURE12);
            glBindTexture(GL_TEXTURE_3D, model_probe.lighting.volume);
            use_unit(GL_TEXTURE0);
            Web_SetVec3(&program->volume_base, model_probe.lighting.base);
            Web_SetVec3(&program->volume_scale, model_probe.lighting.scale);
        }
        int cube_probe = model_probe.active && model_probe.lighting.weight_cubes[0] && model_probe.lighting.weight_cubes[1];
        Web_SetInt(&program->cube_probe, cube_probe);
        if (cube_probe) {
            for (int i = 0; i < 2; ++i) {
                use_unit(GL_TEXTURE10 + i);
                glBindTexture(GL_TEXTURE_CUBE_MAP, model_probe.lighting.weight_cubes[i]);
            }
            use_unit(GL_TEXTURE0);
        }
        if (model_probe.active || tangent_frame)
            Web_SetMatrix(&program->probe_matrix, vertex_frame.matrix);
        if (model_probe.active) {
            Web_SetVec4(&program->ambient_probe, model_probe.ambient);
            if (!volume_probe) {
                glUniform4fv(program->probe_colors, 6, model_probe.colors);
                Web_SetFloat(&program->probe_visibility, model_probe.visibility);
            }
        }
        if (model_probe.active || use_tex1) {
            Web_SetVec3(&program->sun, world_material.sun);
            Web_SetVec4(&program->sun_color, world_material.color);
        }
        if (lit) {
            for (int i = 0; i < 8; ++i) {
                if (gl2.bound_material_textures[i] == maps[i])
                    continue;
                use_unit(GL_TEXTURE2 + i);
                glBindTexture(GL_TEXTURE_2D, maps[i]);
                gl2.bound_material_textures[i] = maps[i];
            }
            use_unit(GL_TEXTURE0);
            Web_SetVec2(&program->detail_scale, world_material.scale);
        }
    }
    Web_SetVec3(&program->view_origin, gl2.view_origin);
    Web_SetVec2(&program->stage_scale, (const float[2]){gl2.rgb_scale[0], gl2.rgb_scale[1]});
    Web_SetInt(&program->tex0, use_tex0);
    Web_SetInt(&program->tex1, use_tex1);
    Web_SetInt(&program->alpha_test, gl2.alpha_test && !coverage);
    Web_SetInt(&program->alpha_func, gl2.alpha_func);
    Web_SetFloat(&program->alpha_ref, gl2.alpha_ref);
}

static void bind_compat_arrays(const void *verts, int vert_count, int use_tex0, int use_tex1, int tangent_frame)
{
    bind_compat_program(use_tex0, use_tex1, tangent_frame);

    bind_layout(gl2.vao[tangent_frame ? 2 : model_probe.active]);
    glBindBuffer(GL_ARRAY_BUFFER, gl2.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vert_count * (tangent_frame ? sizeof(WebGL2TangentVertex) : sizeof(WebGL2Vertex))), verts, GL_STREAM_DRAW);
}

/* R_CreateWorldVertexBuffer produces two immutable layouts. Keep the
 * lighting frame in map order, but expand RGBA with the exact same float
 * division as read_component. Normalized GPU bytes can round differently. */
typedef struct {
    float xyz[3], color[4], uv[2], lightmap[2];
    float normal[3], binormal[3], tangent[3];
} WorldVertex;

/* World draws revisit the same base vertices across materials and frames.
 * Each layout points into the same map VBO and the live index buffer. */
enum { WORLD_LAYOUT_SETS = 16, WORLD_LAYOUT_WAYS = 8 };
typedef struct {
    GLuint vao;
    unsigned base;
} WorldLayout;

typedef struct {
    WorldLayout layouts[WORLD_LAYOUT_WAYS];
    unsigned next;
} WorldLayoutSet;

static struct {
    const unsigned char *data;
    unsigned count, stride;
    GLuint vbo;
    WorldLayoutSet sets[WORLD_LAYOUT_SETS];
} world_buffer;

/* The renderer makes one cloud of 1024 flakes and never changes it. Keep it with the graphics card. */
static struct {
    const void *vertices, *indices;
    int count;
    GLuint vao, buffers[2];
} cloud_buffer;

static void forget_cloud(void)
{
    delete_layout(cloud_buffer.vao);
    if (cloud_buffer.buffers[0]) glDeleteBuffers(2, cloud_buffer.buffers);
    memset(&cloud_buffer, 0, sizeof(cloud_buffer));
}

static int draw_cloud(GLenum mode, int count, GLenum type, const void *indices)
{
    const WebGL2ClientArray *position = &gl2.vertex_array, *corner = &gl2.texcoord_array[0];
    if (mode != GL_TRIANGLES || type != GL_UNSIGNED_SHORT || position->type != GL_FLOAT || position->size != 3 ||
        !corner->enabled || corner->type != GL_FLOAT || corner->stride != position->stride ||
        corner->pointer != position->pointer + 3 * sizeof(float))
        return 0;
    if (cloud_buffer.vertices != position->pointer || cloud_buffer.indices != indices || cloud_buffer.count != count) {
        const uint16_t *index = indices;
        unsigned last = 0;
        for (int i = 0; i < count; ++i)
            if (index[i] > last) last = index[i];
        forget_cloud();
        glGenVertexArrays(1, &cloud_buffer.vao);
        glGenBuffers(2, cloud_buffer.buffers);
        bind_layout(cloud_buffer.vao);
        glBindBuffer(GL_ARRAY_BUFFER, cloud_buffer.buffers[0]);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(last + 1) * position->stride, position->pointer, GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, cloud_buffer.buffers[1]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, count * sizeof(uint16_t), indices, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, position->stride, NULL);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, position->stride, (void *)(3 * sizeof(float)));
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(2);
        cloud_buffer.vertices = position->pointer;
        cloud_buffer.indices = indices;
        cloud_buffer.count = count;
    }
    bind_compat_program(1, 0, 0);
    bind_layout(cloud_buffer.vao);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, 0);
    return 1;
}

/* The engine keeps the vertices of the models that stand in a map in one cache, moved to their places, and writes a
 * model there once. They stay on the card as fill_usual_vertices would hand them over, so the picture is the same to
 * the last bit; only the parts that were written since are filled again. The indices of a draw count from the start
 * of the cache, so one buffer and a layout for each set of values that the draw names is all it takes. */
enum { MODEL_VERTICES = 65536, MODEL_BLOCK = 32, MODEL_BLOCKS = MODEL_VERTICES / MODEL_BLOCK };
enum { MODEL_HAS_ATLAS = 1, MODEL_HAS_NORMALS = 2, MODEL_HAS_FRAME = 4 };
typedef struct {
    float xyz[3], color[4], uv[2], atlas[2];
    float normal[3], tangent[3], binormal[3];
} ModelVertex;

static struct {
    const unsigned char *data;
    unsigned stride, first, last; /* The blocks that may be stale. */
    int bgra, full;
    GLuint vbo, vao[8];
    unsigned char stale[MODEL_BLOCKS];
} model_buffer;

static void forget_models(void)
{
    for (int i = 0; i < 8; ++i)
        if (model_buffer.vao[i]) delete_layout(model_buffer.vao[i]);
    if (model_buffer.vbo) glDeleteBuffers(1, &model_buffer.vbo);
    memset(&model_buffer, 0, sizeof(model_buffer));
}

void Host_WriteModelVertices(const void *data, unsigned stride, unsigned offset, unsigned bytes)
{
    if (!data || !bytes) return;
    if (model_buffer.data != data || model_buffer.stride != stride) {
        forget_models();
        model_buffer.data = data;
        model_buffer.stride = stride;
        model_buffer.first = MODEL_BLOCKS;
        model_buffer.bgra = -1;
    }
    unsigned first = offset / stride / MODEL_BLOCK, last = (offset + bytes - 1) / stride;
    /* WebGL reads the highest index as the end of a strip. */
    if (last >= MODEL_VERTICES - 1) model_buffer.full = 1;
    last /= MODEL_BLOCK;
    if (last >= MODEL_BLOCKS) last = MODEL_BLOCKS - 1;
    if (first > last) return;
    memset(model_buffer.stale + first, 1, last - first + 1);
    if (first < model_buffer.first) model_buffer.first = first;
    if (last > model_buffer.last) model_buffer.last = last;
}

static void fill_model_vertices(ModelVertex *out, unsigned first, unsigned count)
{
    const int frame = model_buffer.stride == 0x40, red = model_buffer.bgra ? 2 : 0;
    const unsigned char *from = model_buffer.data + first * model_buffer.stride;
    for (unsigned i = 0; i < count; ++i, from += model_buffer.stride, ++out) {
        const unsigned char *color = from + (frame ? 0x18 : 0x0c);
        memset(out, 0, sizeof(*out));
        memcpy(out->xyz, from, sizeof(out->xyz));
        out->color[0] = color[red] / 255.0f;
        out->color[1] = color[1] / 255.0f;
        out->color[2] = color[2 - red] / 255.0f;
        out->color[3] = color[3] / 255.0f;
        memcpy(out->uv, color + 4, sizeof(out->uv));
        if (!frame) continue;
        unsigned short center[2];
        memcpy(center, from + 0x24, sizeof(center));
        out->atlas[0] = center[0];
        out->atlas[1] = center[1];
        memcpy(out->normal, from + 0x0c, sizeof(out->normal));
        memcpy(out->binormal, from + 0x28, sizeof(out->binormal));
        memcpy(out->tangent, from + 0x34, sizeof(out->tangent));
    }
}

/* The array buffer is bound. Neighbours go over in one piece. */
static void send_stale_models(void)
{
    enum { most = 32 };
    static ModelVertex batch[most * MODEL_BLOCK];
    for (unsigned block = model_buffer.first; block <= model_buffer.last && block < MODEL_BLOCKS; ) {
        unsigned count = 0;
        while (count < most && block + count < MODEL_BLOCKS && model_buffer.stale[block + count])
            model_buffer.stale[block + count++] = 0;
        if (!count) {
            ++block;
            continue;
        }
        fill_model_vertices(batch, block * MODEL_BLOCK, count * MODEL_BLOCK);
        glBufferSubData(GL_ARRAY_BUFFER, block * MODEL_BLOCK * sizeof(ModelVertex),
                        count * MODEL_BLOCK * sizeof(ModelVertex), batch);
        block += count;
    }
    model_buffer.first = MODEL_BLOCKS;
    model_buffer.last = 0;
}

static int model_attribute(const WebGL2ClientArray *array, int size, GLenum type, unsigned offset)
{
    return array->enabled && array->size == size && array->type == type &&
           array->stride == (int)model_buffer.stride && array->pointer == model_buffer.data + offset;
}

static int draw_kept_models(const uint16_t *indices, int count, int use_tex0, int use_tex1, int tangent_frame)
{
    const unsigned char *data = model_buffer.data;
    if (!data || gl2.vertex_array.pointer != data) return 0;
    const int frame = model_buffer.stride == 0x40;
    const unsigned color = frame ? 0x18 : 0x0c;
    if (!model_attribute(&gl2.vertex_array, 3, GL_FLOAT, 0) ||
        !model_attribute(&gl2.color_array, 4, GL_UNSIGNED_BYTE, color) || !gl2.color_array.normalized ||
        !model_attribute(&gl2.texcoord_array[0], 2, GL_FLOAT, color + 4)) return 0;
    if (model_buffer.bgra < 0) model_buffer.bgra = gl2.color_array.bgra;
    if (model_buffer.bgra != gl2.color_array.bgra) return 0;

    int parts = 0;
    if (model_probe.active && model_probe.lighting.vertex_base) {
        if (!frame || (const unsigned char *)model_probe.lighting.vertex_base != data + 0x24 ||
            vertex_frame.stride != 0x40) return 0;
        parts |= MODEL_HAS_ATLAS;
    } else if (gl2.texcoord_array[1].enabled && gl2.texcoord_array[1].pointer) {
        return 0;
    }
    if (model_probe.active || tangent_frame) {
        if (!frame || vertex_frame.normals != data + 0x0c || vertex_frame.stride != 0x40) return 0;
        parts |= MODEL_HAS_NORMALS;
    }
    if (tangent_frame) {
        if (vertex_frame.binormals != data + 0x28 || vertex_frame.tangents != data + 0x34) return 0;
        parts |= MODEL_HAS_FRAME;
    }
    if (model_buffer.full)
        for (int i = 0; i < count; ++i)
            if (indices[i] == UINT16_MAX) return 0;

    bind_compat_program(use_tex0, use_tex1, tangent_frame);
    if (!model_buffer.vbo) {
        glGenBuffers(1, &model_buffer.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, model_buffer.vbo);
        glBufferData(GL_ARRAY_BUFFER, MODEL_VERTICES * sizeof(ModelVertex), NULL, GL_STATIC_DRAW);
    } else {
        glBindBuffer(GL_ARRAY_BUFFER, model_buffer.vbo);
    }
    if (model_buffer.first <= model_buffer.last) send_stale_models();
    if (model_buffer.vao[parts]) {
        bind_layout(model_buffer.vao[parts]);
    } else {
        static const struct { int size; unsigned offset; int part; } attributes[] = {
            {3, offsetof(ModelVertex, xyz), 0}, {4, offsetof(ModelVertex, color), 0},
            {2, offsetof(ModelVertex, uv), 0}, {2, offsetof(ModelVertex, atlas), MODEL_HAS_ATLAS},
            {3, offsetof(ModelVertex, normal), MODEL_HAS_NORMALS},
            {3, offsetof(ModelVertex, tangent), MODEL_HAS_FRAME}, {3, offsetof(ModelVertex, binormal), MODEL_HAS_FRAME},
        };
        glGenVertexArrays(1, &model_buffer.vao[parts]);
        bind_layout(model_buffer.vao[parts]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl2.ibo);
        for (int i = 0; i < 7; ++i) {
            if (attributes[i].part && !(attributes[i].part & parts)) continue;
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, attributes[i].size, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                                  (void *)(uintptr_t)attributes[i].offset);
        }
    }
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, count * sizeof(uint16_t), indices, GL_STREAM_DRAW);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, 0);
    return 1;
}

void Host_ForgetVertexBuffer(const void *data)
{
    if (data && data == model_buffer.data) forget_models();
    if (data && data == cloud_buffer.vertices) forget_cloud();
    if (!data || data != world_buffer.data) return;
    for (unsigned i = 0; i < WORLD_LAYOUT_SETS; ++i) {
        for (unsigned j = 0; j < WORLD_LAYOUT_WAYS; ++j) {
            GLuint vao = world_buffer.sets[i].layouts[j].vao;
            delete_layout(vao);
        }
    }
    if (world_buffer.vbo) glDeleteBuffers(1, &world_buffer.vbo);
    memset(&world_buffer, 0, sizeof(world_buffer));
}

void Host_SetWorldVertices(const void *data, int count, int bytes)
{
    Host_ForgetVertexBuffer(world_buffer.data);
    if (!data || count <= 0 || bytes <= 0 || bytes % count) return;
    unsigned stride = bytes / count;
    if (stride != 32 && stride != 68) return;
    world_buffer.data = data;
    world_buffer.stride = stride;
    world_buffer.count = count;
}

static int upload_world_vertices(void)
{
    /* Bound temporary memory even for large maps. */
    enum { capacity = 1024 };
    static unsigned char batch[capacity * sizeof(WorldVertex)];
    int full = world_buffer.stride == 68;
    unsigned stride = full ? sizeof(WorldVertex) : offsetof(WorldVertex, normal);
    if (world_buffer.count > INT32_MAX / stride) return 0;
    GLint bytes = world_buffer.count * stride, allocated = 0;
    glGenBuffers(1, &world_buffer.vbo);
    if (!world_buffer.vbo) return 0;
    glBindBuffer(GL_ARRAY_BUFFER, world_buffer.vbo);
    glBufferData(GL_ARRAY_BUFFER, bytes, NULL, GL_STATIC_DRAW);
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &allocated);
    if (allocated != bytes) return 0;
    for (unsigned first = 0; first < world_buffer.count; ) {
        unsigned n = world_buffer.count - first;
        if (n > capacity) n = capacity;
        for (unsigned i = 0; i < n; ++i) {
            const unsigned char *src = world_buffer.data + (first + i) * world_buffer.stride;
            const unsigned char *color = src + (full ? 24 : 12);
            WorldVertex v;
            memcpy(v.xyz, src, sizeof(v.xyz));
            for (int c = 0; c < 4; ++c) v.color[c] = color[c] / 255.0f;
            memcpy(v.uv, color + 4, sizeof(v.uv));
            memcpy(v.lightmap, color + 12, sizeof(v.lightmap));
            if (full) {
                memcpy(v.normal, src + 12, sizeof(v.normal));
                memcpy(v.binormal, src + 44, sizeof(v.binormal));
                memcpy(v.tangent, src + 56, sizeof(v.tangent));
            }
            memcpy(batch + i * stride, &v, stride);
        }
        glBufferSubData(GL_ARRAY_BUFFER, first * stride, n * stride, batch);
        first += n;
    }
    return 1;
}

static int world_attribute(const WebGL2ClientArray *array, int size, GLenum type, const unsigned char *p)
{
    return array->enabled && array->size == size && array->type == type &&
           array->stride == (int)world_buffer.stride && array->pointer == p;
}

static int bind_world_vertices(unsigned max_index, int use_tex0, int use_tex1, int tangent_frame)
{
    if (!world_buffer.data || model_probe.active || max_index == UINT16_MAX) return 0;
    const unsigned char *p = gl2.vertex_array.pointer;
    uintptr_t offset = (uintptr_t)p - (uintptr_t)world_buffer.data;
    unsigned src_stride = world_buffer.stride;
    if (offset >= world_buffer.count * src_stride || offset % src_stride) return 0;
    unsigned base = offset / src_stride;
    if (max_index >= world_buffer.count - base) return 0;
    int full = src_stride == 68;
    const unsigned char *color = p + (full ? 24 : 12);
    if (!world_attribute(&gl2.vertex_array, 3, GL_FLOAT, p) ||
        !world_attribute(&gl2.color_array, 4, GL_UNSIGNED_BYTE, color) || gl2.color_array.bgra ||
        !world_attribute(&gl2.texcoord_array[0], 2, GL_FLOAT, color + 4) ||
        !world_attribute(&gl2.texcoord_array[1], 2, GL_FLOAT, color + 12))
        return 0;
    if (pixel_program == PROGRAM_DEBUG_NORMALS && !tangent_frame) return 0;
    if (tangent_frame && (!full || vertex_frame.stride != src_stride ||
        vertex_frame.normals != p + 12 || vertex_frame.tangents != p + 56 ||
        vertex_frame.binormals != p + 44)) return 0;

    bind_compat_program(use_tex0, use_tex1, tangent_frame);
    if (!world_buffer.vbo && !upload_world_vertices()) {
        Host_ForgetVertexBuffer(world_buffer.data);
        return 0;
    }
    /* Mix high and low bits so regularly spaced bases use different sets. */
    WorldLayoutSet *set = &world_buffer.sets[(base ^ (base >> 8)) % WORLD_LAYOUT_SETS];
    glBindBuffer(GL_ARRAY_BUFFER, world_buffer.vbo);
    for (unsigned i = 0; i < WORLD_LAYOUT_WAYS; ++i) {
        WorldLayout *layout = &set->layouts[i];
        if (layout->vao && layout->base == base) {
            bind_layout(layout->vao);
            return 1;
        }
    }

    WorldLayout *layout = &set->layouts[set->next];
    if (!layout->vao) {
        glGenVertexArrays(1, &layout->vao);
        if (!layout->vao) return 0;
        bind_layout(layout->vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gl2.ibo);
        for (int i = 0; i < (full ? 7 : 4); ++i) glEnableVertexAttribArray(i);
    } else {
        bind_layout(layout->vao);
    }
    set->next = (set->next + 1) % WORLD_LAYOUT_WAYS;
    layout->base = base;

    static const unsigned offsets[] = {
        offsetof(WorldVertex, xyz), offsetof(WorldVertex, color),
        offsetof(WorldVertex, uv), offsetof(WorldVertex, lightmap),
        offsetof(WorldVertex, normal), offsetof(WorldVertex, tangent), offsetof(WorldVertex, binormal)
    };
    static const int sizes[] = {3, 4, 2, 2, 3, 3, 3};
    unsigned stride = full ? sizeof(WorldVertex) : offsetof(WorldVertex, normal);
    for (int i = 0; i < (full ? 7 : 4); ++i)
        glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, stride,
                              (void *)(uintptr_t)(base * stride + offsets[i]));
    return 1;
}

static int component_size(GLenum type)
{
    switch (type) {
    case GL_BYTE:
    case GL_UNSIGNED_BYTE:
        return 1;
    case GL_SHORT:
    case GL_UNSIGNED_SHORT:
        return 2;
    case GL_INT:
    case GL_UNSIGNED_INT:
    case GL_FLOAT:
        return 4;
    default:
        return 4;
    }
}

static float read_component(const unsigned char *src, GLenum type, int normalized)
{
    switch (type) {
    case GL_BYTE:
        return normalized ? (*(const int8_t *)src / 127.0f) : (float)*(const int8_t *)src;
    case GL_UNSIGNED_BYTE:
        return normalized ? (*(const uint8_t *)src / 255.0f) : (float)*(const uint8_t *)src;
    case GL_SHORT:
        return normalized ? (*(const int16_t *)src / 32767.0f) : (float)*(const int16_t *)src;
    case GL_UNSIGNED_SHORT:
        return normalized ? (*(const uint16_t *)src / 65535.0f) : (float)*(const uint16_t *)src;
    case GL_INT:
        return (float)*(const int32_t *)src;
    case GL_UNSIGNED_INT:
        return (float)*(const uint32_t *)src;
    case GL_FLOAT:
    default:
        return *(const float *)src;
    }
}

static void array_set(WebGL2ClientArray *array, int size, GLenum type, int stride, const void *pointer, int normalized)
{
    array->bgra = size == GL_BGRA;
    array->size = array->bgra ? 4 : size;
    array->type = type;
    array->stride = stride ? stride : array->size * component_size(type);
    array->pointer = (const unsigned char *)pointer;
    array->normalized = normalized;
}

static void fill_vertex_from_arrays(WebGL2Vertex *dst, unsigned int index)
{
    int i;

    if (vertex_frame.normals)
        memcpy(dst->normal, vertex_frame.normals + index * vertex_frame.stride, sizeof(dst->normal));
    dst->xyzw[0] = 0.0f;
    dst->xyzw[1] = 0.0f;
    dst->xyzw[2] = 0.0f;
    /* Shorter arrays encode points. A four-component direction such as the
       sun sprite has W = 0 and must ignore camera translation. */
    dst->xyzw[3] = 1.0f;
    dst->color[0] = gl2.color[0];
    dst->color[1] = gl2.color[1];
    dst->color[2] = gl2.color[2];
    dst->color[3] = gl2.color[3];
    dst->tex0[0] = 0.0f;
    dst->tex0[1] = 0.0f;
    dst->tex1[0] = 0.0f;
    dst->tex1[1] = 0.0f;

    if (gl2.vertex_array.enabled && gl2.vertex_array.pointer) {
        const unsigned char *base = gl2.vertex_array.pointer + index * gl2.vertex_array.stride;
        int comps = gl2.vertex_array.size < 4 ? gl2.vertex_array.size : 4;
        for (i = 0; i < comps; i++)
            dst->xyzw[i] = read_component(base + i * component_size(gl2.vertex_array.type), gl2.vertex_array.type, 0);
    }

    if (gl2.color_array.enabled && gl2.color_array.pointer) {
        const unsigned char *base = gl2.color_array.pointer + index * gl2.color_array.stride;
        float c[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        int comps = gl2.color_array.size < 4 ? gl2.color_array.size : 4;
        for (i = 0; i < comps; i++)
            c[i] = read_component(base + i * component_size(gl2.color_array.type), gl2.color_array.type, gl2.color_array.normalized);
        if (gl2.color_array.bgra) {
            dst->color[0] = c[2];
            dst->color[1] = c[1];
            dst->color[2] = c[0];
            dst->color[3] = c[3];
        } else {
            memcpy(dst->color, c, sizeof(c));
        }
    }

    for (i = 0; i < 2; i++) {
        if (gl2.texcoord_array[i].enabled && gl2.texcoord_array[i].pointer) {
            const unsigned char *base = gl2.texcoord_array[i].pointer + index * gl2.texcoord_array[i].stride;
            float *tex = i == 0 ? dst->tex0 : dst->tex1;
            tex[0] = read_component(base, gl2.texcoord_array[i].type, 0);
            if (gl2.texcoord_array[i].size > 1)
                tex[1] = read_component(base + component_size(gl2.texcoord_array[i].type), gl2.texcoord_array[i].type, 0);
        }
    }
    /* Cached DX9 models use the second coordinate pair for their packed atlas center. */
    if (model_probe.active && model_probe.lighting.vertex_base) {
        const unsigned char *base = (const unsigned char *)model_probe.lighting.vertex_base;
        unsigned short coords[2];
        memcpy(coords, base + index * vertex_frame.stride, sizeof(coords));
        dst->tex1[0] = coords[0];
        dst->tex1[1] = coords[1];
    }
}

/* Nearly every draw has positions and texture coordinates as floats and colors as four bytes. Look
 * the arrays up once and copy; the general way above asks for the type of every number. The bytes
 * that go out are the same. Returns 0 for any other layout. */
static int fill_usual_vertices(void *buffer, unsigned first, size_t count, int tangent_frame,
                               const uint16_t *source)
{
    static float shares[256];
    const WebGL2ClientArray position = gl2.vertex_array;
    WebGL2ClientArray color = gl2.color_array, coords[2] = {gl2.texcoord_array[0], gl2.texcoord_array[1]};
    if (!position.enabled || !position.pointer || position.type != GL_FLOAT ||
        (position.size != 3 && position.size != 4)) return 0;
    if (!color.enabled) color.pointer = NULL;
    if (color.pointer && (color.type != GL_UNSIGNED_BYTE || !color.normalized || color.size != 4)) return 0;
    for (int i = 0; i < 2; ++i) {
        if (!coords[i].enabled) coords[i].pointer = NULL;
        if (coords[i].pointer && (coords[i].type != GL_FLOAT || coords[i].size < 2)) return 0;
    }
    if (!shares[255])
        for (int i = 0; i < 256; ++i) shares[i] = i / 255.0f;

    const unsigned char *normals = vertex_frame.normals, *tangents = vertex_frame.tangents;
    const unsigned char *binormals = vertex_frame.binormals;
    const unsigned char *atlas = model_probe.active ? (const unsigned char *)model_probe.lighting.vertex_base : NULL;
    const size_t frame_stride = vertex_frame.stride;
    const int red = color.bgra ? 2 : 0;
    float plain[4];
    memcpy(plain, gl2.color, sizeof(plain));
    unsigned char *out = buffer;
    for (size_t i = 0; i < count; ++i) {
        const size_t index = source ? source[i] : first + i;
        const unsigned char *from = position.pointer + index * position.stride;
        WebGL2Vertex *vertex = (WebGL2Vertex *)out;
        memcpy(vertex->xyzw, from, 3 * sizeof(float));
        vertex->xyzw[3] = 1.0f;
        if (position.size == 4) memcpy(&vertex->xyzw[3], from + 3 * sizeof(float), sizeof(float));
        if (normals) memcpy(vertex->normal, normals + index * frame_stride, sizeof(vertex->normal));
        if (color.pointer) {
            from = color.pointer + index * color.stride;
            vertex->color[0] = shares[from[red]];
            vertex->color[1] = shares[from[1]];
            vertex->color[2] = shares[from[2 - red]];
            vertex->color[3] = shares[from[3]];
        } else {
            memcpy(vertex->color, plain, sizeof(plain));
        }
        if (coords[0].pointer)
            memcpy(vertex->tex0, coords[0].pointer + index * coords[0].stride, sizeof(vertex->tex0));
        else
            vertex->tex0[0] = vertex->tex0[1] = 0.0f;
        if (atlas) {
            unsigned short center[2];
            memcpy(center, atlas + index * frame_stride, sizeof(center));
            vertex->tex1[0] = center[0];
            vertex->tex1[1] = center[1];
        } else if (coords[1].pointer) {
            memcpy(vertex->tex1, coords[1].pointer + index * coords[1].stride, sizeof(vertex->tex1));
        } else {
            vertex->tex1[0] = vertex->tex1[1] = 0.0f;
        }
        if (tangent_frame) {
            WebGL2TangentVertex *framed = (WebGL2TangentVertex *)out;
            memcpy(framed->tangent, tangents + index * frame_stride, sizeof(framed->tangent));
            memcpy(framed->binormal, binormals + index * frame_stride, sizeof(framed->binormal));
            out += sizeof(*framed);
        } else {
            out += sizeof(*vertex);
        }
    }
    return 1;
}

static void fill_draw_vertices(void *buffer, unsigned first, size_t count, int tangent_frame,
                               const uint16_t *source)
{
    if (fill_usual_vertices(buffer, first, count, tangent_frame, source)) return;
    if (tangent_frame) {
        WebGL2TangentVertex *vertices = buffer;
        for (size_t i = 0; i < count; ++i) {
            unsigned index = source ? source[i] : first + i;
            size_t offset = index * vertex_frame.stride;
            fill_vertex_from_arrays(&vertices[i].vertex, index);
            memcpy(vertices[i].tangent, vertex_frame.tangents + offset, sizeof(vertices[i].tangent));
            memcpy(vertices[i].binormal, vertex_frame.binormals + offset, sizeof(vertices[i].binormal));
        }
    } else {
        WebGL2Vertex *vertices = buffer;
        for (size_t i = 0; i < count; ++i)
            fill_vertex_from_arrays(&vertices[i], source ? source[i] : first + i);
    }
}

static unsigned int read_index_value(const void *indices, GLenum type, int i)
{
    const unsigned char *p = (const unsigned char *)indices;

    switch (type) {
    case GL_UNSIGNED_BYTE:
        return p[i];
    case GL_UNSIGNED_INT:
        return ((const uint32_t *)indices)[i];
    case GL_UNSIGNED_SHORT:
    default:
        return ((const uint16_t *)indices)[i];
    }
}

static int index_type_size(GLenum type)
{
    switch (type) {
    case GL_UNSIGNED_BYTE:
        return 1;
    case GL_UNSIGNED_INT:
        return 4;
    case GL_UNSIGNED_SHORT:
    default:
        return 2;
    }
}

static uint32_t source_index_value(const void *indices, GLenum type, int i, int first)
{
    if (!indices)
        return (uint32_t)(first + i);
    return read_index_value(indices, type, i);
}

static uint32_t *build_legacy_triangle_indices(GLenum mode, int first, int count, GLenum type, const void *indices, int *out_count)
{
    uint32_t *out;
    int i;
    int n;

    *out_count = 0;
    if (mode == GL_QUADS) {
        int quad_count = count / 4;
        if (quad_count <= 0)
            return NULL;

        out = (uint32_t *)malloc((size_t)quad_count * 6 * sizeof(uint32_t));
        if (!out)
            return NULL;

        for (i = 0; i < quad_count; i++) {
            uint32_t a = source_index_value(indices, type, i * 4 + 0, first);
            uint32_t b = source_index_value(indices, type, i * 4 + 1, first);
            uint32_t c = source_index_value(indices, type, i * 4 + 2, first);
            uint32_t d = source_index_value(indices, type, i * 4 + 3, first);
            int o = i * 6;
            out[o + 0] = a;
            out[o + 1] = b;
            out[o + 2] = c;
            out[o + 3] = a;
            out[o + 4] = c;
            out[o + 5] = d;
        }
        *out_count = quad_count * 6;
        return out;
    }

    if (mode == GL_QUAD_STRIP) {
        int quad_count = (count - 2) / 2;
        if (quad_count <= 0)
            return NULL;

        out = (uint32_t *)malloc((size_t)quad_count * 6 * sizeof(uint32_t));
        if (!out)
            return NULL;

        for (i = 0; i < quad_count; i++) {
            uint32_t a = source_index_value(indices, type, i * 2 + 0, first);
            uint32_t b = source_index_value(indices, type, i * 2 + 1, first);
            uint32_t c = source_index_value(indices, type, i * 2 + 2, first);
            uint32_t d = source_index_value(indices, type, i * 2 + 3, first);
            int o = i * 6;
            out[o + 0] = a;
            out[o + 1] = b;
            out[o + 2] = c;
            out[o + 3] = b;
            out[o + 4] = d;
            out[o + 5] = c;
        }
        *out_count = quad_count * 6;
        return out;
    }

    if (mode == GL_POLYGON) {
        if (count <= 0)
            return NULL;
        out = (uint32_t *)malloc((size_t)count * sizeof(uint32_t));
        if (!out)
            return NULL;
        for (n = 0; n < count; n++)
            out[n] = source_index_value(indices, type, n, first);
        *out_count = count;
        return out;
    }

    return NULL;
}

static GLenum webgl_draw_mode(GLenum mode)
{
    if (mode == GL_QUADS || mode == GL_QUAD_STRIP)
        return GL_TRIANGLES;
    if (mode == GL_POLYGON)
        return GL_TRIANGLE_FAN;
    return mode;
}

/* How many vertices the next draw may name, from the draw call itself. */
static unsigned named_vertices;

void webgl2_set_vertex_count(unsigned count)
{
    named_vertices = count;
}

WEBGL2_WEAK void webgl2_glDrawElements(unsigned int mode, int count, unsigned int type, const void *indices)
{
    static void *verts;
    static size_t capacity;
    static uint16_t *rebased_indices;
    static size_t index_capacity;
    static WebVertexRemap remap;
    const uint16_t *source_vertices = NULL;
    unsigned packed_count = 0;
    unsigned int min_index = 0;
    uint32_t *legacy_indices;
    unsigned int max_index = 0;
    int i;
    int legacy_count = 0;
    int use_tex0;
    int use_tex1;

    unsigned named = named_vertices;
    named_vertices = 0;
    gl2_init_state();
    if (!gl2.vertex_array.enabled || !gl2.vertex_array.pointer || !indices || count <= 0) {
        bind_layout(0);
        glDrawElements(webgl_draw_mode(mode), count, type, indices);
        return;
    }

    if (pixel_program == PROGRAM_PARTICLE_CLOUD && draw_cloud(mode, count, type, indices)) return;
    use_tex0 = gl2.texture_2d_enabled[0] && gl2.texcoord_array[0].enabled;
    use_tex1 = gl2.texture_2d_enabled[1] && gl2.texcoord_array[1].enabled;
    int tangent_frame = tangent_frame_enabled();
    if (type == GL_UNSIGNED_SHORT && mode == GL_TRIANGLES) {
        const uint16_t *source = indices;
        if (draw_kept_models(source, count, use_tex0, use_tex1, tangent_frame)) return;
        /* The world lies on the card, so its indices need no reading here: the count says whether the
         * draw stays inside it, and WebGL itself checks each index. */
        if (named && named <= UINT16_MAX && bind_world_vertices(named - 1, use_tex0, use_tex1, tangent_frame)) {
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, count * sizeof(uint16_t), indices, GL_STREAM_DRAW);
            glDrawElements(mode, count, type, 0);
            return;
        }
        min_index = UINT16_MAX;
        for (i = 0; i < count; ++i) {
            if (source[i] < min_index) min_index = source[i];
            if (source[i] > max_index) max_index = source[i];
        }
        if (bind_world_vertices(max_index, use_tex0, use_tex1, tangent_frame)) {
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, count * sizeof(uint16_t), indices, GL_STREAM_DRAW);
            glDrawElements(mode, count, type, 0);
            return;
        }
        /* A world batch can reference a few clusters far apart in the
         * same vertex buffer. Pack only if even the worst case is smaller
         * than the span. Leave a possible fixed restart index unchanged. */
        unsigned span = max_index - min_index + 1;
        int sparse = span > (unsigned)count && span <= UINT16_MAX;
        if ((min_index || sparse) && (size_t)count > index_capacity) {
            uint16_t *storage = realloc(rebased_indices, (size_t)count * sizeof(*storage));
            if (storage) {
                rebased_indices = storage;
                index_capacity = count;
            } else {
                min_index = 0;
                sparse = 0;
            }
        }
        if (sparse) {
            packed_count = Web_PackIndices(&remap, source, count, rebased_indices);
            source_vertices = remap.source;
            indices = rebased_indices;
        } else if (min_index) {
            for (i = 0; i < count; ++i)
                rebased_indices[i] = source[i] - min_index;
            indices = rebased_indices;
        }
    } else {
        for (i = 0; i < count; ++i) {
            unsigned int index = read_index_value(indices, type, i);
            if (index > max_index) max_index = index;
        }
    }
    if (max_index > 1048576)
        return;

    size_t needed = source_vertices ? packed_count : max_index - min_index + 1;
    /* The shadow and opaque depth shaders use only position. Preserve W
     * when supplied and let WebGL default it to 1 for xyz. Alpha-tested
     * depth still needs the full layout for color and texture coordinates. */
    int components = gl2.vertex_array.size;
    int positions_only = gl2.vertex_array.type == GL_FLOAT && (components == 3 || components == 4) &&
                         (pixel_program == PROGRAM_CASTER || pixel_program == PROGRAM_RECEIVER ||
                          (pixel_program == PROGRAM_FLOAT_Z && depth_mode == DEPTH_OPAQUE));
    size_t stride = positions_only ? components * sizeof(float) :
                    tangent_frame ? sizeof(WebGL2TangentVertex) : sizeof(WebGL2Vertex);
    size_t bytes = needed * stride;
    if (bytes > capacity) {
        size_t next = capacity ? capacity * 2 : 256;
        if (next < bytes) next = bytes;
        void *storage = realloc(verts, next);
        if (!storage) return;
        verts = storage;
        capacity = next;
    }
    legacy_indices = build_legacy_triangle_indices(mode, 0, count, type, indices, &legacy_count);
    if ((mode == GL_QUADS || mode == GL_QUAD_STRIP) && !legacy_indices) return;
    if (positions_only) {
        unsigned char *dst = verts;
        for (size_t j = 0; j < needed; ++j) {
            unsigned index = source_vertices ? source_vertices[j] : min_index + j;
            const unsigned char *src = gl2.vertex_array.pointer + index * gl2.vertex_array.stride;
            if (components == 3) memcpy(dst, src, 3 * sizeof(float));
            else memcpy(dst, src, 4 * sizeof(float));
            dst += stride;
        }
        bind_compat_program(use_tex0, use_tex1, tangent_frame);
        bind_layout(gl2.position_vao[components - 3]);
        glBindBuffer(GL_ARRAY_BUFFER, gl2.vbo);
        glBufferData(GL_ARRAY_BUFFER, bytes, verts, GL_STREAM_DRAW);
    } else {
        fill_draw_vertices(verts, min_index, needed, tangent_frame, source_vertices);
        bind_compat_arrays(verts, (int)needed, use_tex0, use_tex1, tangent_frame);
    }
    if (legacy_indices) {
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(legacy_count * sizeof(uint32_t)), legacy_indices, GL_STREAM_DRAW);
        glDrawElements(webgl_draw_mode(mode), legacy_count, GL_UNSIGNED_INT, 0);
    } else {
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(count * index_type_size(type)), indices, GL_STREAM_DRAW);
        glDrawElements(webgl_draw_mode(mode), count, type, 0);
    }

    free(legacy_indices);
}

WEBGL2_WEAK void webgl2_glDrawArrays(unsigned int mode, int first, int count)
{
    void *verts;
    uint32_t *legacy_indices;
    int legacy_count = 0;
    int use_tex0;
    int use_tex1;

    gl2_init_state();
    if (!gl2.vertex_array.enabled || !gl2.vertex_array.pointer || count <= 0) {
        bind_layout(0);
        glDrawArrays(webgl_draw_mode(mode), first, count);
        return;
    }

    int tangent_frame = tangent_frame_enabled();
    verts = malloc((size_t)count * (tangent_frame ? sizeof(WebGL2TangentVertex) : sizeof(WebGL2Vertex)));
    if (!verts)
        return;

    fill_draw_vertices(verts, first, count, tangent_frame, NULL);

    use_tex0 = gl2.texture_2d_enabled[0] && gl2.texcoord_array[0].enabled;
    use_tex1 = gl2.texture_2d_enabled[1] && gl2.texcoord_array[1].enabled;
    bind_compat_arrays(verts, count, use_tex0, use_tex1, tangent_frame);
    legacy_indices = build_legacy_triangle_indices(mode, 0, count, GL_UNSIGNED_INT, NULL, &legacy_count);
    if (legacy_indices) {
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(legacy_count * sizeof(uint32_t)), legacy_indices, GL_STREAM_DRAW);
        glDrawElements(webgl_draw_mode(mode), legacy_count, GL_UNSIGNED_INT, 0);
        free(legacy_indices);
    } else {
        glDrawArrays(webgl_draw_mode(mode), 0, count);
    }

    free(verts);
}

WEBGL2_WEAK void webgl2_glDrawRangeElements(unsigned int mode, unsigned int start, unsigned int end, int count, unsigned int type, const void *indices)
{
    (void)start;
    (void)end;
    webgl2_glDrawElements(mode, count, type, indices);
}

WEBGL2_WEAK void webgl2_glEnable(unsigned int cap)
{
    if (cap == 0x8804) { fragment_enabled = 1; return; }
    if (cap == 0x8620) return;
    gl2_init_state();
    if (cap == GL_TEXTURE_CUBE_MAP) { gl2.cube_enabled[gl2.active_tex_unit] = 1; return; }
    if (cap == GL_TEXTURE_2D) {
        gl2.texture_2d_enabled[gl2.active_tex_unit] = 1;
        return;
    }
    if (cap == GL_ALPHA_TEST) {
        gl2.alpha_test = 1;
        return;
    }
    if (cap == 0x0B50 || cap == 0x0B60 || cap == 0x0B57 || cap == 0x0B90)
        return;
    glEnable(cap);
}

WEBGL2_WEAK void webgl2_glDisable(unsigned int cap)
{
    if (cap == 0x8804) { fragment_enabled = 0; return; }
    if (cap == 0x8620) return;
    gl2_init_state();
    if (cap == GL_TEXTURE_CUBE_MAP) { gl2.cube_enabled[gl2.active_tex_unit] = 0; return; }
    if (cap == GL_TEXTURE_2D) {
        gl2.texture_2d_enabled[gl2.active_tex_unit] = 0;
        return;
    }
    if (cap == GL_ALPHA_TEST) {
        gl2.alpha_test = 0;
        return;
    }
    if (cap == 0x0B50 || cap == 0x0B60 || cap == 0x0B57 || cap == 0x0B90)
        return;
    glDisable(cap);
}

WEBGL2_WEAK void glActiveTextureARB(unsigned int texture)
{
    texture_cache.bound = 0;
    gl2_init_state();
    if (texture >= GL_TEXTURE0 && texture <= GL_TEXTURE1)
        gl2.active_tex_unit = (int)(texture - GL_TEXTURE0);
    /* Legacy texture setup may bind on a compatibility shader unit. */
    if (texture >= GL_TEXTURE2 && texture <= GL_TEXTURE9)
        gl2.bound_material_textures[texture - GL_TEXTURE2] = (GLuint)-1;
    want_unit(texture);
}

WEBGL2_WEAK void glClientActiveTextureARB(unsigned int texture)
{
    gl2_init_state();
    if (texture >= GL_TEXTURE0 && texture <= GL_TEXTURE1)
        gl2.client_tex_unit = (int)(texture - GL_TEXTURE0);
}

WEBGL2_WEAK void glEnableClientState(unsigned int array)
{
    gl2_init_state();
    if (array == GL_VERTEX_ARRAY)
        gl2.vertex_array.enabled = 1;
    else if (array == GL_COLOR_ARRAY)
        gl2.color_array.enabled = 1;
    else if (array == GL_TEXTURE_COORD_ARRAY)
        gl2.texcoord_array[gl2.client_tex_unit].enabled = 1;
    else if (array == GL_NORMAL_ARRAY)
        gl2.normal_array.enabled = 1;
}

WEBGL2_WEAK void glDisableClientState(unsigned int array)
{
    gl2_init_state();
    if (array == GL_VERTEX_ARRAY)
        gl2.vertex_array.enabled = 0;
    else if (array == GL_COLOR_ARRAY)
        gl2.color_array.enabled = 0;
    else if (array == GL_TEXTURE_COORD_ARRAY)
        gl2.texcoord_array[gl2.client_tex_unit].enabled = 0;
    else if (array == GL_NORMAL_ARRAY)
        gl2.normal_array.enabled = 0;
}

WEBGL2_WEAK void glVertexPointer(int size, unsigned int type, int stride, const void *pointer)
{
    gl2_init_state();
    array_set(&gl2.vertex_array, size, type, stride, pointer, 0);
}

WEBGL2_WEAK void glColorPointer(int size, unsigned int type, int stride, const void *pointer)
{
    gl2_init_state();
    array_set(&gl2.color_array, size, type, stride, pointer, type != GL_FLOAT);
}

WEBGL2_WEAK void glTexCoordPointer(int size, unsigned int type, int stride, const void *pointer)
{
    gl2_init_state();
    array_set(&gl2.texcoord_array[gl2.client_tex_unit], size, type, stride, pointer, 0);
}

WEBGL2_WEAK int glNormalPointer(unsigned int type, int stride, const void *pointer)
{
    gl2_init_state();
    array_set(&gl2.normal_array, 3, type, stride, pointer, 0);
    return 0;
}

WEBGL2_WEAK void glBegin(unsigned int mode)
{
    gl2_init_state();
    gl2.in_begin = 1;
    gl2.begin_mode = mode;
    gl2.immediate_count = 0;
}

static void push_immediate_vertex(float x, float y, float z)
{
    WebGL2Vertex *v;

    if (!gl2.in_begin)
        return;
    if (gl2.immediate_count == gl2.immediate_capacity) {
        int new_capacity = gl2.immediate_capacity ? gl2.immediate_capacity * 2 : 256;
        WebGL2Vertex *new_data = (WebGL2Vertex *)realloc(gl2.immediate, (size_t)new_capacity * sizeof(WebGL2Vertex));
        if (!new_data)
            return;
        gl2.immediate = new_data;
        gl2.immediate_capacity = new_capacity;
    }

    v = &gl2.immediate[gl2.immediate_count++];
    v->xyzw[0] = x;
    v->xyzw[1] = y;
    v->xyzw[2] = z;
    v->xyzw[3] = 1.0f;
    memcpy(v->color, gl2.color, sizeof(v->color));
    memcpy(v->tex0, gl2.texcoord[0], sizeof(v->tex0));
    memcpy(v->tex1, gl2.texcoord[1], sizeof(v->tex1));
}

WEBGL2_WEAK void glEnd(void)
{
    uint32_t *legacy_indices;
    int legacy_count = 0;
    int use_tex0;
    int use_tex1;

    gl2_init_state();
    if (!gl2.in_begin)
        return;

    gl2.in_begin = 0;
    if (gl2.immediate_count <= 0)
        return;

    use_tex0 = gl2.texture_2d_enabled[0];
    use_tex1 = gl2.texture_2d_enabled[1];
    bind_compat_arrays(gl2.immediate, gl2.immediate_count, use_tex0, use_tex1, 0);
    legacy_indices = build_legacy_triangle_indices(gl2.begin_mode, 0, gl2.immediate_count, GL_UNSIGNED_INT, NULL, &legacy_count);
    if (legacy_indices) {
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(legacy_count * sizeof(uint32_t)), legacy_indices, GL_STREAM_DRAW);
        glDrawElements(webgl_draw_mode(gl2.begin_mode), legacy_count, GL_UNSIGNED_INT, 0);
        free(legacy_indices);
    } else {
        glDrawArrays(webgl_draw_mode(gl2.begin_mode), 0, gl2.immediate_count);
    }
}

WEBGL2_WEAK void glVertex2f(float x, float y)
{
    push_immediate_vertex(x, y, 0.0f);
}

WEBGL2_WEAK void glVertex3f(float x, float y, float z)
{
    push_immediate_vertex(x, y, z);
}

WEBGL2_WEAK void glColor4f(float r, float g, float b, float a)
{
    gl2_init_state();
    gl2.color[0] = r;
    gl2.color[1] = g;
    gl2.color[2] = b;
    gl2.color[3] = a;
}

WEBGL2_WEAK void glTexCoord2f(float s, float t)
{
    gl2_init_state();
    gl2.texcoord[gl2.active_tex_unit][0] = s;
    gl2.texcoord[gl2.active_tex_unit][1] = t;
}

WEBGL2_WEAK void glMatrixMode(unsigned int mode)
{
    gl2_init_state();
    if (mode == GL_MODELVIEW || mode == GL_PROJECTION || mode == GL_TEXTURE)
        gl2.matrix_mode = mode;
}

WEBGL2_WEAK void glLoadIdentity(void)
{
    gl2_init_state();
    mat_identity(current_matrix());
}

WEBGL2_WEAK void glLoadMatrixf(const float *m)
{
    gl2_init_state();
    if (m)
        memcpy(current_matrix(), m, sizeof(float) * 16);
}

WEBGL2_WEAK void glPushMatrix(void)
{
    gl2_init_state();
    if (gl2.matrix_mode == GL_TEXTURE) {
        int unit = gl2.active_tex_unit;
        if (gl2.texture_depth[unit] < 32)
            memcpy(gl2.texture_stack[unit][gl2.texture_depth[unit]++], gl2.texture_matrix[unit], sizeof(gl2.texture_matrix[unit]));
        return;
    }
    if (gl2.matrix_mode == GL_PROJECTION) {
        if (gl2.projection_depth < 32)
            memcpy(gl2.projection_stack[gl2.projection_depth++], gl2.projection, sizeof(gl2.projection));
    } else {
        if (gl2.modelview_depth < 32)
            memcpy(gl2.modelview_stack[gl2.modelview_depth++], gl2.modelview, sizeof(gl2.modelview));
    }
}

WEBGL2_WEAK void glPopMatrix(void)
{
    gl2_init_state();
    if (gl2.matrix_mode == GL_TEXTURE) {
        int unit = gl2.active_tex_unit;
        if (gl2.texture_depth[unit] > 0)
            memcpy(gl2.texture_matrix[unit], gl2.texture_stack[unit][--gl2.texture_depth[unit]], sizeof(gl2.texture_matrix[unit]));
        return;
    }
    if (gl2.matrix_mode == GL_PROJECTION) {
        if (gl2.projection_depth > 0)
            memcpy(gl2.projection, gl2.projection_stack[--gl2.projection_depth], sizeof(gl2.projection));
    } else {
        if (gl2.modelview_depth > 0)
            memcpy(gl2.modelview, gl2.modelview_stack[--gl2.modelview_depth], sizeof(gl2.modelview));
    }
}

WEBGL2_WEAK void glScalef(float x, float y, float z)
{
    float s[16];

    gl2_init_state();
    mat_identity(s);
    s[0] = x;
    s[5] = y;
    s[10] = z;
    mat_postmul_current(s);
}

WEBGL2_WEAK void glOrtho(double left, double right, double bottom, double top, double zNear, double zFar)
{
    float o[16];
    float rl = (float)(right - left);
    float tb = (float)(top - bottom);
    float fn = (float)(zFar - zNear);

    gl2_init_state();
    mat_identity(o);
    if (rl == 0.0f || tb == 0.0f || fn == 0.0f)
        return;
    o[0] = 2.0f / rl;
    o[5] = 2.0f / tb;
    o[10] = -2.0f / fn;
    o[12] = -(float)(right + left) / rl;
    o[13] = -(float)(top + bottom) / tb;
    o[14] = -(float)(zFar + zNear) / fn;
    mat_postmul_current(o);
}

WEBGL2_WEAK void glAlphaFunc(unsigned int func, float ref)
{
    gl2_init_state();
    gl2.alpha_func = func;
    gl2.alpha_ref = ref;
}

WEBGL2_WEAK void glTexEnvi(unsigned int target, unsigned int pname, int param)
{
    gl2_init_state();
    if (target == GL_TEXTURE_ENV && pname == 0x8573 /* GL_RGB_SCALE */)
        gl2.rgb_scale[gl2.active_tex_unit] = param;
    if (target == GL_TEXTURE_ENV && pname == GL_TEXTURE_ENV_MODE)
        gl2.tex_env_mode[gl2.active_tex_unit] = param;
}

WEBGL2_WEAK void glTexEnvfv(unsigned int target, unsigned int pname, const float *params)
{
    if (params)
        glTexEnvi(target, pname, (int)params[0]);
}

WEBGL2_WEAK void glTexEnvf(unsigned int target, unsigned int pname, float param)
{
    glTexEnvi(target, pname, (int)param);
}

WEBGL2_WEAK void glClearDepth(double depth) { glClearDepthf((float)depth); }
WEBGL2_WEAK void glDepthRange(double zNear, double zFar) { glDepthRangef((float)zNear, (float)zFar); }
WEBGL2_WEAK int glBlendEquationEXT(unsigned int mode) { glBlendEquation(mode); return 0; }
WEBGL2_WEAK int glBlendFuncSeparateEXT(unsigned int srcRGB, unsigned int dstRGB, unsigned int srcAlpha, unsigned int dstAlpha)
{
    glBlendFuncSeparate(srcRGB, dstRGB, srcAlpha, dstAlpha);
    return 0;
}
/* Keep D3D lock memory in its original layout. Convert staging bytes only
 * when the WebGL target cannot represent the original pixel format. */
void webgl2_upload_surface(unsigned int target, int level, int internalFormat,
                           int width, int height, int depth, unsigned int format,
                           unsigned int type, const void *pixels, int allocate)
{
    settle_unit();
    unsigned char *converted = NULL;
    int bgra = format == GL_BGRA && (type == GL_UNSIGNED_BYTE || type == 0x8367);
    int legacyVolume = target == GL_TEXTURE_3D && type == GL_UNSIGNED_BYTE &&
                       (format == GL_LUMINANCE || format == GL_LUMINANCE_ALPHA || format == GL_ALPHA);
    if (bgra || legacyVolume) {
        if (width <= 0 || height <= 0 || depth <= 0 ||
            (size_t)width > SIZE_MAX / 4 / (size_t)height / (size_t)depth)
            return;
        size_t count = (size_t)width * height * depth;
        if (pixels) {
            converted = malloc(count * 4);
            if (!converted) return;
            const unsigned char *source = pixels;
            if (bgra) {
                for (size_t i = 0; i < count * 4; i += 4) {
                    converted[i] = source[i + 2];
                    converted[i + 1] = source[i + 1];
                    converted[i + 2] = source[i];
                    converted[i + 3] = source[i + 3];
                }
            } else {
                for (size_t i = 0; i < count; ++i) {
                    unsigned char l = format == GL_ALPHA ? 0 : *source++;
                    unsigned char a = format == GL_LUMINANCE ? 255 : *source++;
                    unsigned char *out = converted + 4*i;
                    out[0] = out[1] = out[2] = l;
                    out[3] = a;
                }
            }
        }
        pixels = converted;
        if (legacyVolume) internalFormat = GL_RGBA;
        format = GL_RGBA;
        type = GL_UNSIGNED_BYTE;
    } else if (format == GL_LUMINANCE) { /* Single-channel 2D lookup/visibility. */
        internalFormat = GL_R8;
        format = GL_RED;
    }
    if (target == GL_TEXTURE_3D) {
        if (allocate)
            glTexImage3D(target, level, internalFormat, width, height, depth, 0, format, type, pixels);
        else
            glTexSubImage3D(target, level, 0, 0, 0, width, height, depth, format, type, pixels);
    } else if (allocate) {
        if (target == GL_TEXTURE_2D)
            complete_count = 0;
        glTexImage2D(target, level, internalFormat, width, height, 0, format, type, pixels);
    } else
        glTexSubImage2D(target, level, 0, 0, width, height, format, type, pixels);
    free(converted);
}

/* Keep the result with the WebGL context, including across video restarts. */
EM_JS(int, Web_HasS3TC, (), {
    if (GLctx.cod2HasS3TC === undefined)
        GLctx.cod2HasS3TC = !!GLctx.getExtension('WEBGL_compressed_texture_s3tc');
    return GLctx.cod2HasS3TC;
});

static int Web_NeedsS3TCDecode(GLenum target, GLenum format)
{
    return format >= WEB_BC1_RGB && format <= WEB_BC3 &&
           (target == GL_TEXTURE_3D || !Web_HasS3TC());
}

WEBGL2_WEAK int glCompressedTexImage2DARB(GLenum target, int level, GLenum format, int width, int height, int border, int size, const void *data)
{
    settle_unit();
    if (Web_NeedsS3TCDecode(target, format)) {
        void *pixels = Web_DecodeS3TC(format, width, height, 1, size, data);
        if (pixels || !data)
            glTexImage2D(target, level, GL_RGBA, width, height, border, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        free(pixels);
    } else {
        glCompressedTexImage2D(target, level, format, width, height, border, size, data);
    }
    return 0;
}

void Web_CompressedTexSubImage2D(GLenum target, int level, int x, int y, int width, int height, GLenum format, int size, const void *data)
{
    settle_unit();
    if (Web_NeedsS3TCDecode(target, format)) {
        void *pixels = Web_DecodeS3TC(format, width, height, 1, size, data);
        if (pixels)
            glTexSubImage2D(target, level, x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        free(pixels);
    } else {
        glCompressedTexSubImage2D(target, level, x, y, width, height, format, size, data);
    }
}

WEBGL2_WEAK int glCompressedTexImage3DARB(GLenum target, int level, GLenum format, int width, int height, int depth, int border, int size, const void *data)
{
    settle_unit();
    if (Web_NeedsS3TCDecode(target, format)) {
        void *pixels = Web_DecodeS3TC(format, width, height, depth, size, data);
        if (pixels || !data)
            glTexImage3D(target, level, GL_RGBA, width, height, depth, border, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        free(pixels);
    } else {
        glCompressedTexImage3D(target, level, format, width, height, depth, border, size, data);
    }
    return 0;
}

void Web_CompressedTexSubImage3D(GLenum target, int level, int x, int y, int z, int width, int height, int depth, GLenum format, int size, const void *data)
{
    settle_unit();
    if (Web_NeedsS3TCDecode(target, format)) {
        void *pixels = Web_DecodeS3TC(format, width, height, depth, size, data);
        if (pixels)
            glTexSubImage3D(target, level, x, y, z, width, height, depth, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        free(pixels);
    } else {
        glCompressedTexSubImage3D(target, level, x, y, z, width, height, depth, format, size, data);
    }
}

WEBGL2_WEAK int glVertexAttribPointerARB(unsigned int index, int size, unsigned int type, unsigned char normalized, int stride, const void *pointer)
{
    bind_layout(0);
    glVertexAttribPointer(index, size, type, normalized, stride, pointer);
    return 0;
}
WEBGL2_WEAK int glEnableVertexAttribArrayARB(unsigned int index) { bind_layout(0); glEnableVertexAttribArray(index); return 0; }
WEBGL2_WEAK int glDisableVertexAttribArrayARB(unsigned int index) { bind_layout(0); glDisableVertexAttribArray(index); return 0; }
WEBGL2_WEAK int glBindVertexArrayAPPLE(unsigned int array) { bind_layout(array); return 0; }
WEBGL2_WEAK int glGenVertexArraysAPPLE(int n, unsigned int *arrays) { glGenVertexArrays(n, arrays); return 0; }
WEBGL2_WEAK int glDeleteVertexArraysAPPLE(int n, const unsigned int *arrays) { for (int i = 0; i < n; ++i) delete_layout(arrays[i]); return 0; }

WEBGL2_WEAK void glBindProgramARB(unsigned int target, unsigned int program) {
    if (program && (program >= arb_capacity || !arb_slots[program].used)) return;
    if (target == 0x8620) bound_vertex = program;
    if (target == 0x8804) bound_fragment = program;
}
WEBGL2_WEAK int glColorMaterial(unsigned int face, unsigned int mode) { (void)face; (void)mode; return 0; }
WEBGL2_WEAK int glCombinerParameterfvNV(unsigned int pname, const float *params) { (void)pname; (void)params; return 0; }
WEBGL2_WEAK int glCombinerStageParameterfvNV(unsigned int stage, unsigned int pname, const float *params) { (void)stage; (void)pname; (void)params; return 0; }
WEBGL2_WEAK int glDeleteFencesAPPLE(int n, const unsigned int *fences) { (void)n; (void)fences; return 0; }
WEBGL2_WEAK int glDeleteProgramsARB(int n, const unsigned int *programs) {
    for (int i = 0; i < n; ++i) {
        GLuint id = programs[i];
        if (!id || id >= arb_capacity) continue;
        arb_slots[id] = (struct ArbSlot){0};
        if (bound_vertex == id) bound_vertex = 0;
        if (bound_fragment == id) bound_fragment = 0;
    }
    return 0;
}
WEBGL2_WEAK int glDrawBuffer(unsigned int mode) { (void)mode; return 0; }
WEBGL2_WEAK int glFinishFenceAPPLE(unsigned int fence) { (void)fence; return 0; }
WEBGL2_WEAK int glFlushVertexArrayRangeAPPLE(int length, const void *pointer) { (void)length; (void)pointer; return 0; }
WEBGL2_WEAK int glFogf(unsigned int pname, float param) { (void)pname; (void)param; return 0; }
WEBGL2_WEAK void glFogfv(unsigned int pname, const float *params) { (void)pname; (void)params; }
WEBGL2_WEAK int glFogi(unsigned int pname, int param) { (void)pname; (void)param; return 0; }
WEBGL2_WEAK int glGenFencesAPPLE(int n, unsigned int *fences)
{
    int i;
    if (fences) {
        for (i = 0; i < n; i++)
            fences[i] = (unsigned int)(i + 1);
    }
    return 0;
}
WEBGL2_WEAK int glGenProgramsARB(int n, unsigned int *programs)
{
    unsigned id = 1;
    for (int i = 0; i < n; ++i) {
        while (id < arb_capacity && arb_slots[id].used) ++id;
        if (id >= arb_capacity) {
            unsigned next = arb_capacity ? arb_capacity * 2 : 128;
            struct ArbSlot *slots = realloc(arb_slots, next * sizeof(*slots));
            if (!slots) { memset(programs + i, 0, (n - i) * sizeof(*programs)); break; }
            memset(slots + arb_capacity, 0, (next - arb_capacity) * sizeof(*slots));
            arb_slots = slots;
            arb_capacity = next;
        }
        arb_slots[id].used = 1;
        programs[i] = id++;
    }
    return 0;
}
WEBGL2_WEAK int glGetProgramivARB(unsigned int target, unsigned int pname, int *params)
{
    if (pname == 0x8677) *params = target == 0x8620 ? bound_vertex : bound_fragment;
    else *params = 0;
    return 0;
}
WEBGL2_WEAK int glLightModelfv(unsigned int pname, const float *params) { (void)pname; (void)params; return 0; }
WEBGL2_WEAK int glLightModeli(unsigned int pname, int param) { (void)pname; (void)param; return 0; }
WEBGL2_WEAK int glLightf(unsigned int light, unsigned int pname, float param) { (void)light; (void)pname; (void)param; return 0; }
WEBGL2_WEAK int glLightfv(unsigned int light, unsigned int pname, const float *params) { (void)light; (void)pname; (void)params; return 0; }
WEBGL2_WEAK int glMaterialf(unsigned int face, unsigned int pname, float param) { (void)face; (void)pname; (void)param; return 0; }
WEBGL2_WEAK int glMaterialfv(unsigned int face, unsigned int pname, const float *params) { (void)face; (void)pname; (void)params; return 0; }
WEBGL2_WEAK int glPointParameterfARB(unsigned int pname, float param) { (void)pname; (void)param; return 0; }
WEBGL2_WEAK int glPointParameterfvARB(unsigned int pname, const float *params) { (void)pname; (void)params; return 0; }
WEBGL2_WEAK int glPolygonMode(unsigned int face, unsigned int mode) { (void)face; (void)mode; return 0; }
WEBGL2_WEAK int glPopAttrib(void) { return 0; }
WEBGL2_WEAK int glPopClientAttrib(void) { return 0; }
WEBGL2_WEAK void glProgramEnvParameter4fvARB(unsigned int target, unsigned int index, const float *params) { (void)target; (void)index; (void)params; }
WEBGL2_WEAK int glProgramStringARB(unsigned int target, unsigned int format, int len, const void *string) {
    GLuint id = target == 0x8620 ? bound_vertex : bound_fragment;
    arb_error = 0;
    if (!id || format != 0x8875 || !string || len <= 0) return 0;
    enum WebArbProgram kind = web_arb_identify(target, string, len);
    CompatProgram *program = ensure_program(kind == WEB_ARB_SKY_VERTEX || kind == WEB_ARB_SKY_FRAGMENT
                                           ? PROGRAM_SKY : PROGRAM_SURFACE);
    arb_slots[id].kind = kind;
    if (kind && program->linked) arb_error = -1;
    return 0;
}
WEBGL2_WEAK int glPushAttrib(unsigned int mask) { (void)mask; return 0; }
WEBGL2_WEAK int glPushClientAttrib(unsigned int mask) { (void)mask; return 0; }
WEBGL2_WEAK int glSetFenceAPPLE(unsigned int fence) { (void)fence; return 0; }
WEBGL2_WEAK int glShadeModel(unsigned int mode) { (void)mode; return 0; }
WEBGL2_WEAK int glTestFenceAPPLE(unsigned int fence) { (void)fence; return 1; }
WEBGL2_WEAK int glTexGenfv(unsigned int coord, unsigned int pname, const float *params) { (void)coord; (void)pname; (void)params; return 0; }
WEBGL2_WEAK int glTexGeni(unsigned int coord, unsigned int pname, int param) { (void)coord; (void)pname; (void)param; return 0; }
WEBGL2_WEAK int glVertexArrayParameteriAPPLE(unsigned int pname, int param) { (void)pname; (void)param; return 0; }
WEBGL2_WEAK int glVertexArrayRangeAPPLE(int length, const void *pointer) { (void)length; (void)pointer; return 0; }

#endif
