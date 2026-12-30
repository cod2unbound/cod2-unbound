/* The native window loop never leaves its pthread. Chromium presents an
   OffscreenCanvas on return to the event loop, so hand off the completed
   buffer at swap instead. Only one image can be in flight. */
#include <emscripten.h>

extern void __real_SDL_GL_SwapWindowDirect(void);

void __wrap_SDL_GL_SwapWindowDirect(void)
{
    static int pending;
    __real_SDL_GL_SwapWindowDirect();
    EM_ASM({
        if (!Atomics.exchange(HEAP32, $0 >> 2, 1)) {
            const image = GLctx.canvas.transferToImageBitmap();
            self.postMessage({campaignFrame:image, pending:$0}, [image]);
        }
    }, &pending);
}
