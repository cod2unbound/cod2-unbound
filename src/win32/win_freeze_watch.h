/* The decision of the CoD2x edition's freeze watchdog on Windows: has the main
 * thread been silent for longer than the limit? Milliseconds, modulo 32 bits,
 * as GetTickCount gives them. No Windows header, so a test runs it anywhere.
 *
 * The caller reads the last heartbeat first and the clock second. The other
 * way round a heartbeat between the two reads lies ahead of the clock, and the
 * difference wraps to 49 days.
 *
 * GetTickCount goes on counting while the PC sleeps. The watchdog looks once a
 * second, so when it was away itself for more than a few seconds, the whole
 * process stood still (sleep, hibernation, modern standby, a paused virtual
 * machine) and the silence says nothing about the game. The count starts again
 * then. In a real stall only the main thread stands still and the watchdog
 * keeps looking. The Mac's watchdog uses a clock that stops in sleep; looking
 * at its own absence also covers modern standby, in which Windows holds the
 * process while the system counts as awake. */
#ifndef COD2_WIN_FREEZE_WATCH_H
#define COD2_WIN_FREEZE_WATCH_H
#include <stdint.h>

#define WIN_FREEZE_WATCH_AWAY 5000u

typedef struct Win_FreezeWatch {
    uint32_t looked; /* the watchdog's last look */
    uint32_t since;  /* silence before this does not count */
} Win_FreezeWatch;

static inline void Win_FreezeWatchStart(Win_FreezeWatch *watch, uint32_t now)
{
    watch->looked = watch->since = now;
}

/* The watchdog comes back from its own question or report: it was busy, not
   away, and a game that is still frozen stays so. */
static inline void Win_FreezeWatchBack(Win_FreezeWatch *watch, uint32_t now)
{
    watch->looked = now;
}

/* How long the main thread has been silent. */
static inline uint32_t Win_FreezeWatchSilence(Win_FreezeWatch *watch, uint32_t heartbeat, uint32_t now)
{
    uint32_t silence = now - heartbeat, counted;
    if (now - watch->looked > WIN_FREEZE_WATCH_AWAY)
        watch->since = now;
    watch->looked = now;
    counted = now - watch->since;
    return silence < counted ? silence : counted;
}
#endif
