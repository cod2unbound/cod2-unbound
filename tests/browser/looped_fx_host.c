/* Exercise the server builtin through the entity it hands to the snapshot system. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

extern void Scr_PlayLoopedFX(void);
static gentity_t emitter;
static float delay;
static int linked, added;

unsigned Scr_GetNumParam(void) { return 4; }
int Scr_GetInt(unsigned i) { assert(i == 0); return 7; }
float Scr_GetFloat(unsigned i) { assert(i == 1 || i == 3); return i == 1 ? delay : 5.0f; }
void Scr_GetVector(unsigned i, vec_t *out)
{
    assert(i == 2);
    out[0] = 1; out[1] = 2; out[2] = 3;
}
gentity_t *G_Spawn(void) { return &emitter; }
void G_SetOrigin(gentity_t *ent, const vec_t *v)
{
    assert(ent == &emitter && v[0] == 1 && v[1] == 2 && v[2] == 3);
}
const byte DirToByte(const vec_t *v) { assert(!v[0] && !v[1] && !v[2]); return 0; }
void SV_LinkEntity(gentity_t *ent) { assert(ent == &emitter); ++linked; }
void Scr_AddEntity(gentity_t *ent) { assert(ent == &emitter); ++added; }

/* These services are only used for errors or optional orientation arguments. */
void Scr_Error(const char *msg) { abort(); }
const char *va(const char *fmt, ...) { abort(); }
const vec_t Vec3Normalize(vec_t *v) { abort(); }
void SV_GetConfigstring(int index, char *out, int size) { abort(); }
void I_strncpyz(char *dest, const char *src, int size) { abort(); }

int main(void)
{
    /* Both half-millisecond inputs have exact binary representations. */
    const float seconds[] = {0.062f, 0.0625f, 0.063f, 0.187f, 0.1875f, 0.188f};
    const int millis[] = {62, 62, 63, 187, 188, 188};
    for (int i = 0; i < 6; ++i) {
        delay = seconds[i];
        emitter = (gentity_t){0};
        Scr_PlayLoopedFX();
        assert(linked == i + 1 && added == i + 1);
        assert(emitter.s.eType == 8 && emitter.s.scale == 7);
        assert(emitter.s.angles2[0] == 5);
        assert(emitter.s.angles2[1] == millis[i]);
    }
    puts("looped FX host repeat delays passed");
}
