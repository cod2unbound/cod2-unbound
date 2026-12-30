#include "macos_system.h"
#include "frame_wait.h"
#include <assert.h>
#include <stdio.h>

/* Simulate both a rounded native clock and an independent 1 ms tick.
 * A fresh slice must leave time for events even on a coarse scheduler. */
static void simulate(unsigned cap, int independent)
{
    frameWait_t state = {0};
    uint64_t now = (UINT64_C(0xffffffff) - 200) * 1000000;
    uint64_t slept = 0, spun = 0;
    unsigned budget = 1000 / cap;
    for (unsigned frame = 0; frame < 500; ++frame) {
        uint64_t offset = independent ? 123456 : 500000;
        uint32_t target = (uint32_t)((now + offset) / 1000000) + budget;
        uint64_t deadline = 0;
        now += 350000 + frame % 17 * 10000;
        for (;;) {
            int32_t left = (int32_t)(target - (uint32_t)((now + offset) / 1000000));
            if (left <= 0) {
                assert(left == 0);
                break;
            }
            deadline = independent ? FrameWait_TickDeadline(now, left, deadline)
                                   : FrameWait_Deadline(now, target);
            if (deadline <= now) {
                assert(independent && left == 1);
                now += 1000;
                spun += 1000;
                continue;
            }
            frameSlice_t slice = FrameWait_Plan(&state, now, deadline);
            assert(slice.wake >= now && slice.wake <= slice.end);
            assert(slice.end <= deadline && slice.end - now <= 500000);
            if (slice.wake > now) {
                uint64_t end = slice.wake + 45000 + frame % 5 * 2000;
                slept += end - now;
                now = end;
                FrameWait_Observe(&state, slice.wake, end);
            }
            if (now < slice.end) {
                spun += slice.end - now;
                now = slice.end;
            }
            now += 3000; /* event pump */
        }
    }
    assert(slept > 2 * spun && state.margin >= 45000 && state.margin <= 53000);
}

int main(void)
{
    frameWait_t state = {0};
    FrameWait_Observe(&state, 0, 9000000);
    assert(state.margin == 0);
    FrameWait_Observe(&state, 0, 9000000);
    frameSlice_t slice = FrameWait_Plan(&state, 1000000, 1400000);
    assert(slice.wake == 1200000 && slice.end == 1400000);
    assert(FrameWait_Deadline(1499999, 2) == 1500000);
    assert(FrameWait_Deadline(1500001, 2) == 1500001);
    const unsigned caps[] = {60, 125, 250, 333};
    for (int i = 0; i < 4; ++i) {
        simulate(caps[i], 0);
        simulate(caps[i], 1);
    }
    uint64_t start = MacSystem_Nanoseconds();
    for (int i = 0; i < 50; ++i) {
        uint64_t deadline = MacSystem_Nanoseconds() + 500000;
        Sys_WaitForFrame(deadline);
        assert(MacSystem_Nanoseconds() >= deadline);
    }
    Sys_WaitForFrame(start);
    puts("PASS measured sleeps, clock wrap, event slices and absolute Mach deadlines");
    return 0;
}
