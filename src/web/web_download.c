#include "common_types.h"
#include "www_download.h"
#include "PC/qcommon/net_hardening.h"
#include <errno.h>
#include <limits.h>
#include <emscripten.h>
#include <stdio.h>
#include <string.h>

extern LegacyHacks *legacyHacks;
extern qboolean FS_CreatePath(char *path);
static FILE *archive;
static unsigned char chunk[65536];
static int last_percent;
static int pending;
static char download_path[1024];
static dlStatus_t download_status = DL_STATUS_IDLE;

/* The network connection and loading UI belong to the page. The game
 * calls the downloader on its pthread. Keep both hooks on the page thread. */
static int Web_ArchiveURL(const char *url, char *out, int capacity)
{
    return MAIN_THREAD_EM_ASM_INT({
        var original = UTF8ToString($0);
        var resolved = Module['gameTransport']?.archiveURL?.(original) || original;
        if (lengthBytesUTF8(resolved) >= $2) return 0;
        stringToUTF8(resolved, $1, $2);
        return 1;
    }, url, out, capacity);
}

static void Web_ArchiveProgress(const char *name, int percent)
{
    MAIN_THREAD_EM_ASM({
        Module['archiveProgress']?.($0 ? UTF8ToString($0) : '', $1);
    }, name, percent);
}

/* Keep file I/O on the game thread. The SDK wget helper buffers the whole
 * response on the page and its WasmFS write can leave the OPFS file locked. */
EMSCRIPTEN_KEEPALIVE int Web_WriteArchiveChunk(int size)
{
    if (!archive || size <= 0 || (size_t)size > sizeof(chunk)) return 0;
    if (fwrite(chunk, 1, size, archive) != (size_t)size) return 0;
    if (legacyHacks) {
        int count = legacyHacks->cl_downloadCount;
        legacyHacks->cl_downloadCount = count <= INT_MAX - size ? count + size : INT_MAX;
    }
    return 1;
}

EMSCRIPTEN_KEEPALIVE void Web_ReportArchiveProgress(int percent)
{
    if (percent != last_percent) {
        last_percent = percent;
        Web_ArchiveProgress(download_path, percent);
    }
}

EMSCRIPTEN_KEEPALIVE void Web_FinishArchive(int success)
{
    if (!archive) return;
    if (fclose(archive) != 0) success = 0;
    archive = NULL;
    if (success) {
        unsigned char magic[2];
        FILE *file = fopen(download_path, "rb");
        success = file && fread(magic, 1, sizeof(magic), file) == sizeof(magic) &&
                  magic[0] == 'P' && magic[1] == 'K';
        if (file) fclose(file);
    }
    if (success) Web_ReportArchiveProgress(100);
    else remove(download_path);
    Web_ArchiveProgress(NULL, 0);
    download_status = success ? DL_STATUS_DONE : DL_STATUS_FAILED;
}

EM_JS(void, Web_FetchArchive, (const char *url, unsigned char *buffer, int capacity), {
    const controller = new AbortController();
    Module.cod2ArchiveRequest = controller;
    const address = UTF8ToString(url);
    // Native wwwdl measures inactivity, allowing a slow transfer to keep going.
    let lastActivity = performance.now();
    const checkActivity = () => {
        const remaining = 30000 - (performance.now() - lastActivity);
        if (remaining <= 0) controller.abort();
        else timer = setTimeout(checkActivity, remaining);
    };
    let timer = setTimeout(checkActivity, 30000);
    (async () => {
        let success = false;
        try {
            const response = await fetch(address, {signal: controller.signal});
            if (!response.ok || !response.body) throw new Error('Archive unavailable');
            lastActivity = performance.now();
            const total = Number(response.headers.get('Content-Length'));
            let received = 0;
            const reader = response.body.getReader();
            while (true) {
                const part = await reader.read();
                if (controller.signal.aborted) return;
                if (part.done) break;
                lastActivity = performance.now();
                for (let offset = 0; offset < part.value.length; offset += capacity) {
                    const bytes = part.value.subarray(offset, offset + capacity);
                    HEAPU8.set(bytes, buffer);
                    if (!_Web_WriteArchiveChunk(bytes.length)) throw new Error('Archive write failed');
                }
                received += part.value.length;
                if (total > 0) _Web_ReportArchiveProgress(Math.min(99, Math.floor(100 * received / total)));
            }
            success = true;
        } catch (error) {
            controller.abort();
        } finally {
            clearTimeout(timer);
            if (Module.cod2ArchiveRequest === controller) {
                Module.cod2ArchiveRequest = null;
                _Web_FinishArchive(success);
            }
        }
    })();
});

/* Some OPFS backends cannot move a file. Copy only into a new destination.
 * A completed prior installation may be reused if its bytes match. */
int DL_InstallArchive(const char *source, const char *destination)
{
    if (rename(source, destination) == 0) return 1;
    FILE *input = fopen(source, "rb");
    if (!input) return 0;
    FILE *output = fopen(destination, "wbx");
    int created = output != NULL;
    if (!output && errno == EEXIST) output = fopen(destination, "rb");
    int ok = output != NULL;
    unsigned char existing[4096];
    while (ok) {
        size_t count = fread(chunk, 1, sizeof(existing), input);
        if (!count) {
            ok = !ferror(input);
            if (!created) ok = ok && fgetc(output) == EOF && !ferror(output);
            break;
        }
        if (created) ok = fwrite(chunk, 1, count, output) == count;
        else ok = fread(existing, 1, count, output) == count && !memcmp(chunk, existing, count);
    }
    fclose(input);
    if (output && fclose(output) != 0) ok = 0;
    if (ok) remove(source);
    else if (created) remove(destination);
    return ok;
}

void DL_InitDownload(void) {}

void DL_CancelDownload(void)
{
    if (archive) {
        EM_ASM({
            const request = Module.cod2ArchiveRequest;
            Module.cod2ArchiveRequest = null;
            request?.abort();
        });
        fclose(archive);
        archive = NULL;
        remove(download_path);
        Web_ArchiveProgress(NULL, 0);
    }
    pending = 0;
    download_status = DL_STATUS_CANCELLED;
}

int DL_BeginDownload(const char *path, const char *url, int debug)
{
    DL_CancelDownload();
    if (!path || !*path || strlen(path) >= sizeof(download_path) || !url || !NetHardening_ValidUrl(url)) return 0;
    strcpy(download_path, path);
    char archive_url[4096];
    if (!Web_ArchiveURL(url, archive_url, sizeof(archive_url))) return 0;
    if (FS_CreatePath(download_path) || !(archive = fopen(download_path, "wb"))) {
        download_status = DL_STATUS_FAILED;
        return 0;
    }
    if (legacyHacks) legacyHacks->cl_downloadCount = 0;
    pending = 1;
    last_percent = 0;
    download_status = DL_STATUS_IN_PROGRESS;
    Web_ArchiveProgress(download_path, 0);
    Web_FetchArchive(archive_url, chunk, sizeof(chunk));
    return 1;
}

/* CL_Frame polls once more after the callback so CL_WWWDownload can
 * install the archive or tell the server to fall back to UDP. */
int DL_InProgress(void) { return pending; }
void DL_DownloadLoop(void) { pending = archive != NULL; }
dlStatus_t DL_GetStatus(void) { return download_status; }
int DL_DLIsMotd(void) { return 0; }
