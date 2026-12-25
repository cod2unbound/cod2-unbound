/* Drive the existing game script callbacks on the game thread. An idle
 * connection costs an atomic read, without a round trip to the page. */
#include "PC/qcommon/cod2x_websocket.h"
#include <stdatomic.h>
#include <stdlib.h>

struct Cod2xWebSocket {
    _Atomic int ready; /* 0 idle, -1 finished, otherwise bytes including NUL */
};

extern int Web_ModSocketStart(_Atomic int *ready, const char *url, const char *headers, unsigned delay);
extern int Web_ModSocketSend(_Atomic int *ready, const char *message);
extern int Web_ModSocketTake(_Atomic int *ready, char *dest);
extern void Web_ModSocketClose(_Atomic int *ready);
extern void Web_ModSocketFree(_Atomic int *ready);

Cod2xWebSocket *Cod2x_WebSocketConnect(const char *url, const char *headers,
                                      unsigned reconnectMs, unsigned pingMs)
{
    /* The browser handles control frames and exposes no ping timer. */
    (void)pingMs;
    Cod2xWebSocket *ws = malloc(sizeof(*ws));
    if (!ws)
        return NULL;
    atomic_init(&ws->ready, 0);
    if (!Web_ModSocketStart(&ws->ready, url, headers, reconnectMs)) {
        free(ws);
        return NULL;
    }
    return ws;
}

int Cod2x_WebSocketSendText(Cod2xWebSocket *ws, const char *text)
{
    return Web_ModSocketSend(&ws->ready, text);
}

void Cod2x_WebSocketClose(Cod2xWebSocket *ws)
{
    Web_ModSocketClose(&ws->ready);
}

int Cod2x_WebSocketNextEvent(Cod2xWebSocket *ws, Cod2xWebSocketEvent *event)
{
    int size = atomic_load(&ws->ready);
    if (size <= 0)
        return 0;
    char *text = size > 1 ? malloc(size) : NULL;
    int flags = Web_ModSocketTake(&ws->ready, text);
    event->type = flags & 255;
    event->text = text;
    event->closedByRemote = !!(flags & 256);
    event->fullyDisconnected = !!(flags & 512);
    return 1;
}

int Cod2x_WebSocketFinished(Cod2xWebSocket *ws)
{
    return atomic_load(&ws->ready) == -1;
}

void Cod2x_WebSocketFree(Cod2xWebSocket *ws)
{
    if (ws) {
        Web_ModSocketFree(&ws->ready);
        free(ws);
    }
}
