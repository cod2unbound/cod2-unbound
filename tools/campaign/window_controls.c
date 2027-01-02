/* Translate physical controls before recording commands. Replay reads
   the commands directly, so changing a key never changes movement. */
#include "probe.h"
#include "window_controls.h"
#include "run_file.h"
#include "detail_table.h"
#include <stdlib.h>
#include <SDL_keyboard.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

extern const dvar_t *cl_sensitivity, *m_pitch, *snd_volume;
extern void Dvar_SetFloat(const dvar_t *, float);

static const int defaults[SP_KEY_CONTROLS] = {
    SDL_SCANCODE_W,SDL_SCANCODE_S,SDL_SCANCODE_A,SDL_SCANCODE_D,
    SDL_SCANCODE_SPACE,SDL_SCANCODE_C,SDL_SCANCODE_Z,SDL_SCANCODE_V,SDL_SCANCODE_F,
    -SDL_BUTTON_LEFT,-SDL_BUTTON_RIGHT,SDL_SCANCODE_R,SDL_SCANCODE_G,SDL_SCANCODE_Q,
    SDL_SCANCODE_B,SDL_SCANCODE_L,SDL_SCANCODE_E,SDL_SCANCODE_TAB,SDL_SCANCODE_1,SDL_SCANCODE_2
};
static int bindings[SP_KEY_CONTROLS], subtitles, reduced, changed, checking;
static char battle[SP_DETAIL_COUNT+1];

extern int FS_FOpenFileRead(const char *, int *, int);
extern int FS_Read(void *, int, int);
extern void FS_FCloseFile(int);

/* Use the mounted game data. Never choose a preset from the hardware. */
static void BattleTable(void)
{
    int file = 0;
    int size = FS_FOpenFileRead("configure.csv",&file,0);
    battle[0] = 0;
    if (!file) return;
    if (size > 0 && size <= 1024*1024) {
        char *data = malloc((size_t)size+1);
        if (data) {
            data[size] = 0;
            if (FS_Read(data,size,file) != size || memchr(data,0,size) || !SpDetailTable(data,battle))
                battle[0] = 0;
            free(data);
        }
    }
    FS_FCloseFile(file);
}

const char *SpBattleTable(void) { return battle[0] ? battle : NULL; }
int SpReducedDetail(void) { return reduced; }

static char labels[SP_KEY_CONTROLS][64];

const char *SpControlName(SpControl action)
{
    static const char *names[SP_KEY_CONTROLS] = {
        "MENU_MOVE_FORWARD","MENU_MOVE_BACK","MENU_MOVE_LEFT","MENU_MOVE_RIGHT",
        "MENU_JUMP","MENU_CROUCH","MENU_PRONE","MENU_LEAN_LEFT","MENU_LEAN_RIGHT",
        "MENU_ATTACK","MENU_AIM_DOWN_THE_SIGHT","MENU_RELOAD_WEAPON","MENU_THROW_FRAG_GRENADE",
        "MENU_THROW_SMOKE_GRENADE","MENU_MELEE_ATTACK","MENU_BINOCULARS","MENU_USE",
        "MENU_SHOW_OBJECTIVES_SCORES","Weapon 1","Weapon 2"
    };
    return names[action];
}

const char *SpControlKey(SpControl action) { return labels[action]; }

static void Bind(SpControl action, int code)
{
    bindings[action] = code;
    char *text = labels[action];
    if (code < 0) {
        /* SDL numbers the middle button before the right button. */
        int mouse = code == -SDL_BUTTON_RIGHT ? 2 : code == -SDL_BUTTON_MIDDLE ? 3 : -code;
        snprintf(text,sizeof(labels[action]),"MOUSE%d",mouse);
    } else {
        snprintf(text,sizeof(labels[action]),"%s",SDL_GetScancodeName((SDL_Scancode)code));
        for (char *p = text; *p; ++p) *p = toupper((unsigned char)*p);
    }
    SpControlLabel(action,code == defaults[action] ? NULL : text);
}

int SpControlDown(const Uint8 *keys, SpControl action)
{
    int code = bindings[action];
    return keys[code < 0 ? SDL_NUM_SCANCODES-code-1 : code] != 0;
}

/* Return -2 for a reserved input, -1 for a free one, or the action to swap. */
int SpControlConflict(int code)
{
    if (!(code >= -SP_MOUSE_BUTTONS && code < 0) &&
        (code < SDL_SCANCODE_A || code >= SDL_NUM_SCANCODES || code == SDL_SCANCODE_ESCAPE ||
         !*SDL_GetScancodeName((SDL_Scancode)code))) return -2;
    for (int i = 0; i < SP_KEY_CONTROLS; ++i)
        if (bindings[i] == code) return i;
    return -1;
}

void SpControlAssign(SpControl action, int code)
{
    int old = SpControlConflict(code);
    if (old == -2 || old == (int)action) return;
    if (old >= 0) Bind(old,bindings[action]);
    Bind(action,code);
    changed = 1;
}

void SpControlsReset(void)
{
    for (int i = 0; i < SP_KEY_CONTROLS; ++i) Bind(i,defaults[i]);
    changed = 1;
}

void SpControlsInit(int check)
{
    checking = check;
    BattleTable();
    const char *detail = getenv("COD2_CAMPAIGN_REDUCED");
    reduced = detail && !strcmp(detail,"1");
    const char *enabled = getenv("COD2_CAMPAIGN_CG_SUBTITLES");
    subtitles = !enabled || strcmp(enabled,"0");
    SpControlsReset();
    changed = 0;
    const char *p = check ? NULL : getenv("COD2_CAMPAIGN_KEYS");
    if (!p) return;
    int codes[SP_KEY_CONTROLS];
    for (int i = 0; i < SP_KEY_CONTROLS; ++i) {
        char *end;
        long code = strtol(p,&end,10);
        if (p == end || code < -SP_MOUSE_BUTTONS || code >= SDL_NUM_SCANCODES ||
            SpControlConflict((int)code) == -2) return;
        for (int j = 0; j < i; ++j) if (codes[j] == code) return;
        codes[i] = (int)code;
        p = end;
    }
    if (!*p)
        for (int i = 0; i < SP_KEY_CONTROLS; ++i) Bind(i,codes[i]);
}

int SpShowSubtitles(void) { return subtitles; }

const char *SpOptionText(int option)
{
    static char text[SP_SETTING_COUNT][32];
    switch (option) {
    case SP_SENSITIVITY:
        snprintf(text[option],sizeof(text[option]),"%.2f",cl_sensitivity->current.value);
        break;
    case SP_VOLUME:
        snprintf(text[option],sizeof(text[option]),"%.0f%%",100*snd_volume->current.value);
        break;
    case SP_BATTLE_DETAIL: return reduced && SpBattleTable() ? "Reduced" : "Full";
    case SP_INVERT: return m_pitch->current.value < 0 ? "MENU_ON" : "MENU_OFF";
    default: return subtitles ? "MENU_ON" : "MENU_OFF";
    }
    return text[option];
}

void SpChangeOption(int option, int direction)
{
    if (option == SP_SUBTITLES) subtitles = !subtitles;
    else if (option == SP_BATTLE_DETAIL && SpBattleTable()) reduced = !reduced;
    else if (option == SP_INVERT) {
        float value = m_pitch->current.value;
        Dvar_SetFloat(m_pitch,value ? -value : -.022f);
    } else if (option == SP_SENSITIVITY) {
        float value = cl_sensitivity->current.value + direction*.25f;
        Dvar_SetFloat(cl_sensitivity,fminf(100,fmaxf(.01f,value)));
    } else if (option == SP_VOLUME && !checking) {
        float value = snd_volume->current.value + direction*.05f;
        Dvar_SetFloat(snd_volume,fminf(1,fmaxf(0,value)));
    }
    changed = 1;
}

/* Each process owns a fresh run directory. The controller publishes
   this record atomically to the profile after a normal exit. */
int SpControlsWrite(void)
{
    if (!changed || checking) return 1;
    FILE *f = SpRunFile("options");
    if (!f) return 0;
    int ok = fprintf(f,"2 %.9f %.9f %.9f %d",cl_sensitivity->current.value,
                     m_pitch->current.value,snd_volume->current.value,subtitles) > 0;
    for (int i = 0; i < SP_KEY_CONTROLS; ++i)
        if (fprintf(f," %d",bindings[i]) < 0) ok = 0;
    if (fprintf(f," %d\n",reduced) < 0) ok = 0;
    return !fclose(f) && ok;
}
