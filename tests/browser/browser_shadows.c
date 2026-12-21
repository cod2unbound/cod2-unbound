/* Run on a WebGL 2 canvas. Read back the caster, feedback blur and receiver
 * mask, with and without a multisampled scene and a float-Z prepass. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "webgl2_compat.h"

extern void webgl2_set_samples(int requested, int width, int height, int scene_alpha);
extern void glBegin(unsigned mode);
extern void glTexCoord2f(float s, float t);
extern void glVertex3f(float x, float y, float z);
extern void glEnd(void);

static int indexed;

static void draw(const char *shader, unsigned texture, float lookupZ, float clipZ)
{
    static const float constants[46][4] = {[45] = {0, 0, 0, 0.75f}};
    /* The caster writes lookupZ * W. Exercise explicit W without changing
     * the expected shadow depth or its location on the render target. */
    float w = indexed && !strcmp(shader, "shadowcookie_caster.hlsl") ? 2 : 1;
    const float matrix[] = {0.5f,0,0,0, 0,0.5f,0,0, 0,0,0,0, 0.5f,0.5f,lookupZ/w,1};
    webgl2_set_material_shaders(shader, shader, constants);
    webgl2_set_shadow_pass(texture, matrix);
    if (indexed && strcmp(shader, "shadowcookie_blur")) {
        const float xyzw[][4] = {{0}, {-w,-w,clipZ,w}, {3*w,-w,clipZ,w}, {-w,3*w,clipZ,w}};
        const unsigned short indices[] = {1, 2, 3};
        glEnableClientState(0x8074); /* GL_VERTEX_ARRAY */
        glVertexPointer(4, GL_FLOAT, 0, xyzw);
        webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        glDisableClientState(0x8074);
        GLint bytes;
        glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bytes);
        assert(bytes == 3 * sizeof(xyzw[0]));
    } else {
        glBegin(GL_TRIANGLES);
        glTexCoord2f(0, 0); glVertex3f(-1, -1, clipZ);
        glTexCoord2f(2, 0); glVertex3f(3, -1, clipZ);
        glTexCoord2f(0, 2); glVertex3f(-1, 3, clipZ);
        glEnd();
    }
    webgl2_set_material_shaders(NULL, NULL, NULL);
}

static void check(int x, int y, int rgb, int alpha)
{
    unsigned char pixel[4];
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    printf("(%d,%d) -> %u %u %u %u\n", x, y, pixel[0], pixel[1], pixel[2], pixel[3]);
    assert(glGetError() == GL_NO_ERROR);
    for (int i = 0; i < 3; ++i) assert(abs(pixel[i] - rgb) <= 1);
    assert(abs(pixel[3] - alpha) <= 1);
}

static void run(int samples, int feather)
{
    webgl2_set_samples(samples, 128, 128, 1);
    GLint scene, bound, actual;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &scene);
    glGetIntegerv(GL_SAMPLES, &actual);
    printf("scene samples %d, feather %d\n", actual, feather);
    assert(scene && actual == (samples == 1 ? 0 : samples));
    enum { CASTER, BLUR, MASK, FLOAT_Z, COUNT };
    GLuint image[COUNT];
    glGenTextures(COUNT, image);
    for (int i = 0; i < COUNT; ++i) {
        glBindTexture(GL_TEXTURE_2D, image[i]);
        glTexStorage2D(GL_TEXTURE_2D, 1, i == FLOAT_Z ? GL_R32F : GL_RGBA8, 128, 128);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glViewport(0, 0, 128, 128);
    assert(webgl2_set_float_z_texture(image[feather ? FLOAT_Z : MASK], 128, 128));
    glClearDepthf(0.5f);
    glClearColor(1, 1, 1, 1);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);

    /* A small, asymmetric patch catches a flipped or stale copy. Its depth
     * clear must not touch the previous target even at equal dimensions. */
    assert(webgl2_set_cookie_texture(image[CASTER]));
    glClearDepthf(1);
    glClearColor(0.5f, 0.5f, 0.5f, 0);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(24, 80, 16, 16);
    draw("shadowcookie_caster.hlsl", 0, 0.25f, 0);
    check(32, 88, 64, 255);
    check(32, 39, 128, 0);
    assert(webgl2_copy_backbuffer(image[BLUR], 0, 1, 128, 128, 128, 128, 1));
    assert(glIsEnabled(GL_SCISSOR_TEST));
    glDisable(GL_SCISSOR_TEST);
    draw("shadowcookie_blur", image[BLUR], 0, 0);
    check(32, 88, 64, 255);
    check(23, 88, 112, 64);
    check(24, 88, 80, 191);
    check(32, 39, 128, 0);

    assert(webgl2_set_float_z_texture(image[MASK], 128, 128));
    if (feather) {
        glClearColor(1, 1, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
    draw("shadowcookie_receiver", image[CASTER], 0.75f, 0.25f);
    check(32, 88, 255, 255); /* Occluded by the prepass. */
    draw("shadowcookie_receiver", image[CASTER], 0.1f, 0);
    check(32, 88, 255, 255); /* In front of the caster. */
    draw("shadowcookie_receiver.hlsl", image[CASTER], 0.75f, 0);
    check(32, 88, 64, 64);
    check(32, 39, 255, 255);
    check(23, 88, 207, 207);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    assert(webgl2_set_filter_texture(0));
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &bound);
    assert(scene == bound);
    for (int i = 0; i < COUNT; ++i) webgl2_forget_material_texture(image[i]);
    glDeleteTextures(COUNT, image);
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.antialias = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    assert(ctx > 0 && emscripten_webgl_make_context_current(ctx) == EMSCRIPTEN_RESULT_SUCCESS);
    assert(emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float"));
    for (indexed = 0; indexed <= 1; ++indexed) {
        for (int feather = 0; feather <= 1; ++feather) {
            run(1, feather);
            run(4, feather);
        }
    }
    webgl2_set_samples(1, 128, 128, 0);
    assert(glGetError() == GL_NO_ERROR);
    puts("Shadow targets and mask passed");
    return 0;
}
