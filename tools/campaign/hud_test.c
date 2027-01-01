#undef NDEBUG
#include <assert.h>
#include "hud.h"

int main(void)
{
    float p[3] = {0, 0, 0}, east[3] = {750, 0, 500}, north[3] = {0, 9000, 10};
    float x, y;
    HudProject(p,0,east,1500,&x,&y);
    assert(fabsf(x) < .001f && fabsf(y+21.875f) < .001f);
    HudProject(p,0,north,1500,&x,&y);
    assert(fabsf(x+43.75f) < .001f && fabsf(y) < .001f);
    HudProject(p,90,north,7000,&x,&y);
    assert(fabsf(x) < .001f && fabsf(y+43.75f) < .001f);
    HudProject(p,90,p,0,&x,&y);
    assert(!x && !y);

    HudClock clock = {0};
    SpPresentation ui = {.current = 2};
    SpObjective *goal = &ui.objectives[2];
    goal->markers = 31;
    HudCompassTick(&clock,&ui,50,0);
    assert(HudFade(clock.compass,50,8000) == 1);
    HudCompassTick(&clock,&ui,203,0);
    assert(HudFade(clock.compass,203,8000) == .5f);
    goal->points[3][0] = 90; /* Moving a point doesn't restart the clock. */
    HudCompassTick(&clock,&ui,210,0);
    assert(!HudFade(clock.compass,210,8000));
    goal->markers = 15;
    HudCompassTick(&clock,&ui,211,0);
    assert(clock.compass == 211);
    ui.objectives[31].additional = 1;
    HudCompassTick(&clock,&ui,250,0);
    assert(clock.compass == 250);
    HudCompassTick(&clock,&ui,430,1);
    HudCompassTick(&clock,&ui,431,0);
    assert(clock.compass == 430);
    assert(HudFade(0,0,8000) == 0 && HudFade(10,9,8000) == 0);
    return 0;
}
