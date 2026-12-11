#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static clientStatic_t state;
static byte *cls_ptr_195ecac = (byte *)&state;
static FILE *cache;

static int FS_SV_FOpenFileRead(const char *name, fileHandle_t *handle)
{
    assert(!strcmp(name, "servercache.dat"));
    rewind(cache);
    *handle = 1;
    return 1;
}

static fileHandle_t FS_SV_FOpenFileWrite(const char *name)
{
    assert(!strcmp(name, "servercache.dat"));
    cache = tmpfile();
    assert(cache);
    return 1;
}

static int FS_Read(void *data, int size, fileHandle_t handle)
{
    assert(handle == 1);
    return (int)fread(data, 1, size, cache);
}

static int FS_Write(const void *data, int size, fileHandle_t handle)
{
    assert(handle == 1);
    return (int)fwrite(data, 1, size, cache);
}

static void FS_FCloseFile(fileHandle_t handle) { assert(handle == 1); }
static void CL_SortGlobalServers(void) {}
static int NET_CompareAdrSigned(netadr_t *a, netadr_t *b) { return memcmp(a, b, sizeof(*a)); }

#include "browser_cache_source.h"

int main(void)
{
    const int globalCapacity = sizeof(state.globalServers) / sizeof(state.globalServers[0]);
    const int favoriteCapacity = sizeof(state.favoriteServers) / sizeof(state.favoriteServers[0]);
    state.numglobalservers = globalCapacity;
    state.numfavoriteservers = favoriteCapacity;
    for (int i = 0; i < globalCapacity; ++i)
        state.globalServers[i].adr.port = i + 1;
    strcpy(state.globalServers[0].hostName, "Internet server");
    strcpy(state.globalServers[globalCapacity - 1].hostName, "Last Internet server");
    strcpy(state.favoriteServers[favoriteCapacity - 1].hostName, "Last favorite");
#if COD2_RECONCILED && COD2_IS_PATCH_13
    for (int i = 0; i < 4; ++i) {
        state.favoriteServers[i].voice = i & 1;
        state.favoriteServers[i].punkbuster = i >> 1;
        state.favoriteServers[i].requestCount = 17 + i;
    }
#endif
    LAN_SaveServersToCache();
    memset(&state, 0, sizeof(state));
    LAN_LoadCachedServers();
    assert(state.numglobalservers == globalCapacity && state.numfavoriteservers == favoriteCapacity);
    assert(!strcmp(state.globalServers[0].hostName, "Internet server"));
    assert(!strcmp(state.globalServers[globalCapacity - 1].hostName, "Last Internet server"));
    assert(!strcmp(state.favoriteServers[favoriteCapacity - 1].hostName, "Last favorite"));
#if COD2_RECONCILED && COD2_IS_PATCH_13
    for (int i = 0; i < 4; ++i) {
        assert(state.favoriteServers[i].voice == (i & 1));
        assert(state.favoriteServers[i].punkbuster == (i >> 1));
        assert(state.favoriteServers[i].requestCount == 17 + i);
    }
#endif

    /* A complete payload with an out-of-range count must still be rejected. */
    const int invalid[][2] = {{globalCapacity + 1, favoriteCapacity}, {globalCapacity, favoriteCapacity + 1}};
    for (int i = 0; i < 2; ++i) {
        assert(fseek(cache, sizeof(int), SEEK_SET) == 0);
        assert(fwrite(invalid[i], sizeof(int), 2, cache) == 2);
        LAN_LoadCachedServers();
        assert(state.numglobalservers == 0 && state.numfavoriteservers == 0);
    }
    fclose(cache);

#if !defined(COD2_X64)
    cache = tmpfile();
    assert(cache);
    const int legacy[] = {1, 1, 1, 0x298100};
    strcpy(state.favoriteServers[0].hostName, "Old favorite");
#if COD2_RECONCILED && COD2_IS_PATCH_13
    /* A previous wasm32 build wrote just the voice boolean at offset 32. */
    assert(sizeof(serverInfo_t) == 144);
    ((byte *)&state.favoriteServers[0])[32] = 1;
#endif
    FS_Write(legacy, sizeof(legacy), 1);
    FS_Write(state.globalServers, 0x298100, 1);
    FS_Write(state.favoriteServers, 0x4400, 1);
    memset(&state, 0, sizeof(state));
    LAN_LoadCachedServers();
    assert(state.numfavoriteservers == 1 && !strcmp(state.favoriteServers[0].hostName, "Old favorite"));
#if COD2_RECONCILED && COD2_IS_PATCH_13
    assert(state.favoriteServers[0].voice && !state.favoriteServers[0].punkbuster);
#endif
    fclose(cache);
#endif
    cache = tmpfile();
    assert(cache);
    const int truncated[] = {1, 1, 1, sizeof(state.globalServers) + sizeof(state.favoriteServers)};
    FS_Write(truncated, sizeof(truncated), 1);
    LAN_LoadCachedServers();
    assert(state.numglobalservers == 0 && state.numfavoriteservers == 0);
    fclose(cache);
    return 0;
}
