/* SDL 2.32.8 scales both cursor coordinates and pointer-lock deltas by
 * window size / CSS size. Only the cursor belongs in window coordinates.
 * Preserve the original deltas across SDL's synchronous motion callback. */
#include <emscripten/html5.h>
#include <stdint.h>
#include <string.h>

typedef struct SDL_Window SDL_Window;

extern EMSCRIPTEN_RESULT __real_emscripten_set_mousemove_callback_on_thread(
    const char *, void *, bool, em_mouse_callback_func, pthread_t);
extern int __real_SDL_SendMouseMotion(SDL_Window *, uint32_t, int, int, int);

/* SDL registers its single canvas on the thread that processes input. */
static _Thread_local em_mouse_callback_func canvasMove;
static _Thread_local const EmscriptenMouseEvent *motion;

static bool CanvasMotion(int type, const EmscriptenMouseEvent *event, void *data)
{
    if (!canvasMove) return false;
    const EmscriptenMouseEvent *previous = motion;
    motion = event;
    bool handled = canvasMove(type, event, data);
    motion = previous;
    return handled;
}

EMSCRIPTEN_RESULT __wrap_emscripten_set_mousemove_callback_on_thread(
    const char *target, void *data, bool capture, em_mouse_callback_func callback, pthread_t thread)
{
    if ((uintptr_t)target > (uintptr_t)EMSCRIPTEN_EVENT_TARGET_SCREEN &&
        !strcmp(target, "#canvas") && thread == EM_CALLBACK_THREAD_CONTEXT_CALLING_THREAD) {
        canvasMove = callback;
        if (callback) callback = CanvasMotion;
    }
    return __real_emscripten_set_mousemove_callback_on_thread(target, data, capture, callback, thread);
}

int __wrap_SDL_SendMouseMotion(SDL_Window *window, uint32_t mouse, int relative, int x, int y)
{
    /* SDL knows the lock state in event order, even during a page resize. */
    if (motion && relative && mouse == 0) {
        x = motion->movementX;
        y = motion->movementY;
    }
    return __real_SDL_SendMouseMotion(window, mouse, relative, x, y);
}
