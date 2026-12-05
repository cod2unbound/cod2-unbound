#ifndef COD2_WEB_FRAME_CLOCK_H
#define COD2_WEB_FRAME_CLOCK_H

double Sys_WebFrameTime(void);

typedef struct {
    double previousCallback;
    double nextFrame;
    int cap;
} WebFrameClock;

/* The caller pumps events on every callback, including those between renders. */
static inline int Web_FrameDue(WebFrameClock *clock, int cap, double now)
{
    double elapsed = now - clock->previousCallback;
    clock->previousCallback = now;
    if (cap <= 0) {
        clock->cap = 0;
        return 1;
    }

    double interval = 1000.0 / cap;
    if (cap != clock->cap || now - clock->nextFrame >= interval || elapsed < 0)
        clock->nextFrame = now;
    clock->cap = cap;

    /* Use the callback nearest the deadline. At 60 Hz a callback a fraction
     * early should not make a 30 FPS frame wait another refresh. */
    if (elapsed > interval) elapsed = interval;
    if (elapsed >= 0 && now + 0.5 * elapsed < clock->nextFrame) return 0;
    clock->nextFrame += interval;
    return 1;
}

#endif
