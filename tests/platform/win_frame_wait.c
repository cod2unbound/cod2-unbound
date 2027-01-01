#include "win32/win_frame_wait.h"
#include <assert.h>
#include <stdio.h>

/* Microseconds on an independent 1 ms clock. Only the timer gets the
 * artificial wake delay. A and C both pay for every event pump. */
static int frame(int *time, int cap, int late, int *sleeps)
{
    int last = *time / 1000;
    int budget = 1000 / cap;
    int raw;
    do {
        *time += 5;
        raw = *time / 1000 - last;
        if (late >= 0 && WinFrame_CanSleep(cap, budget, raw)) {
            assert(raw < budget);
            *time += WIN_FRAME_SLICE_100NS / 10 + late;
            ++*sleeps;
        }
    } while (raw < budget);
    return raw;
}

int main(void)
{
    int sleeps = 0;
    for (int cap = 20; cap <= 1000; ++cap) {
        for (int late = 0; late <= 3000; late += 125) {
            int before = sleeps;
            int a = 0, c = 0;
            for (int i = 0; i < 32; ++i) {
                int expected = frame(&a, cap, -1, &sleeps);
                int actual = frame(&c, cap, late, &sleeps);
                assert(expected == 1000 / cap && actual == expected);
                assert(a / 1000 == c / 1000);
            }
            assert((sleeps != before) == (1000 / cap >= 4));
            for (int phase = 0; phase < 1000; phase += 37) {
                int t = phase;
                int step = frame(&t, cap, late, &sleeps);
                assert(step == 1000 / cap);
            }
        }
    }
    assert(!WinFrame_CanSleep(0, 8, 0));
    assert(!WinFrame_CanSleep(125, 8, -1));
    assert(!WinFrame_CanSleep(125, 8, 8));
    assert(!WinFrame_CanSleep(125, 8, 9));
    puts("PASS 20 through 1000, multiple clock phases, timer wakes 0 to 3 ms late");
    return 0;
}
