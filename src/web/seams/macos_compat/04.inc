/* Included by src/stubs/macos_compat.c in the browser build (COD2_HOSTED). */
    /* The canvas and its shared program cache live through vid_restart. */
    if (!sdl_gl_context) {
#        ifdef __EMSCRIPTEN_PTHREADS__
        if (!emscripten_is_main_runtime_thread()) {
            if (!CreateWorkerContext(inUseStencil))
                return (ContextRef)0;
            sdl_gl_context = (void *)(uintptr_t)worker_gl_context;
        } else
#        endif
            sdl_gl_context = SDL_GL_CreateContext(sdl_gl_window);
    }
