/* Link with EffectsCore/FxUtil.c and universal/com_math.c on wasm32.
 * Use the same rotated entity and translated bone as macos_fx_primitives. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

extern Bool FX_GetBoneOrientation(const FxBoltInfo *, orientation_t *);
static const orientation_t pose = {
    .origin = {10, 20, 30},
    .axis = {{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}
};
static DObjAnimMat bone = {.quat = {0, 0, 0, 1}, .trans = {2, 3, 4}, .transWeight = 2};
static dvar_t disabled;
FxHelper theFxHelpers[1];
void FxHelper_FxHelper(const FxHelper *p) { (void)p; }
const dvar_t *fx_debugBolt = &disabled;
void *imp_colorRed, *imp_colorGreen, *imp_colorBlue;

void CG_GetDObjOrientation(int entity, orientation_t *out)
{
    assert(entity == 557);
    *out = pose;
}

DObj *Com_GetClientDObj(int entity, int client)
{
    assert(entity == 557 && client == 0);
    return (DObj *)&bone;
}

int DObjNumBones(const DObj *obj) { return 1; }
void CG_DObjCalcBoneGeneric(int entity, int client, int index)
{
    assert(entity == 557 && client == 0 && index == 0);
}
DObjAnimMat *DObjGetRotTransArray(const DObj *obj) { return &bone; }
void CL_AddDebugLine(const vec_t *a, const vec_t *b, const vec_t *color, int depth, int duration, int server)
{
    abort();
}

int main(void)
{
    FxBoltInfo bolt = {557, 0};
    orientation_t out;
    int failures = 0;
    for (; bolt.boneIndex >= -1; --bolt.boneIndex) {
        const vec3_t translated = {7, 22, 34};
        const float *expected = bolt.boneIndex == 0 ? translated : pose.origin;
        assert(FX_GetBoneOrientation(&bolt, &out));
        printf("bone %d origin %g %g %g\n", bolt.boneIndex, out.origin[0], out.origin[1], out.origin[2]);
        for (int i = 0; i < 3; ++i) {
            failures += out.origin[i] != expected[i];
            for (int j = 0; j < 3; ++j)
                failures += out.axis[i][j] != pose.axis[i][j];
        }
    }
    bolt.boneIndex = 1;
    assert(!FX_GetBoneOrientation(&bolt, &out));
    return failures != 0;
}
