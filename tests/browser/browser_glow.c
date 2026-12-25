/* Exercise the material selection, GPU sampler bindings and glow equations. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "webgl2_compat.h"

extern void glBegin(unsigned mode);
extern void glEnd(void);
extern void glColor4f(float r, float g, float b, float a);
extern void glTexCoord2f(float s, float t);
extern void glVertex2f(float x, float y);

static void draw(const char *shader, const float (*constants)[4], const int expected[4])
{
    webgl2_set_material_shaders(NULL, shader, constants);
    glBegin(GL_TRIANGLES);
    glTexCoord2f(0, 0);
    glVertex2f(-1, -1);
    glTexCoord2f(2, 0);
    glVertex2f(3, -1);
    glTexCoord2f(0, 2);
    glVertex2f(-1, 3);
    glEnd();
    GLubyte pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    for (int i = 0; i < 4; ++i) {
        if (abs(pixel[i] - expected[i]) > 1) {
            printf("%s channel %d: got %d expected %d\n", shader, i, pixel[i], expected[i]);
            abort();
        }
    }
    assert(glGetError() == GL_NO_ERROR);
    webgl2_set_material_shaders(NULL, NULL, NULL);
}

static void bind_texture(GLenum target, GLuint id)
{
    glBindTexture(target, id);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.antialias = 0;
    attrs.alpha = 1;
    attrs.premultipliedAlpha = 0;
    assert(emscripten_set_canvas_element_size("#canvas", 16, 16) == 0);
    int ctx = emscripten_webgl_create_context("#canvas", &attrs);
    assert(ctx > 0 && emscripten_webgl_make_context_current(ctx) == 0);
    glViewport(0, 0, 16, 16);
    GLuint textures[3];
    glGenTextures(3, textures);
    const GLubyte scene[] = {255, 255, 255, 0,   10,  10,  10,  255,
                             192, 192, 192, 255, 255, 255, 255, 0};
    const GLubyte postSun[] = {0, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    glActiveTexture(GL_TEXTURE0);
    bind_texture(GL_TEXTURE_2D, textures[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, scene);
    glActiveTexture(GL_TEXTURE1);
    bind_texture(GL_TEXTURE_2D, textures[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, postSun);
    glActiveTexture(GL_TEXTURE0);
    float constants[44][4] = {0};
    constants[43][2] = constants[43][3] = 0.5f;
    constants[32][0] = 0.5f;
    constants[32][1] = 2;
    /* One sample is fully bright via post-sun coverage, one is below cutoff,
     * one contributes 129/255, and the uncovered sample contributes sky. */
    draw("glow_setup.hlsl", constants, (int[]){96, 96, 96, 64});
    const GLubyte warm[] = {200, 100, 50, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, warm);
    constants[32][0] = 0;
    constants[32][1] = 1;
    constants[32][3] = 0.5f;
    draw("glow_setup", constants, (int[]){162, 112, 87, 0});
    const GLubyte glow[] = {64, 128, 192, 64};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, glow);
    constants[33][3] = 0.5f;
    draw("glow_apply_bloom", constants, (int[]){32, 64, 96, 64});
    glActiveTexture(GL_TEXTURE1);
    bind_texture(GL_TEXTURE_CUBE_MAP, textures[2]);
    for (int side = 0; side < 6; ++side) {
        const GLubyte face[] = {side == 0 ? 128 : 0, 0, 0, 255};
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + side, 0, GL_RGBA8, 1, 1, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, face);
    }
    glActiveTexture(GL_TEXTURE0);
    constants[33][0] = 0.5f;
    constants[15][0] = 1;
    draw("glow_apply_sky_bleed.hlsl", constants, (int[]){64, 64, 96, 64});
    glActiveTexture(GL_TEXTURE0);
    webgl2_glEnable(GL_TEXTURE_2D);
    webgl2_set_material_pass(0, 0, 0, 1);
    draw("lmap", constants, (int[]){64, 128, 192, 255});
    webgl2_set_material_pass(0, 0, 0, 0);
    draw("lmap_a", constants, (int[]){64, 128, 192, 64});
    /* Scene coverage must not attenuate the feedback blend a second time. */
    glColor4f(1, 1, 1, 0.5f);
    draw("vertcol_notexalpha.hlsl", constants, (int[]){64, 128, 192, 128});
    draw("vertcol_simple", constants, (int[]){64, 128, 192, 32});
    glColor4f(1, 1, 1, 1);
    draw("vertcol_notexalpha", constants, (int[]){64, 128, 192, 255});
    puts("three glow materials passed");
    return 0;
}
