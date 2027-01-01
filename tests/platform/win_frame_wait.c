#include "win32/win_frame_wait.h"
#include <assert.h>
#include <stdio.h>

/* The multimedia tick has a different phase from the performance counter.
 * Sleep can move the next sample. It cannot itself admit a frame. */
static void simulate(int cap, uint64_t hz, int lateUs)
{
    winFrameClock_t clock = {0};
    uint64_t now = UINT64_C(1) << 52, base = now - hz / 5000;
    uint64_t slept = 0, polls = 0;
    int budget = 1000 / cap, last = 0;
    for (int i = 0; i < 80; ++i) {
        for (;;) {
            now += hz / 200000;
            ++polls;
            int tick = (int)((now - base) * 1000 / hz);
            int raw = tick - last;
            uint64_t wait = WinFrame_Plan(&clock, hz, now, cap, budget, raw, tick);
            if (raw >= budget) {
                assert(!wait);
                if (lateUs <= 100) assert(raw == budget);
                last = tick;
                break;
            }
            if (wait) {
                assert(wait <= hz / 2000);
                uint64_t wake = now + wait;
                now = wake + lateUs * hz / 1000000;
                WinFrame_Observe(&clock, hz, wake, now);
                slept += wait;
            }
            assert(clock.margin <= hz * budget / 1000);
        }
    }
    if (budget >= 3 && lateUs <= 100)
        assert(slept > polls * (hz / 200000));
}

int main(void)
{
    const int caps[] = {60, 125, 250, 333, 1000};
    for (int i = 0; i < 5; ++i)
        simulate(caps[i], 3579545, 50);
    for (int cap = 20; cap <= 1000; ++cap)
        for (int late = 0; late <= 3000; late += 500)
            simulate(cap, 10000000, late);
    winFrameClock_t clock = {0};
    uint64_t hz = 10000000;
    assert(!WinFrame_Plan(&clock, hz, 1, 250, 4, 0, 0));
    assert(!WinFrame_Plan(&clock, hz, 20000, 250, 4, 2, 2));
    assert(!WinFrame_Plan(&clock, hz, 29999, 250, 4, 2, 2));
    assert(WinFrame_Plan(&clock, hz, 30005, 250, 4, 3, 3) > 0);
    uint64_t margin = clock.margin;
    WinFrame_Observe(&clock, hz, 35005, 40500);
    assert(clock.margin > margin);
    assert(!WinFrame_Plan(&clock, hz, 40501, 250, 4, 4, 4));
    assert(!WinFrame_Plan(&clock, hz, 40506, 125, 8, 0, 4));
    assert(!WinFrame_Plan(&clock, hz, 40511, 0, 1, 0, 4));
    assert(!clock.cap);
    puts("PASS millisecond acceptance, observed phase, adaptive guard, resets and 0 to 3 ms late wakes");
    return 0;
}
