/* Included by src/PC/win32/win_net.c in the browser build (COD2_HOSTED). */
#include <emscripten.h>

#include <stdatomic.h>
#include "web/goodbye.h"

static atomic_int webPacketsReady;
#ifdef __EMSCRIPTEN_PTHREADS__
extern int Web_HostOnGameThread(void);
extern int Web_RouteOnGameThread(void);
extern int Web_UseWorkerRoute(void);
extern int Web_RouteSuspended(void);

static int webRoutePacketsReady;

EMSCRIPTEN_KEEPALIVE void cod2_web_route_packet(void)
{
    webRoutePacketsReady = 1;
}
#endif

EMSCRIPTEN_KEEPALIVE void cod2_web_packet_ready(void)
{
    atomic_store(&webPacketsReady, 1);
}

static int Web_ReadDatagram(byte *out, int capacity, byte *ip, unsigned short *port)
{
#ifdef __EMSCRIPTEN_PTHREADS__
    if (webRoutePacketsReady) {
        webRoutePacketsReady = 0;
        if (Web_RouteOnGameThread()) {
            int length = EM_ASM_INT({
                return Module['workerRoute'].readDatagram(HEAPU8, $0, $1, $2, $3);
            }, out, capacity, ip, port);
            if (length) return length;
        }
    }
#endif
    if (!atomic_load(&webPacketsReady))
        return 0;
    atomic_store(&webPacketsReady, 0);
#ifdef __EMSCRIPTEN_PTHREADS__
    if (Web_HostOnGameThread())
        return EM_ASM_INT({
            return Module['workerHost'].readDatagram(HEAPU8, $0, $1, $2, $3);
        }, out, capacity, ip, port);
#endif
    return MAIN_THREAD_EM_ASM_INT({
        return Module['gameTransport']?.readDatagram(HEAPU8, $0, $1, $2, $3) || 0;
    }, out, capacity, ip, port);
}

static int Web_SendDatagram(const void *data, int length, int authorize)
{
    return MAIN_THREAD_EM_ASM_INT({
        return Module['gameTransport']?.send(HEAPU8.subarray($0, $0 + $1), $2) ? 1 : 0;
    }, data, length, authorize);
}

/* Whether this match's relay passes key questions on. Only the site's own matches do. */
int Web_KeyServerInReach(void)
{
    return MAIN_THREAD_EM_ASM_INT({ return Module['gameTransport']?.room ? 1 : 0; });
}

static int Web_SendPeerDatagram(const void *data, int length, const byte *ip, const unsigned short *port)
{
#ifdef __EMSCRIPTEN_PTHREADS__
    if (Web_HostOnGameThread())
        return EM_ASM_INT({
            return Module['workerHost'].sendDatagram(HEAPU8, $0, $1, $2, $3) ? 1 : 0;
        }, data, length, ip, port);
    if (Web_UseWorkerRoute())
        return EM_ASM_INT({
            const route = Module['workerRoute'];
            route.suspended = !!$4;
            return route.sendDatagram(HEAPU8, $0, $1, $2, $3) ? 1 : 0;
        }, data, length, ip, port, Web_RouteSuspended());
#endif
    return MAIN_THREAD_EM_ASM_INT({
        return Module['gameTransport']?.sendDatagram(HEAPU8, $0, $1, $2, $3) ? 1 : 0;
    }, data, length, ip, port);
}

/* The relay keeps this one. Nobody has the address, so no server and no older
 * relay ever gets it. */
int Web_LeaveGoodbye(const void *data, int length)
{
    static const byte ip[4] = {192, 0, 2, 4};
    static const unsigned short port = 0x0100;
    return Web_SendPeerDatagram(data, length, ip, &port);
}
