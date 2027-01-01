#include "PC/qcommon/cod2x_hud147.h"
#include "PC/qcommon/cod2x_lag147.h"
#include <assert.h>

static void lag_samples(void)
{
    LagHistory h = {0};
    Lag_Frame(&h, 100, 8);
    Lag_Observe(&h, LAG_FRAME, 90, 3099);
    assert(!h.notices[LAG_FRAME].shown);
    Lag_Observe(&h, LAG_FRAME, 20, 3100);
    assert(!h.notices[LAG_FRAME].shown);
    Lag_Observe(&h, LAG_FRAME, 21, 3120);
    assert(Lag_Opacity(&h.notices[LAG_FRAME], 3120) == 1);
    assert(fabsf(Lag_Opacity(&h.notices[LAG_FRAME], 5870) - .5f) < .001f);
    assert(!Lag_Opacity(&h.notices[LAG_FRAME], 6120));
    Lag_Observe(&h, LAG_JITTER, 100, 7000);
    assert(h.notices[LAG_JITTER].shown);
    Lag_Packet(&h, 7000, 100, 1, 50, 0, 15000, 50, 1);
    for (int i = 1; i <= 12; ++i) {
        Lag_Frame(&h, 7000 + i*50, -8);
        Lag_Packet(&h, 7000 + i*50, 100 + i*50, 1+i, 50, 1, i <= 6 ? 15000 : 25000, 50, 1);
        assert(h.notices[LAG_RATE].shown == (i >= 6));
        assert(h.notices[LAG_SERVER_RATE].shown == (i == 12));
    }
    assert(h.notices[LAG_RATE].value == 15000);
    Lag_Packet(&h, 7700, 800, 15, 50, 0, 25000, 50, 1);
    assert(!h.notices[LAG_LOSS].shown);
    Lag_Packet(&h, 7800, 900, 17, 50, 0, 25000, 50, 1);
    assert(h.notices[LAG_LOSS].shown && h.columns[(7800/25) & 255].lost);
    Lag_Frame(&h, 8100, 2);
    Lag_Frame(&h, 8110, 2);
    assert(h.notices[LAG_TIMEOUT].shown);
    puts("Lagometer warmup, hold, fade, loss, silence and rate diagnosis passed");
}

int main(void)
{
    lag_samples();
    float rgb[4] = {0, 0, 0, .35f};
    Cod2x_CrosshairRGB("1.2 -1 .75", rgb);
    assert(rgb[0] == 1 && !rgb[1] && rgb[2] == .75f && rgb[3] == .35f);
    Cod2x_CrosshairRGB("broken", rgb);
    assert(rgb[0] == 1 && rgb[1] == 1 && rgb[2] == 1);
    assert(Cod2x_ScopeScale(.5f, 3, "scope", 0) == 2);
    assert(Cod2x_ScopeScale(1, .5f, "scope", 0) == .5f);
    assert(Cod2x_ScopeScale(0, 3, "scope", 0) == 1);
    assert(Cod2x_ScopeScale(1, 3, "", 0) == 1);
    assert(Cod2x_ScopeScale(1, 3, "scope", 0x300) == 1);
    char label[64];
    Cod2xFrameHistory h = {0};
    uint64_t now = 1000000;
    for (int i = 0; i < 32; ++i)
        assert(!Cod2x_FrameLabel(&h, now += 10000, 1, label));
    assert(Cod2x_FrameLabel(&h, now += 10000, 1, label) && !strcmp(label, "100fps(100-100,0)"));
    for (int mode = 0; mode < 4; ++mode)
        if (mode != 1)
            assert(!Cod2x_FrameLabel(&h, now += 10000, mode, label));
    assert(Cod2x_FrameLabel(&h, now += 10000, 4, label) && !strcmp(label, "100"));
    assert(Cod2x_FrameLabel(&h, now += 10000, 5, label) && !strcmp(label, "100fps(100)"));
    for (int i = 0; i < 32; ++i)
        assert(Cod2x_FrameLabel(&h, now += 5000, 5, label));
    assert(!strcmp(label, "200fps(100)"));
    for (int i = 0; i < 221; ++i)
        assert(Cod2x_FrameLabel(&h, now += 5000, 5, label));
    assert(!strcmp(label, "200fps(200)"));
    assert(!Cod2x_FrameLabel(&h, 1, 4, label));
    puts("Crosshair, scope zoom, counter modes and minimum window passed");
    return 0;
}
