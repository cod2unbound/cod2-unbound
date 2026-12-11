/* Included by src/PC/gfx_d3d/r_material_load_obj.c in the browser build (COD2_HOSTED). */
#include <emscripten.h>
static void Web_ReportShader(const char *name, const char *profile, int loaded)
{
    MAIN_THREAD_EM_ASM({ Module['shaderResult']?.(UTF8ToString($0), UTF8ToString($1), !!$2); },
                       name, profile, loaded);
}
