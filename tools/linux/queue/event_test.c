/* Exercise the kit's producer and watcher through the pinned SDL2/3 bridge.
 * No game data, display, driver, GPU or physical input is required. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <SDL2/SDL.h>
#include "platform/linux_dxvk.h"

static SDL_Window *sdl_gl_window;
#include "queue_probe.inc"

int main(void)
{
    assert(SDL_Init(SDL_INIT_EVENTS | SDL_INIT_TIMER) == 0);
    assert(SDL_GetHintBoolean("SDL_MOUSE_INTEGER_MODE", SDL_FALSE));
    assert(!SDL_GetHintBoolean("SDL_MOUSE_RELATIVE_SYSTEM_SCALE", SDL_FALSE));
    frequency = SDL_GetPerformanceFrequency();
    recording = Stamp();
    SDL_AddEventWatch(ObserveMotion, NULL);
    worker = SDL_CreateThread(PushMotion, "queue-events", NULL);
    assert(worker);
    int seen = 0;
    while (seen < 5 && Stamp() - recording < 5 * frequency) {
        SDL_Event e;
        if (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_MOUSEMOTION, SDL_MOUSEMOTION) != 1) {
            SDL_Delay(1);
            continue;
        }
        QueueMotion(&e.motion, 1);
        assert(!SDL_AtomicGet(&badEvent));
        assert(frame.events == 1 && frame.raw && frame.dx == ((seen & 1) ? -64 : 64) && frame.dy == 0);
        assert(frame.arrival >= recording && frame.sample >= frame.arrival && frame.age >= 0);
        memset(&frame, 0, sizeof(frame));
        ++seen;
    }
    SDL_AtomicSet(&stopWorker, 1);
    SDL_WaitThread(worker, NULL);
    assert(seen == 5 && generated >= seen);
    SDL_Event stray = {0};
    stray.type = SDL_MOUSEMOTION;
    assert(SDL_PushEvent(&stray) == 1);
    assert(SDL_AtomicGet(&badEvent));
    SDL_DelEventWatch(ObserveMotion, NULL);
    SDL_Quit();
    puts("PASS: SDL producer, timestamps, motion order and rejection of stray input");
    return 0;
}
