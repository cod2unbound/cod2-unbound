/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    /* Pace the requested cap without blocking browser input or audio. */
    int cap = com_maxfps->current.integer;
#if defined(COD2_CODX) && COD2_CODX
    cap = Cod2x_FrameFPS(cap);
#endif
    com_frameTime = Com_EventLoop();
    rawMsec = com_frameTime - com_lastFrameTime;
    if (!Sys_WebFrameDue(cap, rawMsec)) {
        if (rawMsec < 0) com_lastFrameTime = com_frameTime;
        return;
    }
    MatchSummary_Frame(rawMsec, cap > 0 && cap < 1000 ? 1000 / cap : 1, cap);
