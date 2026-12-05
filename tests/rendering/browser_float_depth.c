/* Run on a 16x16 WebGL 2 canvas. Compare the opaque DX9 float-Z producer
 * with the retail clip-space definition, including unequal vertex W. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "webgl2_compat.h"

extern void glBegin(unsigned mode);
extern void glTexCoord2f(float s, float t);
extern void glVertex3f(float x, float y, float z);
extern void glEnd(void);

static void check_triangle(const char *vertex, const char *shader, const float (*constants)[4], float w0, float w1, float w2, float expected)
{
    webgl2_set_material_shaders(vertex, shader, constants);
    glBegin(GL_TRIANGLES);
    glTexCoord2f(0.5f, 0.75f);
    glVertex3f(-w0, -w0, -w0);
    glVertex3f(3 * w1, -w1, -w1);
    glVertex3f(-w2, 3 * w2, -w2);
    glEnd();

    float pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_FLOAT, pixel);
    printf("%s read %.6f expected %.6f\n", shader, pixel[0], expected);
    assert(fabsf(pixel[0] - expected) < 0.00001f);
    assert(glGetError() == GL_NO_ERROR);
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    int ctx = emscripten_webgl_create_context("#canvas", &attrs);
    assert(ctx > 0 && !emscripten_webgl_make_context_current(ctx));
    assert(emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float"));

    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R32F, 16, 16);
    glBindTexture(GL_TEXTURE_2D, 0);
    assert(webgl2_set_filter_texture(texture));

    /* GL clip Z is zero and W is -eye.z, hence D3D clip Z is W/2. */
    const float projection[16] = {1,0,0,0, 0,1,0,0, 0,0,0,-1, 0,0,0,0};
    glMatrixMode(0x1701); /* GL_PROJECTION */
    glLoadMatrixf(projection);
    check_triangle(NULL, "floatz_clear.hlsl", NULL, 1, 1, 1, 524288.0f * 1.732f);
    check_triangle(NULL, "floatz_build.hlsl", NULL, 64, 64, 64, 32);
    /* At pixel center (8.5, 8.5) the barycentric weights are 30/64,17/64,17/64. */
    check_triangle(NULL, "floatz_build", NULL, 2, 4, 8, 0.5f / (30.0f/128 + 17.0f/256 + 17.0f/512));
    /* The lower texel passes at exactly 128/255. The upper texel and a
     * lower vertex opacity must preserve the depth already in the target. */
    const unsigned char texels[] = {255,255,255,128, 255,255,255,127};
    GLuint mask;
    glGenTextures(1, &mask);
    glBindTexture(GL_TEXTURE_2D, mask);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    const float constants[3][4] = {[2] = {0, 0, 0.5f, 0}};
    check_triangle(NULL, "floatz_build", NULL, 6, 6, 6, 3);
    check_triangle(NULL, "floatz_build_atest", constants, 4, 4, 4, 3);
    check_triangle("floatz_build_atest_scroll.hlsl", "floatz_build_atest.hlsl", constants, 4, 4, 4, 2);
    glColor4f(1, 1, 1, 0.75f);
    check_triangle("floatz_build_atest_scroll", "floatz_build_atest", constants, 8, 8, 8, 2);
    glDeleteTextures(1, &mask);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    webgl2_set_filter_texture(0);
    glDeleteTextures(1, &texture);
    puts("scene depth and cutout coverage passed");
    return 0;
}
