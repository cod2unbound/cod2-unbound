/* The Windows multiplayer renderer and server preserve the retail x86
   dot-product order. Single-player checkpoints need the same triangle
   distances on every host. Select the common arithmetic only in this
   translation unit, after loading the real platform ABI and imports. */
#include "common_types.h"
#include "imports.h"
#include "bytematch.h"
#if COD2_WINDOWS_NATIVE
#undef COD2_WINDOWS_NATIVE
#define COD2_WINDOWS_NATIVE 0
#endif
#include "PC/qcommon/cm_mesh.c"
