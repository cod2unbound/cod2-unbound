/* Included by src/stubs/macos_compat.c in the browser build (COD2_HOSTED). */
#    ifdef __EMSCRIPTEN_PTHREADS__
/* SDL's EGL path creates the context on the page even when the canvas has
 * transferred to the game worker. WebGL must create and use it on its owner. */
static EMSCRIPTEN_WEBGL_CONTEXT_HANDLE worker_gl_context;

static int CreateWorkerContext(int stencil)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    attrs.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
    attrs.alpha = 0;
    attrs.depth = 1;
    attrs.stencil = stencil != 0;
    attrs.antialias = 0;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &attrs);
    if (ctx <= 0)
        return 0;
    if (emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS) {
        emscripten_webgl_destroy_context(ctx);
        return 0;
    }
    worker_gl_context = ctx;
    return 1;
}
#    endif
