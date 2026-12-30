#ifndef COD2_FRAME_WAIT_H
#define COD2_FRAME_WAIT_H

#include <stdint.h>

/* All times are monotonic nanoseconds. A slice ends back in the event
 * loop. Only the end of the frame needs a spin, not every event poll. */
typedef struct {
    uint64_t previousLate, margin;
    uint64_t deadline, tail;
} frameWait_t;

typedef struct {
    uint64_t wake, end;
} frameSlice_t;

static inline frameSlice_t FrameWait_Plan(frameWait_t *state, uint64_t now, uint64_t deadline)
{
    const uint64_t poll = 500000;
    if (deadline <= now)
        return (frameSlice_t){now, now};
    if (state->deadline != deadline) {
        state->deadline = deadline;
        state->tail = (deadline - now) / 2;
    }
    uint64_t reserve = state->margin < state->tail ? state->margin : state->tail;
    uint64_t wake = deadline - now > reserve ? deadline - reserve : now;
    if (deadline - now > poll) {
        if (wake > now + poll)
            wake = now + poll;
        return (frameSlice_t){wake, wake > now ? wake : now + poll};
    }
    return (frameSlice_t){wake, deadline};
}

static inline void FrameWait_Observe(frameWait_t *state, uint64_t wake, uint64_t end)
{
    /* A single preemption should not make subsequent frames busy-wait.
     * Follow sustained lateness immediately and decay as wakes improve. */
    uint64_t late = end > wake ? end - wake : 0;
    uint64_t sustained = late < state->previousLate ? late : state->previousLate;
    state->previousLate = late;
    state->margin = sustained >= state->margin ? sustained : (7 * state->margin + sustained) / 8;
}

/* The native emulated millisecond clock rounds to nearest. Keep the
 * subtraction in that wrapping clock, even after 49 days of uptime. */
static inline uint64_t FrameWait_Deadline(uint64_t now, uint32_t target)
{
    uint64_t whole = (now + 500000) / 1000000;
    int32_t left = (int32_t)(target - (uint32_t)whole);
    return left > 0 ? (whole + left) * 1000000 - 500000 : now;
}

/* A counter sample taken before a tick read gives a lower bound for
 * the following tick. Retain it when the clock crosses into the final
 * millisecond so a fast event pump need not spin through that tick. */
static inline uint64_t FrameWait_TickDeadline(uint64_t now, int32_t left, uint64_t previous)
{
    if (left <= 0)
        return now;
    uint64_t earliest = now + (uint64_t)(left - 1) * 1000000;
    return earliest > previous ? earliest : previous;
}
#endif
