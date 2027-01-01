#ifndef WIN_COD2X_CORES147_H
#define WIN_COD2X_CORES147_H
#include <stdint.h>
/* One entry per physical core in the process's processor group. */
typedef struct {
    uint64_t threads;
    int performance;
} ProcessorCore147;

static void Win_Cod2xMasks(const ProcessorCore147 *core, int count, uint64_t available, uint64_t masks[4])
{
    int low = 256, high = -1, siblings = 0;
    masks[0] = available;
    masks[1] = masks[2] = masks[3] = 0;
    int physical = 0, performance = 0;
    uint64_t seen = 0;
    for (int i = 0; i < count; ++i) {
        uint64_t bits = core[i].threads & available;
        if (!bits) continue;
        if (core[i].performance < low) low = core[i].performance;
        if (core[i].performance > high) high = core[i].performance;
        siblings |= (bits & (bits-1)) != 0;
        seen |= bits;
        ++physical;
    }
    if (seen != available || physical < 2)
        return;
    for (int i = 0; i < count; ++i) {
        uint64_t bits = core[i].threads & available;
        uint64_t first = bits & (0-bits);
        if (siblings)
            masks[2] |= first;
        if (bits && low != high && core[i].performance == high) {
            ++performance;
            masks[1] |= bits;
            if (siblings)
                masks[3] |= first;
        }
    }
    if (performance < 2)
        masks[1] = masks[3] = 0;
    if (masks[3] == masks[1])
        masks[3] = 0;
}

static int Win_Cod2xBehind(uint32_t tick, uint32_t last)
{
    return last != 0 && (int32_t)(tick-last) < 0;
}

static uint64_t Win_Cod2xElapsedUs(uint64_t ticks, uint64_t frequency)
{
    if (!frequency)
        return 0;
    return ticks/frequency*1000000 + (ticks%frequency)*1000000/frequency;
}
#endif
