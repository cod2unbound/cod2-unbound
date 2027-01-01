#ifndef COD2_WIN_FRAME_WAIT_H
#define COD2_WIN_FRAME_WAIT_H

#include <stdint.h>

typedef struct {
    uint64_t last, phase, margin, late, target, budget;
    uint32_t previousTick, phaseTick;
    int cap, synced, slept;
} winFrameClock_t;

/* A prediction can only shorten a sleep. The caller still admits frames
 * exclusively by the original event loop's raw millisecond difference. */
static inline uint64_t WinFrame_Plan(winFrameClock_t *clock, uint64_t hz, uint64_t now,
                                     int cap, int budget, int rawMsec, uint32_t tick)
{
    if (cap <= 0 || budget < 1 || budget > 1000 || rawMsec < 0 ||
        hz < 10000 || hz > UINT64_C(10000000000)) {
        *clock = (winFrameClock_t){0};
        return 0;
    }
    if (clock->cap != cap || now < clock->last || now - clock->last > hz * 2 ||
        tick - clock->previousTick > 2000) {
        *clock = (winFrameClock_t){0};
        clock->cap = cap;
        clock->margin = hz * 300 / 1000000;
    } else if (!clock->slept && tick - clock->previousTick == 1 && now - clock->last <= hz / 10000) {
        /* Only adjacent polls can locate an edge. A timer return or a
         * long event handler can be nearly a full tick past it. */
        clock->phase = now;
        clock->phaseTick = tick;
        clock->synced = 1;
    }
    clock->slept = 0;
    clock->last = now;
    clock->previousTick = tick;
    clock->budget = hz * budget / 1000;
    if (clock->margin > clock->budget)
        clock->margin = clock->budget;
    if (rawMsec >= budget) {
        /* Recover from a wake that consumed the whole budget, even if
         * there will be no timer samples for a few frames. */
        if (clock->margin > hz / 2000)
            clock->margin -= clock->margin / 16;
        return 0;
    }
    uint32_t elapsed = tick - clock->phaseTick;
    if (!clock->synced || elapsed > 100)
        return 0;
    clock->target = clock->phase + (elapsed + budget - rawMsec) * hz / 1000;
    if (clock->target <= now || clock->target - now <= clock->margin + hz / 20000)
        return 0;
    uint64_t wait = clock->target - now - clock->margin;
    return wait < hz / 2000 ? wait : hz / 2000;
}

static inline void WinFrame_Observe(winFrameClock_t *clock, uint64_t hz, uint64_t wake, uint64_t now)
{
    uint64_t late = now > wake ? now - wake : 0;
    uint64_t sustained = late < clock->late ? late : clock->late;
    clock->late = late;
    clock->slept = 1;
    uint64_t guard = sustained + hz * 120 / 1000000;
    if (now >= clock->target) {
        /* Widen immediately on a miss, then follow repeated late wakes. */
        guard = clock->margin + (now - clock->target) + hz / 10000;
    }
    if (guard > clock->budget)
        guard = clock->budget;
    clock->margin = guard >= clock->margin ? guard : (clock->margin * 15 + guard) / 16;
}
#endif
