#ifndef COD2_LINUX_DXVK_H
#define COD2_LINUX_DXVK_H

#include <stddef.h>
#include <stdint.h>
#define COBJMACROS
#include <windows.h>
/* The native SDK leaves THIS and THIS_ empty, even for its C vtables.
 * Its C call macros pass the interface pointer as the first argument. */
#undef THIS
#undef THIS_
#define THIS void *self
#define THIS_ void *self,
#include <d3d9.h>

#endif
