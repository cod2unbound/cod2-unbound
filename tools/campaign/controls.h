#ifndef CAMPAIGN_CONTROLS_H
#define CAMPAIGN_CONTROLS_H
#include "live.h"

/* Stable order in version 1 of the window's options record. A binding
   belongs to the player. It is independent of the recorded input stream. */
typedef enum {
    SP_KEY_FORWARD, SP_KEY_BACK, SP_KEY_LEFT, SP_KEY_RIGHT, SP_KEY_JUMP, SP_KEY_CROUCH, SP_KEY_PRONE,
    SP_KEY_LEAN_LEFT, SP_KEY_LEAN_RIGHT, SP_KEY_ATTACK, SP_KEY_AIM, SP_KEY_RELOAD, SP_KEY_FRAG,
    SP_KEY_SMOKE, SP_KEY_MELEE, SP_KEY_BINOCULARS, SP_KEY_USE, SP_KEY_OBJECTIVES, SP_KEY_PRIMARY,
    SP_KEY_SECONDARY, SP_KEY_CONTROLS
} SpControl;
/* The interpreter keeps stable control identities. The overlay supplies
   the current labels when it draws a localized, numbered placeholder. */
unsigned char SpScriptKey(const char *label);
SP_API const char *SpHintText(char *out, size_t size, const char *text, const unsigned char keys[4]);
SP_API const char *SpBinding(const char *action);
SP_API void SpControlLabel(SpControl control, const char *name);
#endif
