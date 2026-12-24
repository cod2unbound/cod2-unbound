#ifndef COD2_SHARED_CALLS_H
#define COD2_SHARED_CALLS_H

#include "common_types.h"

/* Calls between files that once declared them differently. A byte returned
   where the caller expects an int happens to work in most builds, but the
   optimised browser build replaces such a call with a trap. The file that
   defines a function and the files that call it all read it here, so the
   compiler refuses a declaration that differs.
   tests/browser/call_types.py looks for new ones. */
qboolean Com_FilterPath(const char *filter, const char *name, int casesensitive);
Bool DObjIgnoreCollision(const DObj *obj, int modelIndex);
int I_CleanChar(char character);
Bool R_RecoverLostDevice(void);
int SND_GetAliasOffset(const snd_alias_t *alias);
scr_thread_t Scr_ExecEntThread(gentity_t *ent, scr_func_t handle, unsigned int paramcount);
void Scr_FreeThread(int handle);

#if defined(COD2_X64)
int MacDisplay_GetSupportsAnisotropicFiltering(void);
int MacDisplay_GetSupportsSeparateBlendFunc(void);
int MacDisplay_IsGLExtensionSupported(const char *name);
#else
Boolean MacDisplay_GetSupportsAnisotropicFiltering(void);
Boolean MacDisplay_GetSupportsSeparateBlendFunc(void);
Boolean MacDisplay_IsGLExtensionSupported(const char *name);
#endif

#endif
