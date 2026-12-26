/* On a real WebGL 2 context: the smoothed edges of alpha-tested pictures (r_aaAlpha) and the
 * blend operations a material can ask for. */
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "webgl2_compat.h"

extern void webgl2_scale_scene(int width, int height);
extern void webgl2_set_samples(int requested, int width, int height, int scene_alpha);
extern void webgl2_scene_begin(void);
extern void webgl2_scene_end(void);
extern void webgl2_glEnable(unsigned cap);
extern void webgl2_glDisable(unsigned cap);
extern void glBegin(unsigned mode);
extern void glVertex2f(float x, float y);
extern void glEnd(void);
enum { SIZE = 16, ALPHA_TEST = 0x0BC0 };

static void draw(float red, float alpha)
{
    glColor4f(red, red, red, alpha);
    glBegin(GL_TRIANGLES);
    glVertex2f(-1, -1);
    glVertex2f(3, -1);
    glVertex2f(-1, 3);
    glEnd();
}

/* The mean red of the picture: dithered coverage may differ from pixel to pixel. */
static int mean(void)
{
    static GLubyte pixels[SIZE * SIZE * 4];
    int sum = 0;
    webgl2_read_pixels_rgba(0, 0, SIZE, SIZE, pixels);
    for (int i = 0; i < SIZE * SIZE; ++i) sum += pixels[i * 4];
    return sum / (SIZE * SIZE);
}

static void expect(const char *what, int low, int high)
{
    int got = mean();
    printf("%s: %d\n", what, got);
    if (got < low || got > high) printf("FAIL, not %d to %d\n", low, high);
    assert(got >= low && got <= high);
    assert(!glGetError());
}

static void clear(float value)
{
    glClearColor(value, value, value, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

/* Whether this graphics card has two samples or more, up to `wanted`, for color and depth alike. A software
 * one may have four and not two; the scene is not smoothed then. */
static int offered(int wanted)
{
    return EM_ASM_INT({
        const counts = format => Array.from(GLctx.getInternalformatParameter(GLctx.RENDERBUFFER, format, GLctx.SAMPLES));
        const depth = counts(GLctx.DEPTH24_STENCIL8);
        return counts(GLctx.RGBA8).some(count => count > 1 && count <= $0 && depth.includes(count));
    }, wanted);
}

static void edges(int samples, int scaled)
{
    if (scaled) webgl2_scale_scene(SIZE / 2, SIZE / 2);
    webgl2_set_samples(samples, SIZE, SIZE, 1);
    webgl2_scene_begin();
    if (scaled) glViewport(0, 0, SIZE / 2, SIZE / 2);
    int smooth = webgl2_scene_antialiased();
    assert(smooth == offered(samples));
    printf("%d samples, %s%s\n", samples, scaled ? "smaller scene" : "full size", samples > 1 && !smooth ? ", not offered here" : "");

    webgl2_glEnable(ALPHA_TEST);
    glAlphaFunc(GL_GEQUAL, 0.5f);
    webgl2_set_coverage_pass(0);
    clear(0);
    draw(1, 0.75f);
    if (scaled) webgl2_scene_end();
    expect("alpha test alone, alpha 0.75", 255, 255);

    webgl2_scene_begin();
    webgl2_set_coverage_pass(1);
    clear(0);
    draw(1, 0.75f);
    if (scaled) webgl2_scene_end();
    expect("smoothed, alpha 0.75", smooth ? 150 : 255, smooth ? 230 : 255);

    webgl2_scene_begin();
    clear(0);
    draw(1, 0.25f);
    if (scaled) webgl2_scene_end();
    expect("smoothed, alpha 0.25", smooth ? 25 : 0, smooth ? 105 : 0);

    if (scaled) { /* on the canvas, after the scene */
        glViewport(0, 0, SIZE, SIZE);
        clear(0);
        draw(1, 0.75f);
        expect("on the canvas, alpha 0.75", 255, 255);
    } else { /* a picture of its own has one sample */
        GLuint picture;
        glGenTextures(1, &picture);
        glBindTexture(GL_TEXTURE_2D, picture);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, SIZE, SIZE);
        glBindTexture(GL_TEXTURE_2D, 0);
        assert(webgl2_set_filter_texture(picture));
        clear(0);
        draw(1, 0.75f);
        expect("in a picture of its own, alpha 0.75", 255, 255);
        assert(webgl2_set_filter_texture(0));
        glDeleteTextures(1, &picture);
    }

    webgl2_scene_begin();
    webgl2_glDisable(ALPHA_TEST); /* the next material has no alpha test */
    clear(0);
    draw(1, 0.25f);
    if (scaled) webgl2_scene_end();
    expect("without an alpha test, alpha 0.25", 255, 255);
    webgl2_set_coverage_pass(0);
    glViewport(0, 0, SIZE, SIZE);
}

static void blend(const char *name, unsigned operation, int wanted)
{
    clear(0.25f);
    webgl2_set_blend_operation(operation, operation);
    draw(0.75f, 1);
    expect(name, wanted - 1, wanted + 1);
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.alpha = 0;
    attrs.depth = 1;
    attrs.stencil = 1;
    attrs.antialias = 0;
    emscripten_set_canvas_element_size("#canvas", SIZE, SIZE);
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = emscripten_webgl_create_context("#canvas", &attrs);
    assert(context > 0 && emscripten_webgl_make_context_current(context) == EMSCRIPTEN_RESULT_SUCCESS);
    glDisable(GL_DITHER);
    glViewport(0, 0, SIZE, SIZE);

    assert(offered(4)); /* WebGL 2 promises four */
    for (int samples = 1; samples <= 4; samples *= 2)
        for (int scaled = 0; scaled <= 1; ++scaled)
            edges(samples, scaled);

    /* 0.75 over 0.25, both factors one. */
    webgl2_set_samples(1, SIZE, SIZE, 1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    blend("add", 1, 255);
    blend("subtract", 2, 128);
    blend("reverse subtract", 3, 0);
    blend("smaller", 4, 64);
    blend("larger", 5, 191);
    blend("add again", 1, 255);
    blend("none given", 0, 255);
    puts("PASS");
}
