/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    /* Pace the requested cap without blocking browser input or audio. */
    static WebFrameClock browserClock;
    int cap = com_maxfps->current.integer;
#if defined(COD2_CODX) && COD2_CODX
    cap = Cod2x_FrameFPS(cap);
#endif
    double now = Sys_WebFrameTime(cap);
    com_frameTime = Com_EventLoop();
    rawMsec = com_frameTime - com_lastFrameTime;
    if (rawMsec < 0) {
        browserClock.cap = 0;
        com_lastFrameTime = com_frameTime;
        return;
    }
    if (rawMsec == 0 || !Web_FrameDue(&browserClock, cap, now)) return;
