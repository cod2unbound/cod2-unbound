/* The game's rarer shaders in the browser's own programs, without any game file: flags, the saved
 * screen of a concussion, falling snow, the planted bomb, moving treads and the sea. Compile with
 * webgl2_compat.c and run on a WebGL 2 canvas. */
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "webgl2_compat.h"

extern void Host_ForgetVertexBuffer(const void *data);
extern void webgl2_set_view_origin(const float origin[3]);

static const float positions[4][3] = {{0}, {-1, -1, 0}, {3, -1, 0}, {-1, 3, 0}};
static const float texcoords[4][2] = {{0}, {0, 0}, {2, 0}, {0, 2}};
static const float normals[4][3] = {{0}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
static const float none[24] = {0}, white[] = {1, 1, 1}, front[] = {0, 0, 1}, behind[] = {0, 0, -1};
static const unsigned short indices[] = {1, 2, 3};
static float constants[64][4];
static int failures;

static void picture(int red, int green, int blue, int alpha)
{
    const GLubyte pixel[4] = {red, green, blue, alpha};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
}

static int column = 8, tolerance = 2;

static void draw(const char *what, int red, int green, int blue, int alpha)
{
    GLubyte got[4];
    const int want[4] = {red, green, blue, alpha};
    int wrong = 0;
    glClearColor(1, 0, 1, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    webgl2_glDrawElements(GL_TRIANGLES, 3, GL_UNSIGNED_SHORT, indices);
    glReadPixels(column, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, got);
    for (int i = 0; i < 4; ++i)
        wrong |= abs(got[i] - want[i]) > tolerance;
    wrong |= glGetError() != GL_NO_ERROR;
    printf("%s %s: %d %d %d %d\n", wrong ? "FAIL" : "ok", what, got[0], got[1], got[2], got[3]);
    if (wrong) printf("     expected %d %d %d %d\n", red, green, blue, alpha);
    failures += wrong;
}

static void sun(const float *direction)
{
    static const unsigned maps[8] = {0};
    webgl2_set_world_material(maps, none, direction, white, 1, none, none);
    webgl2_set_model_probe(none, 1, 0, identity, normals, sizeof(normals[0]), NULL, NULL, NULL);
}

/* What the flag program is meant to do, worked out here a second time. */
static void cloth(float seconds, float u, float v, float *lift, float lean[2])
{
    static const float waves[3][4] = {{1.73f, 4, 0.9f, 1.5f}, {0.75f, -10, 1.5f, 0.6f}, {0.31f, 15, 1.2f, 0.34f}};
    const float turn = 2 * M_PI;
    float slope[2] = {0};
    *lift = 0;
    for (int i = 0; i < 3; ++i) {
        float angle = waves[i][1] * M_PI / 180;
        float along = turn / waves[i][0] * cosf(angle), down = turn / waves[i][0] * sinf(angle);
        float phase = along * (1 - u) + down * (1 - v) + turn * seconds * waves[i][2];
        *lift += waves[i][3] * sinf(phase);
        slope[0] += waves[i][3] * along * cosf(phase);
        slope[1] += waves[i][3] * down * cosf(phase);
    }
    lean[0] = atanf(slope[0] / turn);
    lean[1] = atanf(slope[1] / turn);
}

static void flags(GLuint white_picture)
{
    /* The cloth covers the right half. Its normal points right, so a wave moves its left edge. */
    static const float half[4][3] = {{0}, {0, -4, 0}, {8, 0, 0}, {0, 4, 0}};
    static const float corner[4][2] = {{0}, {0.3f, 0.6f}, {0.3f, 0.6f}, {0.3f, 0.6f}};
    static const float right[4][3] = {{0}, {0.1f, 0, 0}, {0.1f, 0, 0}, {0.1f, 0, 0}};
    static const float across[4][3] = {{0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
    static const float upward[4][3] = {{0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}};
    static const float side[] = {1, 0, 0};
    static const unsigned maps[8] = {0};
    float seconds = 0.4f, lift, lean[2];
    cloth(seconds, 0.3f, 0.6f, &lift, lean);
    int edge = (int)floorf(8 + 8 * 5 * lift * 0.1f + 0.5f);
    printf("the cloth's edge moves to column %d\n", edge);
    if (abs(edge - 8) < 2 || edge < 2 || edge > 14) { puts("FAIL: a time that shows nothing"); ++failures; }
    constants[2][3] = seconds;
    glVertexPointer(3, GL_FLOAT, 0, half);
    glTexCoordPointer(2, GL_FLOAT, 0, corner);
    webgl2_set_world_material(maps, none, side, white, 1, none, none);
    webgl2_set_model_probe(none, 1, 0, identity, right, sizeof(right[0]), NULL, NULL, NULL);
    picture(200, 100, 50, 255);
    webgl2_set_material_shaders("lprobe_flag_s", "lprobe_flag_a_s", constants);
    glColor4f(1, 1, 1, 0);
    column = 7;
    draw("flag at its pole, left of the edge", 255, 0, 255, 0);
    column = 8;
    draw("flag at its pole", 200, 100, 50, 255);
    glColor4f(1, 1, 1, 1);
    column = edge - 1;
    draw("waving flag, left of the edge", 255, 0, 255, 0);
    column = edge;
    draw("waving flag", 200, 100, 50, 255);

    /* A muzzle flash lights the cloth where it is, not where the model has it. */
    constants[3][0] = 100; constants[3][3] = 1000;
    for (int i = 0; i < 3; ++i) constants[5][i] = 1;
    webgl2_set_world_frame(right[0], across[0], upward[0], sizeof(right[0]), identity);
    webgl2_set_material_shaders("l_point_flag", "l_point_flag", constants);
    webgl2_set_point_pass(white_picture, 0);
    column = edge - 1;
    draw("point light, left of the edge", 255, 0, 255, 0);
    column = edge;
    webgl2_set_model_probe(none, 1, 0, identity, right, sizeof(right[0]), across[0], upward[0], NULL);
    float bent[2] = {lean[0] + 0.1f * sqrtf(fabsf(1 - lean[0] * lean[0] - lean[1] * lean[1])), lean[1]};
    float facing = fabsf(bent[0]) / sqrtf(bent[0] * bent[0] + bent[1] * bent[1]);
    if (bent[0] < 0) facing = 0;
    tolerance = 4;
    draw("point light on the waving flag", 200 * facing, 100 * facing, 50 * facing, 255);

    /* The cloth leans with the wave, and the sun with it. Half as loose, half as much. */
    glMatrixMode(0x1700); /* GL_MODELVIEW */
    glLoadIdentity();
    glScalef(1, 1, 0.01f);
    glVertexPointer(3, GL_FLOAT, 0, positions);
    column = 8;
    webgl2_set_world_material(maps, none, front, white, 1, none, none);
    webgl2_set_model_probe(none, 1, 0, identity, normals, sizeof(normals[0]), across[0], upward[0], NULL);
    webgl2_set_material_shaders("lprobe_flag_s", "lprobe_flag_a_s", constants);
    glColor4f(1, 1, 1, 0.5f);
    float out = sqrtf(fabsf(1 - 0.25f * (lean[0] * lean[0] + lean[1] * lean[1])));
    draw("sun on the leaning cloth", 200 * out, 100 * out, 50 * out, 255);
    glLoadIdentity();
    tolerance = 2;
    webgl2_set_model_probe(NULL, 0, 0, NULL, NULL, 0, NULL, NULL, NULL);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    glTexCoordPointer(2, GL_FLOAT, 0, texcoords);
    glColor4f(1, 1, 1, 1);
}

static void snow(void)
{
    typedef struct { float at[3], corner[2]; } Flake;
    static const Flake clouds[2][4] = {
        {{{0, 0, 0}, {0, 0}}, {{0, 0, 0}, {1, 0}}, {{0, 0, 0}, {1, 1}}, {{0, 0, 0}, {0, 1}}},
        {{{0, 0, 0.75f}, {0, 0}}, {{0, 0, 0.75f}, {1, 0}}, {{0, 0, 0.75f}, {1, 1}}, {{0, 0, 0.75f}, {0, 1}}}};
    static const unsigned short quad[] = {0, 1, 2, 0, 2, 3};
    static const float axes[4] = {1, 0, 0, 1}, tint[4] = {1, 0.5f, 1, 0.5f};
    const GLubyte roof[4] = {128, 0, 0, 0};
    GLuint outdoor, picture_name;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, (GLint *)&picture_name);
    glGenTextures(1, &outdoor);
    glBindTexture(GL_TEXTURE_2D, outdoor);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, roof);
    glBindTexture(GL_TEXTURE_2D, picture_name);
    picture(200, 100, 50, 255);
    for (int i = 0; i < 4; ++i) { constants[49][i] = axes[i]; constants[48][i] = tint[i]; }
    for (int i = 0; i < 2; ++i) {
        glVertexPointer(3, GL_FLOAT, sizeof(Flake), clouds[i][0].at);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Flake), clouds[i][0].corner);
        for (int covered = 0; covered < 2; ++covered) {
            GLubyte got[2][4];
            webgl2_set_material_shaders("particle_cloud", "particle_cloud", constants);
            webgl2_set_cloud_pass(covered ? outdoor : 0, covered ? identity : NULL);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            webgl2_glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, quad);
            glReadPixels(5, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, got[0]);
            glReadPixels(3, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, got[1]);
            int alpha = covered && !i ? 0 : 128;
            int wrong = abs(got[0][0] - 200) > 2 || abs(got[0][1] - 50) > 2 || abs(got[0][3] - alpha) > 2 ||
                        got[1][0] || glGetError();
            printf("%s snowflake %d%s: %d %d %d %d, beside it %d\n", wrong ? "FAIL" : "ok", i,
                   covered ? " with a roof map" : "", got[0][0], got[0][1], got[0][2], got[0][3], got[1][0]);
            failures += wrong;
        }
    }
    Host_ForgetVertexBuffer(clouds[1]);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    glVertexPointer(3, GL_FLOAT, 0, positions);
    glTexCoordPointer(2, GL_FLOAT, 0, texcoords);
    glDeleteTextures(1, &outdoor);
}

static void bomb(void)
{
    static const float sideways[4][3] = {{0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
    picture(51, 51, 51, 200);
    constants[2][2] = 0.25f;
    webgl2_set_material_shaders("objective_base", "objective_base", constants);
    webgl2_set_model_probe(none, 1, 0, identity, normals, sizeof(normals[0]), NULL, NULL, NULL);
    draw("bomb, facing the player", 178, 178, 89, 200);
    webgl2_set_model_probe(none, 1, 0, identity, sideways, sizeof(sideways[0]), NULL, NULL, NULL);
    draw("bomb, its edge", 45, 27, 0, 200);
    constants[2][2] = 0.75f;
    draw("bomb, its edge half a second later", 178, 178, 89, 200);
    webgl2_set_model_probe(NULL, 0, 0, NULL, NULL, 0, NULL, NULL, NULL);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    picture(200, 100, 50, 200);
    glColor4f(0, 0, 0, 0.5f);
    webgl2_set_constant_color(0xff804020);
    draw("DX7 bomb", 100, 25, 6, 100);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    glColor4f(1, 1, 1, 1);
}

static void treads(void)
{
    static const float low[4][2] = {{0}, {0.5f, 0.25f}, {0.5f, 0.25f}, {0.5f, 0.25f}};
    const GLubyte rows[2][4] = {{200, 0, 0, 255}, {0, 200, 0, 255}};
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, rows);
    glTexCoordPointer(2, GL_FLOAT, 0, low);
    constants[2][2] = 0.5f;
    webgl2_set_material_shaders("vertcol_simple", "vertcol_simple", constants);
    draw("a still tread", 200, 0, 0, 255);
    webgl2_set_material_shaders("vertcol_simple_scroll", "vertcol_simple", constants);
    draw("a moving tread, half a second later", 0, 200, 0, 255);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    draw("the next pass", 200, 0, 0, 255);
    glTexCoordPointer(2, GL_FLOAT, 0, texcoords);
}

enum { SWELL = 16 };
static GLubyte swell[SWELL][SWELL];

static float wave(float u, float v)
{
    float x = u * SWELL - 0.5f, y = v * SWELL - 0.5f;
    int left = floorf(x), low = floorf(y);
    float across = x - left, up = y - low, sum = 0;
    for (int i = 0; i < 4; ++i)
        sum += (i & 1 ? across : 1 - across) * (i & 2 ? up : 1 - up) *
               swell[(low + (i >> 1)) & (SWELL - 1)][(left + (i & 1)) & (SWELL - 1)];
    return sum / 255;
}

static float height(float u, float v)
{
    return wave(u, v) + 0.6f * wave(3.7f * u, 3.7f * v) + 0.36f * wave(13.69f * u, 13.69f * v);
}

static void sea(void)
{
    static const float calm[4][2] = {{0}, {0.35f, 0.2f}, {0.35f, 0.2f}, {0.35f, 0.2f}};
    static const float color[] = {0.2f, 0.4f, 0.8f}, eye[] = {0.0625f, 0.0625f, 1}, fog[4] = {1, -3000, 1000, 0};
    static const float gray[] = {0.5f, 0.5f, 0.5f};
    static const unsigned maps[8] = {0};
    GLuint waves, cube, picture_name;
    GLubyte flat[4] = {128, 128, 128, 255};
    glGetIntegerv(GL_TEXTURE_BINDING_2D, (GLint *)&picture_name);
    glGenTextures(1, &waves);
    glBindTexture(GL_TEXTURE_2D, waves);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, flat);
    glBindTexture(GL_TEXTURE_2D, picture_name);
    glGenTextures(1, &cube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    for (int face = 0; face < 6; ++face) {
        /* Only the sky above, half in front of the water's own color. */
        const GLubyte sky[4] = {face == 4 ? 200 : 0, 0, 0, 128};
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, sky);
    }
    glTexCoordPointer(2, GL_FLOAT, 0, calm);
    webgl2_set_view_origin(eye);
    webgl2_set_world_material(maps, none, front, white, 1, none, none);
    for (int i = 0; i < 3; ++i) { constants[3][i] = i == 0; constants[5][i] = i == 2 ? 0.5f : 1; }
    glColor4f(1, 1, 1, 0.5f);
    webgl2_set_material_shaders("water_l_sun", "water_l_sun", constants);
    webgl2_set_water_pass(waves, 0, color);
    draw("sea with a flat reflection picture", 0, 0, 0, 128);
    webgl2_set_water_pass(waves, cube, color);
    draw("sea under a sky", 125, 51, 102, 128);
    constants[3][0] = 0; constants[3][2] = 1;
    webgl2_set_water_pass(waves, 0, color);
    draw("the sun in a calm sea", 255, 255, 128, 128);
    webgl2_set_world_material(maps, none, front, white, 1, fog, gray);
    draw("the same in fog", 159, 159, 128, 128);
    webgl2_set_world_material(maps, none, front, white, 1, none, none);

    /* A rough sea turns the sun's light away. */
    for (int y = 0; y < SWELL; ++y)
        for (int x = 0; x < SWELL; ++x) swell[y][x] = 128 + 100 * sinf(x * 0.8f + y * 0.5f);
    GLubyte pixels[SWELL * SWELL * 4];
    for (int i = 0; i < SWELL * SWELL * 4; ++i) pixels[i] = swell[i / 4 / SWELL][i / 4 % SWELL];
    glBindTexture(GL_TEXTURE_2D, waves);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SWELL, SWELL, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, picture_name);
    float u = 0.35f, v = 0.2f, step = 1 / 256.0f; /* straight below the eye nothing shifts */
    float dx = height(u + step, v) - height(u, v), dy = height(u, v + step) - height(u, v);
    float upright = 2 / (dx * dx + dy * dy + 1) - 1, glint = powf(upright, 64);
    printf("the sun's share in a rough sea: %.2f\n", glint);
    tolerance = 14;
    draw("the sun in a rough sea", 255 * glint, 255 * glint, 128 * glint, 128);
    tolerance = 2;

    /* 4*((0.75-0.5)*(1-0.5) + 2*(0.5-0.5)*...) with the half angle straight up, then the water's own cube. */
    const GLubyte normal[4] = {128, 128, 191, 255};
    glBindTexture(GL_TEXTURE_2D, waves);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, normal);
    glBindTexture(GL_TEXTURE_2D, picture_name);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    for (int pass = 0; pass < 2; ++pass) {
        const GLubyte half[4] = {128, 128, 255, 255}, own[4] = {51, 64, 77, 90}, other[4] = {0};
        glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
        for (int face = 0; face < 6; ++face) /* seen from above, the face below */
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         face != 5 ? other : pass ? own : half);
        webgl2_set_dx7_water_pass(pass ? 0 : waves, cube);
        if (pass) draw("DX7 sea, its color", 51, 64, 77, 90);
        else draw("DX7 sea, the sun on its waves", 127, 127, 127, 127);
        webgl2_set_material_shaders(NULL, NULL, NULL);
    }
    webgl2_set_material_shaders(NULL, NULL, NULL);
    glTexCoordPointer(2, GL_FLOAT, 0, texcoords);
    glColor4f(1, 1, 1, 1);
    glDeleteTextures(1, &waves);
    glDeleteTextures(1, &cube);
}

int main(void)
{
    enum { VERTEX_ARRAY = 0x8074, TEXTURE_COORD_ARRAY = 0x8078, ALPHA_TEST = 0x0BC0 };
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.alpha = 1;
    attrs.antialias = 0;
    attrs.premultipliedAlpha = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = emscripten_webgl_create_context("#canvas", &attrs);
    if (context <= 0 || emscripten_webgl_make_context_current(context) != EMSCRIPTEN_RESULT_SUCCESS ||
        !webgl2_prepare_programs()) {
        puts("FAIL: no WebGL 2, or a program did not link");
        return 1;
    }
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    webgl2_glEnable(GL_TEXTURE_2D);
    glViewport(0, 0, 16, 16);
    glEnableClientState(VERTEX_ARRAY);
    glEnableClientState(TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, positions);
    glTexCoordPointer(2, GL_FLOAT, 0, texcoords);

    /* Near its pole a flag stores little opacity. It is solid all the same, and lit on both sides. */
    picture(200, 100, 50, 255);
    webgl2_glEnable(ALPHA_TEST);
    glAlphaFunc(GL_GEQUAL, 128 / 255.0f);
    glColor4f(1, 1, 1, 0.1f);
    webgl2_set_material_shaders("lprobe_s", "lprobe_a_s", constants);
    sun(front);
    draw("a cutout with little opacity is left out", 255, 0, 255, 0);
    webgl2_set_material_shaders("lprobe_flag_s", "lprobe_flag_a_s", constants);
    sun(front);
    draw("flag, sun on the front", 200, 100, 50, 255);
    sun(behind);
    draw("flag, sun behind the cloth", 200, 100, 50, 255);
    picture(200, 100, 50, 60);
    draw("flag, outside the cloth", 255, 0, 255, 0);
    webgl2_glDisable(ALPHA_TEST);
    picture(200, 100, 50, 255);
    glColor4f(1, 1, 1, 1);
    webgl2_set_material_shaders("lprobe_s", "lprobe_a_s", constants);
    sun(behind);
    draw("an ordinary model, sun behind it", 0, 0, 0, 255);
    webgl2_set_model_probe(NULL, 0, 0, NULL, NULL, 0, NULL, NULL, NULL);

    /* DX7 flags select the opacity of the picture. */
    webgl2_set_material_shaders(NULL, NULL, NULL);
    glColor4f(1, 1, 1, 0.5f);
    picture(200, 100, 50, 200);
    draw("DX7, both opacities", 200, 100, 50, 100);
    webgl2_set_texture_alpha(1);
    draw("DX7, the picture's opacity", 200, 100, 50, 200);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    draw("DX7, the next pass", 200, 100, 50, 100);

    /* 0.299*200 + 0.587*100 + 0.114*50 = 124.2, a quarter of it and three quarters of the color. */
    picture(200, 100, 50, 10);
    webgl2_set_material_shaders("shell_shock", "shell_shock", constants);
    draw("concussion, half faded", 181, 106, 69, 128);
    webgl2_set_material_shaders(NULL, NULL, NULL);
    GLuint blank;
    const GLubyte full[4] = {255, 255, 255, 255};
    glGenTextures(1, &blank);
    glBindTexture(GL_TEXTURE_2D, blank);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, full);
    glBindTexture(GL_TEXTURE_2D, texture);
    flags(blank);
    snow();
    bomb();
    treads();
    sea();
    puts(failures ? "FAIL" : "PASS game programs");
    return failures != 0;
}
