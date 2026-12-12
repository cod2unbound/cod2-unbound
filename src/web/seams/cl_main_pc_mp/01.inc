/* Included by src/PC/client_mp/cl_main_pc_mp.c in the browser build (COD2_HOSTED). */
#include <emscripten.h>

#include <stdatomic.h>

static atomic_int webDirectoryReady;

EMSCRIPTEN_KEEPALIVE void cod2_web_directory_ready(void)
{
    atomic_store(&webDirectoryReady, 1);
}

/* Read cached replies on the game thread, in directory order before sorting.
 * Leave missing, expired or incompatible replies on the regular ping path. */
static void CL_WebApplyDirectoryInfo(const byte *data, size_t size)
{
    const byte *end = data + size;
    while (end - data >= 5) {
        int index = data[0] | (data[1] << 8);
        int ping = data[2] | (data[3] << 8);
        data += 4;
        const byte *next = memchr(data, 0, end - data);
        if (!next || next - data >= 1024 || index >= cls.numglobalservers || ping < 1 || ping > 32767)
            return;
        const char *info = (const char *)data;
        data = next + 1;
        int protocol = atoi(Info_ValueForKey(info, "protocol"));
#if defined(COD2_CODX) && COD2_CODX
        if (!Cod2x_ConnectProtocol(protocol))
#else
        const char *override = Dvar_GetString("debug_protocol");
        if (protocol != (*override ? atoi(override) : 118))
#endif
            continue;
        CL_SetServerInfo(&cls.globalServers[index], info, ping);
    }
}

/* The page owns the WebSocket and fetch. Only the game thread updates cls. */
void CL_WebPollDirectory(void)
{
    if (!atomic_load(&webDirectoryReady))
        return;
    atomic_store(&webDirectoryReady, 0);
    size_t capacity = sizeof(cls.globalServers) / sizeof(cls.globalServers[0]) * 6;
    /* One bounded handoff for both buffers. The first four bytes give the
     * size of the optional detail section after the address table. */
    const int limit = 1024 * 1024;
    byte *block = malloc(4 + capacity + limit);
    byte *addresses = block ? block + 4 : NULL;
    int bytes = addresses ? MAIN_THREAD_EM_ASM_INT({
        const transport = Module['gameTransport'];
        const result = transport.directoryReply;
        if (result === undefined) return -2;
        transport.directoryReply = undefined;
        if (result === null || result.length > $1) return -1;
        const details = transport.directoryDetails;
        transport.directoryDetails = undefined;
        const size = details && details.length <= $2 ? details.length : 0;
        HEAPU32[($0 - 4) >> 2] = size;
        HEAPU8.set(result, $0);
        if (size) HEAPU8.set(details, $0 + result.length);
        return result.length;
    }, addresses, capacity, limit) : -1;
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
            unsigned int size;
            memcpy(&size, block, sizeof(size));
            if (size && size <= limit)
                CL_WebApplyDirectoryInfo(addresses + bytes, size);
            CL_SortGlobalServers();
        }
    }
    free(block);
}
