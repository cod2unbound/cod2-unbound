/* SDL scales each mouse event using the CSS size of #canvas. Querying the DOM
 * from the game worker waits for the page, including any pending page work.
 * The cursor uses this conversion. mouse_motion.c preserves captured deltas. */
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>

static atomic_uint revision;
static _Atomic double canvasWidth, canvasHeight;

/* One writer on the page. An odd revision means the pair is being replaced. */
EMSCRIPTEN_KEEPALIVE void cod2_web_canvas_size(double width, double height)
{
    atomic_fetch_add(&revision, 1);
    atomic_store(&canvasWidth, width);
    atomic_store(&canvasHeight, height);
    atomic_fetch_add(&revision, 1);
}

extern EMSCRIPTEN_RESULT __real_emscripten_get_element_css_size(const char *, double *, double *);

EMSCRIPTEN_RESULT __wrap_emscripten_get_element_css_size(const char *target, double *width, double *height)
{
    if ((uintptr_t)target > (uintptr_t)EMSCRIPTEN_EVENT_TARGET_SCREEN && !strcmp(target, "#canvas")) {
        unsigned int before = atomic_load(&revision);
        double w = atomic_load(&canvasWidth);
        double h = atomic_load(&canvasHeight);
        if (!(before & 1) && w > 0 && h > 0 && before == atomic_load(&revision)) {
            *width = w;
            *height = h;
            return EMSCRIPTEN_RESULT_SUCCESS;
        }
    }
    /* Preserve the SDK path for other targets, startup and concurrent resizes. */
    return __real_emscripten_get_element_css_size(target, width, height);
}
