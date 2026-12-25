/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
            extern void Web_ApplyDisplayRate(void);
            Web_ApplyDisplayRate();
            R_WebSetAspect(width, height);
            /* The transferred canvas owns the framebuffer. Its DOM placeholder
             * can still expose the initial dimensions when the menu appears. */
            MAIN_THREAD_EM_ASM({
                Module['fitCanvas']?.($1, $2);
                Module['configureFullscreen']?.(!!$0);
            }, r_fullscreen->current.enabled, width, height);
