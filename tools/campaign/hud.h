#ifndef CAMPAIGN_HUD_H
#define CAMPAIGN_HUD_H

#include "presentation.h"
#include "inventory.h"
#include <math.h>

/* Derived display state. The journal recreates it even on frames that
   have no camera, without feeding any menu state back into the script. */
typedef struct {
    unsigned compass, selected, markers[SP_OBJECTIVES], rings[SP_OBJECTIVES];
    unsigned pulseEnd[SP_OBJECTIVES];
} HudClock;

enum { HUD_PULSE_TICKS = 10000/SP_TICK_MS };

typedef struct {
    unsigned ammo, grenades;
    int weapon, clip, reserve, index[2], count[2];
} HudGear;

static inline void HudGearTick(HudGear *g, const SpInventory *inv, unsigned now, int list)
{
    int id = inv->current;
    const SpWeapon *w = inv->items+id;
    if (list || id != g->weapon || w->clip != g->clip || w->reserve != g->reserve)
        g->ammo = now;
    g->weapon = id;
    g->clip = w->clip;
    g->reserve = w->reserve;
    int index[2] = {0}, count[2] = {0};
    for (int i = 1; i <= inv->count; ++i) {
        const SpWeapon *item = inv->items+i;
        if (!item->owned || (item->kind != SP_FRAG && item->kind != SP_SMOKE)) continue;
        int n = item->kind == SP_SMOKE;
        if (!index[n] || (!count[n] && item->clip)) index[n] = i;
        count[n] += item->clip;
    }
    for (int n = 0; n < 2; ++n) {
        if (list || g->index[n] != index[n] || g->count[n] != count[n]) g->grenades = now;
        g->index[n] = index[n];
        g->count[n] = count[n];
    }
}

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
        unsigned bit = 1u<<i;
        if (i == ui->current || o->additional) selected |= bit;
        /* Both a new current objective and an explicit ring start the
           pointer pulse. Its primary position keeps the compass awake
           for the whole pulse, then the ordinary fade timer takes over. */
        if (!(selected & bit)) clock->pulseEnd[i] = 0;
        else {
            if (!(clock->selected & bit) || (o->ringUntil && o->ringUntil != clock->rings[i]))
                clock->pulseEnd[i] = now+HUD_PULSE_TICKS;
            int primary = o->positioned || (o->markers & 1);
            if (clock->markers[i] != o->markers || (primary && now < clock->pulseEnd[i]))
                show = 1;
        }
        clock->markers[i] = o->markers;
        clock->rings[i] = o->ringUntil;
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
