/* Included by src/PC/client_mp/cl_main_pc_mp.c in the browser build (COD2_HOSTED). */
#include <emscripten.h>

#include <stdatomic.h>

static atomic_int webDirectoryReady;

EMSCRIPTEN_KEEPALIVE void cod2_web_directory_ready(void)
{
    atomic_store(&webDirectoryReady, 1);
}

/* The page owns the WebSocket and fetch. Only the game thread updates cls. */
void CL_WebPollDirectory(void)
{
    if (!atomic_load(&webDirectoryReady))
        return;
    atomic_store(&webDirectoryReady, 0);
    size_t capacity = sizeof(cls.globalServers) / sizeof(cls.globalServers[0]) * 6;
    byte *addresses = malloc(capacity);
    int bytes = addresses ? MAIN_THREAD_EM_ASM_INT({
        const transport = Module['gameTransport'];
        const result = transport.directoryReply;
        if (result === undefined) return -2;
        transport.directoryReply = undefined;
        if (result === null || result.length > $1) return -1;
        HEAPU8.set(result, $0);
        return result.length;
    }, addresses, capacity) : -1;
    if (bytes != -2) {
        cls.waitglobalserverresponse = 0;
        if (bytes < 0) {
            Com_Printf("Multiplayer server list unavailable.\n");
        } else {
            cls.numglobalservers = 0;
            for (int i = 0; i < bytes; i += 6) {
                serverInfo_t *server = &cls.globalServers[cls.numglobalservers++];
                memset(server, 0, sizeof(*server));
                server->adr.type = NA_IP;
                memcpy(server->adr.ip, addresses + i, 4);
                memcpy(&server->adr.port, addresses + i + 4, 2);
                server->ping = -1;
                server->dirty = 1;
            }
            CL_SortGlobalServers();
        }
    }
    free(addresses);
}
