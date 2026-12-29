/* Keep the SDL initialization header (including platform and SIMD
   declarations) separate from the translated engine headers. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

int SpDriveEvents(void)
{
    return SDL_InitSubSystem(SDL_INIT_EVENTS) == 0;
}
