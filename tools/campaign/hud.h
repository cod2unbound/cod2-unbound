#ifndef CAMPAIGN_HUD_H
#define CAMPAIGN_HUD_H

#include "presentation.h"
#include <math.h>

/* Derived display state. The journal recreates it even on frames that
   have no camera, without feeding any menu state back into the script. */
typedef struct {
    unsigned compass, selected, markers[SP_OBJECTIVES], rings[SP_OBJECTIVES];
} HudClock;

static inline float HudFade(unsigned start, unsigned now, unsigned duration)
{
    if (!start || now < start || now-start >= duration/SP_TICK_MS) return 0;
    unsigned left = duration - (now-start)*SP_TICK_MS;
    return fminf(1, left/700.f);
}

static inline void HudCompassTick(HudClock *clock, const SpPresentation *ui, unsigned now, int show)
{
    unsigned selected = 0;
    for (int i = 0; i < SP_OBJECTIVES; ++i) {
        const SpObjective *o = ui->objectives+i;
        if (i == ui->current || o->additional) selected |= 1u<<i;
        if (clock->markers[i] != o->markers || clock->rings[i] != o->ringUntil) {
            if ((selected & (1u<<i)) || o->ringUntil > now) show = 1;
            clock->markers[i] = o->markers;
            clock->rings[i] = o->ringUntil;
        }
    }
    if (show || selected != clock->selected) clock->compass = now;
    clock->selected = selected;
}

/* Compass ticks and the 16-unit objective icon share a square in the
   480-high menu coordinate system, independent of the window's aspect. */
static inline void HudProject(const float eye[3], float yaw, const float point[3],
                              float range, float *x, float *y)
{
    float dx = point[0]-eye[0], dy = point[1]-eye[1];
    float scale = 43.75f / fmaxf(1, fmaxf(range,hypotf(dx,dy)));
    float a = yaw*.01745329252f, s = sinf(a), c = cosf(a);
    *x = scale*(dx*s-dy*c);
    *y = -scale*(dx*c+dy*s);
}
#endif
