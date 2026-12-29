#if COD2_LINUX_D3D9
#include <SDL2/SDL.h>
#include <limits.h>
#include "macos_rawmouse.h"

/* SDL delivers relative motion on the thread pumping the window. Accumulate
 * only the events removed from that queue, so changing focus or switching
 * between menus and gameplay cannot replay an earlier frame's movement. */
static int initialized, active;
static int64_t deltaX, deltaY;
static uint64_t eventCount;

void MacRawMouse_Init(void)
{
    initialized = 1;
}

void MacRawMouse_Shutdown(void)
{
    MacRawMouse_SetActive(0);
    initialized = 0;
    if (SDL_WasInit(SDL_INIT_VIDEO) && SDL_GetRelativeMouseMode())
        SDL_SetRelativeMouseMode(SDL_FALSE);
}

int MacRawMouse_Available(void)
{
    return initialized && SDL_GetRelativeMouseMode() == SDL_TRUE;
}

void MacRawMouse_SetActive(int enabled)
{
    active = enabled && MacRawMouse_Available();
    if (!active)
        deltaX = deltaY = 0;
}

void LinuxRawMouse_Motion(int dx, int dy)
{
    if (!active)
        return;
    deltaX += dx;
    deltaY += dy;
    ++eventCount;
}

static int MotionDelta(int64_t delta)
{
    return delta > INT_MAX ? INT_MAX : delta < INT_MIN ? INT_MIN : (int)delta;
}

int MacRawMouse_Read(int *dx, int *dy)
{
    *dx = MotionDelta(deltaX);
    *dy = MotionDelta(deltaY);
    deltaX = deltaY = 0;
    return *dx || *dy;
}

uint64_t MacRawMouse_EventCount(void)
{
    return eventCount;
}

#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
const char *MacRawMouse_SetMode(int mode)
{
    MacRawMouse_SetActive(0);
    if (mode == 0 || mode == 2)
        return NULL;
    return "SDL mouse input uses the main thread. Use m_rinput 2 instead. m_rinput was set to 0.";
}
#endif
#endif
