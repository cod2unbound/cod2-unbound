/* Included by src/Mac/DirectX_9/D3DXShader.c in the browser build (COD2_HOSTED). */
#include "web/arb_program.h"

HRESULT D3DXGetShaderConstantTable(const void *function, void **out)
{
    if (!function || !out) return (HRESULT)0x80070057;
    *out = NULL;
    CD3DXConstantTableImpl *ct = calloc(1, sizeof(*ct));
    if (!ct) return (HRESULT)0x8007000e;
    ct->size = 32;
    ct->data = calloc(1, ct->size);
    if (!ct->data) { free(ct); return (HRESULT)0x8007000e; }
    ct->vtable = vtbl_CD3DXConstantTable;
    ct->refCount = 1;
    *out = ct;
    return 0;
}


enum WebArbProgram web_arb_identify(unsigned int target, const char *source, int length)
{
    const struct { unsigned int target; const char *arb; enum WebArbProgram kind; } programs[] = {
        {0x8620, arb_vs_sky, WEB_ARB_SKY_VERTEX},
        {0x8804, arb_ps_sky, WEB_ARB_SKY_FRAGMENT},
        {0x8620, arb_vs_simple, WEB_ARB_VERTEX},
        {0x8620, arb_vs_passthrough, WEB_ARB_VERTEX},
        {0x8620, arb_vs_lightmap, WEB_ARB_VERTEX},
        {0x8804, arb_ps_textured, WEB_ARB_TEXTURE},
        {0x8804, arb_ps_lightmap, WEB_ARB_LIGHTMAP},
        {0x8804, arb_ps_vertcolor, WEB_ARB_COLOR}
    };
    for (unsigned i = 0; i < sizeof(programs) / sizeof(programs[0]); ++i) {
        if (programs[i].target == target && (int)strlen(programs[i].arb) == length &&
            !memcmp(programs[i].arb, source, length))
            return programs[i].kind;
    }
    return WEB_ARB_UNKNOWN;
}
