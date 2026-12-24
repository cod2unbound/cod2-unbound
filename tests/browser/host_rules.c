/* Run by host_rules.py. */
#include "PC/qcommon/port_debug.h" /* the developers' lines, as this build has them */
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cod2_platform.h" /* which build this is, and so which code of the game's files it takes */

#define __cdecl
typedef float vec_t, vec3_t[3];
typedef int qboolean;
typedef struct { int trType; } trajectory_t;
typedef struct { int number, eType; trajectory_t pos; } entityState_t;
typedef struct { int pm_type; vec3_t origin; } playerState_t;
typedef struct { playerState_t ps; } gclient_t;
typedef struct { entityState_t s; struct { vec3_t mins, maxs; } r; gclient_t *client; int handler; } gentity_t;
typedef struct { void (*touch)(gentity_t *, gentity_t *, int); } entityHandler_t;
typedef struct { int touch; } scr_const_t;

#if !COD2_HOSTED
int cod2_native_trace_enabled;
#endif
static struct { int time; } level;
static gentity_t g_entities[2];
static scr_const_t constants;
#define SCR_CONST() (&constants)
static int lines, near, touches;

static void take(gentity_t *self, gentity_t *other, int touch) { ++touches; }
static entityHandler_t handlers[2] = {{NULL}, {take}};
static void *imp_entityHandlers = handlers;
void Com_Printf(const char *format, ...) { ++lines; }
int CM_AreaEntities(const vec_t *mins, const vec_t *maxs, int *list, int count, int mask) { return list[0] = 1; }
void ShrinkBoundsToHeight(vec_t *mins, vec_t *maxs) {}
qboolean BG_PlayerTouchesItem(playerState_t *ps, entityState_t *item, int time) { return near; }
qboolean SV_EntityContact(const vec_t *mins, const vec_t *maxs, const gentity_t *ent) { return 0; }
qboolean Scr_IsSystemActive(int user) { return 0; }
void Scr_AddEntity(gentity_t *ent) {}
void Scr_Notify(gentity_t *ent, int name, int count) {}
#include "host_rules_source.h"

int main(void)
{
    /* A player stands on a weapon, with a full bag for the first half of the time. */
    gclient_t client = {0};
    g_entities[0].client = &client;
    g_entities[1].s.eType = 3;
    g_entities[1].handler = 1;
    for (int i = 0; i < 1000; ++i) {
        near = i >= 500;
        G_TouchTriggers(&g_entities[0]);
    }
    printf("%d of 1000 touches taken, %d lines in the log", touches, lines);
    assert(touches == 500 && !lines);

    /* The order of a sum decides its last bit. */
    uint32_t seed = 1, sum = 0;
    for (int i = 0; i < 10000; ++i) {
        float in[2][4][3], out[4][3];
        for (int k = 0; k < 24; ++k) {
            seed = seed * 214013 + 2531011;
            (&in[0][0][0])[k] = (float)(int32_t)seed / 1e7f;
        }
        MatrixMultiply43(in[0], in[1], out);
        for (int k = 0; k < 12; ++k) {
            uint32_t bits;
            memcpy(&bits, &out[k / 3][k % 3], 4);
            sum = (sum ^ bits) * 16777619;
        }
    }
    printf(", products %08x\n", (unsigned)sum);
    return 0;
}
