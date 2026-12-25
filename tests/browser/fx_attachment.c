/* Run with tests/browser/fx_attachment.py against a wasm32 build.
 * Use the same rotated entity and translated bone as macos_fx_primitives. */
#include "common_types.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

extern Bool FX_GetBoneOrientation(const FxBoltInfo *, orientation_t *);
extern scr_string_t *s_barrelTags[4];
scr_const_t scr_const;

static void check_barrel_tags(void)
{
    /* These point to script strings that are assigned after startup. */
    assert(s_barrelTags[0] == &scr_const.tag_flash);
    assert(s_barrelTags[1] == &scr_const.tag_flash_11);
    assert(s_barrelTags[2] == &scr_const.tag_flash_2);
    assert(s_barrelTags[3] == &scr_const.tag_flash_22);
}

extern void test_particle_axis(EffectPrimitive *, vec_t *, const vec_t *, vec3_t *);
extern void AxisTransformVector(vec3_t *, float, float, float, vec_t *);

float FxRange_GetVal(const FxRange *range) { assert(range->mMin == range->mMax); return range->mMin; }
const orientation_t *FxBoltFrame_GetOrientation(const FxBoltFrame *bolt) { abort(); }
void OrientationPosFromWorldPos(const orientation_t *pose, const vec_t *pos, vec_t *out) { abort(); }

static void check_debris_axis(void)
{
    /* Radial emission around a vertical cylinder. Local Z must point up. */
    PrimitiveTemplate pt = {0};
    pt.mSpawnFlags = 4 | 2;  /* orgOnCylinder and axisFromSphere */
    pt.mRadius = (FxRange){12, 12};
    EffectPrimitive prim = {.primTemp = &pt};
    vec3_t origin = {10, 20, 30}, position, velocity;
    vec3_t axis[3] = {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}};
    test_particle_axis(&prim, position, origin, axis);
    AxisTransformVector(axis, 90, 0, 400, velocity);
    printf("debris z velocity %g\n", velocity[2]);
    float dx = position[0] - origin[0], dy = position[1] - origin[1];
    assert(fabsf(dx * dx + dy * dy - 144.0f) < 0.001f);
    assert(fabsf(position[2] - 30.0f) < 0.001f);
    assert(fabsf(velocity[2] - 400.0f) < 0.001f);
}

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
    check_barrel_tags();
    check_debris_axis();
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
