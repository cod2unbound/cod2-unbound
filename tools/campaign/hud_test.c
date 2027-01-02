#undef NDEBUG
#include <assert.h>
#include "hud.h"
#include "hud_messages.h"

typedef int *MaterialHandle;
static int registrations, icon;
static MaterialHandle CL_RegisterMaterial(const char *name, int track)
{
    assert(name && *name && (track == 6 || track == 7));
    ++registrations;
    return &icon;
}

#include "hud_material.inc"

static void CheckMaterialHandles(void)
{
    ClearHudMaterials();
    char key[24] = "objectiveA";
    assert(SpHudMaterial(key,7) == &icon);
    strcpy(key,"other");
    for (int i = 1; i < 600; ++i)
        assert(SpHudMaterial("objectiveA",7) == &icon);
    assert(registrations == 1);
    SpHudMaterial("objectivea",7);
    SpHudMaterial("objectiveA",6);
    assert(registrations == 3);
    ClearHudMaterials();
    SpHudMaterial("objectiveA",7);
    assert(registrations == 4);
    for (int i = 1; i < HUD_MATERIALS; ++i) {
        snprintf(key,sizeof(key),"icon%d",i);
        SpHudMaterial(key,7);
    }
    int full = registrations;
    assert(SpHudMaterial("extra",7) == &icon);
    assert(SpHudMaterial("extra",7) == &icon);
    assert(SpHudMaterial("objectiveA",7) == &icon);
    assert(registrations == full+2);
}

int main(void)
{
    CheckMaterialHandles();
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
    goal->markers = 30; /* Additional points only, no primary pointer. */
    HudCompassTick(&clock,&ui,50,0);
    assert(HudFade(clock.compass,50,8000) == 1);
    HudCompassTick(&clock,&ui,203,0);
    assert(HudFade(clock.compass,203,8000) == .5f);
    goal->points[3][0] = 90; /* Moving a point doesn't restart the clock. */
    HudCompassTick(&clock,&ui,210,0);
    assert(!HudFade(clock.compass,210,8000));
    goal->markers = 14;
    HudCompassTick(&clock,&ui,211,0);
    assert(clock.compass == 211);
    ui.objectives[31].additional = 1;
    HudCompassTick(&clock,&ui,250,0);
    assert(clock.compass == 250);
    HudCompassTick(&clock,&ui,430,1);
    HudCompassTick(&clock,&ui,431,0);
    assert(clock.compass == 430);
    assert(HudFade(0,0,8000) == 0 && HudFade(10,9,8000) == 0);
    /* Selecting a current objective starts the pointer pulse even
       when the mission never calls objective_ring. The 8 s timeout
       runs from the last frame of the 10 s pulse. */
    HudClock dial = {0};
    goal->positioned = 1;
    goal->location[0] = 50;
    goal->markers = 0;
    HudCompassTick(&dial,&ui,60,0);
    HudCompassTick(&dial,&ui,259,0);
    assert(dial.compass == 259);
    HudCompassTick(&dial,&ui,260,0);
    HudCompassTick(&dial,&ui,320,0);
    assert(dial.compass == 259 && HudFade(dial.compass,320,8000) == 1);
    assert(!HudFade(dial.compass,419,8000));
    goal->ringUntil = 450;
    HudCompassTick(&dial,&ui,430,0);
    HudCompassTick(&dial,&ui,629,0);
    assert(dial.compass == 629);
    HudCompassTick(&dial,&ui,630,0);
    assert(dial.compass == 629);
    ui.current = -1;
    HudCompassTick(&dial,&ui,640,0);
    ui.current = 2;
    HudCompassTick(&dial,&ui,650,0);
    HudCompassTick(&dial,&ui,750,0);
    assert(dial.compass == 750);
    goal->positioned = 0;
    HudCompassTick(&dial,&ui,751,0);
    assert(dial.compass == 750);
    HudGear gear = {0};
    SpInventory inv = {.current = 1, .count = 4};
    inv.items[1] = (SpWeapon){.owned = 1, .kind = SP_PRIMARY, .clip = 8, .reserve = 80};
    inv.items[2] = (SpWeapon){.owned = 1, .kind = SP_FRAG, .clip = 0};
    inv.items[3] = (SpWeapon){.owned = 1, .kind = SP_FRAG, .clip = 2};
    inv.items[4] = (SpWeapon){.owned = 1, .kind = SP_SMOKE, .clip = 3};
    HudGearTick(&gear,&inv,20,0);
    assert(gear.index[0] == 3 && gear.count[0] == 2 && gear.count[1] == 3);
    inv.items[1].clip--;
    HudGearTick(&gear,&inv,80,0);
    assert(!HudFade(gear.grenades,80,3000) && HudFade(gear.ammo,80,3000) == 1);
    inv.items[3].owned = 0;
    HudGearTick(&gear,&inv,140,0);
    assert(!gear.count[0] && gear.index[0] == 2 && gear.grenades == 140);
    assert(!HudFade(gear.ammo,140,3000));
    HudGearTick(&gear,&inv,205,1);
    HudGearTick(&gear,&inv,206,0);
    assert(gear.ammo == 205 && gear.grenades == 205);
    SpHud pulse = {.color={1,1,1}, .colorFrom={.96f,.96f,.5f}, .start=12, .colorTicks=10};
    float tint[3];
    SpHudColor(&pulse,12,tint);
    assert(tint[2] == .5f);
    SpHudColor(&pulse,17,tint);
    assert(tint[2] == .75f && pulse.color[2] == 1);
    SpHudColor(&pulse,22,tint);
    assert(tint[2] == 1);
    HudLines lines = {0};
    HudPush(&lines,250,HudSubtitleDuration(1384),"First",0);
    HudPush(&lines,278,HudSubtitleDuration(1417),"Second",0);
    assert(HudLineAlpha(lines.lines,249) == 0);
    assert(HudLineAlpha(lines.lines,251) == .2f);
    assert(HudLineAlpha(lines.lines,296) == 1 && HudLineAlpha(lines.lines+1,296) == 1);
    assert(HudLineAlpha(lines.lines,305) == .5f && HudLineAlpha(lines.lines,310) == 0);
    assert(HudLineAlpha(lines.lines+1,310) == 1 && HudLineAlpha(lines.lines+1,338) == 0);
    assert(HudSubtitleDuration(10678) == 10678);
    for (int i = 0; i < 7; ++i) HudPush(&lines,400+i,4000,"Goal",1);
    assert(lines.next == 1 && lines.lines[0].start == 406 && lines.lines[1].start == 278);
    assert(lines.lines[0].green && !lines.lines[1].green);
    HudPush(&lines,81,HUD_NOTICE_MS,"Saved",0);
    HudPush(&lines,81,HUD_BOLD_MS,"Hint",0);
    assert(HudLineAlpha(lines.lines+1,181) == 0 && HudLineAlpha(lines.lines+2,181) == 1);
    assert(HudLineAlpha(lines.lines+2,241) == 0);
    return 0;
}
