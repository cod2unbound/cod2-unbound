#include "../../src/web/frame_clock.h"
#include <assert.h>
#include <stdlib.h>

static void check_cadence(int refresh, int cap)
{
    WebFrameClock clock = {0};
    int count = 0;
    int last = -1;
    for (int tick = 0; tick < refresh * 10; ++tick) {
        /* A stable display clock with varying worker callback latency. */
        const double jitter[] = {0.8, 0.1, 1.4, 0.4, 0.9};
        double now = 1000.0 + tick * (1000.0 / refresh) + jitter[tick % 5];
        if (!Web_FrameDue(&clock, cap, now)) continue;
        if (cap && cap <= refresh && refresh % cap == 0 && last >= 0)
            assert(tick - last == refresh / cap);
        last = tick;
        ++count;
    }
    int expected = (cap > 0 && cap < refresh ? cap : refresh) * 10;
    assert(abs(count - expected) <= 1);
}

static void check_display_changes(void)
{
    WebRefreshClock clock = {0};
    double time = 0.0;
    assert(!Web_ExceedsRefresh(&clock, 0));
    assert(!Web_ExceedsRefresh(&clock, 85));
    const double rates[] = {59.94, 144.0, 30.0};
    const int caps[] = {60, 144, 30};
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
        for (int tick = 0; tick < 8; ++tick) {
            time += 1000.0 / rates[i];
            Web_SampleRefresh(&clock, time);
        }
        assert(!Web_ExceedsRefresh(&clock, caps[i]));
        assert(Web_ExceedsRefresh(&clock, caps[i] + 10));
        assert(!Web_ExceedsRefresh(&clock, 0));
        time += 1000.0;
        Web_SampleRefresh(&clock, time);
        assert(!Web_ExceedsRefresh(&clock, caps[i]));
    }
    clock.interval = -1.0;
    assert(Web_ExceedsRefresh(&clock, 30));
    assert(!Web_ExceedsRefresh(&clock, 0));
}

static void check_rounded_refresh(void)
{
    WebRefreshClock clock = {0};
    const int rates[] = {60, 120, 144, 165, 240, 60};
    double time = 1000.0;
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
        const int hz = rates[i];
        for (int tick = 0; tick < hz; ++tick) {
            time += 1000.0 / hz;
            Web_SampleRefresh(&clock, (int)(time + 0.5));
            if (tick >= hz / 2) {
                assert(!Web_ExceedsRefresh(&clock, hz));
                assert(Web_ExceedsRefresh(&clock, hz + 10));
            }
        }
        /* One skipped callback must not lower the estimated rate. */
        time += 2000.0 / hz;
        Web_SampleRefresh(&clock, (int)(time + 0.5));
        assert(!Web_ExceedsRefresh(&clock, hz));
    }

    /* Integer intervals mixed with fractional ones still use the precise clock. */
    for (int tick = 0; tick < 30; ++tick) {
        time += tick % 2 ? 10.25 : 10.0;
        Web_SampleRefresh(&clock, time);
    }
    assert(!Web_ExceedsRefresh(&clock, 100));
    assert(Web_ExceedsRefresh(&clock, 110));
}

static void check_timer(int cap)
{
    WebFrameClock clock = {0};
    double now = 1000.0;
    for (int tick = 0; tick < cap * 10; ++tick) {
        assert(Web_FrameDue(&clock, cap, now));
        /* The worker timer takes whole milliseconds and can wake late. */
        const double latency[] = {0.8, 0.1, 1.4, 0.4, 0.9};
        now += Web_TimerDelay(&clock, now) + latency[tick % 5];
    }
    assert(now >= 10999.5 && now <= 11002.0);
    now += 1000.0;
    assert(Web_FrameDue(&clock, cap, now));
    assert(Web_TimerDelay(&clock, now) == (int)(1000.0 / cap + 0.5));
    assert(Web_FrameDue(&clock, 0, now + 1.0));
    assert(Web_TimerDelay(&clock, now + 1.0) == 1);
}

int main(void)
{
    check_timer(85);
    check_timer(125);
    check_timer(144);
    check_display_changes();
    check_rounded_refresh();
    const int displays[] = {30, 50, 60, 90, 120, 144, 165, 240};
    const int caps[] = {0, 20, 24, 30, 40, 60, 75, 120, 125, 144, 200};
    for (unsigned i = 0; i < sizeof(displays) / sizeof(*displays); ++i)
        for (unsigned j = 0; j < sizeof(caps) / sizeof(*caps); ++j)
            check_cadence(displays[i], caps[j]);

    WebFrameClock clock = {0};
    assert(Web_FrameDue(&clock, 30, 1000.0));
    assert(!Web_FrameDue(&clock, 30, 1016.0));
    assert(Web_FrameDue(&clock, 0, 1018.0));
    assert(Web_FrameDue(&clock, 24, 1020.0));
    assert(Web_FrameDue(&clock, 24, 3000.0));
    assert(!Web_FrameDue(&clock, 24, 3001.0));
    assert(Web_FrameDue(&clock, 24, 500.0));
    return 0;
}
