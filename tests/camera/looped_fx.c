/* Compile with the production entity source included so its private dispatch
 * can be exercised without initializing a renderer or a network session. */
#include "PC/cgame_mp/cg_ents_mp.c"
#include <assert.h>
#include <math.h>
#include <stdio.h>

/* No jump in a recording runs here. */
demoSeekStage_t cl_demoSeekStage;
cg_t cgArray[1];
unsigned char cgsArray[sizeof(cgs_t)] __attribute__((aligned(16)));
static centity_t emitter;
static char dispatched;
static int errors;

void Com_Printf(const char *fmt, ...) { ++errors; }
const vec_t Vec3DistanceSq(const vec_t *a, const vec_t *b)
{
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x*x + y*y + z*z;
}
void ByteToDir(int index, vec_t *up)
{
    assert(index == 1);
    up[0] = 0.6f; up[1] = 0.8f; up[2] = 0;
}
const vec_t Vec3Normalize(vec_t *v)
{
    float length = sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    for (int i = 0; i < 3; ++i) v[i] /= length;
    return length;
}

static void record(char effect, EffectTemplate *fx, const vec_t *origin)
{
    assert(dispatched == '-' && fx == cgs->fxs[1] && origin == emitter.lerpOrigin);
    dispatched = effect;
}
void FX_PlaySimpleEffect(EffectTemplate *fx, const vec_t *origin) { record('S', fx, origin); }
void FX_PlayEffect(EffectTemplate *fx, const vec_t *origin, const vec_t *forward)
{
    assert(forward == emitter.nextState.origin2);
    record('F', fx, origin);
}
void FX_PlayOrientedEffect(EffectTemplate *fx, const vec_t *origin, const vec_t *forward, const vec_t *up)
{
    assert(forward == emitter.nextState.origin2 && up[0] == 0 && up[1] == 1 && up[2] == 0);
    record('O', fx, origin);
}

static void CheckEmission(int time, char expected, int lastEmission)
{
    cg->time = time;
    dispatched = '-';
    CG_PlayLoopedFx(&emitter);
    assert(dispatched == expected && emitter.dl_time == lastEmission);
}
int main(void)
{
    cgs->fxs[1] = (EffectTemplate *)&emitter;
    emitter.nextState.scale = 1;
    emitter.nextState.angles2[1] = 20;
    CheckEmission(19, '-', 0);
    CheckEmission(20, 'S', 20);
    emitter.nextState.origin2[0] = 1;
    CheckEmission(87, 'F', 80);
    emitter.nextState.eventParm = 1;
    CheckEmission(10, 'O', 10);
    emitter.nextState.angles2[0] = 5;
    cg->refdef.vieworg[0] = 8;
    CheckEmission(30, 'O', 30);
    cg->predictedPlayerState.origin[0] = 5;
    cg->refdef.vieworg[0] = 0;
    CheckEmission(50, '-', 50);
    emitter.nextState.angles2[0] = 0;
    emitter.nextState.scale = 64;
    CheckEmission(70, '-', 70);
    assert(errors == 1);
    puts("looped FX dispatch, basis, timing and distance passed");
}
