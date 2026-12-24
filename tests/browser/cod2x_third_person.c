/* cg_thirdPersonMode 1 keeps the camera where it is instead of moving it in front of a wall.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/web/seams -I.
 * tests/browser/cod2x_third_person.c -sERROR_ON_UNDEFINED_SYMBOLS=0 -o view.js && node view.js */
#include "PC/cgame_mp/cg_view_mp.c"
#include <assert.h>
#include <stdio.h>

cg_t cgArray[1];
static dvar_t range, angle;
const dvar_t *cg_thirdPersonRange = &range, *cg_thirdPersonAngle = &angle;
static int setting, traces;
int Cod2x_GameVersion(void) { return 6; }
int Cod2x_ThirdPersonMode(void) { return setting; }
void AngleVectors(const vec_t *angles, vec_t *forward, vec_t *right, vec_t *up)
{
    forward[0] = 1;
    forward[1] = forward[2] = 0;
}
void CG_TraceCapsule(trace_t *trace, const vec_t *start, const vec_t *mins, const vec_t *maxs,
                     const vec_t *end, int skip, int mask)
{
    ++traces;
    memset(trace, 0, sizeof(*trace));
    trace->fraction = 0.5f;
}

static void camera(int value, int chase)
{
    memset(cg, 0, sizeof(*cg));
    cg->refdefViewAngles[0] = 20;
    setting = value;
    traces = 0;
    CG_OffsetThirdPersonView(60, 0, chase);
}

int main(void)
{
    range.current.value = 120;
    camera(1, 0);
    assert(traces == 0 && cg->refdef.vieworg[0] == -120 && cg->refdef.vieworg[2] == 68);
    assert(cg->refdefViewAngles[0] > 11.99f && cg->refdefViewAngles[0] < 12.01f);
    camera(0, 0);
    assert(traces == 2 && cg->refdef.vieworg[0] > -120);
    /* Following another player is not affected. */
    camera(1, 1);
    assert(traces == 2 && cg->refdef.vieworg[0] > -120);

    printf("CoD2x third-person view: pass\n");
    return 0;
}
