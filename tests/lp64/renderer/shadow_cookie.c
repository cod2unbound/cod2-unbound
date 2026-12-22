/* A point of the caster must land on the texel the receiver looks up, for a target
 * whose first row is the bottom of the picture (OpenGL) and one whose first row is
 * the top (Windows Direct3D 9). Uses the production view, lookup and blur ranges. */
#include "common_types.h"
#include "imports.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "PC/gfx_d3d/r_shadowcookie.c"

#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
#define TOP_FIRST 1
#else
#define TOP_FIRST 0
#endif

GfxScene scene;
static GfxBackEndData backEndData;
GfxBackEndData *frontEndDataOut = &backEndData;
r_globals_t rg;
r_global_permanent_t rgp;
refimport_t ri;
static dvar_t lengthVar, casterVar;
const dvar_t *sc_length = &lengthVar, *sc_debugCasterCount = &casterVar;
static GfxViewParms view;
static GfxWorld testWorld;

void CG_UsedDObjCalcPose(const centity_t *cent) { (void)cent; }
void R_UpdateXModelBounds(GfxSceneEntity *sceneEnt, GfxEntity *ent) { (void)sceneEnt; (void)ent; }
GfxViewParms *R_AllocViewParms(void) { return &view; }
void R_FrustumClipPlanes(const D3DMATRIX *matrix, vec4_t *sides, int count, DpvsPlane *planes)
{ (void)matrix; (void)sides; (void)count; (void)planes; }
/* No caster surfaces and no receivers are submitted here. */
void CG_CullIn(const centity_t *cent) { (void)cent; assert(0); }
void R_SkinSceneEnt(GfxSceneEntity *sceneEnt, GfxEntity *ent) { (void)sceneEnt; (void)ent; assert(0); }
void R_AddXModelSurfaces(int entIndex) { (void)entIndex; assert(0); }
void R_DecomposeSort(unsigned int sort, int *entIndex, const Material **material, int *lmapIndex)
{ (void)sort; (void)entIndex; (void)material; (void)lmapIndex; assert(0); }

void Vec3Cross(const vec_t *a, const vec_t *b, vec_t *out)
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}
vec_t Vec3Normalize(vec_t *v)
{
    float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3; ++i) v[i] /= length;
    return length;
}
void MatrixMultiply44(const float (*a)[4], const float (*b)[4], float (*out)[4])
{
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            out[i][j] = 0;
            for (int k = 0; k < 4; ++k) out[i][j] += a[i][k] * b[k][j];
        }
}
void MatrixInverse44(const float *matrix, float *inverse) { memcpy(inverse, matrix, 64); }

static float Column(const D3DMATRIX *m, const float *p, int column)
{
    return p[0] * m->m[0][column] + p[1] * m->m[1][column] + p[2] * m->m[2][column] + m->m[3][column];
}

int main(void)
{
    static const float suns[][3] = { { .3f, .5f, .8f }, { -.7f, .2f, .6f }, { .05f, -.1f, .99f } };
    static const float points[][3] = { { 98, 41, 5 }, { 120, 60, 70 }, { 107, 52, 33 } };
    float largestMirror = 0;

    rgp.world = &testWorld;
    lengthVar.current.value = 200;
    scene.sceneEnts[0].curMins[0] = 95; scene.sceneEnts[0].curMaxs[0] = 125;
    scene.sceneEnts[0].curMins[1] = 38; scene.sceneEnts[0].curMaxs[1] = 64;
    scene.sceneEnts[0].curMins[2] = 0; scene.sceneEnts[0].curMaxs[2] = 72;
    for (int s = 0; s < 3; ++s) {
        ShadowCookieList list = { 0 };
        memcpy(testWorld.sunLight.position, suns[s], sizeof(suns[s]));
        Vec3Normalize(testWorld.sunLight.position);
        R_AddShadowCookie(&view, 0, 0, 1.0f, &list);
        assert(list.cookieCount == 1);
        for (int i = 0; i < 3; ++i) {
            float x = Column(&view.viewProjectionMatrix, points[i], 0);
            float y = Column(&view.viewProjectionMatrix, points[i], 1);
            float u = Column(&list.cookies[0].shadowLookupMatrix, points[i], 0);
            float v = Column(&list.cookies[0].shadowLookupMatrix, points[i], 1);
            /* where the rasterizer writes the point, as a texture coordinate */
            float drawnV = TOP_FIRST ? 0.5f - 0.5f * y : 0.5f + 0.5f * y;
            assert(fabsf(u - (0.5f + 0.5f * x)) < 1e-5f);
            if (fabsf(v - drawnV) >= 1e-5f)
                printf("sun %d point %d: drawn at v %.4f, looked up at v %.4f\n", s, i, drawnV, v);
            assert(fabsf(v - drawnV) < 1e-5f);
            largestMirror = fmaxf(largestMirror, fabsf(1 - 2 * drawnV));
        }
    }
    assert(largestMirror > 0.3f); /* a mirrored lookup would have been seen */

    /* RB_BlurShadowCookieCmd's two ranges: the first draw row must sample the first row. */
    static const float ranges[2][4] = SHADOW_BLUR_RANGES;
    static const float low[2] = { 0.01171875f, 0.00390625f }, high[2] = { 0.99609375f, 0.98828125f };
    for (int pass = 0; pass < 2; ++pass) {
        assert(ranges[pass][0] == low[pass] && ranges[pass][2] == high[pass]);
        assert(ranges[pass][1] == (TOP_FIRST ? low[pass] : 1 - low[pass]));
        assert(ranges[pass][3] == (TOP_FIRST ? high[pass] : 1 - high[pass]));
    }
    printf("shadow cookies: caster, lookup and blur agree for a %s-first target\n", TOP_FIRST ? "top" : "bottom");
    return 0;
}
