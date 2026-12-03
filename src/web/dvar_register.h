#ifndef COD2_WEB_DVAR_REGISTER_H
#define COD2_WEB_DVAR_REGISTER_H

#include "common_types.h"

/* Wasm LTO traps calls whose C prototypes disagree with the definitions. */
void Dvar_SetBool(const dvar_t *dvar, unsigned char value);
const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags);
const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags);
const dvar_t *Dvar_RegisterVec3(const char *name, float x, float y, float z, float min, float max, unsigned short flags);
const dvar_t *Dvar_RegisterVec4(const char *name, float x, float y, float z, float w, float min, float max, unsigned short flags);
const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, unsigned short flags);
const dvar_t *Dvar_RegisterString(const char *name, const char *value, unsigned short flags);
const dvar_t *Dvar_RegisterBool_mac(const char *name, int value, int flags);
const dvar_t *Dvar_RegisterString_mac(const char *name, const char *value, int flags);

#endif
