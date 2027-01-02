/* A synchronous native game loop does not yield to the worker's event
   loop. Transfer a completed frame explicitly. Reuse one pixel buffer,
   even during a long session or while waiting for a background tab. */
#include <emscripten.h>
#include <stdlib.h>
#include <emscripten/threading.h>
#include "../window_menu.h"

extern void __real_SDL_GL_SwapWindowDirect(void);

static int pending, hidden;

int SpWindowHidden(void)
{
    static int watching;
    if (!watching) {
        watching = 1;
        MAIN_THREAD_ASYNC_EM_ASM({
            const address = $0 >> 2;
            const update = () => Atomics.store(HEAP32, address, document.hidden ? 1 : 0);
            document.addEventListener('visibilitychange', update);
            update();
        }, &hidden);
    }
    return __atomic_load_n(&hidden,__ATOMIC_ACQUIRE);
}

int SpWaitForDisplay(double remainingMs)
{
    /* The main thread has one outstanding animation frame. Don't draw
       another world that would be discarded, or delay the next command. */
    if (!__atomic_load_n(&pending,__ATOMIC_ACQUIRE)) return 0;
    emscripten_futex_wait(&pending,1,remainingMs);
    return 1;
}

void __wrap_SDL_GL_SwapWindowDirect(void)
{
    static unsigned char *pixels;
    static size_t capacity;
    __real_SDL_GL_SwapWindowDirect();
    if (__atomic_exchange_n(&pending,1,__ATOMIC_ACQUIRE)) return;
    unsigned width = EM_ASM_INT({ return GLctx.drawingBufferWidth; });
    unsigned height = EM_ASM_INT({ return GLctx.drawingBufferHeight; });
    if (!width || !height || width > 4096 || height > 4096) abort();
    size_t size = 4*width*height;
    if (size > capacity) {
        pixels = realloc(pixels,size);
        if (!pixels) abort();
        capacity = size;
    }
    EM_ASM({
        GLctx.readPixels(0, 0, $0, $1, GLctx.RGBA, GLctx.UNSIGNED_BYTE,
                         HEAPU8.subarray($2, $2 + $3));
    }, width, height, pixels, size);
    MAIN_THREAD_ASYNC_EM_ASM({
        Module['present']($0, $1, $2, $3);
    }, width, height, pixels, &pending);
}
