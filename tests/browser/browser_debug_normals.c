/* Compile with webgl2_compat.c and run on a 16x16 WebGL 2 canvas. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include <stdlib.h>
#include "webgl2_compat.h"

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    if (ctx <= 0 || emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS)
        return 1;

    const float positions[3][3] = {{-1,-1,0}, {3,-1,0}, {-1,3,0}};
    const float frame[3][9] = {
        {0,0,1, 1,0,0, 0,1,0},
        {0,0,1, 1,0,0, 0,1,0},
        {0,0,1, 1,0,0, 0,1,0}
    };
    const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float zero[4] = {0};
    glViewport(0, 0, 16, 16);
    glEnableClientState(0x8074); /* GL_VERTEX_ARRAY */
    glVertexPointer(3, GL_FLOAT, sizeof(positions[0]), positions);
    webgl2_set_world_frame(frame[0], frame[0]+3, frame[0]+6, sizeof(frame[0]), identity);

    /* Alpha and green encode slopes +1 and -1 in tangent space. */
    const GLubyte sample[4] = {0,0,0,255};
    GLuint maps[8] = {0};
    glGenTextures(1, maps);
    glBindTexture(GL_TEXTURE_2D, maps[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, sample);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    const GLubyte expected[][3] = {
        {255,128,128}, {128,255,128}, {128,128,255}, {201,54,201}, {128,128,255}
    };
    for (int pass = 0; pass < 5; ++pass) {
        if (pass == 4) maps[0] = 0; /* A missing normal map uses the vertex normal. */
        webgl2_set_world_material(maps, zero, zero, zero, 0, zero, zero);
        float constants[27][4] = {0};
        constants[26][pass < 4 ? pass : 3] = 1;
        webgl2_set_material_shaders("debug_normals", "debug_normals.hlsl", constants);
        webgl2_glDrawArrays(GL_TRIANGLES, 0, 3);

        GLubyte pixel[4];
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        printf("pass %d: %u,%u,%u\n", pass, pixel[0], pixel[1], pixel[2]);
        for (int channel = 0; channel < 3; ++channel)
            if (abs((int)pixel[channel] - expected[pass][channel]) > 1)
                return 1;
        if (glGetError() != GL_NO_ERROR)
            return 1;
    }
    puts("debug basis and normal map passed");
    return 0;
}
