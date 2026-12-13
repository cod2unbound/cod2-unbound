/* Included by src/stubs/macos_compat.c in the browser build (COD2_HOSTED). */
#    ifdef __EMSCRIPTEN_PTHREADS__
        if (worker_gl_context) {
            glGetIntegerv(GL_DEPTH_BITS, &got_depth);
            glGetIntegerv(GL_STENCIL_BITS, &got_stencil);
            got_db = 1;
        } else {
#    endif
