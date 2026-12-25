/* Included by src/PC/universal/com_files.c in the browser build (COD2_HOSTED). */
#include "web/dvar_register.h"
#include <emscripten.h>
#include <stdlib.h>
#include <unistd.h>
#if defined(COD2_CODX) && COD2_CODX
extern int Web_LoadsForServer(const char *path, int state);
extern int Web_ServerIwd(const char *folder, const char *file, const char *const *files, int count);
#endif
