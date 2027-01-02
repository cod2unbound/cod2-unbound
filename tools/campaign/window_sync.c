/* Native swap chains wait inside EndFrame when vertical sync is on. */
#include <SDL_video.h>
#include "window_menu.h"

extern SDL_Window *sdl_gl_window;

int SpWindowHidden(void)
{
    return (SDL_GetWindowFlags(sdl_gl_window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) != 0;
}

int SpWaitForDisplay(double remainingMs)
{
    (void)remainingMs;
    return 0;
}
