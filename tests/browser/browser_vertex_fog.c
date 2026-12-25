/* Indexed surface shader readback on a 16x16 WebGL 2 canvas. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include <string.h>
#include "webgl2_compat.h"

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.antialias = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    if (ctx <= 0 || emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS)
        return 1;

    /* Every vertex has eye depth 0.5 and radial distance sqrt(0.8125). */
    const float positions[][3] = {{-.75f,0,-.5f}, {.75f,0,-.5f}, {0,.75f,-.5f}};
    const unsigned short indices[] = {0, 1, 2};
    const unsigned maps[8] = {0};
    const float zero[3] = {0};
    static const struct {
        float fog[4]; /* mode, start, end, density */
        unsigned char rgb[3];
    } cases[] = {
        {{-1, 0, 1, 0}, {110, 80, 20}},
        {{-2, 0, 0, 1}, {133, 97, 24}},
        {{-1, 0, 2, 0}, {165, 120, 30}},
        {{-1, 1, 1, 0}, {220, 160, 40}},
        {{ 1, 0, 1, 0}, {22, 16, 4}},
        {{ 2, 0, 0, 1}, {89, 65, 16}},
        {{ 1, 0, 2, 0}, {121, 88, 22}},
        {{ 0, 0, 0, 0}, {220, 160, 40}},
    };
    glViewport(0, 0, 16, 16);
    glEnableClientState(0x8074); /* GL_VERTEX_ARRAY */
    glVertexPointer(3, GL_FLOAT, 0, positions);
    glColor4f(220 / 255.f, 160 / 255.f, 40 / 255.f, 1);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        webgl2_set_world_material(maps, zero, zero, zero, 1, cases[i].fog, zero);
        glClear(GL_COLOR_BUFFER_BIT);
        webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        unsigned char pixel[4];
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        if (glGetError() || memcmp(pixel, cases[i].rgb, 3)) {
            printf("fog case %zu returned %u %u %u\n", i, pixel[0], pixel[1], pixel[2]);
            return 1;
        }
    }
    /* The two bottom vertices are beyond the DX9 fog end. At (8.5, 8.5)
     * their signed coordinates interpolate with the top vertex to 1.24/255.
     * Clamping the bottom vertices first gives 22.58/255 instead. */
    const float crossing[][3] = {{-1,-1,0}, {1,-1,0}, {0,1,0}};
    const float linearFog[4] = {1, 0, 1.2f, 0};
    glVertexPointer(3, GL_FLOAT, 0, crossing);
    glColor4f(1, 1, 1, 1);
    webgl2_set_world_material(maps, zero, zero, zero, 1, linearFog, zero);
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    unsigned char pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    if (glGetError() || pixel[0] != 1 || pixel[1] != 1 || pixel[2] != 1) {
        printf("crossing the DX9 fog end returned %u %u %u\n", pixel[0], pixel[1], pixel[2]);
        return 1;
    }
    /* DX7 doubles the lightmap contribution before applying fog. Only red
     * saturates here. Fog at half visibility should bring it back to 0.5. */
    const unsigned char lightmap[] = {192, 64, 32, 255};
    const float uv[3][2] = {{0}};
    GLuint texture;
    glActiveTextureARB(GL_TEXTURE1);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, lightmap);
    webgl2_glEnable(GL_TEXTURE_2D);
    glTexEnvi(0x2300 /* GL_TEXTURE_ENV */, 0x8573 /* GL_RGB_SCALE */, 2);
    glClientActiveTextureARB(GL_TEXTURE1);
    glEnableClientState(0x8078 /* GL_TEXTURE_COORD_ARRAY */);
    glTexCoordPointer(2, GL_FLOAT, 0, uv);
    glVertexPointer(3, GL_FLOAT, 0, positions);
    webgl2_set_world_material(maps, zero, zero, zero, 1, cases[0].fog, zero);
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    glDeleteTextures(1, &texture);
    if (glGetError() || pixel[0] < 127 || pixel[0] > 128 || pixel[1] != 64 || pixel[2] != 32) {
        printf("DX7 lightmap under fog returned %u %u %u\n", pixel[0], pixel[1], pixel[2]);
        return 1;
    }
    puts("DX7 depth and DX9 radial fog matched all 10 reference pixels");
    return 0;
}
