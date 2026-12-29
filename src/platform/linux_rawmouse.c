#if COD2_LINUX_D3D9
#include <SDL2/SDL.h>
#include <dlfcn.h>
#include <limits.h>
#define __m128 __m128_cod2
#include "common_types.h"
#undef __m128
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

static void Deactivate(void)
{
    active = 0;
    deltaX = deltaY = 0;
}

void MacRawMouse_Shutdown(void)
{
    Deactivate();
    initialized = 0;
    if (SDL_WasInit(SDL_INIT_VIDEO) && SDL_GetRelativeMouseMode())
        SDL_SetRelativeMouseMode(SDL_FALSE);
}

int MacRawMouse_Available(void)
{
    return initialized && SDL_GetRelativeMouseMode() == SDL_TRUE;
}

/* SDL2-compat caches the last successful global request. Ask the same
 * SDL3 instance about the game window too. Never load a second runtime
 * just for diagnostics, or pass it a window owned by another library. */
static void ReportCapture(void)
{
    extern void Com_Printf(const char *, ...);
    extern int MacDisplay_WindowState(void);
    extern SDL_Window *sdl_gl_window;
    extern void *imp_cl;
    extern const dvar_t *com_developer, *cl_bypassMouseInput;
    extern dvar_t *in_mouse, *in_nograb;
    static int reported;
    if (reported || !com_developer || !com_developer->current.integer)
        return;

    /* Only report focused gameplay. A failed request and an intentional
     * release both turn off raw input, but only the former is diagnostic. */
    clientActive_t *client = imp_cl ? *(clientActive_t **)imp_cl : NULL;
    SDL_Window *window = sdl_gl_window;
    if (!window || !client || !client->active || !in_mouse || !in_mouse->current.enabled ||
        (in_nograb && in_nograb->current.enabled) || MacDisplay_WindowState() != 3)
        return;
    int catchers = client->keyCatchers;
    if (cl_bypassMouseInput && cl_bypassMouseInput->current.enabled)
        catchers &= ~8;
    if (catchers & ~16)
        return;
    reported = 1;

    const char *driver = SDL_GetCurrentVideoDriver();
    const char *relative = "unknown";
    void *sdl = dlopen("libSDL3.so.0", RTLD_NOLOAD | RTLD_LAZY);
    if (sdl) {
        SDL_Window *(*byId)(Uint32) = dlsym(sdl, "SDL_GetWindowFromID");
        _Bool (*getRelative)(SDL_Window *) = dlsym(sdl, "SDL_GetWindowRelativeMouseMode");
        if (byId && getRelative && byId(SDL_GetWindowID(window)) == window)
            relative = getRelative(window) ? "on" : "off";
        dlclose(sdl);
    }
    Com_Printf("Linux mouse: driver=%s requested=on relative=%s window=%s raw=%s systemScale=%s\n",
        driver ? driver : "unknown", SDL_GetRelativeMouseMode() ? "on" : "off", relative,
        active ? "on" : "off", SDL_GetHintBoolean("SDL_MOUSE_RELATIVE_SYSTEM_SCALE", SDL_FALSE) ? "on" : "off");
}

void MacRawMouse_SetActive(int enabled)
{
    if (enabled && MacRawMouse_Available())
        active = 1;
    else
        Deactivate();
    ReportCapture();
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
    Deactivate();
    if (mode == 0 || mode == 2)
        return NULL;
    return "SDL mouse input uses the main thread. Use m_rinput 2 instead. m_rinput was set to 0.";
}
#endif
#endif
