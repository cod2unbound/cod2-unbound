/* Included by src/PC/win32/win_net.c in the browser build (COD2_HOSTED). */
#include <emscripten.h>

#include <stdatomic.h>

static atomic_int webPacketsReady;

EMSCRIPTEN_KEEPALIVE void cod2_web_packet_ready(void)
{
    atomic_store(&webPacketsReady, 1);
}

static int Web_ReadDatagram(byte *out, int capacity, byte *ip, unsigned short *port)
{
    if (!atomic_load(&webPacketsReady))
        return 0;
    atomic_store(&webPacketsReady, 0);
    return MAIN_THREAD_EM_ASM_INT({
        var queue = Module['gameTransport']?.incoming;
        while (queue && queue.length) {
            var packet = queue.shift();
            if (packet.length && packet.length <= $1) {
                HEAPU8.set(packet, $0);
                if (packet.peer) {
                    HEAPU8.set(packet.peer.subarray(0, 4), $2);
                    HEAPU8.set(packet.peer.subarray(4, 6), $3);
                } else {
                    if (!packet.authorize) continue;
                    HEAPU8.set([192, 0, 2, 2], $2);
                    const sourcePort = 20700;
                    HEAPU8[$3] = sourcePort >> 8;
                    HEAPU8[$3 + 1] = sourcePort & 255;
                }
                if (queue.length) Module._cod2_web_packet_ready();
                return packet.length;
            }
        }
        return 0;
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
    return MAIN_THREAD_EM_ASM_INT({
        var transport = Module['gameTransport'];
        if (!transport) return 0;
        var address = new Uint8Array(6);
        address.set(HEAPU8.subarray($2, $2 + 4));
        address.set(HEAPU8.subarray($3, $3 + 2), 4);
        return transport.sendAddressed(HEAPU8.subarray($0, $0 + $1), address) ? 1 : 0;
    }, data, length, ip, port);
}
