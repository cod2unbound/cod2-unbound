/* Compare CPU-streamed and resident world vertices in a WebGL 2 context.
 * Alternate bases across the upload chunk boundary, then reuse the address.
 * The cache of placed models keeps its vertices too, and takes a rewritten part again. */
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "webgl2_compat.h"
#include "../../src/headers/cod2_host.h"

enum { vertices = 1026, second = 1023 };
static _Alignas(float) unsigned char map[vertices * 68];
static const unsigned char colors[][4] = { {213, 37, 91, 255}, {18, 123, 241, 255} };

static void triangle(int stride, int base, int tint)
{
    const float xyz[][3] = { {-1,-1,0}, {3,-1,0}, {-1,3,0} };
    for (int i = 0; i < 3; ++i) {
        unsigned char *p = map + (base + i) * stride;
        memcpy(p, xyz[i], sizeof(xyz[i]));
        memcpy(p + (stride == 32 ? 12 : 24), colors[tint], 4);
    }
}

static void check(int stride, int base, int tint, int separate)
{
    const GLushort indices[] = {0, 1, 2};
    const unsigned char *p = map + base * stride;
    const unsigned char *rgba = p + (stride == 32 ? 12 : 24);
    unsigned char override[3][4], pixel[4];
    for (int i = 0; i < 3; ++i) memcpy(override[i], colors[tint], 4);
    glVertexPointer(3, GL_FLOAT, stride, p);
    glColorPointer(4, GL_UNSIGNED_BYTE, separate ? 4 : stride, separate ? override[0] : rgba);
    glClientActiveTextureARB(GL_TEXTURE1);
    glEnableClientState(0x8078);
    glTexCoordPointer(2, GL_FLOAT, stride, rgba + 12);
    glClientActiveTextureARB(GL_TEXTURE0);
    glEnableClientState(0x8078);
    glTexCoordPointer(2, GL_FLOAT, stride, rgba + 4);
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_set_vertex_count(base % 2 ? 3 : 0); /* with the count of the draw call, and without */
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    assert(glGetError() == GL_NO_ERROR);
    assert(!memcmp(pixel, colors[tint], 4));
}

static _Alignas(float) unsigned char models[65536 * 64];

/* A model's place in the cache is part of its indices. */
static void place(int stride, int first, int tint, int tell)
{
    const float xyz[][3] = { {-1,-1,0}, {3,-1,0}, {-1,3,0} };
    if (tell) Host_WriteModelVertices(models, stride, first * stride, 3 * stride);
    for (int i = 0; i < 3; ++i) {
        unsigned char *p = models + (first + i) * stride;
        memcpy(p, xyz[i], sizeof(xyz[i]));
        memcpy(p + (stride == 24 ? 12 : 24), colors[tint], 4);
    }
}

static GLint draw_model(int stride, int first, int tint)
{
    const GLushort indices[] = {first, first + 1, first + 2};
    const unsigned char *rgba = models + (stride == 24 ? 12 : 24);
    unsigned char pixel[4];
    GLint bound;
    glVertexPointer(3, GL_FLOAT, stride, models);
    glColorPointer(4, GL_UNSIGNED_BYTE, stride, rgba);
    glTexCoordPointer(2, GL_FLOAT, stride, rgba + 4);
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_set_vertex_count(first + 3);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    assert(glGetError() == GL_NO_ERROR);
    assert(!memcmp(pixel, colors[tint], 4));
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
    return bound;
}

static void check_models(void)
{
    enum { near = 510, far = 65024, end = 65533 };
    glClientActiveTextureARB(GL_TEXTURE1);
    glDisableClientState(0x8078);
    glClientActiveTextureARB(GL_TEXTURE0);
    for (int stride = 24; stride <= 64; stride += 40) {
        memset(models, 0, sizeof(models));
        place(stride, near, 0, 0);
        GLint stream = draw_model(stride, near, 0);
        place(stride, near, 0, 1);
        place(stride, far, 1, 1);
        GLint kept = draw_model(stride, near, 0);
        assert(kept && kept != stream);
        assert(draw_model(stride, far, 1) == kept);
        EM_ASM({ Module['layoutCalls'] = 0; });
        place(stride, near, 1, 1);
        assert(draw_model(stride, near, 1) == kept);
        assert(draw_model(stride, far, 1) == kept);
        assert(EM_ASM_INT({ return Module['layoutCalls']; }) == 0);
        /* The highest index ends a strip, so that one draw is streamed as before. */
        place(stride, end, 0, 1);
        assert(draw_model(stride, end, 0) == stream);
        assert(draw_model(stride, far, 1) == kept);
        Host_ForgetVertexBuffer(models);
        assert(!glIsBuffer(kept));
        assert(draw_model(stride, far, 1) == stream);
    }
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.antialias = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    assert(ctx > 0 && emscripten_webgl_make_context_current(ctx) == EMSCRIPTEN_RESULT_SUCCESS);
    EM_ASM({
        const pointer = GLctx.vertexAttribPointer.bind(GLctx);
        Module['layoutCalls'] = 0;
        GLctx.vertexAttribPointer = function(...args) {
            Module['layoutCalls']++;
            pointer(...args);
        };
    });
    glViewport(0, 0, 16, 16);
    glEnableClientState(0x8074);
    glEnableClientState(0x8076);
    for (int stride = 32; stride <= 68; stride += 36) {
        memset(map, 0, sizeof(map));
        for (int base = 0; base < second; base += 3) triangle(stride, base, base / 3 % 2);
        triangle(stride, second, 1);
        check(stride, 0, 0, 0);
        check(stride, second, 1, 0);
        GLint stream, resident, bound;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &stream);
        Host_SetWorldVertices(map, vertices, vertices * stride);
        check(stride, second, 1, 0);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &resident);
        assert(resident && resident != stream);
        check(stride, 0, 0, 0);
        check(stride, 0, 1, 1);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
        assert(bound == stream);
        /* Returning to either resident base must not rebuild its layout. */
        EM_ASM({ Module['layoutCalls'] = 0; });
        check(stride, second, 1, 0);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bound);
        assert(bound == resident);
        check(stride, 0, 0, 0);
        assert(EM_ASM_INT({ return Module['layoutCalls']; }) == 0);
        /* Cover replacement and reuse with more bases than the cache holds. */
        for (int base = 0; base < second; base += 3) check(stride, base, base / 3 % 2, 0);
        check(stride, second, 1, 0);
        Host_ForgetVertexBuffer(map);
        assert(!glIsBuffer(resident));
        triangle(stride, second, 0);
        check(stride, second, 0, 0);
        Host_SetWorldVertices(map, vertices, vertices * stride);
        check(stride, second, 0, 0);
        Host_ForgetVertexBuffer(map);
    }
    check_models();
    puts("PASS world vertex reuse");
    return 0;
}
