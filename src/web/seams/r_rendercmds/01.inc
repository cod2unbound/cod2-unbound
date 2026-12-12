/* Included by src/PC/gfx_d3d/r_rendercmds.c in the browser build (COD2_HOSTED). */
#if COD2_DRAW_TIMING
    extern void Web_FinishDrawTimings(void);
    Web_FinishDrawTimings();
#endif
    static int measure = -1;
    if (measure < 0)
        measure = MAIN_THREAD_EM_ASM_INT({ return typeof Module['renderFrame'] === 'function'; });
    if (measure)
        MAIN_THREAD_EM_ASM({ Module['renderFrame'](); });
