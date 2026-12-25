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

/* A game whose graphics chip is slower than the display, or not. The game's own work and the chip's take turns
 * in time as they do in a browser: a frame's work holds up every callback, the chip does one frame after another. */
typedef struct {
    double frames, startToDone; /* a second; milliseconds */
    int most; /* unfinished frames when one starts */
    double starts[4096];
    int count;
} Played;

static Played play_uneven(double refresh, int cap, double work, double chip, int limited, int late, double uneven)
{
    WebFrameClock clock = {0};
    WebFrameHold hold = {0};
    unsigned dice = 1;
    Played played = {0};
    double done[4096];
    double now = 1000.0, chipFree = 0.0, total = 0.0;
    int finished = 0;
    const double tick = 1000.0 / refresh;
    while (now < 11000.0) {
        int interval, waiting = 0;
        for (int i = played.count - 1; i >= 0 && done[i] > now; --i) ++waiting;
        if (late) Web_HoldDone(&hold, played.count - waiting - finished, now);
        finished = played.count - waiting;
        const int ready = !limited || (waiting < 2 && (!late || Web_HoldOver(&hold, waiting, now)));
        const int due = Web_StepFrame(&clock, cap, now, 0, ready, 1, &interval);
        double end = now;
        if (due) {
            if (waiting > played.most) played.most = waiting;
            hold.started = now;
            end = now + work * (1.0 + uneven * ((dice = dice * 1103515245u + 12345u) >> 16 & 255) / 255.0);
            int left = 0;
            for (int i = played.count - 1; i >= 0 && done[i] > end; --i) ++left;
            if (late) {
                Web_HoldDone(&hold, played.count - left - finished, end);
                finished = played.count - left;
                Web_HoldHanded(&hold, left, end);
            }
            chipFree = (chipFree > end ? chipFree : end) +
                       chip * (1.0 + uneven * ((dice = dice * 1103515245u + 12345u) >> 16 & 255) / 255.0);
            done[played.count] = chipFree;
            played.starts[played.count++] = now;
            total += chipFree - now;
        }
        /* Two milliseconds later, by a timer that is a little late, or the next refresh the game's thread is free for. */
        assert(interval == (ready ? -1 : 2));
        if (interval > 0) now += interval + 0.3;
        else now = 1000.0 + tick * ((int)((end - 1000.0) / tick + 0.001) + 1);
    }
    played.frames = played.count / 10.0;
    played.startToDone = total / played.count;
    return played;
}

static Played play(double refresh, int cap, double work, double chip, int limited)
{
    return play_uneven(refresh, cap, work, chip, limited, 0, 0.0);
}

/* A chip that is the slow part: each frame starts as late as the last ones allow. The hand shows sooner by at least the
 * time given, and no more than one frame in a hundred is lost. */
static void check_hold(void)
{
    const struct { double work, chip, uneven, sooner; } slow[] = {
        {5.0, 22.0, 0.0, 4.5}, {5.0, 22.0, 0.3, 5.0}, {12.0, 26.0, 0.0, 3.0}, {12.0, 26.0, 0.3, 1.5}, {5.0, 45.0, 0.3, 20.0},
        /* Little to gain: the game's own work takes as long as the chip. */
        {16.0, 18.0, 0.3, 0.0},
    };
    const double refreshes[] = {60.0, 120.0, 144.0};
    const int caps[] = {0, 60, 30, 125};
    for (unsigned s = 0; s < 6; ++s)
        for (unsigned r = 0; r < 3; ++r)
            for (unsigned c = 0; c < 4; ++c) {
                const Played kept = play_uneven(refreshes[r], caps[c], slow[s].work, slow[s].chip, 1, 0, slow[s].uneven);
                const Played held = play_uneven(refreshes[r], caps[c], slow[s].work, slow[s].chip, 1, 1, slow[s].uneven);
                /* A cap that the chip can keep up with sets the pace by itself. */
                const double sooner = caps[c] == 30 && slow[s].chip < 30.0 ? 0.0 : slow[s].sooner;
                assert(held.frames >= kept.frames * 0.99);
                assert(held.startToDone <= kept.startToDone - sooner + 0.01);
            }
    /* A chip that keeps up is left alone: not one start moves. */
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 4; ++c) {
            const double tick = 1000.0 / refreshes[r];
            const Played kept = play_uneven(refreshes[r], caps[c], tick * 0.3, tick * 0.5, 1, 0, 0.2);
            const Played held = play_uneven(refreshes[r], caps[c], tick * 0.3, tick * 0.5, 1, 1, 0.2);
            assert(held.count == kept.count);
            for (int i = 0; i < held.count; ++i) assert(held.starts[i] == kept.starts[i]);
        }
}

static void check_queue(void)
{
    /* As on a small graphics chip: 16 ms of work and 26 ms on the chip. Without a limit the frames pile up. The limit
     * doesn't cost a frame, because the page doesn't leave the wait to the next refresh. */
    const int slow[] = {0, 60, 50};
    for (unsigned i = 0; i < 3; ++i) {
        const Played piled = play(60.0, slow[i], 16.0, 26.0, 0);
        const Played kept = play(60.0, slow[i], 16.0, 26.0, 1);
        assert(piled.most > 2);
        assert(kept.most == 1 && kept.startToDone < 65.0);
        assert(kept.frames > 1000.0 / 26.0 * 0.98);
    }

    /* A chip that keeps up never makes a frame wait: not one start moves. */
    const double refreshes[] = {60.0, 120.0, 144.0};
    const int caps[] = {0, 30, 60};
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 3; ++c) {
            const double tick = 1000.0 / refreshes[r];
            const Played free = play(refreshes[r], caps[c], tick * 0.4, tick * 0.5, 0);
            const Played kept = play(refreshes[r], caps[c], tick * 0.4, tick * 0.5, 1);
            assert(free.count == kept.count);
            for (int i = 0; i < free.count; ++i) assert(free.starts[i] == kept.starts[i]);
        }
}

static void check_waiting_clock(void)
{
    /* 30 a second on a 60 Hz display. The chip is late for one frame: that frame starts with the next refresh,
     * and the one after it keeps its own place. */
    WebFrameClock clock = {0};
    const double tick = 1000.0 / 60.0;
    int interval;
    assert(Web_StepFrame(&clock, 30, 1000.0, 0, 1, 1, &interval));
    assert(!Web_StepFrame(&clock, 30, 1000.0 + tick, 0, 1, 1, &interval));
    assert(!Web_StepFrame(&clock, 30, 1000.0 + 2 * tick, 0, 0, 1, &interval));
    assert(Web_StepFrame(&clock, 30, 1000.0 + 3 * tick, 0, 1, 1, &interval));
    assert(Web_StepFrame(&clock, 30, 1000.0 + 4 * tick, 0, 1, 1, &interval));
    /* A wait before its time doesn't bring a frame forward. */
    assert(!Web_StepFrame(&clock, 30, 1000.0 + 5 * tick, 0, 0, 1, &interval));
    assert(Web_StepFrame(&clock, 30, 1000.0 + 6 * tick, 0, 1, 1, &interval));
    clock = (WebFrameClock){0};
    assert(Web_StepFrame(&clock, 20, 1000.0, 0, 1, 1, &interval));
    assert(!Web_StepFrame(&clock, 20, 1000.0 + tick, 0, 0, 1, &interval));
    assert(!Web_StepFrame(&clock, 20, 1000.0 + 2 * tick, 0, 1, 1, &interval));
    assert(Web_StepFrame(&clock, 20, 1000.0 + 3 * tick, 0, 1, 1, &interval));

    /* The game's own clock has not moved: no frame, and nothing is used up. */
    assert(!Web_StepFrame(&clock, 20, 1000.0 + 6 * tick, 0, 1, 0, &interval));
    assert(Web_StepFrame(&clock, 20, 1000.0 + 6 * tick, 0, 1, 1, &interval));

    /* A refresh carries the time it began, which can be before the last look. That is no new clock. */
    clock = (WebFrameClock){0};
    assert(Web_StepFrame(&clock, 30, 1000.0, 0, 1, 1, &interval));
    assert(!Web_StepFrame(&clock, 30, 1000.0 + tick + 0.4, 0, 0, 1, &interval));
    assert(!Web_StepFrame(&clock, 30, 1000.0 + tick, 0, 1, 1, &interval));
    assert(Web_StepFrame(&clock, 30, 1000.0 + 2 * tick, 0, 1, 1, &interval));
    /* The page looks again after 2 ms, whoever sets the pace. */
    assert(!Web_StepFrame(&clock, 0, 1500.0, 0, 0, 1, &interval) && interval == 2);
    assert(Web_StepFrame(&clock, 0, 1502.0, 0, 1, 1, &interval) && interval == -1);
    assert(!Web_StepFrame(&clock, 200, 2000.0, 1, 0, 1, &interval) && interval == 2);
    assert(Web_StepFrame(&clock, 200, 2002.0, 1, 1, 1, &interval) && interval == 5);
}

static void check_where(void)
{
    /* Whoever sets the pace, only a match on the screen. */
    assert(Web_LimitsQueue(0, 8, 0));
    assert(!Web_LimitsQueue(1, 8, 0)); /* hidden: the clock of a host's tab */
    assert(!Web_LimitsQueue(0, 8, 1)); /* a recording */
    for (int state = 0; state < 8; ++state) assert(!Web_LimitsQueue(0, state, 0)); /* menu and loading */
}

int main(void)
{
    check_where();
    check_waiting_clock();
    check_queue();
    check_hold();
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
