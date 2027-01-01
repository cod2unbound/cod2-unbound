#include "win32/win_frame_wait.h"
#include <assert.h>
#include <stdio.h>

/* Feed the candidate a jittery millisecond clock independent of QPC. */
static void simulate(int cap, uint64_t hz)
{
    winFrameClock_t clock = {0};
    int budget = 1000 / cap;
    if (!budget)
        budget = 1;
    uint64_t now = UINT64_C(1) << 55, start = now, sleep = 0, slept = 0, spun = 0;
    assert(WinFrame_Plan(&clock, hz, now, cap, budget, 0, &sleep) == WIN_FRAME_ORIGINAL);
    assert(WinFrame_Plan(&clock, hz, now, cap, budget, budget, &sleep) == WIN_FRAME_READY);
    for (unsigned frame = 1; frame <= 1000; ++frame) {
        uint64_t target = start + frame * hz * budget / 1000;
        assert(clock.deadline == target);
        for (;;) {
            /* Early multimedia tick, then a late (even zero) event time. */
            int raw = now < target ? budget + 1 : 0;
            winFrameStep_t step = WinFrame_Plan(&clock, hz, now, cap, budget, raw, &sleep);
            if (step == WIN_FRAME_READY)
                break;
            assert(now < target);
            if (step == WIN_FRAME_POLL) {
                ++now;
                ++spun;
            } else {
                assert(step == WIN_FRAME_SLEEP && sleep > 0 && sleep <= hz / 2000);
                uint64_t wake = now + sleep;
                now = wake + hz / 20000;
                slept += sleep;
                WinFrame_Observe(&clock, hz, wake, now);
            }
        }
        assert(now == target);
    }
    assert(slept > 2 * spun);
    assert(now - start == hz * budget);
}

int main(void)
{
    const int caps[] = {60, 125, 250, 333, 1001};
    for (int i = 0; i < 5; ++i) {
        simulate(caps[i], 10000000);
        simulate(caps[i], 3579545);
    }
    winFrameClock_t clock = {0};
    uint64_t sleep = 0, hz = 10000000;
    assert(WinFrame_Plan(&clock, hz, 1, 125, 8, 8, &sleep) == WIN_FRAME_READY);
    assert(WinFrame_Plan(&clock, hz, 80000, 125, 8, 9, &sleep) == WIN_FRAME_POLL);
    assert(WinFrame_Plan(&clock, hz, 80001, 125, 8, 7, &sleep) == WIN_FRAME_READY);
    assert(WinFrame_Plan(&clock, hz, hz, 125, 8, 70, &sleep) == WIN_FRAME_READY);
    assert(clock.deadline == hz + 80000);
    /* Reset on mode changes, even when the new cap has the same integer budget. */
    assert(WinFrame_Plan(&clock, hz, hz + 1, 124, 8, 0, &sleep) == WIN_FRAME_ORIGINAL);
    assert(WinFrame_Plan(&clock, hz, hz + 2, 124, 8, 8, &sleep) == WIN_FRAME_READY);
    assert(WinFrame_Plan(&clock, hz, hz + 3, 0, 1, 1, &sleep) == WIN_FRAME_ORIGINAL);
    assert(!clock.cap);
    assert(WinFrame_Plan(&clock, hz, 9, 250, 4, 4, &sleep) == WIN_FRAME_READY);
    assert(WinFrame_Plan(&clock, hz, 8, 250, 4, 0, &sleep) == WIN_FRAME_ORIGINAL);
    assert(WinFrame_Plan(&clock, hz, 9, 250, 4, 4, &sleep) == WIN_FRAME_READY);
    assert(WinFrame_Plan(&clock, hz, 3 * hz, 250, 4, 0, &sleep) == WIN_FRAME_ORIGINAL);
    assert(WinFrame_Plan(&clock, 0, 10, 250, 4, 4, &sleep) == WIN_FRAME_ORIGINAL);
    WinFrame_Observe(&clock, hz, 1, hz);
    assert(clock.margin < 1000);
    WinFrame_Observe(&clock, hz, 1, hz);
    assert(clock.margin == hz / 2500);
    puts("PASS independent counters, tick carry, bounded sleep, stalls, mode changes and clock resets");
    return 0;
}
