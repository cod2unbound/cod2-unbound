/* Run on a game pthread with WasmFS and a fresh loopback origin. The first
 * page is destroyed mid-response. Another server installs its version of
 * the file before we return to the first server and resume. */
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
static LegacyHacks ui;
LegacyHacks *legacyHacks = &ui;

qboolean FS_CreatePath(char *path) { return 0; }

/* When B installs map.iwd before A, FS_CompareIwds gives A a new local
 * name with its checksum. A still requests the original remote map.iwd. */
static const char normal[] = "/opfs/home/map.iwd";
static const char alternate[] = "/opfs/home/map.12345678.iwd";
static char file[128];
static const char url[] = "http://127.0.0.1/map.iwd";
static int phase;
static DownloadPart source;

/* One older partial can make room for server B without losing server A's
 * interrupted map. Only the storage estimate is simulated. */
static DownloadPart oldest;

static void low_space(void)
{
    Part_Select(&oldest, &connection.serverAddress, "http://127.0.0.1/old.iwd");
    assert(Part_Begin(&oldest, 8192, "\"old\""));
    oldest.info.started = 1;
    FILE *f = fopen(oldest.meta, "wb");
    assert(f && fwrite(&oldest.info, sizeof(oldest.info), 1, f) == 1 && !fclose(f));
    f = fopen(oldest.path, "wb");
    assert(f && fseek(f, 4095, SEEK_SET) == 0 && fputc(1, f) == 1 && !fclose(f));
    assert(Part_Read(&oldest) && oldest.offset == 4096);
    EM_ASM({
        navigator.storage.estimate = async () => ({quota:262144, usage:4096});
    });
}

static void verify(const char *path, int marker)
{
    FILE *f = fopen(path, "rb");
    assert(f);
    for (int i = 0; i < 262144; ++i)
        assert(fgetc(f) == (i == 0 ? 'P' : i == 1 ? 'K' : (i + marker) % 251));
    assert(fgetc(f) == EOF && !ferror(f));
    fclose(f);
}

static void inspect(void)
{
    DL_DownloadLoop();
    if (DL_InProgress()) return;
    emscripten_cancel_main_loop();
    if (phase == 2 && DL_GetStatus() == DL_STATUS_FAILED) {
        /* After wwwdl fail the game clears the HTTP state before the
         * game connection supplies the complete file under the same name. */
        DL_CancelDownload();
        FILE *f = fopen(file, "wb");
        assert(f);
        for (int i = 0; i < 262144; ++i)
            assert(fputc(i == 0 ? 'P' : i == 1 ? 'K' : i % 251, f) != EOF);
        assert(!fclose(f));
        assert(!DL_InstallArchive(file, normal)); /* existing, different contents */
        assert(Part_Read(&source));
        connection.serverAddress.port++;
        assert(DL_InstallArchive(file, alternate));
        assert(Part_Read(&source));
        connection.serverAddress.port--;
        assert(!rename(alternate, file));
    } else {
        assert(DL_GetStatus() == DL_STATUS_DONE);
    }
    assert(DL_InstallArchive(file, phase == 1 ? normal : alternate));
    if (phase == 1)
        assert(access(oldest.path, F_OK) != 0 && access(oldest.meta, F_OK) != 0);
    verify(normal, 1);
    if (phase == 2) verify(alternate, 0);
    assert(access(source.path, F_OK) != 0 && access(source.meta, F_OK) != 0);
    MAIN_THREAD_EM_ASM({ Module['verified'](); });
}

int main(void)
{
    backend_t backend = wasmfs_create_opfs_backend();
    assert(backend && !wasmfs_create_directory("/opfs", 0777, backend));
    assert(!mkdir("/opfs/home", 0700) || errno == EEXIST);
    phase = MAIN_THREAD_EM_ASM_INT({
        return location.search === '?other' ? 1 : location.search === '?again' ? 2 : 0;
    });
    snprintf(file, sizeof(file), "%s.tmp", phase == 2 ? alternate : normal);
    connection.serverAddress.port = phase == 1 ? 28961 : 28960;
    connection.serverAddress.ip[0] = 127;
    connection.serverAddress.ip[3] = 1;
    DownloadPart other;
    Part_Select(&source, &connection.serverAddress, url);
    netadr_t second = connection.serverAddress;
    second.port++;
    Part_Select(&other, &second, url);
    assert(!other.offset && strcmp(other.path, source.path));
    Part_Select(&other, &connection.serverAddress, "http://127.0.0.1/other.iwd");
    assert(!other.offset && strcmp(other.path, source.path));
    if (phase == 2) {
        verify(normal, 1);
        assert(source.offset > 0 && source.offset <= 131072);
        assert(source.info.total == 262144 && !strcmp(source.info.tag, "\"map-v1\""));
    } else if (phase == 0) {
        assert(!source.offset);
        assert(!Part_Begin(&source, 100, "W/\"weak\""));
        assert(!Part_Begin(&source, PART_LIMIT+1, "\"big\""));
        assert(Part_Begin(&other, 100, "\"old\""));
        FILE *f = fopen(other.path, "wb");
        assert(f && fputs("PK", f) >= 0 && !fclose(f));
        assert(!Part_Trim(&source, 0, 3));
        assert(Part_Read(&other) && other.offset == 2);
        assert(!Part_Trim(&other, 0, 1));
        assert(Part_Read(&other) && other.offset == 2);
        assert(Part_Reserve(&source, PART_LIMIT));
        assert(access(other.path, F_OK) != 0 && access(other.meta, F_OK) != 0);
    } else {
        assert(!source.offset);
    }
    if (phase == 1) low_space();
    ui.cl_downloadSize = 262144; /* Size in the game server redirect. */
    assert(DL_BeginDownload(file, url, 0));
    int initial = MAIN_THREAD_EM_ASM_INT({ return Module['firstPercent'] ?? -1; });
    assert(initial == source.offset * 100 / 262144);
    emscripten_set_main_loop(inspect, 20, 1);
}
