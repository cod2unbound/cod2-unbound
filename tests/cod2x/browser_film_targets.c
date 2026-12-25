/* Exercise the film pass across same-size opaque and alpha MSAA scenes. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include "platform/cod2x_film_gl.h"
#include "web/webgl2_compat.h"

extern void webgl2_set_samples(int requested, int width, int height, int scene_alpha);

static int check_scene(int alpha, GLubyte green)
{
    const Cod2xFilmPass pass = {
        .width = 16, .height = 16, .targetWidth = 16, .targetHeight = 16,
        .settings = {1, 0, 1, 1, 1, {0, 1, 1}, {1, 1, 1}, {1, 1, 1}}
    };
    GLubyte pixel[4];
    GLint samples;
    webgl2_set_samples(4, 16, 16, alpha);
    glGetIntegerv(GL_SAMPLES, &samples);
    glClearColor(0.75f, green / 255.0f, 1, 0.25f);
    glClear(GL_COLOR_BUFFER_BIT);
    const char *failure = Cod2xFilm_GLApply(&pass);
    webgl2_read_pixels_rgba(8, 8, 1, 1, pixel);
    GLenum error = glGetError();
    printf("alpha %d samples %d pixel %u %u %u %u GL error %x\n",
           alpha, samples, pixel[0], pixel[1], pixel[2], pixel[3], error);
    return !failure && samples > 1 && error == GL_NO_ERROR &&
           pixel[0] == 0 && pixel[1] == green && pixel[2] == 255 &&
           pixel[3] == (alpha ? 64 : 255);
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.alpha = 0;
    attrs.antialias = 0;
    if (emscripten_set_canvas_element_size("#canvas", 16, 16) != EMSCRIPTEN_RESULT_SUCCESS)
        return 1;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    if (ctx <= 0 || emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS)
        return 1;

    int passed = check_scene(0, 128);
    passed &= check_scene(1, 64);
    passed &= check_scene(0, 32);
    Cod2xFilm_GLRelease();
    webgl2_set_samples(1, 16, 16, 0);
    return !passed;
}
