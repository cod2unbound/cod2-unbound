#ifndef COD2_WEB_FRAME_CLOCK_H
#define COD2_WEB_FRAME_CLOCK_H

typedef struct {
    double previous, candidate, interval;
    unsigned samples;
    unsigned shortest, longest, elapsed, ticks;
} WebRefreshClock;

/* Accept a new display rate after at least six consistent animation intervals.
 * A single missed refresh or a background pause must not change the rate. */
static inline void Web_SampleRefresh(WebRefreshClock *clock, double timestamp)
{
    double delta = timestamp - clock->previous;
    clock->previous = timestamp;
    /* A whole-millisecond clock reports 60 Hz as 16, 17, 17 ms. These
     * intervals fail the 5% test below, leaving even a 125 FPS cap on the
     * display clock. Average adjacent integer durations over at least 64 ms
     * so a 1 ms rounding error stays inside the 2% margin. */
    if (delta > 0.0 && delta < 100.0 && delta == (unsigned)delta) {
        unsigned ms = (unsigned)delta;
        if (!clock->ticks || ms + 1 < clock->longest || ms > clock->shortest + 1) {
            clock->shortest = clock->longest = ms;
            clock->ticks = clock->elapsed = 0;
        }
        if (ms < clock->shortest) clock->shortest = ms;
        if (ms > clock->longest) clock->longest = ms;
        clock->elapsed += ms;
        if (++clock->ticks >= 6 && clock->elapsed >= 64) {
            clock->interval = (double)clock->elapsed / clock->ticks;
            clock->ticks = 0;
            return;
        }
    } else {
        clock->ticks = 0;
    }

    /* A precise clock can occasionally return an integer interval too. */
    if (delta <= 0.0 || delta >= 100.0) {
        clock->samples = 0;
        clock->candidate = 0.0;
    } else if (delta < clock->candidate * 0.95 || delta > clock->candidate * 1.05) {
        clock->candidate = delta;
        clock->samples = 1;
    } else {
        clock->candidate += (delta - clock->candidate) * 0.25;
        if (clock->samples < 6) ++clock->samples;
        if (clock->samples == 6 && !clock->ticks) clock->interval = clock->candidate;
    }
}

static inline int Web_ExceedsRefresh(const WebRefreshClock *clock, int cap)
{
    /* 0 follows the display, so only a cap can ask for more than it shows.
     * Without an animation callback Emscripten then keeps 60 frames a second. */
    if (cap <= 0) return 0;
    /* Negative means this worker has no animation callback. Allow a 2%
     * margin for nominal rates such as 60 FPS on a 59.94 Hz display. */
    return clock->interval < 0.0 || cap * clock->interval > 1020.0;
}

int Sys_WebFrameDue(int frameCap, int rawMsec);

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

static inline int Web_TimerDelay(const WebFrameClock *clock, double now)
{
    /* Emscripten subtracts this tick's work from the requested period.
     * Correct half the deadline error per tick. Full correction makes a
     * late wakeup alternate with a short frame on coarse browser timers. */
    if (clock->cap <= 0) return 1;
    double period = 1000.0 / clock->cap;
    double remaining = clock->nextFrame - now;
    double delay = (period + remaining) * 0.5;
    return delay < 1.0 ? 1 : (int)(delay + 0.5);
}

/* A browser takes frames faster than a slow graphics chip finishes them, whether
 * a timer or the display sets the pace, and every waiting frame shows the
 * player's hand later. Only a match on the screen has the limit: the menu has
 * its own, and a hidden host has to go on. */
static inline int Web_LimitsQueue(int hidden, int connection, int recording)
{
    return !hidden && connection == 8 /* CA_ACTIVE */ && !recording;
}

/* While the chip is the slow part, one frame is on it and the next one is ready long before it is wanted: the
 * player's hand is read early and then waits. So the next frame starts later, as late as the last frames say it may:
 * after the shortest time of the chip, less the longest work of the game's thread, less a margin. The chip must never
 * be out of work. When it was, the margin grows at once, and it shrinks again slowly. */
enum { WEB_HOLD_FRAMES = 12, WEB_HOLD_MARGIN = 4, WEB_HOLD_MOST = 24 };
typedef struct {
    double chip[WEB_HOLD_FRAMES], work[WEB_HOLD_FRAMES];
    double lastDone, started, margin;
    unsigned chips, works;
    int behind; /* The newest frame was handed over while the chip had another one. */
} WebFrameHold;

/* Frames that the chip has finished since the last look, seen at now. */
static inline void Web_HoldDone(WebFrameHold *hold, int frames, double now)
{
    if (frames <= 0) return;
    /* Only from one end to the next with work in between is it the time of the chip. */
    if (hold->lastDone > 0.0 && hold->behind)
        hold->chip[hold->chips++ % WEB_HOLD_FRAMES] = (now - hold->lastDone) / frames;
    hold->lastDone = now;
}

/* A frame has been handed over; left are the frames the chip still had before it. */
static inline void Web_HoldHanded(WebFrameHold *hold, int left, double now)
{
    hold->work[hold->works++ % WEB_HOLD_FRAMES] = now - hold->started;
    if (hold->margin < WEB_HOLD_MARGIN) hold->margin = WEB_HOLD_MARGIN;
    if (!left) {
        if (hold->behind && hold->margin < WEB_HOLD_MOST) hold->margin += 4.0;
        hold->chips = 0;
    } else if (hold->margin > WEB_HOLD_MARGIN) {
        hold->margin -= 0.05;
    }
    hold->behind = left > 0;
}

/* Whether the next frame may start: waiting frames are on the chip or before it. */
static inline int Web_HoldOver(const WebFrameHold *hold, int waiting, double now)
{
    if (waiting != 1 || !hold->behind || hold->chips < WEB_HOLD_FRAMES || hold->works < WEB_HOLD_FRAMES) return 1;
    double chip = hold->chip[0], work = hold->work[0];
    for (int i = 1; i < WEB_HOLD_FRAMES; ++i) {
        if (hold->chip[i] < chip) chip = hold->chip[i];
        if (hold->work[i] > work) work = hold->work[i];
    }
    return now - hold->lastDone >= chip - work - hold->margin;
}

/* One callback: whether a frame starts, and when to call again (-1: with the
 * display). A frame that waits for the chip keeps its place on a cap's clock. */
static inline int Web_StepFrame(WebFrameClock *clock, int cap, double now, int timer, int ready, int moved, int *interval)
{
    /* A refresh carries the time it began, which can be before the last look. */
    if (now < clock->previousCallback && now > clock->previousCallback - 20.0) now = clock->previousCallback;
    int due = ready && moved && Web_FrameDue(clock, cap, now);
    /* FrameDue goes by the time since the last callback, also one that only waited. */
    if (!ready) clock->previousCallback = now;
    /* The chip gets free between two refreshes. One that waited for the next refresh would lose frames. */
    *interval = !ready ? 2 : timer ? Web_TimerDelay(clock, now) : -1;
    return due;
}

#endif
