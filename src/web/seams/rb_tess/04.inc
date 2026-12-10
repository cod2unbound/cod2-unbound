/* Included by src/PC/gfx_d3d/rb_tess.c in the browser build (COD2_HOSTED). */

static void RB_TESS_REGPARM3_SSE_ABI RB_AddLineDx7(const vec_t *start, const vec_t *end, float width,
                                                   D3DCOLOR nativeColor, float s0, float t0, float s1, float t1)
{
    RB_AddLineDx7_impl(start, end, width, nativeColor, s0, t0, s1, t1);
}
