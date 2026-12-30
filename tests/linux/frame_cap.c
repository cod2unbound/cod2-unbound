/* Timed integration test. Replace event delivery with a clock read and
 * observe the actual Linux absolute sleeps, including one interrupted wait. */
#include "common_types.h"
#include "platform/macos_system.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

extern int Sys_Milliseconds(void);
extern void Sys_WaitUntilMilliseconds(unsigned int target);

static dvar_t cap, dedicated;
static const dvar_t *com_maxfps = &cap, *com_dedicated = &dedicated;
static int com_frameTime, com_lastFrameTime, competitive, effective, expected;
static int polls, waits, sleeps, lateFrames, seen, retries;
static uint64_t targetNs, firstWake, overshoot[8192], marginMax;
static int frameStartSleeps, frameStartWaits;
static uint64_t lastSleepEnd, tailMax;

#if COD2_CODX
static int Cod2x_Competitive(void) { return competitive; }
#include "frame_helpers.h"
#endif

static int Com_EventLoop(void)
{
    ++polls;
    return Sys_Milliseconds();
}

static void NET_Sleep(int msec) { assert(!effective && !msec); }

static void LastMinute_Frame(int now, int rawMsec)
{
    assert(now == com_frameTime && rawMsec == now - com_lastFrameTime);
}

static void MatchSummary_Frame(int elapsed, int budget, int fps)
{
    assert(fps == effective && budget == expected && elapsed >= budget);
    assert(com_frameTime - com_lastFrameTime == elapsed);
    lateFrames += elapsed > budget;
    ++seen;
}

void MacFrameProbe_Wait(uint64_t start, uint64_t deadline, uint64_t end)
{
    assert(deadline > start && deadline - start <= 500000);
    if (!end) {
        targetNs = deadline;
    } else {
        assert(deadline == targetNs && end >= deadline);
        /* Each frame that waits must begin with a real sleep. */
        if (frameStartWaits == waits)
            assert(sleeps > frameStartSleeps);
        if (end - lastSleepEnd > tailMax)
            tailMax = end - lastSleepEnd;
        ++waits;
    }
}

extern int __real_clock_nanosleep(clockid_t, int, const struct timespec *, struct timespec *);
int __wrap_clock_nanosleep(clockid_t clock, int flags, const struct timespec *ts, struct timespec *left)
{
    assert(clock == CLOCK_MONOTONIC && flags == TIMER_ABSTIME);
    uint64_t wake = (uint64_t)ts->tv_sec * 1000000000 + ts->tv_nsec;
    assert(targetNs >= wake && targetNs - wake <= 500000);
    if (targetNs - wake > marginMax)
        marginMax = targetNs - wake;
    if (!retries) {
        firstWake = wake;
        ++retries;
        return EINTR;
    }
    if (retries == 1) {
        assert(wake == firstWake);
        ++retries;
    }
    int result = __real_clock_nanosleep(clock, flags, ts, left);
    if (!result) {
        uint64_t end = MacSystem_Nanoseconds();
        assert(end >= wake && sleeps < (int)(sizeof(overshoot) / sizeof(*overshoot)));
        lastSleepEnd = end;
        overshoot[sleeps++] = end - wake;
    }
    return result;
}

static int compare(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void measure(int requested, int limited, int fps, int budget)
{
    enum { frames = 100 };
    cap.current.integer = requested;
    competitive = limited;
    effective = fps;
    expected = budget;
    polls = waits = sleeps = lateFrames = seen = 0;
    marginMax = tailMax = 0;
    com_lastFrameTime = Sys_Milliseconds();
    uint64_t start = MacSystem_Nanoseconds();
    clock_t cpu = clock();
    for (int i = 0; i < frames; ++i) {
        int rawMsec, minMsec;
        frameStartSleeps = sleeps;
        frameStartWaits = waits;
#include "frame_loop.h"
        com_lastFrameTime = com_frameTime;
    }
    double seconds = (MacSystem_Nanoseconds() - start) / 1e9;
    double cpuPercent = 100.0 * (clock() - cpu) / CLOCKS_PER_SEC / seconds;
    assert(seen == frames && polls >= frames && waits >= sleeps);
    if (fps)
        assert(sleeps && retries == 2);
    else
        assert(!waits && !sleeps);
    qsort(overshoot, sleeps, sizeof(*overshoot), compare);
    printf("request=%d competitive=%d cap=%d tick=%dms frames=%d late=%d fps=%.2f cpu=%.1f%% "
           "polls=%d waits=%d sleeps=%d wake_late_us_p50=%.1f p95=%.1f max_sleep_margin_us=%.1f max_tail_us=%.1f\n",
           requested, limited, fps, budget, frames, lateFrames, frames / seconds, cpuPercent,
           polls, waits, sleeps, sleeps ? overshoot[sleeps / 2] / 1e3 : 0.0,
           sleeps ? overshoot[sleeps * 95 / 100] / 1e3 : 0.0, marginMax / 1e3, tailMax / 1e3);
}

int main(void)
{
    assert(setenv("COD2_FRAME_CSV", "test", 1) == 0);
    measure(60, 0, 60, 16);
    measure(85, 0, 85, 11);
    measure(125, 0, 125, 8);
    measure(250, 0, 250, 4);
    measure(333, 0, 333, 3);
    measure(0, 0, 0, 1);
#if COD2_CODX
    measure(333, 1, 250, 4);
    measure(0, 1, 250, 4);
#endif
    puts("PASS Linux frame cap");
    return 0;
}
