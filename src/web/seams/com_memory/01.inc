/* Included by src/PC/universal/com_memory.c in the browser build (COD2_HOSTED). */
#include "web/dvar_register.h"

#include <unistd.h>

/* This arena lives for the lifetime of the engine. With the wasm32 SDK,
 * sbrk advances atomically and the allocator never trims the break. Newly
 * reserved bytes are already zero, including any pre-grown heap pages.
 * Keeping the arena out of calloc avoids touching every page at startup.
 * Hunk_Clear resets the cursors, and the engine clears permanent allocations
 * as usual. The arena must never be passed to free. */
static byte *Host_ReserveHunk(int size)
{
    void *base = sbrk(size);
    return base == (void *)-1 ? NULL : (byte *)base;
}
