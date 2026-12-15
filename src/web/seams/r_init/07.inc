/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
            extern const dvar_t *r_aspectRatio;
            extern void Web_ApplyDisplayRate(void);
            Web_ApplyDisplayRate();
            const float aspectRatios[] = {0, 4.0f / 3.0f, 16.0f / 10.0f, 16.0f / 9.0f};
            int aspect = r_aspectRatio->current.integer;
            if (!aspect) {
                /* Match R_SetNativeAspectRatio. The page preserves the canvas
                 * proportions even when the document enters fullscreen. */
                int ratio = (int)floorf(((float)height * 16.0f) / (float)width + 0.5f);
                aspect = ratio == 10 ? 2 : ratio > 9 ? 1 : 3;
            }
            if (aspect >= 1 && aspect <= 3) vidConfig.aspectRatioWindow = aspectRatios[aspect];
            /* The transferred canvas owns the framebuffer. Its DOM placeholder
             * can still expose the initial dimensions when the menu appears. */
            MAIN_THREAD_EM_ASM({
                Module['fitCanvas']?.($1, $2);
                Module['configureFullscreen']?.(!!$0);
            }, r_fullscreen->current.enabled, width, height);
