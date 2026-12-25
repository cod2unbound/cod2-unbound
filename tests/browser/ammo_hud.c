/* Exercise the HUD when the player owns a rifle but the snapshot shows a sidearm. */
#include "PC/cgame_mp/cg_newDraw_mp.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

cg_t cgArray[1];
static centity_t entities[2];
centity_t *cg_entities = entities;
static snapshot_t snap;
static dvar_t enabled, fade;
const dvar_t *hud_fade_ammodisplay = &fade;
static char drawn[3][8];
static int count;

int CL_GetKeyCatchers(void) { return 0; }
Bool CL_GetDisplayHUDWithKeycatchUI(void) { return 0; }
float *CG_FadeColor(int start, int duration, int out) { return NULL; }
int BG_GetNumWeapons(void) { return 3; }
int BG_AmmoForWeapon(int weapon) { return weapon; }
int BG_ClipForWeapon(int weapon) { return weapon; }
int BG_GetAmmoTypeMax(int index) { return 60; }
int BG_GetAmmoClipSize(int index) { return 10; }
qboolean BG_WeaponIsClipOnly(int weapon) { return 0; }
int BG_GetTotalAmmoReserve(const playerState_t *ps, int weapon) { return ps->ammo[weapon]; }

int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = vsnprintf(dest, size, fmt, args);
    va_end(args);
    return result;
}

int UI_TextWidth(const char *text, int maxChars, FontHandle font, float scale) { return 1; }

void UI_DrawText(const char *text, int maxChars, FontHandle font, float x, float y,
                 int ha, int va, float scale, const vec_t *rgba, int style)
{
    assert(count < 3 && strlen(text) < sizeof(drawn[0]));
    strcpy(drawn[count++], text);
}

static void assert_ammo(int clip, int reserve)
{
    const rectDef_t rect = {0, 0, 128, 24, 1, 3};
    static struct Font_s font;
    vec4_t rgba = {1, 1, 1, 1};
    count = 0;
    CG_DrawPlayerAmmoValue(&rect, &font, 1, rgba, NULL, 0, 0);
    if (!clip) {
        assert(count == 0);
        return;
    }
    assert(count == 3 && !strcmp(drawn[2], "|"));
    assert(atoi(drawn[0]) == clip && atoi(drawn[1]) == reserve);
}

int main(void)
{
    playerState_t *ps = &cg->predictedPlayerState;
    hud_enable = &enabled;
    enabled.current.enabled = 1;
    cg->drawHud = 1;
    cg->nextSnap = &snap;
    snap.ps.clientNum = 1;
    entities[1].nextState.weapon = 2;
    cg->weaponSelect = 1;
    ps->weapon = 2;
    ps->weapons[0] = (1 << 1) | (1 << 2);
    ps->ammoclip[1] = 10;
    ps->ammo[1] = 60;
    ps->ammoclip[2] = 6;
    ps->ammo[2] = 18;

    assert_ammo(6, 18);
    ps->weapon = 1;
    assert_ammo(6, 18);
    snap.ps.eFlags = 0x800000;
    assert_ammo(10, 60);
    cg->weaponSelect = BG_GetNumWeapons();
    assert_ammo(6, 18);
    snap.ps.eFlags = 0;
    entities[1].nextState.weapon = 0;
    assert_ammo(0, 0);
    puts("ammo HUD snapshot and selection checks passed");
    return 0;
}
