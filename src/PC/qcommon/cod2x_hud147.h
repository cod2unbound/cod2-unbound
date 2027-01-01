#ifndef COD2X_HUD147_H
#define COD2X_HUD147_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static inline void Cod2x_CrosshairRGB(const char *text, float *color)
{
    float rgb[3];
    int ok = text && sscanf(text, "%f %f %f", &rgb[0], &rgb[1], &rgb[2]) == 3;
    for (int i = 0; i < 3; ++i)
        color[i] = ok && isfinite(rgb[i]) ? fminf(1, fmaxf(0, rgb[i])) : 1;
}

static inline float Cod2x_ScopeScale(float zoom, float factor, const char *overlay, int flags)
{
    return overlay && *overlay && !(flags & 0x300) && isfinite(factor) && factor > 0
        ? 1 + (factor - 1) * fminf(1, fmaxf(0, zoom)) : 1;
}

typedef struct {
    uint64_t previous, bucket[10];
    int minimum[10], cursor, count;
    float precise[32], whole[32];
} Cod2xFrameHistory;

/* End-of-frame observations continue in menus, independent of the HUD.
   The simple mode keeps the game's integer millisecond clock behaviour. */
static inline int Cod2x_FrameLabel(Cod2xFrameHistory *history, uint64_t us, int mode, char text[64])
{
    if (history->previous && us >= history->previous) {
        int i = history->cursor;
        history->precise[i] = (float)(us - history->previous) * .001f;
        history->whole[i] = (float)(us / 1000 - history->previous / 1000);
        history->cursor = (i + 1) % 32;
        if (history->count < 32)
            ++history->count;
    } else {
        memset(history, 0, sizeof(*history));
    }
    history->previous = us;
    if (mode != 5)
        memset(history->minimum, 0, sizeof(history->minimum));
    if (history->count < 32 || (mode != 1 && mode != 4 && mode != 5))
        return 0;
    const float *samples = mode == 1 ? history->whole : history->precise;
    float total = 0, shortest = samples[0], longest = 0;
    for (int i = 0; i < 32; ++i) {
        total += samples[i];
        shortest = fminf(shortest, samples[i]);
        longest = fmaxf(longest, samples[i]);
    }
    float quantum = mode == 1 ? 1 : .001f;
    int average = (int)(32000 / fmaxf(total, quantum) + .5f);
    if (mode == 4) {
        snprintf(text, 64, "%d", average);
    } else if (mode == 5) {
        uint64_t bucket = us / 100000;
        int slot = (int)(bucket % 10), low = average;
        if (history->bucket[slot] != bucket || !history->minimum[slot] || history->minimum[slot] > average) {
            history->minimum[slot] = average;
            history->bucket[slot] = bucket;
        }
        for (int i = 0; i < 10; ++i)
            if (bucket - history->bucket[i] < 10 && history->minimum[i] && history->minimum[i] < low)
                low = history->minimum[i];
        snprintf(text, 64, "%dfps(%d)", average, low);
    } else {
        float deviation = 0;
        for (int i = 0; i < 32; ++i)
            deviation += fabsf(samples[i] - total / 32);
        snprintf(text, 64, "%dfps(%d-%d,%d)", average,
                 (int)(1000 / fmaxf(longest, quantum) + .5f),
                 (int)(1000 / fmaxf(shortest, quantum) + .5f), (int)(deviation / 32 + .5f));
    }
    return 1;
}
#endif
