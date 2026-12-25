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

/* The frames at the chip, oldest first, and what a frame costs in milliseconds:
 * the game's thread its work, the chip the time from when it could begin. */
typedef struct {
    double start[2];
    int count;
    double looked, lastDone, work, chip;
} WebChipQueue;

static inline double Web_ChipBegan(const WebChipQueue *queue)
{
    return queue->start[0] > queue->lastDone ? queue->start[0] : queue->lastDone;
}

static inline int Web_ChipBehind(const WebChipQueue *queue, double refresh)
{
    return refresh > 0.0 && queue->chip > refresh * 1.15;
}

/* The chip only says whether a frame is done, and the thread can ask only
 * between its own frames: a frame was done after the last look and before this
 * one. Believe the cost so far as long as it fits in between. */
static inline void Web_ChipLook(WebChipQueue *queue, int unfinished, double now)
{
    if (queue->count > unfinished) {
        const double began = Web_ChipBegan(queue);
        const double least = queue->looked - began, most = now - began;
        if (queue->chip < least) queue->chip += (least - queue->chip) * 0.25;
        else if (queue->chip > most) queue->chip += (most - queue->chip) * 0.25;
        queue->lastDone = queue->chip < least ? queue->looked : queue->chip > most ? now : began + queue->chip;
        queue->start[0] = queue->start[1];
        /* Of two frames at once the second tells nothing. */
        if (queue->count > unfinished + 1) queue->lastDone = now;
        queue->count = unfinished;
    }
    queue->looked = now;
}

/* A chip slower than the display always has a frame waiting, and that frame is
 * as old as its wait. Start it so that its work ends when the chip gets free:
 * the chip loses no time and the player's input is newer. A chip that keeps up
 * with the display only has the limit of two. The millisecond is for a page that
 * looks every 2 ms: rather a little early than a chip without work. */
static inline int Web_ChipReady(const WebChipQueue *queue, double refresh, double now)
{
    if (queue->count >= 2) return 0;
    if (!queue->count || !Web_ChipBehind(queue, refresh)) return 1;
    return Web_ChipBegan(queue) + queue->chip - now <= queue->work + 1.0;
}

static inline void Web_ChipStarted(WebChipQueue *queue, double start, double end)
{
    if (queue->count == 2) return;
    queue->start[queue->count++] = start;
    queue->work += (end - start - queue->work) * 0.2;
}

/* One callback: whether a frame starts, and when to call again (-1: with the
 * display). A frame that waits for the chip keeps its place on a cap's clock.
 * For a chip that is behind, look again before the next refresh. A cap that the
 * display can show stays on the refreshes. */
static inline int Web_StepFrame(WebFrameClock *clock, int cap, double now, int timer, int ready, int behind, int moved,
                                int *interval)
{
    int due = ready && moved && Web_FrameDue(clock, cap, now);
    /* FrameDue goes by the time since the last callback, also one that only waited. */
    if (!ready) clock->previousCallback = now;
    /* Don't spin on a full queue. */
    if (ready) *interval = timer ? Web_TimerDelay(clock, now) : -1;
    else *interval = timer || (behind && cap <= 0) ? 2 : -1;
    return due;
}

#endif
