/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
#include <stdatomic.h>
static atomic_int webConnectionEvent;

/* Only the game thread touches this flag. Com_Error can leave the frame
 * through longjmp, so acknowledge the event after Com_Frame returns. */
static int webConnectionEventHandled;

int Web_TakeHandledConnectionEvent(void)
{
    int handled = webConnectionEventHandled;
    webConnectionEventHandled = 0;
    return handled;
}

EMSCRIPTEN_KEEPALIVE void cod2_web_connection_event(int leaving)
{
    atomic_fetch_or(&webConnectionEvent, leaving ? 2 : 1);
}
