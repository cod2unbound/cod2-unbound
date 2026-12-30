/* A synchronous native game loop does not yield to the worker's event
   loop. Transfer a completed frame explicitly. Reuse one pixel buffer,
   even during a long session or while waiting for a background tab. */
#include <emscripten.h>
#include <stdlib.h>

extern void __real_SDL_GL_SwapWindowDirect(void);

void __wrap_SDL_GL_SwapWindowDirect(void)
{
    static int pending;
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
