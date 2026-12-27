/* The engine's record of its last minute, on its way to the page. A page keeps it as a file beside the log
 * (src/web/launcher/src/game-record.ts). After a crash the engine runs no more, so the page asks for it. */
#include "cod2_platform.h"
#include "cod2_host.h"
#include "PC/qcommon/last_minute.h"
#include <emscripten/emscripten.h>

static char text[256 * 160 + 1024];

EMSCRIPTEN_KEEPALIVE const char *cod2_last_minute(void)
{
    return LastMinute_Text(text, sizeof(text), 1) ? text : "";
}

void Host_KeepLastMinute(void)
{
    if (LastMinute_Text(text, sizeof(text), 0))
        MAIN_THREAD_EM_ASM({ if (Module['gameMinute']) Module['gameMinute'](UTF8ToString($0)); }, text);
}
