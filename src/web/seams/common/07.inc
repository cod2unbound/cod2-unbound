/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
#include <stdatomic.h>
static atomic_int webConnectionEvent;

EMSCRIPTEN_KEEPALIVE void cod2_web_connection_event(int leaving)
{
    atomic_fetch_or(&webConnectionEvent, leaving ? 2 : 1);
}
