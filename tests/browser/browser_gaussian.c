/* Compare every channel of the GPU filter with the same weighted sum on the CPU. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "webgl2_compat.h"
extern void glBegin(unsigned);
extern void glEnd(void);
extern void glTexCoord2f(float, float);
extern void glVertex2f(float, float);
int main(void)
{
    EmscriptenWebGLContextAttributes a;
    assert(emscripten_set_canvas_element_size("#canvas", 16, 16) == 0);
    emscripten_webgl_init_context_attributes(&a);
    a.majorVersion = 2;
    a.alpha = 1;
    a.antialias = 0;
    a.premultipliedAlpha = 0;
    int ctx = emscripten_webgl_create_context("#canvas", &a);
    assert(ctx > 0);
    assert(emscripten_webgl_make_context_current(ctx) == 0);
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    unsigned char pixels[16 * 16 * 4] = {0};
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            for (int k = 0; k < 4; k++)
                pixels[(y * 16 + x) * 4 + k] = (x * x + y * 17 + k * 33) % 256;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glViewport(0, 0, 16, 16);
    for (int n = 1; n <= 8; n++) {
        float taps[8][4] = {0};
        for (int i = 0; i < n; i++) {
            taps[i][0] = (float)(i % 3) / 16;
            taps[i][1] = (float)(i / 3) / 16;
            taps[i][3] = (float)(i + 1) / (n * (n + 1));
        }
        webgl2_set_gaussian_pass(n, taps[0]);
        glBegin(GL_TRIANGLES);
        glTexCoord2f(0, 0);
        glVertex2f(-1, -1);
        glTexCoord2f(2, 0);
        glVertex2f(3, -1);
        glTexCoord2f(0, 2);
        glVertex2f(-1, 3);
        glEnd();
        unsigned char got[4];
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, got);
        for (int k = 0; k < 4; k++) {
            int sum = 0;
            for (int i = 0; i < n; i++) {
                int delta = (i / 3 * 16 + i % 3) * 4;
                int center = (8 * 16 + 8) * 4 + k;
                sum += (i + 1) * (pixels[center + delta] + pixels[center - delta]);
            }
            int divisor = n * (n + 1);
            int expected = (sum + divisor / 2) / divisor;
            if (abs((int)got[k] - expected) > 1) {
                printf("n %d channel %d got %d expected %d\n", n, k, got[k], expected);
                abort();
            }
        }
        assert(glGetError() == GL_NO_ERROR);
    }
    webgl2_set_gaussian_pass(0, NULL);
    puts("eight Gaussian kernels passed");
    return 0;
}
