/* The 3D scene in a buffer smaller than the canvas, on a real WebGL 2 context: how it is
 * stretched, that what follows it keeps the canvas's own pixels, the copies glow and the saved
 * screen take, and CoD2x's film pass with the smaller scene's depth. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "platform/cod2x_film_gl.h"
#include "webgl2_compat.h"

extern void webgl2_scale_scene(int width, int height);
extern void webgl2_set_samples(int requested, int width, int height, int scene_alpha);
extern void webgl2_scene_begin(void);
extern void webgl2_scene_end(void);
extern int webgl2_scene_scaled(void);
extern int webgl2_scene_is_open(void);
extern int webgl2_scene_has_alpha(void);
extern void webgl2_scene_depth_to_canvas(void);
extern void webgl2_resolve_for_present(void);
extern void webgl2_resume_after_present(void);
extern void glBegin(unsigned mode);
extern void glVertex2f(float x, float y);
extern void glEnd(void);

static int value(GLenum name)
{
    GLint out;
    glGetIntegerv(name, &out);
    return out;
}

static void fill(int x, int y, int width, int height, float red, float green, float blue)
{
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, width, height);
    glClearColor(red, green, blue, 0.25f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
}

static void check(int x, int y, int red, int green, int blue)
{
    GLubyte pixel[4];
    webgl2_read_pixels_rgba(x, y, 1, 1, pixel);
    if (abs(pixel[0] - red) > 1 || abs(pixel[1] - green) > 1 || abs(pixel[2] - blue) > 1)
        printf("%d,%d: %d %d %d, not %d %d %d\n", x, y, pixel[0], pixel[1], pixel[2], red, green, blue);
    assert(abs(pixel[0] - red) <= 1 && abs(pixel[1] - green) <= 1 && abs(pixel[2] - blue) <= 1);
}

static GLuint texture(int width, int height)
{
    GLuint name;
    glGenTextures(1, &name);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width, height);
    return name;
}

static void check_texture(GLuint name, int x, int y, int red, int green, int blue)
{
    GLuint read;
    GLint before = value(GL_READ_FRAMEBUFFER_BINDING);
    GLubyte pixel[4];
    glGenFramebuffers(1, &read);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, name, 0);
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, before);
    glDeleteFramebuffers(1, &read);
    assert(pixel[0] == red && pixel[1] == green && pixel[2] == blue);
}

static void check_scale(int width, int height, int percent, int samples, int alpha)
{
    const int w = ((width * percent + 50) / 100) & ~1, h = ((height * percent + 50) / 100) & ~1;
    GLboolean mask;

    webgl2_scale_scene(w, h);
    webgl2_set_samples(samples, width, height, alpha);
    assert(webgl2_scene_scaled() && !webgl2_scene_is_open());
    assert(webgl2_scene_has_alpha() == alpha);
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) == 0);

    /* The scene: red left, blue right; sky (far) above, the world below. */
    webgl2_scene_begin();
    assert(webgl2_scene_is_open() && value(GL_DRAW_FRAMEBUFFER_BINDING) != 0);
    assert(samples > 1 ? value(GL_SAMPLES) > 1 : value(GL_SAMPLES) == 0);
    fill(0, 0, w / 2, h, 1, 0, 0);
    fill(w / 2, 0, w - w / 2, h, 0, 0, 1);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, w, h);
    glClearDepth(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glScissor(0, 0, w, h / 2);
    glClearDepth(0.5);
    glClear(GL_DEPTH_BUFFER_BIT);
    glScissor(0, 0, 1, 1); /* neither the copies nor the stretch may heed it */

    /* Glow's copy is the scene's size, though the engine names the back buffer's. */
    GLuint small = texture(w, h), whole = texture(width, height);
    assert(webgl2_copy_backbuffer(small, 0, 1, width, height, w, h, 1));
    check_texture(small, 0, 0, 255, 0, 0);
    check_texture(small, w - 1, h - 1, 0, 0, 255);
    check_texture(small, w / 2 - 1, h / 2, 255, 0, 0);
    check_texture(small, w / 2, h / 2, 0, 0, 255);

    /* An engine texture is the target for a while: the scene is what comes back. */
    GLint scene = value(GL_DRAW_FRAMEBUFFER_BINDING);
    assert(webgl2_set_filter_texture(small));
    assert(webgl2_set_filter_texture(0));
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) == scene);

    /* The end: corner to corner over the canvas, with a seam only where the colours meet. */
    glDepthMask(GL_FALSE);
    webgl2_scene_end();
    assert(!webgl2_scene_is_open());
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) == 0 && value(GL_READ_FRAMEBUFFER_BINDING) == 0);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
    assert(!mask && glIsEnabled(GL_SCISSOR_TEST));
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    check(0, 0, 255, 0, 0);
    check(0, height - 1, 255, 0, 0);
    check(width - 1, 0, 0, 0, 255);
    check(width - 1, height - 1, 0, 0, 255);
    check(width / 2 - 3, height / 2, 255, 0, 0);
    check(width / 2 + 3, height / 2, 0, 0, 255);
    int mixed = 0; /* smoothly: at the seam the colours run into each other */
    for (int x = width / 2 - 3; x <= width / 2 + 3; ++x) {
        GLubyte pixel[4];
        glReadPixels(x, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        mixed += pixel[0] > 8 && pixel[2] > 8;
    }
    assert(mixed);

    /* CoD2x's film: grey sky above, colour kept below. */
    Cod2xFilmPass pass = {.width = width, .height = height, .targetWidth = width, .targetHeight = height,
        .settings = {1, 0, 1, 1, 0, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}}};
    GLuint smooth; /* what a material left on the first unit must neither be used nor lost */
    glGenSamplers(1, &smooth);
    glSamplerParameteri(smooth, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glBindSampler(0, smooth);
    glBindTexture(GL_TEXTURE_2D, small);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_NEVER, 0, 255);
    glDepthFunc(GL_EQUAL);
    glDepthMask(GL_FALSE);
    glViewport(1, 2, 3, 4);
    webgl2_scene_depth_to_canvas();
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
    assert(viewport[0] == 1 && viewport[1] == 2 && viewport[2] == 3 && viewport[3] == 4);
    assert(!mask && glIsEnabled(GL_STENCIL_TEST) && !glIsEnabled(GL_DEPTH_TEST));
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) == 0 && value(GL_READ_FRAMEBUFFER_BINDING) == 0);
    assert(value(GL_TEXTURE_BINDING_2D) == (GLint)small && value(GL_SAMPLER_BINDING) == (GLint)smooth);
    assert(value(GL_DEPTH_FUNC) == GL_EQUAL);
    glDepthFunc(GL_LESS);
    glStencilFunc(GL_ALWAYS, 0, 255);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    glViewport(0, 0, width, height);
    glDeleteSamplers(1, &smooth);
    check(0, 0, 255, 0, 0); /* depth alone */
    const char *problem = Cod2xFilm_GLApply(&pass);
    if (problem) puts(problem);
    assert(!problem);
    check(1, 1, 255, 0, 0);
    check(width - 2, 1, 0, 0, 255);
    check(1, height - 2, 76, 76, 76);
    check(width - 2, height - 2, 29, 29, 29);
    check(1, height / 2 - 2, 255, 0, 0);
    check(1, height / 2 + 2, 76, 76, 76);

    /* The HUD: a line one of the canvas's pixels wide stays one. */
    for (int x = 1; x < width; x += 4) fill(x, 0, 1, 2, 0, 1, 0);
    for (int x = 1; x + 1 < width; x += 4) {
        if (abs(x - width / 2) < 4) continue; /* the seam */
        check(x, 0, 0, 255, 0);
        check(x + 1, 0, x < width / 2 ? 255 : 0, 0, x < width / 2 ? 0 : 255);
    }

    /* The saved screen is a copy of the canvas, HUD and all. */
    assert(webgl2_copy_backbuffer(whole, 0, 1, width, height, width, height, 1));
    check_texture(whole, 1, 0, 0, 255, 0);
    check_texture(whole, 2, 1, 255, 0, 0);

    /* The end of the frame leaves all of it alone. */
    webgl2_resolve_for_present();
    check(1, 0, 0, 255, 0);
    webgl2_resume_after_present();
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) == 0);

    /* A scene that never ended is put on the canvas at the end of the frame, and one that
     * begins or ends while a texture is the target takes effect when that is left. */
    webgl2_scene_begin();
    fill(0, 0, w, h, 0, 1, 1);
    webgl2_resolve_for_present();
    check(width / 2, height / 2, 0, 255, 255);
    assert(webgl2_set_filter_texture(small));
    webgl2_scene_begin();
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) != scene);
    assert(webgl2_set_filter_texture(0));
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) == scene);
    fill(0, 0, w, h, 1, 1, 0);
    assert(webgl2_set_filter_texture(small));
    webgl2_scene_end();
    fill(0, 0, w, h, 0, 0, 0); /* the texture's */
    assert(webgl2_set_filter_texture(0));
    check(width / 2, height / 2, 255, 255, 0);

    /* What the canvas's own depth held before is not in the way of what follows the scene. */
    glClearDepth(0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glClearDepth(1);
    webgl2_scene_begin();
    webgl2_scene_end();
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glColor4f(0, 1, 0, 1);
    glBegin(GL_TRIANGLES);
    glVertex2f(-1, -1);
    glVertex2f(3, -1);
    glVertex2f(-1, 3);
    glEnd();
    glDisable(GL_DEPTH_TEST);
    check(width / 2, height / 2, 0, 255, 0);

    glDeleteTextures(1, &small);
    glDeleteTextures(1, &whole);
    GLenum error = glGetError();
    printf("%dx%d at %d%%: %dx%d, %d samples, alpha %d, error %x\n", width, height, percent, w, h, samples, alpha, error);
    assert(!error);
}

int main(void)
{
    static const int sizes[][2] = {{64, 48}, {97, 61}, {200, 40}}, steps[] = {85, 75, 67, 50};
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.alpha = 0;
    attrs.depth = 1;
    attrs.stencil = 1;
    attrs.antialias = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = emscripten_webgl_create_context("#canvas", &attrs);
    assert(context > 0 && emscripten_webgl_make_context_current(context) == EMSCRIPTEN_RESULT_SUCCESS);

    for (unsigned s = 0; s < sizeof(sizes) / sizeof(*sizes); ++s) {
        emscripten_set_canvas_element_size("#canvas", sizes[s][0], sizes[s][1]);
        for (unsigned p = 0; p < sizeof(steps) / sizeof(*steps); ++p)
            for (int alpha = 0; alpha <= 1; ++alpha)
                for (int samples = 1; samples <= 4; samples += 3)
                    check_scale(sizes[s][0], sizes[s][1], steps[p], samples, alpha);
    }

    /* Full size after a smaller one: as before the setting, and begin and end do nothing. */
    webgl2_set_samples(1, 200, 40, 1);
    assert(!webgl2_scene_scaled() && webgl2_scene_has_alpha());
    GLint scene = value(GL_DRAW_FRAMEBUFFER_BINDING);
    webgl2_scene_begin();
    assert(scene && !webgl2_scene_is_open());
    webgl2_scene_depth_to_canvas();
    webgl2_scene_end();
    assert(value(GL_DRAW_FRAMEBUFFER_BINDING) == scene);

    /* More than WebGL can make: no smaller scene, and the canvas is drawn on. */
    int most = value(GL_MAX_RENDERBUFFER_SIZE);
    webgl2_scale_scene(most + 2, 8);
    webgl2_set_samples(1, most * 2 + 4, 16, 0);
    assert(!webgl2_scene_scaled() && value(GL_DRAW_FRAMEBUFFER_BINDING) == 0);
    while (glGetError()) {}

    webgl2_set_samples(1, 16, 16, 0);
    Cod2xFilm_GLRelease();
    puts("PASS");
    return 0;
}
