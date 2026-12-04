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
    state.numglobalservers = 1;
    state.numfavoriteservers = 128;
    strcpy(state.globalServers[0].hostName, "Internet server");
    strcpy(state.favoriteServers[127].hostName, "Last favorite");
    LAN_SaveServersToCache();
    memset(&state, 0, sizeof(state));
    LAN_LoadCachedServers();
    assert(state.numglobalservers == 1 && state.numfavoriteservers == 128);
    assert(!strcmp(state.globalServers[0].hostName, "Internet server"));
    assert(!strcmp(state.favoriteServers[127].hostName, "Last favorite"));
    fclose(cache);

#if !defined(COD2_X64)
    cache = tmpfile();
    assert(cache);
    const int legacy[] = {1, 1, 1, 0x298100};
    strcpy(state.favoriteServers[0].hostName, "Old favorite");
    FS_Write(legacy, sizeof(legacy), 1);
    FS_Write(state.globalServers, 0x298100, 1);
    FS_Write(state.favoriteServers, 0x4400, 1);
    memset(&state, 0, sizeof(state));
    LAN_LoadCachedServers();
    assert(state.numfavoriteservers == 1 && !strcmp(state.favoriteServers[0].hostName, "Old favorite"));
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
