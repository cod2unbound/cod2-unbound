#include "platform/cod2x_film_gl.h"
#include <GLES3/gl3.h>
#include <string.h>

extern unsigned webgl2_scene_depth(int *width, int *height);

/* The scene command runs before the HUD. Preserve the active scene depth for
 * the sky test, including when rendering to the multisample framebuffer. With a
 * render scale the picture is on the canvas and the depth is the smaller scene's:
 * there the shader looks the sky up in it. */
static struct {
    GLuint program, image, copy;
    GLint adjustment, shadow, highlight, sky;
    int width, height;
    GLenum format;
} film;

void Cod2xFilm_GLRelease(void)
{
    if (film.program) glDeleteProgram(film.program);
    if (film.image) glDeleteTextures(1, &film.image);
    if (film.copy) glDeleteFramebuffers(1, &film.copy);
    memset(&film, 0, sizeof(film));
}

static int prepare_program(void)
{
    static const char *vertex =
        "#version 300 es\n"
        "void main(){ vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);"
        "gl_Position=vec4(p*2.0-1.0,1.0,1.0); }";
    static const char *fragment =
        "#version 300 es\nprecision highp float;\n"
        "uniform sampler2D scene; uniform vec4 adjustment;"
        "uniform highp sampler2D sceneDepth; uniform vec3 sky;" /* its share of the picture each way, its saturation */
        "uniform vec3 shadowGain,highlightGain; out vec4 result;"
        "void main(){ vec3 rgb=texelFetch(scene,ivec2(gl_FragCoord.xy),0).rgb;"
        "float saturation=adjustment.z; if(sky.x>0.0&&texelFetch(sceneDepth,min(ivec2(gl_FragCoord.xy*sky.xy),"
        "textureSize(sceneDepth,0)-1),0).r>=1.0) saturation=sky.z;"
        "rgb=rgb*adjustment.x+adjustment.y; float grey=dot(rgb,vec3(.299,.587,.114));"
        "rgb=mix(vec3(grey),rgb,saturation)*(shadowGain+highlightGain*clamp(grey,0.0,1.0));"
        "result=vec4(pow(clamp(rgb,0.0,1.0),vec3(adjustment.w)),1.0); }";
    if (film.program) return 1;
    GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs, 1, &vertex, NULL);
    glShaderSource(fs, 1, &fragment, NULL);
    glCompileShader(vs);
    glCompileShader(fs);
    film.program = glCreateProgram();
    glAttachShader(film.program, vs);
    glAttachShader(film.program, fs);
    glLinkProgram(film.program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked;
    glGetProgramiv(film.program, GL_LINK_STATUS, &linked);
    if (!linked) {
        Cod2xFilm_GLRelease();
        return 0;
    }
    film.adjustment = glGetUniformLocation(film.program, "adjustment");
    film.shadow = glGetUniformLocation(film.program, "shadowGain");
    film.highlight = glGetUniformLocation(film.program, "highlightGain");
    film.sky = glGetUniformLocation(film.program, "sky");
    GLint before;
    glGetIntegerv(GL_CURRENT_PROGRAM, &before);
    glUseProgram(film.program);
    glUniform1i(glGetUniformLocation(film.program, "sceneDepth"), 1);
    glUseProgram(before);
    return 1;
}

const char *Cod2xFilm_GLApply(const Cod2xFilmPass *pass)
{
    int left = pass->x < 0 ? 0 : pass->x;
    int right = pass->x + pass->width;
    int bottom = pass->targetHeight - pass->y - pass->height;
    int top = pass->targetHeight - pass->y;
    if (right > pass->targetWidth) right = pass->targetWidth;
    if (bottom < 0) bottom = 0;
    if (top > pass->targetHeight) top = pass->targetHeight;
    if (right <= left || top <= bottom) return NULL;
    if (!prepare_program()) return "the WebGL film program could not be linked";

    int depthWidth = 1, depthHeight = 1;
    GLuint depth = pass->settings.skySaturation != pass->settings.saturation ?
        webgl2_scene_depth(&depthWidth, &depthHeight) : 0;
    GLint depthTexture = 0, depthSampler = 0;
    GLint source, originalRead, active, texture, program, viewport[4], depthFunc, alphaBits;
    GLboolean colorMask[4], depthMask;
    GLfloat depthRange[2];
    static const GLenum caps[] = { GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_BLEND,
        GL_CULL_FACE, GL_POLYGON_OFFSET_FILL, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_DITHER };
    GLboolean enabled[sizeof(caps)/sizeof(caps[0])];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &source);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &originalRead);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetFloatv(GL_DEPTH_RANGE, depthRange);
    glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    for (unsigned i = 0; i < sizeof(caps)/sizeof(caps[0]); ++i) {
        enabled[i] = glIsEnabled(caps[i]);
        if (enabled[i]) glDisable(caps[i]);
    }

    const char *error = NULL;
    if (!film.image) glGenTextures(1, &film.image);
    if (!film.copy) glGenFramebuffers(1, &film.copy);
    glBindTexture(GL_TEXTURE_2D, film.image);
    glGetIntegerv(GL_ALPHA_BITS, &alphaBits);
    GLenum format = alphaBits ? GL_RGBA : GL_RGB;
    /* A multisample blit requires matching formats even at the same resolution. */
    if (film.width != pass->targetWidth || film.height != pass->targetHeight || film.format != format) {
        glTexImage2D(GL_TEXTURE_2D, 0, alphaBits ? GL_RGBA8 : GL_RGB8,
                     pass->targetWidth, pass->targetHeight, 0, format, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        film.width = pass->targetWidth;
        film.height = pass->targetHeight;
        film.format = format;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, film.copy);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, film.image, 0);
    if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        error = "the WebGL film framebuffer is incomplete";
    } else {
        glBlitFramebuffer(left, bottom, right, top, left, bottom, right, top, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, source);
        glUseProgram(film.program);
        glViewport(left, bottom, right-left, top-bottom);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        glDepthMask(GL_FALSE);
        glDepthRangef(0, 1);
        const Cod2xFilmSettings *s = &pass->settings;
        float shadow[3], highlight[3];
        for (int i = 0; i < 3; ++i) {
            shadow[i] = s->color[i] * s->darkTint[i];
            highlight[i] = s->color[i] * (s->lightTint[i] - s->darkTint[i]);
        }
        glUniform3fv(film.shadow, 1, shadow);
        glUniform3fv(film.highlight, 1, highlight);
        glUniform3f(film.sky, 0, 0, 0);
        if (depth) {
            glActiveTexture(GL_TEXTURE1);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &depthTexture);
            glGetIntegerv(GL_SAMPLER_BINDING, &depthSampler);
            glBindTexture(GL_TEXTURE_2D, depth);
            glBindSampler(1, 0);
            glActiveTexture(GL_TEXTURE0);
            glUniform3f(film.sky, (float)depthWidth / pass->targetWidth, (float)depthHeight / pass->targetHeight,
                        s->skySaturation);
        }
        float bias = s->brightness + .5f - .5f*s->contrast;
        float exponent = 1.0f / s->gamma;
        if (s->skySaturation != s->saturation && !depth) {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glUniform4f(film.adjustment, s->contrast, bias, s->skySaturation, exponent);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glDepthFunc(GL_GREATER);
        }
        glUniform4f(film.adjustment, s->contrast, bias, s->saturation, exponent);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        if (depth) {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, depthTexture);
            glBindSampler(1, depthSampler);
            glActiveTexture(GL_TEXTURE0);
        }
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, originalRead);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, source);
    glUseProgram(program);
    glBindTexture(GL_TEXTURE_2D, texture);
    glActiveTexture(active);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
    glDepthMask(depthMask);
    glDepthRangef(depthRange[0], depthRange[1]);
    glDepthFunc(depthFunc);
    for (unsigned i = 0; i < sizeof(caps)/sizeof(caps[0]); ++i) {
        if (enabled[i]) glEnable(caps[i]); else glDisable(caps[i]);
    }
    return error;
}
