/* Included by src/PC/gfx_d3d/r_rendercmds.c in the browser build (COD2_HOSTED). */
#if COD2_DRAW_TIMING
    extern void Web_FinishDrawTimings(void);
    Web_FinishDrawTimings();
#endif
    static int measure = -1;
    if (measure < 0)
        measure = MAIN_THREAD_EM_ASM_INT({ return typeof Module['renderFrame'] === 'function'; });
    if (measure) {
        /* Measure submission on the render thread. A busy page must not stall
         * a host or turn queued meter updates into near-zero frame times. */
        double timestamp = EM_ASM_DOUBLE({ return performance.timeOrigin + performance.now(); });
        MAIN_THREAD_ASYNC_EM_ASM({ Module['renderFrame']($0); }, timestamp);
    }
