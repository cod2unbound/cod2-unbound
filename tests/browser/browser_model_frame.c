/* Compile with webgl2_compat.c and run on a 16x16 WebGL 2 canvas. */
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <stdio.h>
#include "webgl2_compat.h"

/* Check the actual WebGL calls, including any status reads made by the SDK. */
EM_JS(void, observe_programs, (), {
    const gl = document.querySelector('#canvas').getContext('webgl2');
    let links = 0, firstCheck = -1;
    const ready = new Set();
    const link = gl.linkProgram;
    gl.linkProgram = function(program) {
        ++links;
        return link.call(this, program);
    };
    for (const [name, status] of [['getShaderParameter', gl.COMPILE_STATUS],
                                  ['getProgramParameter', gl.LINK_STATUS]]) {
        const get = gl[name];
        gl[name] = function(object, parameter) {
            if (parameter === status && firstCheck < 0) firstCheck = links;
            return get.call(this, object, parameter);
        };
    }
    Module['gpuProgramResult'] = (name, ok, count) => {
        if (ok && count === links) ready.add(name);
    };
    Module['checkPrograms'] = () => firstCheck === 24 && links === 24 && ready.size === 24;
});

static int check_shadow_edges(int expected)
{
    GLubyte vertical[4], horizontal[4];
    glReadPixels(9, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, vertical);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, horizontal);
    printf("shadow edges: %u %u (expected %d)\n", vertical[0], horizontal[0], expected);
    for (int i = 0; i < 3; ++i) {
        if (vertical[i] < expected - 2 || vertical[i] > expected + 2 ||
            horizontal[i] < expected - 2 || horizontal[i] > expected + 2)
            return 0;
    }
    return 1;
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.antialias = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    if (ctx <= 0 || emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS)
        return 1;

    observe_programs();
    if (!webgl2_prepare_programs() || !webgl2_prepare_programs() ||
        !EM_ASM_INT({ return Module['checkPrograms'](); }) || glGetError() != GL_NO_ERROR)
        return 1;

    /* Vertex zero is padding: an indexed draw rebases indices 1 through 3. */
    const float positions[4][3] = {{0}, {-1,-1,0}, {3,-1,0}, {-1,3,0}};
    const float texcoords[4][2] = {{0}, {0,0}, {2,0}, {0,2}};
    const float normals[4][3] = {{0}, {0,0,1}, {0,0,1}, {0,0,1}};
    const float tangents[4][3] = {{0}, {0,1,0}, {0,1,0}, {0,1,0}};
    const float binormals[4][3] = {{0}, {-1,0,0}, {-1,0,0}, {-1,0,0}};
    const unsigned short indices[] = {1,2,3};
    const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float sun[] = {0,1,0}, white[] = {1,1,1}, zero[24] = {0};
    const GLubyte sample[] = {0,128,0,255};
    GLuint maps[8] = {0};
    glGenTextures(1, maps);
    glBindTexture(GL_TEXTURE_2D, maps[0]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, sample);
    glViewport(0,0,16,16);
    glEnableClientState(0x8074); /* GL_VERTEX_ARRAY */
    glEnableClientState(0x8078); /* GL_TEXTURE_COORD_ARRAY */
    glVertexPointer(3,GL_FLOAT,0,positions);
    glTexCoordPointer(2,GL_FLOAT,0,texcoords);
    webgl2_set_world_material(maps,zero,sun,white,1,zero,zero);

    /* Quarter sunlight below row 8 or right of column 9. The projected
     * lookup falls halfway towards the next column and the previous row. */
    GLuint shadow;
    GLubyte visibility[16][16][4];
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            for (int c = 0; c < 4; ++c) visibility[y][x][c] = y < 8 || x >= 10 ? 64 : 255;
    glGenTextures(1, &shadow);
    glBindTexture(GL_TEXTURE_2D, shadow);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, visibility);
    glBindTexture(GL_TEXTURE_2D, maps[0]);

    /* The UV gradient points along +X. The mesh rotates its tangent to +Y
       and binormal to -X. Both draws must source the frame from vertex 1. */
    for (int pass = 0; pass < 7; ++pass) {
        webgl2_set_shadow_pass(pass == 5 ? shadow : 0, NULL);
        const int authored = pass != 0 && pass != 3;
        if (pass == 4) {
            const GLubyte binormalSample[] = {0, 255, 0, 128};
            const float binormalLight[] = {-1, 0, 0};
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, maps[0]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, binormalSample);
            glActiveTexture(GL_TEXTURE0);
            webgl2_set_world_material(maps, zero, binormalLight, white, 1, zero, zero);
        }
        webgl2_set_model_probe(zero, 1, 0, identity, normals, sizeof(normals[0]),
                               authored ? tangents : NULL, authored ? binormals : NULL, NULL);
        glClearColor(1, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (pass < 2)
            webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        else
            webgl2_glDrawArrays(GL_TRIANGLES, 1, 3);
        GLubyte pixel[4];
        glReadPixels(8, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        if (pass >= 5) {
            GLubyte lower[4];
            glReadPixels(8, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lower);
            int expected = pass == 5 ? 45 : 180;
            if (lower[0] < expected - 2 || lower[0] > expected + 2) return 1;
            if (pass == 5 && !check_shadow_edges(113)) return 1;
        }
        printf("pass %d: %u %u %u\n", pass, pixel[0], pixel[1], pixel[2]);
        if (glGetError() != GL_NO_ERROR || pixel[0] != pixel[1] || pixel[1] != pixel[2] ||
            (authored ? pixel[0] < 178 || pixel[0] > 182 : pixel[0] > 2))
            return 1;
    }
    /* The BSP foliage normal points towards the sun even though its triangles
       face the camera. A flat normal map must still use that authored normal. */
    GLuint worldMaps[8] = {0};
    glGenTextures(4, &worldMaps[3]);
    for (int i = 3; i <= 6; ++i) {
        const GLubyte sample[] = {i == 5 ? 255 : 0, 0, 0, 0};
        glActiveTexture(GL_TEXTURE2 + i);
        glBindTexture(GL_TEXTURE_2D, worldMaps[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, sample);
    }
    glActiveTextureARB(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, worldMaps[3]);
    webgl2_glEnable(GL_TEXTURE_2D);
    glClientActiveTextureARB(GL_TEXTURE1);
    glEnableClientState(0x8078);
    glTexCoordPointer(2, GL_FLOAT, 0, texcoords);
    glClientActiveTextureARB(GL_TEXTURE0);
    glActiveTextureARB(GL_TEXTURE0);
    webgl2_set_world_material(worldMaps, zero, sun, white, 1, zero, zero);
    for (int draw = 0; draw < 5; ++draw) {
        webgl2_set_shadow_pass(draw == 2 ? shadow : 0, NULL);
        webgl2_set_model_probe(NULL, 0, 0, NULL, NULL, 0, NULL, NULL, NULL);
        if (draw >= 1 && draw <= 3)
            webgl2_set_world_frame(tangents[0], binormals[0], normals[0], sizeof(normals[0]), identity);
        webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        GLubyte pixel[4];
        glReadPixels(8, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        printf("world frame %d: %u %u %u\n", draw, pixel[0], pixel[1], pixel[2]);
        int expected = draw >= 1 && draw <= 3 ? 255 : 0;
        GLubyte lower[4];
        glReadPixels(8, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lower);
        if (lower[0] != (draw == 2 ? 64 : expected)) return 1;
        if (draw == 2 && !check_shadow_edges(160)) return 1;
        if (draw == 2) {
            /* Switching from opaque lightmaps to a cutout must restore
             * alpha rejection, then reuse the opaque program. */
            GLint opaque, tested, again;
            glGetIntegerv(GL_CURRENT_PROGRAM, &opaque);
            webgl2_glEnable(0x0BC0); /* GL_ALPHA_TEST */
            glAlphaFunc(GL_NEVER, 0);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
            glGetIntegerv(GL_CURRENT_PROGRAM, &tested);
            GLubyte rejected[4];
            glReadPixels(8, 12, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rejected);
            webgl2_glDisable(0x0BC0);
            webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
            glGetIntegerv(GL_CURRENT_PROGRAM, &again);
            printf("opaque, cutout, opaque programs %d %d %d\n", opaque, tested, again);
            if (opaque == tested || again != opaque || rejected[0] || !check_shadow_edges(160))
                return 1;
        }
        if (glGetError() != GL_NO_ERROR || pixel[0] != expected || pixel[1] != expected || pixel[2] != expected)
            return 1;
    }
    webgl2_forget_material_texture(shadow);
    glDeleteTextures(1, &shadow);
    glActiveTextureARB(GL_TEXTURE1);
    webgl2_glDisable(GL_TEXTURE_2D);
    glClientActiveTextureARB(GL_TEXTURE1);
    glDisableClientState(0x8078);
    glClientActiveTextureARB(GL_TEXTURE0);
    glActiveTextureARB(GL_TEXTURE0);

    /* A stale texture must not tint the alpha clear. Reuse the same surface
       for two lights and test the edge of a two-texel falloff ramp. */
    {
        const GLubyte ramp[] = {255,255,255,255, 0,0,0,255};
        const GLubyte diffuse[] = {128,192,64,128};
        GLuint textures[2];
        glGenTextures(2, textures);
        for (int i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, textures[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, i ? 1 : 2, 1, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, i ? diffuse : ramp);
        }
        unsigned empty[8] = {0};
        webgl2_set_world_material(empty, zero, sun, white, 1, zero, zero);
        webgl2_set_world_frame(normals[0], tangents[0], binormals[0], sizeof(normals[0]), identity);
        float constants[6][4] = {[3] = {0.0625f,0.0625f,1,4}, [5] = {1,0.5f,0,1}};
        for (int i = 0; i < 3; ++i) {
            glClearColor(0,0,0,1);
            glClear(GL_COLOR_BUFFER_BIT);
            glColorMask(0,0,0,1);
            webgl2_set_material_shaders(NULL, "null.hlsl", constants);
            webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
            glColorMask(1,1,1,0);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE_MINUS_DST_ALPHA, GL_ONE);
            constants[3][3] = i == 2 ? 1 : 4;
            webgl2_set_material_shaders(NULL, "l_point.hlsl", constants);
            webgl2_set_point_pass(textures[0], i == 1);
            webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
            glDisable(GL_BLEND);
            glColorMask(1,1,1,1);
            GLubyte rgb[4];
            glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgb);
            printf("point light %d: %u %u %u\n", i, rgb[0], rgb[1], rgb[2]);
            if (glGetError() != GL_NO_ERROR || rgb[0] != (i == 0 ? 128 : i == 1 ? 64 : 0) ||
                rgb[1] != (i == 0 ? 96 : i == 1 ? 48 : 0) || rgb[2] != 0) return 1;
        }
        webgl2_set_material_shaders(NULL, NULL, NULL);
        webgl2_forget_material_texture(textures[0]);
        glDeleteTextures(2, textures);
        glBindTexture(GL_TEXTURE_2D, maps[0]);
    }

    /* Only the +Z faces contain light. Independent channels exercise both samplers. */
    struct WebModelLightingTextures lighting = {0};
    glGenTextures(2, lighting.weight_cubes);
    for (int i = 0; i < 2; ++i) {
        glActiveTexture(GL_TEXTURE10 + i);
        glBindTexture(GL_TEXTURE_CUBE_MAP, lighting.weight_cubes[i]);
        for (int face = 0; face < 6; ++face) {
            GLubyte weight[4] = {0};
            if (face == GL_TEXTURE_CUBE_MAP_POSITIVE_Z - GL_TEXTURE_CUBE_MAP_POSITIVE_X)
                weight[i] = i ? 192 : 64;
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA, 1, 1, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, weight);
        }
    }
    glActiveTexture(GL_TEXTURE0);
    float colors[24] = {0};
    colors[0] = 1;   /* red, first cube, red channel */
    colors[13] = 1;  /* green, second cube, green channel */
    unsigned no_maps[8] = {0};
    webgl2_set_world_material(no_maps, zero, sun, white, 1, zero, zero);
    webgl2_set_model_probe(colors, 0, 0, identity, normals, sizeof(normals[0]), NULL, NULL, &lighting);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    GLubyte lit[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lit);
    printf("cube weights: %u %u %u\n", lit[0], lit[1], lit[2]);
    if (glGetError() != GL_NO_ERROR || lit[0] != 64 || lit[1] != 192 || lit[2] != 0)
        return 1;
    /* Two probes share an atlas. +Z rotates towards the upper corner on all three axes. */
    GLubyte atlas[2][2][4][4] = {0};
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 2; x < 4; ++x) {
                int extra = (z && y && x == 3) ? 64 : 0;
                for (int c = 0; c < 4; ++c)
                    atlas[z][y][x][c] = (c == 3 ? 32 : 16 * (1 + c)) + extra;
            }
        }
    }
    struct WebModelLightingTextures rigid = {.base = {0.75f, 0.5f, 0.5f},
                                              .scale = {0.125f, 0.25f, 0.25f}};
    glGenTextures(1, &rigid.volume);
    glActiveTexture(GL_TEXTURE12);
    glBindTexture(GL_TEXTURE_3D, rigid.volume);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 4, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas);
    glActiveTexture(GL_TEXTURE0);
    const float overhead[] = {0, 0, 1};
    webgl2_set_world_material(no_maps, zero, overhead, white, 1, zero, zero);
    for (int ambient = 0; ambient < 2; ++ambient) {
        webgl2_set_model_probe(zero, 0, ambient, identity, normals, sizeof(normals[0]), NULL, NULL, &rigid);
        webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lit);
        printf("volume ambient=%d: %u %u %u\n", ambient, lit[0], lit[1], lit[2]);
        int red = ambient ? 64 : 176;
        if (glGetError() != GL_NO_ERROR || lit[0] != red || lit[1] != red + 16 || lit[2] != red + 32)
            return 1;
    }
    /* Two cached triangles use different probes in one indexed batch. Index 0 is padding. */
    struct CachedVertex { float normal[3]; unsigned short base[2]; } cached[7] = {0};
    const float triangles[7][3] = {{0}, {-1,-1,0}, {0,-1,0}, {-0.5f,1,0},
                                   {0,-1,0}, {1,-1,0}, {0.5f,1,0}};
    const unsigned short batch[] = {4,5,6,1,2,3};
    for (int i = 1; i < 7; ++i) {
        cached[i].normal[2] = 1;
        cached[i].base[0] = i <= 3 ? 8192 : 24576;
        cached[i].base[1] = 16384;
    }
    glDisableClientState(0x8078);
    glVertexPointer(3, GL_FLOAT, 0, triangles);
    rigid.vertex_base = cached[0].base;
    for (int ambient = 0; ambient < 2; ++ambient) {
        webgl2_set_model_probe(NULL, 0, ambient, identity, cached[0].normal, sizeof(cached[0]),
                               NULL, NULL, &rigid);
        glClearColor(1, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        webgl2_glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, batch);
        GLubyte left[4], right[4];
        glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, left);
        glReadPixels(12, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, right);
        printf("cached ambient=%d: %u %u %u / %u %u %u\n", ambient, left[0], left[1], left[2],
               right[0], right[1], right[2]);
        int red = ambient ? 64 : 176;
        if (glGetError() != GL_NO_ERROR || left[0] || left[1] || left[2] ||
            right[0] != red || right[1] != red + 16 || right[2] != red + 32)
            return 1;
    }
    /* Both passes share the material texture table. Only the detail pass reads
       the second texel at scaled U=0.6 and modulates it with the vertex color. */
    GLuint baseTexture, detailMaps[8] = {0};
    const GLubyte baseSample[] = {96,128,160,255};
    const GLubyte detailSamples[] = {0,0,0,0, 192,64,128,0};
    const float detailScale[] = {2,1};
    const float uvs[4][2] = {{0}, {.3f,0}, {.3f,0}, {.3f,0}};
    glGenTextures(1, &detailMaps[2]);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, detailMaps[2]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, detailSamples);
    glGenTextures(1, &baseTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, baseTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, baseSample);
    webgl2_glEnable(GL_TEXTURE_2D);
    glEnableClientState(0x8078);
    glTexCoordPointer(2, GL_FLOAT, 0, uvs);
    glVertexPointer(3, GL_FLOAT, 0, positions);
    const float tint[4][4] = {{0},{.5f,.5f,.5f,1},{.5f,.5f,.5f,1},{.5f,.5f,.5f,1}};
    glColorPointer(4, GL_FLOAT, 0, tint);
    glEnableClientState(0x8076);
    webgl2_set_world_material(detailMaps, detailScale, overhead, white, 1, zero, zero);
    webgl2_set_model_probe(zero, 1, 0, identity, normals, sizeof(normals[0]), NULL, NULL, NULL);
    for (int draw = 0; draw < 3; ++draw) {
        int detail = draw == 1;
        webgl2_set_material_pass(0, detail, 0, 0);
        webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lit);
        printf("model detail=%d: %u %u %u %u\n", detail, lit[0], lit[1], lit[2], lit[3]);
        if (glGetError() != GL_NO_ERROR || lit[0] != (detail ? 80 : 48) ||
            lit[1] != (detail ? 32 : 64) || lit[2] != 80 || lit[3] != 255)
            return 1;
    }
    /* The eye-offset sprite moves ahead of the stored depth without growing
       on screen. Both neighbors use the same material without the offset. */
    const float sprite[4][3] = {{0}, {-.5f,-1,0}, {1.5f,-1,0}, {-.5f,1,0}};
    const float projection[16] = {20,0,0,0, 0,20,0,0, 0,0,1,0, 0,0,10,20};
    glVertexPointer(3, GL_FLOAT, 0, sprite);
    glMatrixMode(0x1701); /* GL_PROJECTION */
    glLoadMatrixf(projection);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glClearDepthf(.625f);
    glClearColor(0,0,0,1);
    for (int draw = 0; draw < 3; ++draw) {
        int offset = draw == 1;
        webgl2_set_material_pass(0, 0, offset, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        GLubyte edge[4];
        glReadPixels(8,3,1,1,GL_RGBA,GL_UNSIGNED_BYTE,lit);
        glReadPixels(2,3,1,1,GL_RGBA,GL_UNSIGNED_BYTE,edge);
        printf("sprite eye offset=%d: %u %u %u, outside %u\n", offset, lit[0], lit[1], lit[2], edge[0]);
        if (glGetError() != GL_NO_ERROR || lit[0] != (offset ? 48 : 0) ||
            lit[1] != (offset ? 64 : 0) || lit[2] != (offset ? 80 : 0) || edge[0])
            return 1;
    }
    /* A direction ignores the camera translation. Three-component positions
       on either side of the draw must still get the implicit point W of 1. */
    const float directions[4][4] = {{0}, {-1,-1,1,0}, {3,-1,1,0}, {-1,3,1,0}};
    const float translated[16] = {1,0,0,0, 0,1,0,0, 0,0,0,1, 4,0,0,0};
    glDisable(GL_DEPTH_TEST);
    glLoadMatrixf(translated);
    for (int draw = 0; draw < 3; ++draw) {
        int components = draw == 1 ? 4 : 3;
        glVertexPointer(components, GL_FLOAT, sizeof(directions[0]), directions);
        glClear(GL_COLOR_BUFFER_BIT);
        webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lit);
        printf("position components=%d: %u %u %u\n", components, lit[0], lit[1], lit[2]);
        if (glGetError() != GL_NO_ERROR || lit[0] != (components == 4 ? 48 : 0) ||
            lit[1] != (components == 4 ? 64 : 0) || lit[2] != (components == 4 ? 80 : 0))
            return 1;
    }
    puts("PASS model tangent frame");
    return 0;
}
