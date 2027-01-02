#ifndef CAMPAIGN_WINDOW_CONTROLS_H
#define CAMPAIGN_WINDOW_CONTROLS_H
#include "controls.h"
#include <SDL_events.h>

enum { SP_MOUSE_BUTTONS = 5, SP_KEY_STATE = SDL_NUM_SCANCODES + SP_MOUSE_BUTTONS };
enum { SP_SENSITIVITY, SP_VOLUME, SP_INVERT, SP_SUBTITLES, SP_BATTLE_DETAIL, SP_SETTING_COUNT };
void SpControlsInit(int check);
int SpControlsWrite(void);
int SpControlDown(const Uint8 *keys, SpControl action);
int SpControlConflict(int code);
void SpControlAssign(SpControl action, int code);
void SpControlsReset(void);
const char *SpControlName(SpControl action);
const char *SpControlKey(SpControl action);
void SpChangeOption(int option, int direction);
const char *SpOptionText(int option);
int SpShowSubtitles(void);
const char *SpBattleTable(void);
int SpReducedDetail(void);
#endif
