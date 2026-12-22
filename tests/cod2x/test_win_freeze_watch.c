/* The Windows freeze watchdog's decision (src/win32/win_freeze_watch.h) with a
 * stand-in clock. "Before" is the original comparison, kept here to show what
 * it answered in the same cases. */
#include "win_freeze_watch.h"
#include <assert.h>
#include <stdio.h>

#define LIMIT 12000u

static uint32_t clock32, beat;
static Win_FreezeWatch watch;

static int before(void) { return clock32 - beat > LIMIT; }

/* The watchdog's loop: one look a second. The game beats unless it is stalled. */
static int looks(int count, int stalled)
{
    int asked = 0;
    while (count--) {
        clock32 += 1000;
        if (!stalled)
            beat = clock32 - 5;
        asked += Win_FreezeWatchSilence(&watch, beat, clock32) > LIMIT;
    }
    return asked;
}

static void cases(uint32_t start)
{
    clock32 = beat = start;
    Win_FreezeWatchStart(&watch, clock32);
    assert(!looks(60, 0));

    /* Eight hours of sleep: the watchdog may look before the game's next frame. */
    clock32 += 8u * 3600u * 1000u;
    assert(before());
    assert(Win_FreezeWatchSilence(&watch, beat, clock32) <= LIMIT);
    /* The game needs a few seconds to come back (display, sound), then runs. */
    assert(!looks(10, 1));
    assert(!looks(60, 0));

    /* It never comes back after the wake: that is a freeze, 12 s after
       the first look. */
    clock32 += 3600u * 1000u;
    assert(!looks(13, 1));
    assert(looks(3, 1) == 3);
    assert(!looks(1, 0));

    /* A real stall while the PC is awake trips it as before: at 13 looks, not at 12. */
    beat = clock32;
    assert(!looks(12, 1) && !before());
    assert(looks(1, 1) == 1 && before());

    /* The player read the question for a minute and chose No; the game is still
       frozen, so the watchdog keeps waiting instead of starting to count again. */
    clock32 += 60000;
    Win_FreezeWatchBack(&watch, clock32);
    clock32 += 1000;
    assert(Win_FreezeWatchSilence(&watch, beat, clock32) > 5000);
    assert(!looks(1, 0));

    /* A late look on a busy PC is not sleep. */
    beat = clock32;
    for (int i = 0; i < 4; ++i) {
        clock32 += 4000;
        assert((Win_FreezeWatchSilence(&watch, beat, clock32) > LIMIT) == (i == 3));
    }
}

int main(void)
{
    /* The clock read first, a heartbeat right after it: the original order's bad case. */
    clock32 = 1000;
    beat = 1001;
    assert(before());

    cases(100000);
    cases(UINT32_MAX - 30000); /* across the 49-day wrap of the tick count */
    puts("windows freeze watch: sleep does not trip it, a real stall does, also across the tick count's wrap");
    return 0;
}
