#ifndef COD2_WIN_FRAME_WAIT_H
#define COD2_WIN_FRAME_WAIT_H

#include <stdint.h>

/* All times here are performance-counter ticks. The multimedia clock only
 * decides the first frame after a reset, never a performance-counter deadline. */
typedef struct {
    uint64_t deadline, last, carry;
    uint64_t late, margin;
    int cap;
} winFrameClock_t;

typedef enum { WIN_FRAME_ORIGINAL, WIN_FRAME_READY, WIN_FRAME_POLL, WIN_FRAME_SLEEP } winFrameStep_t;

static inline winFrameStep_t WinFrame_Plan(winFrameClock_t *clock, uint64_t hz, uint64_t now,
                                         int cap, int budget, int rawMsec, uint64_t *sleepTicks)
{
    /* Limit conversions to safe products, even at the one-second cap. */
    if (cap <= 0 || hz < 10000 || hz > UINT64_C(10000000000) || budget < 1 || budget > 1000) {
        *clock = (winFrameClock_t){0};
        return WIN_FRAME_ORIGINAL;
    }

    if (cap != clock->cap || now < clock->last || now - clock->last > hz * 2) {
        *clock = (winFrameClock_t){0};
        if (rawMsec < budget)
            return WIN_FRAME_ORIGINAL;
        clock->cap = cap;
        clock->margin = hz / 4000;
    }
    clock->last = now;
    if (now >= clock->deadline) {
        /* Start from the accepted boundary, never catch up after a stall. */
        uint64_t interval = hz * budget + clock->carry;
        clock->deadline = now + interval / 1000;
        clock->carry = interval % 1000;
        return WIN_FRAME_READY;
    }

    /* Poll the event queue throughout the tail. Bound the timer request
     * including the measured wake allowance to half a millisecond. */
    uint64_t left = clock->deadline - now;
    uint64_t slice = hz / 2000;
    if (left < slice)
        slice = left;
    if (slice <= clock->margin + hz / 20000)
        return WIN_FRAME_POLL;
    *sleepTicks = slice - clock->margin;
    return WIN_FRAME_SLEEP;
}

static inline void WinFrame_Observe(winFrameClock_t *clock, uint64_t hz, uint64_t wake, uint64_t now)
{
    /* Ignore an isolated preemption. Follow sustained lateness, then
     * decay towards a 75 us guard as the scheduler becomes more precise. */
    uint64_t late = now > wake ? now - wake : 0;
    uint64_t sustained = late < clock->late ? late : clock->late;
    clock->late = late;
    uint64_t target = sustained + hz * 75 / 1000000;
    if (target > hz / 2500)
        target = hz / 2500;
    clock->margin = target >= clock->margin ? target : (clock->margin * 7 + target) / 8;
    clock->last = now;
}
#endif
