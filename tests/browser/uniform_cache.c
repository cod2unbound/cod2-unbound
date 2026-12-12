/* Count actual uploads with a minimal GL stub. No context or game data is needed. */
#include <assert.h>
#include <string.h>

typedef int GLint;
typedef float GLfloat;
#define GL_FALSE 0
static int uploads, last_location, last_width;
static float last_values[32];

static void record(GLint location, int width, const GLfloat *values)
{
    assert(location >= 0);
    ++uploads;
    last_location = location;
    last_width = width;
    memcpy(last_values, values, width * sizeof(*values));
}

static void glUniform1i(GLint location, GLint x) { record(location, 1, (float[]){x}); }
static void glUniform3i(GLint location, GLint x, GLint y, GLint z) { record(location, 3, (float[]){x,y,z}); }
static void glUniform1f(GLint location, GLfloat x) { record(location, 1, &x); }
static void glUniform2fv(GLint location, int n, const float *v) { record(location, 2 * n, v); }
static void glUniform3fv(GLint location, int n, const float *v) { record(location, 3 * n, v); }
static void glUniform4fv(GLint location, int n, const float *v) { record(location, 4 * n, v); }
static void glUniformMatrix4fv(GLint location, int n, int transpose, const float *v)
{
    assert(!transpose);
    record(location, 16 * n, v);
}

#include "../../src/web/uniform_cache.h"

int main(void)
{
    /* Equal locations in two programs must keep independent state. */
    WebIntUniform world = {.location = 0}, hud = {.location = 0}, missing = {.location = -1};
    Web_SetInt(&missing, 1);
    Web_SetInt(&world, 0);
    assert(!uploads);
    Web_SetInt(&world, 1);
    Web_SetInt(&world, 1);
    Web_SetInt(&hud, 1);
    Web_SetInt(&hud, 0);
    Web_SetInt(&world, 1);
    assert(uploads == 3 && last_location == 0 && last_values[0] == 0);

    WebInt3Uniform maps = {.location = 4};
    Web_SetInt3(&maps, 1, 0, 0);
    Web_SetInt3(&maps, 1, 0, 0);
    Web_SetInt3(&maps, 1, 0, 1);
    assert(uploads == 5 && last_width == 3 && last_values[2] == 1);

    WebVectorUniform fog = {.location = 8}, alpha = {.location = 9};
    float color[] = {1, 1, 1, 1};
    Web_SetVec4(&fog, color);
    Web_SetVec4(&fog, (float[]){1, 1, 1, 1});
    color[3] = 0;
    Web_SetVec4(&fog, color);
    assert(uploads == 7 && last_width == 4 && last_values[3] == 0);
    Web_SetFloat(&alpha, -0.0f);
    Web_SetFloat(&alpha, -0.0f);
    Web_SetFloat(&alpha, 0.0f);
    assert(uploads == 9 && last_location == 9);

    WebMatrixUniform tex = {.location = 2}, view = {.location = 3};
    float matrices[2][16] = {{1}, {1}};
    Web_SetTextureMatrices(&tex, matrices);
    Web_SetTextureMatrices(&tex, matrices);
    matrices[1][15] = 2;
    Web_SetTextureMatrices(&tex, matrices);
    assert(uploads == 11 && last_width == 32 && last_values[31] == 2);
    Web_SetMatrix(&view, matrices[0]);
    Web_SetMatrix(&view, matrices[0]);
    assert(uploads == 12 && last_width == 16 && last_location == 3);
    WebVectorUniform scale = {.location = 1}, sun = {.location = 5};
    Web_SetVec2(&scale, color);
    Web_SetVec3(&sun, color);
    Web_SetVec2(&scale, color);
    Web_SetVec3(&sun, color);
    assert(uploads == 14 && last_width == 3 && last_location == 5);
    return 0;
}
