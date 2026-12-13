/* Replay the SDL motion callback boundary at different canvas sizes.
 * Run with emcc -O2 -sUSE_SDL=2 -Isrc tests/browser/mouse_motion.c -o motion.js && node motion.js */
#include "web/mouse_motion.c"
#include <assert.h>

static em_mouse_callback_func installed;
static int deliveredX, deliveredY;
static Uint32 held;
static int resets, releases;

void __real_SDL_ResetKeyboard(void) { ++resets; }
Uint32 SDL_GetMouseState(int *x, int *y) { return held; }

int SDL_SendMouseButton(SDL_Window *window, Uint32 mouse, Uint8 state, Uint8 button)
{
    assert(!window && mouse == 0 && state == SDL_RELEASED);
    assert(held & SDL_BUTTON(button));
    held &= ~SDL_BUTTON(button);
    ++releases;
    return 1;
}

EMSCRIPTEN_RESULT __real_emscripten_set_mousemove_callback_on_thread(
    const char *target, void *data, bool capture, em_mouse_callback_func callback, pthread_t thread)
{
    installed = callback;
    return EMSCRIPTEN_RESULT_SUCCESS;
}

int __real_SDL_SendMouseMotion(SDL_Window *window, uint32_t mouse, int relative, int x, int y)
{
    deliveredX = x;
    deliveredY = y;
    return 1;
}

typedef struct {
    int locked;
    double width, height;
} View;

static bool SendMotion(int type, const EmscriptenMouseEvent *event, void *data)
{
    const View *view = data;
    int x = view->locked ? event->movementX : event->targetX;
    int y = view->locked ? event->movementY : event->targetY;
    return __wrap_SDL_SendMouseMotion(NULL, 0, view->locked,
                                      (int)(x * 800 / view->width), (int)(y * 600 / view->height));
}

int main(void)
{
    char canvas[] = "#canvas";
    View view = {1, 640, 480};
    EmscriptenMouseEvent event = {.movementX = 8, .movementY = -4, .targetX = 160, .targetY = 120};
    __wrap_emscripten_set_mousemove_callback_on_thread(canvas, &view, false, SendMotion,
                                                       EM_CALLBACK_THREAD_CONTEXT_CALLING_THREAD);
    assert(installed);
    bool delivered = installed(EMSCRIPTEN_EVENT_MOUSEMOVE, &event, &view);
    assert(delivered && deliveredX == 8 && deliveredY == -4);
    view.width = 845.328125;
    view.height = 634;
    event.movementX = -1;
    event.movementY = 1;
    installed(EMSCRIPTEN_EVENT_MOUSEMOVE, &event, &view);
    assert(deliveredX == -1 && deliveredY == 1);

    view = (View){0, 640, 480};
    installed(EMSCRIPTEN_EVENT_MOUSEMOVE, &event, &view);
    assert(deliveredX == 200 && deliveredY == 150);
    __wrap_SDL_SendMouseMotion(NULL, 0, 1, 3, 5);
    assert(deliveredX == 3 && deliveredY == 5);
    __wrap_emscripten_set_mousemove_callback_on_thread(canvas, NULL, false, NULL,
                                                       EM_CALLBACK_THREAD_CONTEXT_CALLING_THREAD);
    assert(!installed);

    held = SDL_BUTTON_LMASK | SDL_BUTTON_MMASK | SDL_BUTTON_RMASK | SDL_BUTTON_X1MASK;
    __wrap_SDL_ResetKeyboard();
    assert(held == SDL_BUTTON_X1MASK && releases == 3 && resets == 1);
    __wrap_SDL_ResetKeyboard();
    assert(releases == 3 && resets == 2);
    return 0;
}
