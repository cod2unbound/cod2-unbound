/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    /* The cap is the one that 06.inc paced this frame with. */
    MatchSummary_Frame(rawMsec, cap > 0 && cap < 1000 ? 1000 / cap : 1, cap);
    LastMinute_Frame(com_frameTime, rawMsec);
