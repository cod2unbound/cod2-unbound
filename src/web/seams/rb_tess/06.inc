/* Included by src/PC/gfx_d3d/rb_tess.c in the browser build (COD2_HOSTED). */
/* The skinned cache submits model BGRA directly. The dynamic tessellation
 * buffer expects ARGB and reverses the bytes when it uploads each vertex. */
static inline void RB_CopySkinnedVertices(byte *dst, const byte *src, int count,
                                          unsigned stride, unsigned colorOffset)
{
    for (int i = 0; i < count; ++i, dst += stride, src += stride) {
        unsigned int color;
        memcpy(&color, src + colorOffset, sizeof(color));
        color = __builtin_bswap32(color);
        memcpy(dst, src, stride);
        memcpy(dst + colorOffset, &color, sizeof(color));
    }
}
