/* Included by src/stubs/macos_compat.c in the browser build (COD2_HOSTED). */
#    ifdef __EMSCRIPTEN_PTHREADS__
    if (worker_gl_context) {
        glFlush();
        return;
    }
#    endif
