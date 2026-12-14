/* Exercise a recycled client array, changing indices and cache wrap in WebGL 2. */
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "webgl2_compat.h"

enum { count = 6000 };
static GLfloat xyz[count][3];
static GLubyte rgba[count][4];
static GLushort indices[count];

static int draw(int triangle, int green)
{
    /* The last triangle spans the whole array. The others are degenerate. */
    indices[count - 3] = 0;
    indices[count - 2] = 1 + triangle;
    indices[count - 1] = count - 1;
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, indices);
    GLubyte pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    assert(glGetError() == GL_NO_ERROR);
    assert(pixel[0] == 177 && pixel[1] == green && pixel[2] == 65 && pixel[3] == 255);
    return EM_ASM_INT({ return Module.uploads; });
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
        Module.uploads = 0;
        const api = WebGL2RenderingContext.prototype;
        for (const name of ['bufferData', 'bufferSubData']) {
            const original = api[name];
            api[name] = function(...args) {
                if (args[0] === this.ARRAY_BUFFER && ArrayBuffer.isView(args[name === 'bufferData' ? 1 : 2]))
                    ++Module.uploads;
                return original.apply(this, args);
            };
        }
    });
    glViewport(0, 0, 16, 16);
    glEnableClientState(0x8074);
    glEnableClientState(0x8076);
    glVertexPointer(3, GL_FLOAT, 0, xyz);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, rgba);
    const GLfloat corners[][3] = { {-1,-1,0}, {3,-1,0}, {-1,3,0} };
    memcpy(xyz[0], corners[0], sizeof(xyz[0]));
    memcpy(xyz[1], corners[1], sizeof(xyz[1]));
    memcpy(xyz[2], corners[1], sizeof(xyz[2]));
    memcpy(xyz[count-1], corners[2], sizeof(xyz[0]));
    for (int i = 0; i < count; ++i)
        memcpy(rgba[i], (GLubyte[]){177, 24, 65, 255}, 4);
    rgba[2][1] = 152;
    assert(draw(0, 24) == 1);
    assert(draw(1, 58) == 1);
    rgba[count-1][1] = 152;
    assert(draw(0, 58) == 2);
    rgba[count-1][1] = 24;
    assert(draw(0, 24) == 2);
    for (int i = 1; i <= 8; ++i) {
        rgba[count/2][1] = i;
        assert(draw(0, 24) == i + 2);
    }
    rgba[count/2][1] = 24;
    assert(draw(0, 24) == 11);
    assert(draw(1, 58) == 11);
    puts("PASS stream vertex reuse");
    return 0;
}
