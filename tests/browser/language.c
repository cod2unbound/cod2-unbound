/* Run the desktop Czech-only language fixture with the selected menu code
 * and the real dvar implementation. No filesystem or demo is active. */
#include "common_types.h"
#include <strings.h>

const dvar_t *fs_ignoreLocalized;
void Dvar_SetInt(const dvar_t *dvar, int value);

int CL_AllowDemoCameraSetting(const dvar_t *dvar) { return 0; }
int I_strnicmp(const char *a, const char *b, int n) { return strncasecmp(a, b, n); }

#include "../fidelity/language.c"
