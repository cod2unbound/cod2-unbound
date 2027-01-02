#ifndef CAMPAIGN_DETAIL_H
#define CAMPAIGN_DETAIL_H
#include <string.h>

/* Journal order. Only these mission switches belong to Battle detail.
   Renderer settings and hardware detection stay outside this path. */
enum { SP_DETAIL_COUNT = 13 };
static inline const char *SpDetailKey(int i)
{
    static const char *const keys[SP_DETAIL_COUNT] = {
        "scr_duhoc_assault_drones", "scr_duhoc_assault_fast", "scr_elalamein_fxlevel",
        "scr_88ridge_fxlevel", "scr_duhoc_defend_fast", "scr_rhine_fast",
        "scr_silotown_minspec", "scr_hill400defend_minspec", "scr_moscow_fx",
        "scr_moscow_drones", "scr_88ridge_fast", "scr_demolition_fast", "scr_toujane_ride_fast"
    };
    return keys[i];
}

static inline int SpDetailValid(const char *text)
{
    return text && strspn(text,"01") == SP_DETAIL_COUNT && !text[SP_DETAIL_COUNT];
}
#endif
