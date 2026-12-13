/* Included by src/PC/win32/win_net.c in the browser build (COD2_HOSTED). */
#include <emscripten.h>

#include <stdatomic.h>

static atomic_int webPacketsReady;
#ifdef __EMSCRIPTEN_PTHREADS__
extern int Web_HostOnGameThread(void);
#endif

EMSCRIPTEN_KEEPALIVE void cod2_web_packet_ready(void)
{
    atomic_store(&webPacketsReady, 1);
}

static int Web_ReadDatagram(byte *out, int capacity, byte *ip, unsigned short *port)
{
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

static int Web_SendPeerDatagram(const void *data, int length, const byte *ip, const unsigned short *port)
{
#ifdef __EMSCRIPTEN_PTHREADS__
    if (Web_HostOnGameThread())
        return EM_ASM_INT({
            return Module['workerHost'].sendDatagram(HEAPU8, $0, $1, $2, $3) ? 1 : 0;
        }, data, length, ip, port);
#endif
    return MAIN_THREAD_EM_ASM_INT({
        return Module['gameTransport']?.sendDatagram(HEAPU8, $0, $1, $2, $3) ? 1 : 0;
    }, data, length, ip, port);
}
