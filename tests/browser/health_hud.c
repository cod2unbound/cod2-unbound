/* Capture the actual HUD draw calls for a local player with changing health. */
#include "PC/cgame_mp/cg_newDraw_mp.c"
#include <assert.h>

cg_t cgArray[1];
const dvar_t *cg_drawHealth, *hud_fade_ammodisplay, *hud_fade_healthbar;
const dvar_t *hud_fade_compass, *hud_fade_stance, *hud_fade_offhand;
const dvar_t *hud_health_startpulse_injured, *hud_health_startpulse_critical;
const dvar_t *hud_health_pulserate_injured, *hud_health_pulserate_critical;
const dvar_t *hud_deathQuoteFadeTime;

static dvar_t drawHealth;
static snapshot_t snap;
static Material image;
static const rectDef_t area = {14, 1, 128, 10, 1, 3};
static vec4_t fade = {1, 1, 1, 1};
static int count;
static struct {
    float x, w, left, right;
    vec4_t rgba;
} calls[2];

static dvar_t *setting(void)
{
    static dvar_t vars[32];
    static unsigned used;
    assert(used < sizeof(vars) / sizeof(*vars));
    return &vars[used++];
}

const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, unsigned short flags)
{
    dvar_t *v = setting();
    v->current.value = value;
    return v;
}

const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags)
{
    dvar_t *v = setting();
    v->current.integer = value;
    return v;
}

const dvar_t *Dvar_RegisterBool_mac(const char *name, int value, int flags)
{
    dvar_t *v = setting();
    v->current.enabled = value;
    return v;
}

const dvar_t *Dvar_FindVar(const char *name)
{
    assert(!strcmp(name, "cg_drawHealth"));
    return &drawHealth;
}

int CL_GetKeyCatchers(void) { return 0; }
Bool CL_GetDisplayHUDWithKeycatchUI(void) { return 0; }

float *CG_FadeColor(int start, int duration, int out)
{
    assert(start == cg->healthFadeTime && duration == 2000 && out == 700);
    return fade;
}

void CL_DrawStretchPic(float x, float y, float w, float h, int ha, int va,
                       float s, float t, float s2, float t2, const vec_t *rgba, MaterialHandle m)
{
    assert(m == &image && count < 2);
    assert(y == area.y && h == area.h && ha == area.horzAlign && va == area.vertAlign);
    assert(t == 0 && t2 == 1);
    calls[count].x = x;
    calls[count].w = w;
    calls[count].left = s;
    calls[count].right = s2;
    memcpy(calls[count++].rgba, rgba, sizeof(vec4_t));
}

void UI_DrawHandlePic(float x, float y, float w, float h, int ha, int va,
                      const vec_t *rgba, MaterialHandle m)
{
    CL_DrawStretchPic(x, y, w, h, ha, va, 0, 0, 1, 1, rgba, m);
}

#define NEAR(a, b) assert(fabsf((a) - (b)) < 0.0001f)
#define DRAW(fn, expected) do { \
    count = 0; \
    fn(&area, &image, (vec4_t){1, 1, 1, 1}); \
    assert(count == (expected)); \
} while (0)

static void overlay(void)
{
    /* The optional health bar starts off. The full-screen warning still pulses. */
    cg->time = 1000;
    CG_ResetLowHealthOverlay();
    snap.ps.stats[0] = 35;
    DRAW(CG_DrawLowHealthOverlay, 0);
    snap.ps.stats[0] = 12;
    DRAW(CG_DrawLowHealthOverlay, 0);
    assert(cg->healthOverlayPulseDuration == 150);
    cg->time += 75;
    DRAW(CG_DrawLowHealthOverlay, 1);
    NEAR(calls[0].rgba[3], 0.5f);
    cg->time += 75;
    DRAW(CG_DrawLowHealthOverlay, 1);
    NEAR(calls[0].rgba[3], 1.0f);
    cg->time += 320;
    DRAW(CG_DrawLowHealthOverlay, 1);
    NEAR(calls[0].rgba[3], 0.7f);
    cg->time += 400;
    DRAW(CG_DrawLowHealthOverlay, 1);
    NEAR(calls[0].rgba[3], 0.6f);
    snap.ps.stats[0] = 0;
    DRAW(CG_DrawLowHealthOverlay, 0);

    const float magnitudes[] = {1, 0.8f, 0.6f, 0.3f};
    for (int i = 0; i < 4; ++i) {
        CG_ResetLowHealthOverlay();
        cg->healthOverlayOldHealth = 0.12f;
        cg->healthOverlayPulseIndex = i;
        CG_PulseLowHealthOverlay(0.12f);
        NEAR(cg->healthOverlayToAlpha, magnitudes[i]);
    }
}

static void bar(void)
{
    snap.ps.stats[0] = 100;
    DRAW(CG_DrawPlayerHealthBar, 0);
    DRAW(CG_DrawPlayerHealthBack, 0);
    drawHealth.current.enabled = 1;
    cg->frametime = 100;
    DRAW(CG_DrawPlayerHealthBar, 1);
    assert(calls[0].w == 128);
    NEAR(calls[0].rgba[0], 0);
    NEAR(calls[0].rgba[1], 1);
    snap.ps.stats[0] = 75;
    DRAW(CG_DrawPlayerHealthBar, 2);
    assert(calls[0].w == 96 && calls[1].w == 32);
    NEAR(calls[0].rgba[0], 0.5f);
    NEAR(calls[0].right, 0.75f);
    NEAR(calls[1].left, 0.75f);
    NEAR(calls[1].x, area.x + 96);
    NEAR(calls[1].rgba[0], 1);
    NEAR(calls[1].rgba[1], 0);
    DRAW(CG_DrawPlayerHealthBar, 2);
    NEAR(calls[1].right, 0.88f);
    snap.ps.clientNum++;
    snap.ps.stats[0] = 12;
    DRAW(CG_DrawPlayerHealthBar, 1);
    NEAR(calls[0].w, 15.36f);
    NEAR(calls[0].rgba[1], 0.62f);
    cg->lastHealthPulseTime = cg->time - 250;
    DRAW(CG_DrawPlayerHealthBack, 2);
    NEAR(calls[1].rgba[3], 0.5f);
    snap.ps.stats[0] = 50;
    DRAW(CG_DrawPlayerHealthBack, 2);
    NEAR(calls[1].rgba[3], 0.75f);
    fade[3] = 0.25f;
    DRAW(CG_DrawPlayerHealthBack, 2);
    NEAR(calls[1].rgba[3], 0.25f);
    cg->drawHud = 0;
    DRAW(CG_DrawPlayerHealthBack, 0);
    DRAW(CG_DrawPlayerHealthBar, 0);
}

int main(void)
{
    CG_AntiBurnInHUD_RegisterDvars();
    cg_drawHealth = &drawHealth;
    cg->nextSnap = &snap;
    cg->drawHud = 1;
    snap.ps.stats[2] = 100;
    overlay();
    bar();
    puts("Health overlay, bar colors, trail, pulse rates, fade and client switch passed");
    return 0;
}
