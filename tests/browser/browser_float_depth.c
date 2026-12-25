/* Run on a 16x16 WebGL 2 canvas. Compare the opaque DX9 float-Z producer
 * with the retail clip-space definition, including unequal vertex W. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "webgl2_compat.h"

extern void glBegin(unsigned mode);
extern void glTexCoord2f(float s, float t);
extern void glVertex3f(float x, float y, float z);
extern void glEnd(void);

/* A sparse, indexed opaque draw only needs xyz. Cutouts still need
 * the vertex alpha and texture coordinates from the full layout. */
static void check_indexed_depth(void)
{
    const float positions[10][4] = {
        [2] = {-6, -6, -6, 99}, [8] = {18, -6, -6, 99}, [9] = {-6, 18, -6, 99}
    };
    const unsigned short indices[] = {2, 8, 9};
    glEnableClientState(0x8074); /* GL_VERTEX_ARRAY */
    glVertexPointer(3, GL_FLOAT, sizeof(positions[0]), positions);
    webgl2_set_material_shaders(NULL, "floatz_build", NULL);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    GLint bytes;
    glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bytes);
    float pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_FLOAT, pixel);
    printf("indexed depth %.6f, position bytes %d\n", pixel[0], bytes);
    assert(pixel[0] == 3 && bytes == 3 * 3 * sizeof(float));

    const float uv[10][2] = {[2] = {0.5f, 0.75f}, [8] = {0.5f, 0.75f}, [9] = {0.5f, 0.75f}};
    glEnableClientState(0x8078); /* GL_TEXTURE_COORD_ARRAY */
    glTexCoordPointer(2, GL_FLOAT, 0, uv);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_set_material_shaders(NULL, "floatz_build_atest", NULL);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_FLOAT, pixel);
    assert(pixel[0] == 0);
    glDisableClientState(0x8078);
    glDisableClientState(0x8074);
    assert(glGetError() == GL_NO_ERROR);
}

static void check_triangle(const char *vertex, const char *shader, const float (*constants)[4], float w0, float w1, float w2, float expected)
{
    webgl2_set_material_shaders(vertex, shader, constants);
    glBegin(GL_TRIANGLES);
    glTexCoord2f(0.5f, 0.75f);
    glVertex3f(-w0, -w0, -w0);
    glVertex3f(3 * w1, -w1, -w1);
    glVertex3f(-w2, 3 * w2, -w2);
    glEnd();

    float pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_FLOAT, pixel);
    printf("%s read %.6f expected %.6f\n", shader, pixel[0], expected);
    assert(fabsf(pixel[0] - expected) < 0.00001f);
    assert(glGetError() == GL_NO_ERROR);
}

extern void webgl2_set_samples(int requested, int width, int height, int scene_alpha);

static GLuint draw_depth_attachment(void)
{
    GLint name;
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &name);
    if (name == GL_NONE) return 0;
    assert(name == GL_RENDERBUFFER);
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
    return (GLuint)name;
}

static void check_target_switches(GLuint texture, int samples)
{
    webgl2_set_samples(samples, 16, 16, 1);
    GLint scene, bound, actual_samples;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &scene);
    glGetIntegerv(GL_SAMPLES, &actual_samples);
    assert(scene && actual_samples == (samples == 1 ? 0 : samples));
    GLuint scene_depth = draw_depth_attachment();
    assert(scene_depth);

    GLuint read, missing;
    glGenFramebuffers(1, &read);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glGenTextures(1, &missing);
    glBindTexture(GL_TEXTURE_2D, missing);
    glBindTexture(GL_TEXTURE_2D, 0);
    assert(webgl2_set_float_z_texture(texture, 16, 16));
    GLuint depth = draw_depth_attachment();
    assert(depth && ((depth == scene_depth) == (samples == 1)));
    assert(!webgl2_set_float_z_texture(missing, 16, 16));
    assert(draw_depth_attachment() == depth);

    glLoadIdentity();
    glClearDepthf(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    webgl2_set_material_shaders(NULL, "floatz_build", NULL);
    for (int i = 0; i < 3; ++i) {
        float z = i == 1 ? -0.5f : 0.5f;
        glBegin(GL_TRIANGLES);
        glVertex3f(-1, -1, z);
        glVertex3f(3, -1, z);
        glVertex3f(-1, 3, z);
        glEnd();
    }
    float pixel[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_FLOAT, pixel);
    assert(pixel[0] == 0.25f);
    glDisable(GL_DEPTH_TEST);
    assert(webgl2_set_filter_texture(texture));
    assert(!draw_depth_attachment());
    assert(webgl2_set_float_z_texture(texture, 16, 16));
    assert(draw_depth_attachment() == depth);
    assert(webgl2_set_filter_texture(0));
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &bound);
    assert(bound == scene);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &bound);
    assert(bound == (GLint)read);
    assert(glGetError() == GL_NO_ERROR);
    glDeleteFramebuffers(1, &read);
    glDeleteTextures(1, &missing);
    printf("nearest depth and target switching passed at %dx AA\n", samples);
}

static void check_particle(GLuint depth, GLuint diffuse, GLuint outdoor, float surface_z,
                           float vertex_w, unsigned expected_alpha)
{
    float pixels[16 * 16];
    for (int i = 0; i < 16 * 16; ++i) pixels[i] = surface_z;
    glBindTexture(GL_TEXTURE_2D, depth);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 16, 16, GL_RED, GL_FLOAT, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);
    const float matrix[16] = {0,0,0,0, 0,0,0,0, 0,0,0,0, 0.5f,0.5f,0.75f,1};
    webgl2_set_feather_pass(depth, diffuse, 0.5f, outdoor, matrix, 2, 0);
    glBegin(GL_TRIANGLES);
    glVertex3f(-vertex_w, -vertex_w, -vertex_w);
    glVertex3f(3 * vertex_w, -vertex_w, -vertex_w);
    glVertex3f(-vertex_w, 3 * vertex_w, -vertex_w);
    glEnd();
    unsigned char rgba[4];
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    printf("particle depth %.2f surface %.2f alpha %u expected %u\n",
           vertex_w / 2, surface_z, rgba[3], expected_alpha);
    assert(rgba[0] == 255 && rgba[1] == 128 && rgba[2] == 64 && rgba[3] == expected_alpha);
    assert(glGetError() == GL_NO_ERROR);
}

static void check_particles(GLuint depth, const float projection[16])
{
    GLuint textures[3];
    glGenTextures(3, textures);
    glBindTexture(GL_TEXTURE_2D, textures[0]);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 16, 16);
    const unsigned char color[] = {255,128,64,200}, height[] = {128,0,0,255};
    for (int i = 1; i < 3; ++i) {
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 1, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                        i == 1 ? color : height);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    assert(webgl2_set_filter_texture(textures[0]));
    glLoadMatrixf(projection);
    glColor4f(1,1,1,1);
    check_particle(depth, textures[1], 0, 2, 4, 0);
    check_particle(depth, textures[1], 0, 3, 4, 100);
    check_particle(depth, textures[1], 0, 1, 4, 100);
    check_particle(depth, textures[1], 0, 8, 4, 200);
    check_particle(depth, textures[1], 0, 8, 1, 50);
    check_particle(depth, textures[1], textures[2], 8, 4, 99);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    webgl2_set_filter_texture(0);
    glDeleteTextures(3, textures);
}

int main(void)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    assert(emscripten_set_canvas_element_size("#canvas", 16, 16) == 0); /* every expected value below is for this size */
    int ctx = emscripten_webgl_create_context("#canvas", &attrs);
    assert(ctx > 0 && !emscripten_webgl_make_context_current(ctx));
    assert(emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float"));

    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R32F, 16, 16);
    glBindTexture(GL_TEXTURE_2D, 0);
    assert(webgl2_set_filter_texture(texture));

    /* GL clip Z is zero and W is -eye.z, hence D3D clip Z is W/2. */
    const float projection[16] = {1,0,0,0, 0,1,0,0, 0,0,0,-1, 0,0,0,0};
    glMatrixMode(0x1701); /* GL_PROJECTION */
    glLoadMatrixf(projection);
    check_triangle(NULL, "floatz_clear.hlsl", NULL, 1, 1, 1, 524288.0f * 1.732f);
    check_triangle(NULL, "floatz_build.hlsl", NULL, 64, 64, 64, 32);
    /* At pixel center (8.5, 8.5) the barycentric weights are 30/64,17/64,17/64. */
    check_triangle(NULL, "floatz_build", NULL, 2, 4, 8, 0.5f / (30.0f/128 + 17.0f/256 + 17.0f/512));
    /* The lower texel passes at exactly 128/255. The upper texel and a
     * lower vertex opacity must preserve the depth already in the target. */
    const unsigned char texels[] = {255,255,255,128, 255,255,255,127};
    GLuint mask;
    glGenTextures(1, &mask);
    glBindTexture(GL_TEXTURE_2D, mask);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    check_indexed_depth();
    const float constants[3][4] = {[2] = {0, 0, 0.5f, 0}};
    check_triangle(NULL, "floatz_build", NULL, 6, 6, 6, 3);
    check_triangle(NULL, "floatz_build_atest", constants, 4, 4, 4, 3);
    check_triangle("floatz_build_atest_scroll.hlsl", "floatz_build_atest.hlsl", constants, 4, 4, 4, 2);
    glColor4f(1, 1, 1, 0.75f);
    check_triangle("floatz_build_atest_scroll", "floatz_build_atest", constants, 8, 8, 8, 2);
    glDeleteTextures(1, &mask);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    webgl2_set_filter_texture(0);
    check_target_switches(texture, 1);
    check_target_switches(texture, 4);
    webgl2_set_samples(1, 16, 16, 0);
    check_particles(texture, projection);
    glDeleteTextures(1, &texture);
    puts("scene depth and cutout coverage passed");
    return 0;
}
