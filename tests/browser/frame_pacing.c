#include "../../src/web/frame_clock.h"
#include <assert.h>
#include <stdio.h>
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

/* A game whose graphics chip is slower than the display, or not. The game's own work holds up every callback, and
 * the chip, which begins with a frame soon after its work does, takes one frame after another. */
enum { UNLIMITED, TWO, LATE };
typedef struct {
    double frames, startToDone; /* a second; milliseconds */
    int most; /* unfinished frames when one starts */
    double starts[4096];
    int count;
} Played;

static Played play(double refresh, int cap, double work, double chip, int limit)
{
    WebFrameClock clock = {0};
    WebChipQueue queue = {0};
    Played played = {0};
    double done[4096];
    double now = 1000.0, chipFree = 0.0, total = 0.0;
    const double tick = 1000.0 / refresh;
    while (now < 11000.0) {
        int interval, waiting = 0;
        for (int i = played.count - 1; i >= 0 && done[i] > now; --i) ++waiting;
        if (limit == LATE) Web_ChipLook(&queue, waiting, now);
        const int ready = limit == LATE ? Web_ChipReady(&queue, tick, now) : limit == UNLIMITED || waiting < 2;
        const int due = Web_StepFrame(&clock, cap, now, 0, ready, Web_ChipBehind(&queue, tick), 1, &interval);
        double end = now;
        if (due) {
            /* Each frame is up to a sixth shorter or longer than the last. */
            const double uneven = 1.0 + ((played.count * 7) % 5 - 2) / 24.0;
            if (waiting > played.most) played.most = waiting;
            end = now + work * uneven;
            const double begin = now + work * 0.5;
            chipFree = (chipFree > begin ? chipFree : begin) + chip * uneven;
            if (chipFree < end + 1.0) chipFree = end + 1.0;
            /* The page looks again after the work, then its new frame counts too. */
            waiting = 0;
            for (int i = played.count - 1; i >= 0 && done[i] > end; --i) ++waiting;
            if (limit == LATE) Web_ChipLook(&queue, waiting, end), Web_ChipStarted(&queue, now, end);
            total += chipFree - now;
            done[played.count] = chipFree;
            played.starts[played.count++] = now;
        }
        if (interval > 0) {
            assert(interval == 2 && limit == LATE && cap == 0 && !due);
            now += 2.3; /* A timer is late. */
        } else {
            /* The next refresh that the game's thread is free for. */
            now = 1000.0 + tick * ((int)((end - 1000.0) / tick + 0.001) + 1);
        }
    }
    played.frames = played.count / 10.0;
    played.startToDone = total / played.count;
    return played;
}

static void check_queue(void)
{
    /* As on a small laptop chip: 15 ms of work, 31 on the chip. Without a limit the frames pile up. */
    const Played piled = play(60.0, 0, 15.0, 31.0, UNLIMITED);
    const Played two = play(60.0, 0, 15.0, 31.0, TWO);
    const Played late = play(60.0, 0, 15.0, 31.0, LATE);
    assert(piled.most > 2);
    assert(two.most == 1 && two.startToDone < piled.startToDone);
    assert(late.most == 1 && late.startToDone < two.startToDone - 6.0);
    assert(late.frames > two.frames * 0.97);
    /* The same with a cap that the display can show. */
    const Played capped = play(60.0, 60, 15.0, 31.0, TWO);
    assert(capped.most == 1 && capped.startToDone < piled.startToDone);
    for (int work = 4; work <= 20; work += 4)
        for (int chip = 20; chip <= 44; chip += 4) {
            const Played a = play(60.0, 0, work, chip, TWO);
            const Played b = play(60.0, 0, work, chip, LATE);
            if (getenv("SHOW")) printf("%2d %2d  %4.1f %4.1f ms   %4.1f %4.1f ms\n", work, chip, a.frames, a.startToDone, b.frames, b.startToDone);
            assert(b.frames > a.frames * 0.96 && b.startToDone < a.startToDone + 1.0);
        }

    /* A chip that keeps up never makes a frame wait: not one start moves. */
    const double refreshes[] = {60.0, 120.0, 144.0};
    const int caps[] = {0, 30, 60};
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 3; ++c)
            for (unsigned l = 1; l < 9; ++l) {
                const double tick = 1000.0 / refreshes[r];
                const Played free = play(refreshes[r], caps[c], tick * 0.4, tick * 0.1 * l, UNLIMITED);
                const Played kept = play(refreshes[r], caps[c], tick * 0.4, tick * 0.1 * l, LATE);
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
    assert(Web_StepFrame(&clock, 30, 1000.0, 0, 1, 0, 1, &interval));
    assert(!Web_StepFrame(&clock, 30, 1000.0 + tick, 0, 1, 0, 1, &interval));
    assert(!Web_StepFrame(&clock, 30, 1000.0 + 2 * tick, 0, 0, 0, 1, &interval));
    assert(Web_StepFrame(&clock, 30, 1000.0 + 3 * tick, 0, 1, 0, 1, &interval));
    assert(Web_StepFrame(&clock, 30, 1000.0 + 4 * tick, 0, 1, 0, 1, &interval));
    /* A wait before its time doesn't bring a frame forward. */
    assert(!Web_StepFrame(&clock, 30, 1000.0 + 5 * tick, 0, 0, 0, 1, &interval));
    assert(Web_StepFrame(&clock, 30, 1000.0 + 6 * tick, 0, 1, 0, 1, &interval));
    clock = (WebFrameClock){0};
    assert(Web_StepFrame(&clock, 20, 1000.0, 0, 1, 0, 1, &interval));
    assert(!Web_StepFrame(&clock, 20, 1000.0 + tick, 0, 0, 0, 1, &interval));
    assert(!Web_StepFrame(&clock, 20, 1000.0 + 2 * tick, 0, 1, 0, 1, &interval));
    assert(Web_StepFrame(&clock, 20, 1000.0 + 3 * tick, 0, 1, 0, 1, &interval));

    /* The game's own clock has not moved: no frame, and nothing is used up. */
    assert(!Web_StepFrame(&clock, 20, 1000.0 + 6 * tick, 0, 1, 0, 0, &interval));
    assert(Web_StepFrame(&clock, 20, 1000.0 + 6 * tick, 0, 1, 0, 1, &interval));

    /* A chip that is behind is asked again after 2 ms, but not for a cap that the display can show. */
    assert(!Web_StepFrame(&clock, 0, 1500.0, 0, 0, 1, 1, &interval) && interval == 2);
    assert(Web_StepFrame(&clock, 0, 1502.0, 0, 1, 1, 1, &interval) && interval == -1);
    assert(!Web_StepFrame(&clock, 0, 1504.0, 0, 0, 0, 1, &interval) && interval == -1);
    assert(!Web_StepFrame(&clock, 30, 1600.0, 0, 0, 1, 1, &interval) && interval == -1);
    /* A timer looks again after 2 ms in any case. */
    assert(!Web_StepFrame(&clock, 200, 2000.0, 1, 0, 0, 1, &interval) && interval == 2);
    assert(Web_StepFrame(&clock, 200, 2002.0, 1, 1, 0, 1, &interval) && interval == 5);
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
