#ifndef COD2_WEB_FRAME_CLOCK_H
#define COD2_WEB_FRAME_CLOCK_H

typedef struct {
    double previous, candidate, interval;
    unsigned samples;
} WebRefreshClock;

/* Accept a new display rate after six consistent animation timestamps.
 * A single missed refresh or a background pause must not change the rate. */
static inline void Web_SampleRefresh(WebRefreshClock *clock, double timestamp)
{
    double delta = timestamp - clock->previous;
    clock->previous = timestamp;
    if (delta <= 0.0 || delta >= 100.0) {
        clock->samples = 0;
        clock->candidate = 0.0;
    } else if (delta < clock->candidate * 0.95 || delta > clock->candidate * 1.05) {
        clock->candidate = delta;
        clock->samples = 1;
    } else {
        clock->candidate += (delta - clock->candidate) * 0.25;
        if (clock->samples < 6) ++clock->samples;
        if (clock->samples == 6) clock->interval = clock->candidate;
    }
}

static inline int Web_ExceedsRefresh(const WebRefreshClock *clock, int cap)
{
    /* Negative means this worker has no animation callback. Allow a 2%
     * margin for nominal rates such as 60 FPS on a 59.94 Hz display. */
    return cap <= 0 || clock->interval < 0.0 || cap * clock->interval > 1020.0;
}

double Sys_WebFrameTime(int frameCap);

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
