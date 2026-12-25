/* Included by src/PC/gfx_d3d/rb_tess.c in the browser build (COD2_HOSTED). */

static void RB_TESS_REGPARM3_SSE_ABI RB_AddQuadStampDx7(const vec_t *origin, const vec_t *left, const vec_t *up,
                                                        int nativeColor, float s0, float t0, float s1, float t1)
{
    RB_AddQuadStampDx7_impl(origin, left, up, nativeColor, s0, t0, s1, t1);
}
