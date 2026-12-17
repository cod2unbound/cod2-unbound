/* The browser's side of engine functions that the Mac platform files
 * (src/Mac) leave to a COD2_HOSTED build: see src/headers/cod2_host.h. */
#include "common_types.h"
#include "imports.h"
#include "cod2_host.h"
#include <emscripten.h>
#include <emscripten/heap.h>
#include <stdlib.h>
#include <string.h>

/* src/Mac/Main/mac_configure.c */

EM_JS_DEPS(gpu_description, "$stringToUTF8");

/* Retail selects its GPU configuration before the game creates its GL context. */
EM_JS(void, Web_DetectVideoCard, (int descLimit, char *description), {
    if (descLimit <= 0) return;
    var renderer = 'Unknown GPU';
    var gl;
    try {
        var probe = typeof OffscreenCanvas === 'function'
            ? new OffscreenCanvas(1, 1) : document.createElement('canvas');
        gl = probe.getContext('webgl2');
        if (gl) {
            var info = gl.getExtension('WEBGL_debug_renderer_info');
            renderer = (info && gl.getParameter(info.UNMASKED_RENDERER_WEBGL)) ||
                       gl.getParameter(gl.RENDERER) || renderer;
        }
    } catch (error) {
        /* Context creation can be disabled by the browser. */
    } finally {
        if (gl) gl.getExtension('WEBGL_lose_context')?.loseContext();
    }
    stringToUTF8(renderer, description, descLimit);
})

/* Keep the JavaScript import and its caller in one translation unit so
 * the strict Wasm linker sees the Emscripten import attributes. */
void Sys_DetectVideoCard(int descLimit, char *description)
{
    Web_DetectVideoCard(descLimit, description);
}

/* src/Mac/Main/mac_syscon.c */
char *Sys_ConsoleInput(void)
{
    /* Browser console input arrives through SDL, without a terminal. */
    return NULL;
}

/* src/Mac/Tools/MacMSS_Object.c declares these. */
AIL_file_open_callback __ZN12CSoundObject13sOpenCallbackE;
AIL_file_close_callback __ZN12CSoundObject14sCloseCallbackE;
AIL_file_seek_callback __ZN12CSoundObject13sSeekCallbackE;
AIL_file_read_callback __ZN12CSoundObject13sReadCallbackE;

/* MessageBoxA (src/Mac/Tools/MacWin32.c) */
int Host_AskYesNo(const char *text)
{
    /* Browser builds can start without the loose localization.txt file. */
    const char *body = text ? text : "";
    if (!strcmp(body, "WIN_CONFIGURE_UPDATED_BODY"))
        body = "The recommended settings have changed. Apply them to this profile?";
    else if (!strcmp(body, "WIN_COMPUTER_CHANGE_BODY"))
        body = "Your hardware configuration has changed. Apply the recommended settings to this profile?";
    return MAIN_THREAD_EM_ASM_INT({
        return globalThis.confirm(UTF8ToString($0)) ? 6 : 7;
    }, body);
}

/* MacFeatures_GetMemorySizeInMB (src/Mac/Tools/MacFeatures.c) */
/* Keep the old estimate only when this startup used the new fallback.
 * A reported device memory change must still reach the retail prompt. */
static unsigned int previousHeapEstimateMB;

int Host_IsPreviousHeapEstimate(int savedMB)
{
    return savedMB > 0 && (unsigned int)savedMB == previousHeapEstimateMB;
}

unsigned int Host_MemorySizeInMB(void)
{
    int estimatedMB = EM_ASM_INT({
        const gib = typeof navigator === 'undefined' ? 0 : navigator['deviceMemory'];
        return Number.isFinite(gib) && gib > 0 ? Math.round(gib * 1024) : 0;
    });
    previousHeapEstimateMB = 0;
    if (estimatedMB > 0)
        return (unsigned int)estimatedMB;

    /* Firefox can omit deviceMemory. The initial 256 MiB Wasm heap excludes
     * the browser and graphics allocations and selects the lowest retail
     * texture tier. Use the 512 MiB recommendation row as a conservative
     * fallback for the desktop game, keeping any larger known heap. */
    unsigned int heapMB = (unsigned int)(emscripten_get_heap_size() >> 20);
    if (heapMB >= 512)
        return heapMB;
    previousHeapEstimateMB = heapMB;
    return 512;
}

/* CDirect3DVertexBuffer (src/Mac/DirectX_9/CDirect3DVertexBuffer.c) */
void *Host_AlignedZeroAlloc(size_t size)
{
    /* R_LockSkinnedCache requires a 16-byte-aligned base for each frame. */
    void *data = NULL;
    if (posix_memalign(&data, 16, size) == 0 && data)
        memset(data, 0, size);
    return data;
}
