/* Script movers: a time under one millisecond becomes 1 ms where the move's
 * length is divided by (g_scr_mover_mp.c), and BG_EvaluateTrajectory
 * (bg_misc.c) gives the start position, not "not a number", for a move of zero
 * length. Ordinary moves evaluate exactly as before. */
#include "common_types.h"
#include <math.h>
#include <setjmp.h>
#include <stdio.h>

static jmp_buf failure;
static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_Error(errorParm_t code, const char *fmt, ...)
{
    (void)code;
    (void)fmt;
    longjmp(failure, 1);
}
uintptr_t MacSystem_ImageOffset(const void *p) { return (uintptr_t)p; }
float Vec3NormalizeTo(const vec_t *v, vec_t *out)
{
    float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3; ++i)
        out[i] = length ? v[i] / length : 0;
    return length;
}

#include "mover_source.h"

static int finite3(const vec_t *v)
{
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

static void test_times(void)
{
    CHECK(ScriptMover_TimeToMsec(0.0004f) == 1);
    CHECK(ScriptMover_TimeToMsec(1e-8f) == 1);
    CHECK(ScriptMover_TimeToMsec(0.0009999f) == 1);
    /* Unchanged: zero, whole and fractional milliseconds, negatives. */
    CHECK(ScriptMover_TimeToMsec(0.0f) == 0);
    CHECK(ScriptMover_TimeToMsec(0.001f) == 1);
    CHECK(ScriptMover_TimeToMsec(0.0015f) == 1);
    CHECK(ScriptMover_TimeToMsec(0.05f) == (int)(0.05f * 1000.0f));
    CHECK(ScriptMover_TimeToMsec(0.3f) == (int)(0.3f * 1000.0f));
    CHECK(ScriptMover_TimeToMsec(2.0f) == 2000);
    CHECK(ScriptMover_TimeToMsec(-0.0004f) == 0);
    CHECK(ScriptMover_TimeToMsec(-1.0f) == -1000);
}

static void evaluate(trType_t type, int duration, int atTime, vec_t *out)
{
    trajectory_t tr;

    memset(&tr, 0, sizeof(tr));
    tr.trType = type;
    tr.trTime = 1000;
    tr.trDuration = duration;
    tr.trBase[0] = 10.0f;
    tr.trBase[1] = 20.0f;
    tr.trBase[2] = 30.0f;
    tr.trDelta[0] = 100.0f;
    if (setjmp(failure) == 0)
        BG_EvaluateTrajectory(&tr, atTime, out);
    else
        out[0] = out[1] = out[2] = NAN;
}

static void evaluate_delta(trType_t type, int duration, int atTime, vec_t *out)
{
    trajectory_t tr;

    memset(&tr, 0, sizeof(tr));
    tr.trType = type;
    tr.trTime = 1000;
    tr.trDuration = duration;
    tr.trDelta[0] = 100.0f;
    if (setjmp(failure) == 0)
        BG_EvaluateTrajectoryDelta(&tr, atTime, out);
    else
        out[0] = out[1] = out[2] = NAN;
}

static void test_trajectories(void)
{
    static const trType_t divided[] = { TR_ACCELERATE, TR_DECELERATE, TR_SINE };
    vec3_t v;
    size_t i;

    for (i = 0; i < sizeof(divided) / sizeof(divided[0]); ++i) {
        int at;
        for (at = 1000; at <= 1002; ++at) {
            evaluate(divided[i], 0, at, v);
            CHECK(finite3(v));
            CHECK(v[0] == 10.0f && v[1] == 20.0f && v[2] == 30.0f);
        }
    }
    evaluate_delta(TR_SINE, 0, 1000, v);
    CHECK(finite3(v));
    evaluate_delta(TR_SINE, 0, 1001, v);
    CHECK(finite3(v));

    /* Ordinary moves give the values they always gave. */
    evaluate(TR_ACCELERATE, 1000, 1500, v);
    CHECK(v[0] == 10.0f + 0.5f * 100.0f * 0.5f * 0.5f && v[1] == 20.0f && v[2] == 30.0f);
    evaluate(TR_ACCELERATE, 1000, 3000, v);
    CHECK(v[0] == 10.0f + 0.5f * 100.0f && v[1] == 20.0f);
    evaluate(TR_DECELERATE, 1000, 1500, v);
    CHECK(v[0] == 10.0f + 100.0f * 0.5f + -0.5f * 100.0f * 0.5f * 0.5f);
    evaluate(TR_LINEAR_STOP, 0, 1500, v);
    CHECK(v[0] == 10.0f && v[1] == 20.0f && v[2] == 30.0f);
    evaluate(TR_LINEAR_STOP, 1000, 1250, v);
    CHECK(v[0] == 10.0f + 25.0f);
}

int main(void)
{
    test_times();
    test_trajectories();
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
