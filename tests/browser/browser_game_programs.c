/* The game's rarer shaders in the browser's own programs, without any game file: flags and the
 * saved screen of a concussion. Compile with webgl2_compat.c and run on a WebGL 2 canvas. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include <stdlib.h>
#include "webgl2_compat.h"

static const float positions[4][3] = {{0}, {-1, -1, 0}, {3, -1, 0}, {-1, 3, 0}};
static const float texcoords[4][2] = {{0}, {0, 0}, {2, 0}, {0, 2}};
static const float normals[4][3] = {{0}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
static const float none[24] = {0}, white[] = {1, 1, 1}, front[] = {0, 0, 1}, behind[] = {0, 0, -1};
static const unsigned short indices[] = {1, 2, 3};
static float constants[64][4];
static int failures;

static void picture(int red, int green, int blue, int alpha)
{
    const GLubyte pixel[4] = {red, green, blue, alpha};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
}

static void draw(const char *what, int red, int green, int blue, int alpha)
{
    GLubyte got[4];
    const int want[4] = {red, green, blue, alpha};
    int wrong = 0;
    glClearColor(1, 0, 1, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, got);
    for (int i = 0; i < 4; ++i)
        wrong |= abs(got[i] - want[i]) > 2;
    wrong |= glGetError() != GL_NO_ERROR;
    printf("%s %s: %d %d %d %d\n", wrong ? "FAIL" : "ok", what, got[0], got[1], got[2], got[3]);
    if (wrong) printf("     expected %d %d %d %d\n", red, green, blue, alpha);
    failures += wrong;
}

static void sun(const float *direction)
{
    static const unsigned maps[8] = {0};
    webgl2_set_world_material(maps, none, direction, white, 1, none, none);
    webgl2_set_model_probe(none, 1, 0, identity, normals, sizeof(normals[0]), NULL, NULL, NULL);
}

int main(void)
{
    enum { VERTEX_ARRAY = 0x8074, TEXTURE_COORD_ARRAY = 0x8078, ALPHA_TEST = 0x0BC0 };
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.alpha = 1;
    attrs.antialias = 0;
    attrs.premultipliedAlpha = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = emscripten_webgl_create_context("#canvas", &attrs);
    if (context <= 0 || emscripten_webgl_make_context_current(context) != EMSCRIPTEN_RESULT_SUCCESS ||
        !webgl2_prepare_programs()) {
        puts("FAIL: no WebGL 2, or a program did not link");
        return 1;
    }
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    webgl2_glEnable(GL_TEXTURE_2D);
    glViewport(0, 0, 16, 16);
    glEnableClientState(VERTEX_ARRAY);
    glEnableClientState(TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, positions);
    glTexCoordPointer(2, GL_FLOAT, 0, texcoords);

    /* Near its pole a flag stores little opacity. It is solid all the same, and lit on both sides. */
    picture(200, 100, 50, 255);
    webgl2_glEnable(ALPHA_TEST);
    glAlphaFunc(GL_GEQUAL, 128 / 255.0f);
    glColor4f(1, 1, 1, 0.1f);
    webgl2_set_material_shaders("lprobe_s", "lprobe_a_s", constants);
    sun(front);
    draw("a cutout with little opacity is left out", 255, 0, 255, 0);
    webgl2_set_material_shaders("lprobe_flag_s", "lprobe_flag_a_s", constants);
    sun(front);
    draw("flag, sun on the front", 200, 100, 50, 255);
    sun(behind);
    draw("flag, sun behind the cloth", 200, 100, 50, 255);
    picture(200, 100, 50, 60);
    draw("flag, outside the cloth", 255, 0, 255, 0);
    webgl2_glDisable(ALPHA_TEST);
    picture(200, 100, 50, 255);
    glColor4f(1, 1, 1, 1);
    webgl2_set_material_shaders("lprobe_s", "lprobe_a_s", constants);
    sun(behind);
    draw("an ordinary model, sun behind it", 0, 0, 0, 255);
    webgl2_set_model_probe(NULL, 0, 0, NULL, NULL, 0, NULL, NULL, NULL);

    /* DX7 flags select the opacity of the picture. */
    webgl2_set_material_shaders(NULL, NULL, NULL);
    glColor4f(1, 1, 1, 0.5f);
    picture(200, 100, 50, 200);
    draw("DX7, both opacities", 200, 100, 50, 100);
    webgl2_set_texture_alpha(1);
    draw("DX7, the picture's opacity", 200, 100, 50, 200);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    draw("DX7, the next pass", 200, 100, 50, 100);

    /* 0.299*200 + 0.587*100 + 0.114*50 = 124.2, a quarter of it and three quarters of the color. */
    picture(200, 100, 50, 10);
    webgl2_set_material_shaders("shell_shock", "shell_shock", constants);
    draw("concussion, half faded", 181, 106, 69, 128);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    puts(failures ? "FAIL" : "PASS game programs");
    return failures != 0;
}
