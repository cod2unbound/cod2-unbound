/* Run on a 16x16 WebGL 2 canvas. Exercise both canvas and MSAA rendering. */
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdio.h>
#include "webgl2_compat.h"

extern void webgl2_resolve_for_present(void);
extern void webgl2_resume_after_present(void);
extern void webgl2_set_samples(int requested, int width, int height, int scene_alpha);

extern int glBlendFuncSeparateEXT(unsigned srcRGB, unsigned dstRGB, unsigned srcAlpha, unsigned dstAlpha);
extern void glBegin(unsigned mode);
extern void glVertex2f(float x, float y);
extern void glEnd(void);

static int binding(GLenum name)
{
    GLint value;
    glGetIntegerv(name, &value);
    return value;
}

static void check_pixel(unsigned red, unsigned green, unsigned blue)
{
    GLubyte pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    assert(pixel[0] == red && pixel[1] == green && pixel[2] == blue);
}

static void check_filters(int requested, int sceneAlpha)
{
    GLuint texture[4], read;
    webgl2_set_samples(requested, 16, 16, sceneAlpha);
    GLint scene = binding(GL_DRAW_FRAMEBUFFER_BINDING);
    GLint samples = binding(GL_SAMPLES);
    assert(samples <= requested);
    if (requested == 1) assert(samples == 0);
    if (requested == 4) assert(samples > 1);
    glClearColor(0, 0, 1, 0.25f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (sceneAlpha) {
        /* Replace RGB with red while preserving destination alpha. */
        glEnable(GL_BLEND);
        glBlendFuncSeparateEXT(GL_ONE, GL_ZERO, GL_ZERO, GL_ONE);
        glColor4f(1, 0, 0, 0.75f);
        glBegin(GL_TRIANGLES);
        glVertex2f(-1, -1);
        glVertex2f(3, -1);
        glVertex2f(-1, 3);
        glEnd();
        GLubyte blended[4];
        webgl2_read_pixels_rgba(8, 8, 1, 1, blended);
        assert(blended[0] == 255 && !blended[1] && !blended[2] && blended[3] == 64);
        glDisable(GL_BLEND);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    GLubyte pixel[4];
    webgl2_read_pixels_rgba(8, 8, 1, 1, pixel);
    assert(pixel[2] == 255 && pixel[3] == (sceneAlpha ? 64 : 255));
    webgl2_resolve_for_present();
    assert(binding(GL_DRAW_FRAMEBUFFER_BINDING) == 0);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    assert(pixel[2] == 255 && pixel[3] == 255);
    webgl2_resume_after_present();
    assert(binding(GL_DRAW_FRAMEBUFFER_BINDING) == scene);

    glGenTextures(4, texture);
    for (int i = 0; i < 4; ++i) {
        glBindTexture(GL_TEXTURE_2D, texture[i]);
        if (i < 3)
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 16, 16);
    }
    glGenFramebuffers(1, &read);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture[2], 0);
    assert(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);

    /* An image without level storage must leave both original bindings intact. */
    assert(!webgl2_set_filter_texture(texture[3]));
    assert(binding(GL_READ_FRAMEBUFFER_BINDING) == (GLint)read);
    assert(binding(GL_DRAW_FRAMEBUFFER_BINDING) == scene);
    assert(webgl2_set_filter_texture(texture[0]));
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    assert(!webgl2_set_filter_texture(texture[3]));
    check_pixel(255, 0, 0);
    assert(webgl2_set_filter_texture(texture[1]));
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    assert(webgl2_set_filter_texture(texture[0]));
    check_pixel(255, 0, 0);
    assert(webgl2_set_filter_texture(texture[1]));
    check_pixel(0, 255, 0);

    /* Both targets are complete. Switching back must not wait on another
     * status query, and a depth attachment needs its own validation. */
    EM_ASM({ Module['statusChecks'] = 0; });
    assert(webgl2_set_filter_texture(texture[0]));
    assert(webgl2_set_filter_texture(texture[1]));
    assert(EM_ASM_INT({ return Module['statusChecks']; }) == 0);
    assert(webgl2_set_float_z_texture(texture[1], 16, 16));
    assert(EM_ASM_INT({ return Module['statusChecks']; }) == 1);
    assert(webgl2_set_filter_texture(texture[1]));
    check_pixel(0, 255, 0);

    /* A failed check is never cached. Redefining storage under the same
     * name must also discard a previous success and preserve the binding. */
    glBindTexture(GL_TEXTURE_2D, texture[3]);
    webgl2_upload_surface(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 1, GL_RGBA, GL_UNSIGNED_BYTE, NULL, 1);
    assert(webgl2_set_filter_texture(texture[3]));
    assert(webgl2_set_filter_texture(texture[1]));
    webgl2_upload_surface(GL_TEXTURE_2D, 0, GL_RGBA8, 0, 0, 1, GL_RGBA, GL_UNSIGNED_BYTE, NULL, 1);
    assert(!webgl2_set_filter_texture(texture[3]));
    check_pixel(0, 255, 0);
    assert(webgl2_set_filter_texture(0));
    assert(binding(GL_READ_FRAMEBUFFER_BINDING) == (GLint)read);
    assert(binding(GL_DRAW_FRAMEBUFFER_BINDING) == scene);

    /* A scene copy reads the game's backbuffer even with a separate read
     * binding. It must ignore and then restore the caller's scissor. */
    glScissor(0, 0, 1, 1);
    glEnable(GL_SCISSOR_TEST);
    EM_ASM({ Module['blits'] = 0; });
    assert(webgl2_copy_backbuffer(texture[2], 0, 1, 16, 16, 16, 16, 1));
    /* The equal-sized RGBA8 copy should resolve straight into the texture. */
    assert(EM_ASM_INT({ return Module['blits']; }) == (samples && !sceneAlpha ? 2 : 1));
    assert(glIsEnabled(GL_SCISSOR_TEST));
    assert(binding(GL_READ_FRAMEBUFFER_BINDING) == (GLint)read);
    assert(binding(GL_DRAW_FRAMEBUFFER_BINDING) == scene);
    check_pixel(0, 0, 255);
    GLubyte copied[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, copied);
    assert(copied[3] == (sceneAlpha ? 64 : 255));
    assert(glGetError() == GL_NO_ERROR);
    glDisable(GL_SCISSOR_TEST);

    /* A scaled copy still needs a single-sample source before filtering. */
    if (samples && sceneAlpha) {
        glBindTexture(GL_TEXTURE_2D, texture[3]);
        webgl2_upload_surface(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 1, GL_RGBA, GL_UNSIGNED_BYTE, NULL, 1);
        EM_ASM({ Module['blits'] = 0; });
        assert(webgl2_copy_backbuffer(texture[3], 0, 1, 16, 16, 8, 8, 1));
        assert(EM_ASM_INT({ return Module['blits']; }) == 2);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture[3], 0);
        glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, copied);
        assert(copied[0] == 0 && copied[1] == 0 && copied[2] == 255 && copied[3] == 64);
        assert(glGetError() == GL_NO_ERROR);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, scene);
    glDeleteFramebuffers(1, &read);
    glDeleteTextures(4, texture);
    printf("filter targets and scene copy passed with %d samples\n", samples);
}

int main(void)
{
    assert(emscripten_set_canvas_element_size("#canvas", 16, 16) == EMSCRIPTEN_RESULT_SUCCESS);
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.alpha = 0;
    attrs.antialias = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    assert(ctx > 0 && emscripten_webgl_make_context_current(ctx) == EMSCRIPTEN_RESULT_SUCCESS);
    EM_ASM({
        const blit = GLctx.blitFramebuffer.bind(GLctx);
        GLctx.blitFramebuffer = function(...args) {
            Module['blits']++;
            return blit(...args);
        };
        Module['blits'] = 0;
        const check = GLctx.checkFramebufferStatus.bind(GLctx);
        GLctx.checkFramebufferStatus = function(target) {
            Module['statusChecks']++;
            return check(target);
        };
        Module['statusChecks'] = 0;
    });
    check_filters(1, 0);
    check_filters(4, 0);
    check_filters(1, 1);
    check_filters(3, 1);
    check_filters(4, 1);
    webgl2_set_samples(1, 16, 16, 0);
    puts("PASS filter target validation");
    return 0;
}
