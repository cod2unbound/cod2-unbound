/* Run on a game pthread with WasmFS and a fresh loopback origin. The first
 * page is destroyed while the response is pending. The next page must
 * request the rest and install exactly the expected bytes. */
#include "common_types.h"
#include "www_download.h"
#include <assert.h>
#include <emscripten.h>
#include <emscripten/wasmfs.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "web/download_cache.h"

static clientConnection_t connection;
static clientConnection_t *client = &connection;
void *clc_ptr = &client;
LegacyHacks *legacyHacks;

qboolean FS_CreatePath(char *path) { return 0; }

static const char file[] = "/opfs/home/map.iwd.tmp";
static const char url[] = "http://127.0.0.1/map.iwd";

static void inspect(void)
{
    DL_DownloadLoop();
    if (DL_InProgress()) return;
    emscripten_cancel_main_loop();
    assert(DL_GetStatus() == DL_STATUS_DONE);
    assert(DL_InstallArchive(file, "/opfs/home/map.iwd"));
    FILE *f = fopen("/opfs/home/map.iwd", "rb");
    assert(f);
    for (int i = 0; i < 262144; ++i)
        assert(fgetc(f) == (i == 0 ? 'P' : i == 1 ? 'K' : i % 251));
    assert(fgetc(f) == EOF && !ferror(f));
    fclose(f);
    DownloadPart check;
    Part_Select(&check, &connection.serverAddress, url, file);
    assert(!check.offset && access(check.path, F_OK) != 0);
    MAIN_THREAD_EM_ASM({ Module['verified'](); });
}

int main(void)
{
    backend_t backend = wasmfs_create_opfs_backend();
    assert(backend && !wasmfs_create_directory("/opfs", 0777, backend));
    assert(!mkdir("/opfs/home", 0700) || errno == EEXIST);
    connection.serverAddress.port = 28960;
    connection.serverAddress.ip[0] = 127;
    connection.serverAddress.ip[3] = 1;
    DownloadPart source, other;
    Part_Select(&source, &connection.serverAddress, url, file);
    netadr_t second = connection.serverAddress;
    second.port++;
    Part_Select(&other, &second, url, file);
    assert(!other.offset && strcmp(other.path, source.path));
    if (MAIN_THREAD_EM_ASM_INT({ return location.search === '?again'; })) {
        assert(source.offset > 0 && source.offset <= 131072);
        assert(source.info.total == 262144 && !strcmp(source.info.tag, "\"map-v1\""));
    } else {
        assert(!source.offset);
        assert(!Part_Begin(&source, 100, "W/\"weak\""));
        assert(!Part_Begin(&source, PART_LIMIT+1, "\"big\""));
        assert(Part_Begin(&other, 100, "\"old\""));
        FILE *f = fopen(other.path, "wb");
        assert(f && fputs("PK", f) >= 0 && !fclose(f));
        assert(Part_Reserve(&source, PART_LIMIT));
        assert(access(other.path, F_OK) != 0 && access(other.meta, F_OK) != 0);
    }
    assert(DL_BeginDownload(file, url, 0));
    emscripten_set_main_loop(inspect, 20, 1);
}
