#ifndef COD2_WEB_UNIFORM_CACHE_H
#define COD2_WEB_UNIFORM_CACHE_H

#include <string.h>

/* Each linked program owns its uniforms. The linker's initial values are
 * zero, just like the static CompatProgram storage. Samplers and uniforms
 * with varying element counts are uploaded separately. */
typedef struct { GLint location, value; } WebIntUniform;
typedef struct { GLint location, value[3]; } WebInt3Uniform;
typedef struct { GLint location; GLfloat value[4]; } WebVectorUniform;
typedef struct { GLint location; GLfloat value[32]; } WebMatrixUniform;

static inline void Web_SetInt(WebIntUniform *u, GLint value)
{
    if (u->location >= 0 && u->value != value) {
        glUniform1i(u->location, value);
        u->value = value;
    }
}

static inline void Web_SetInt3(WebInt3Uniform *u, GLint x, GLint y, GLint z)
{
    if (u->location >= 0 && (u->value[0] != x || u->value[1] != y || u->value[2] != z)) {
        glUniform3i(u->location, x, y, z);
        u->value[0] = x;
        u->value[1] = y;
        u->value[2] = z;
    }
}

/* Compare the complete bit pattern, including signed zero. Copy the
 * values since the renderer reuses the same arrays across draws. */
static inline int Web_UpdateFloats(GLint location, GLfloat *saved, const GLfloat *value, size_t count)
{
    size_t bytes = count * sizeof(*saved);
    if (location < 0 || !memcmp(saved, value, bytes))
        return 0;
    memcpy(saved, value, bytes);
    return 1;
}

static inline void Web_SetFloat(WebVectorUniform *u, GLfloat value)
{
    if (Web_UpdateFloats(u->location, u->value, &value, 1))
        glUniform1f(u->location, value);
}

static inline void Web_SetVec2(WebVectorUniform *u, const GLfloat value[2])
{
    if (Web_UpdateFloats(u->location, u->value, value, 2))
        glUniform2fv(u->location, 1, value);
}

static inline void Web_SetVec3(WebVectorUniform *u, const GLfloat value[3])
{
    if (Web_UpdateFloats(u->location, u->value, value, 3))
        glUniform3fv(u->location, 1, value);
}

static inline void Web_SetVec4(WebVectorUniform *u, const GLfloat value[4])
{
    if (Web_UpdateFloats(u->location, u->value, value, 4))
        glUniform4fv(u->location, 1, value);
}

static inline void Web_SetMatrix(WebMatrixUniform *u, const GLfloat value[16])
{
    if (Web_UpdateFloats(u->location, u->value, value, 16))
        glUniformMatrix4fv(u->location, 1, GL_FALSE, value);
}

static inline void Web_SetTextureMatrices(WebMatrixUniform *u, const GLfloat value[2][16])
{
    if (Web_UpdateFloats(u->location, u->value, value[0], 32))
        glUniformMatrix4fv(u->location, 2, GL_FALSE, value[0]);
}

#endif
