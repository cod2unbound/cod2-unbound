#include "common_types.h"
#include "www_download.h"
#include "PC/qcommon/net_hardening.h"
#include <emscripten/wget.h>
#include <emscripten.h>
#include <stdio.h>
#include <string.h>

extern LegacyHacks *legacyHacks;
static int request = -1;
static int pending;
static char download_path[1024];
static dlStatus_t download_status = DL_STATUS_IDLE;

EM_JS(int, Web_ArchiveURL, (const char *url, char *out, int capacity), {
    var original = UTF8ToString(url);
    var resolved = Module['gameTransport']?.archiveURL?.(original) || original;
    if (lengthBytesUTF8(resolved) >= capacity) return 0;
    stringToUTF8(resolved, out, capacity);
    return 1;
});

EM_JS(void, Web_ArchiveProgress, (const char *name, int percent), {
    Module['archiveProgress']?.(name ? UTF8ToString(name) : '', percent);
});

static void completed(unsigned handle, void *unused, const char *path)
{
    if ((int)handle != request) return;
    request = -1;
    Web_ArchiveProgress(NULL, 0);
    FILE *file = fopen(path, "rb");
    unsigned char magic[2];
    int valid = file && fread(magic, 1, sizeof(magic), file) == sizeof(magic) &&
                magic[0] == 'P' && magic[1] == 'K';
    if (file) fclose(file);
    if (!valid) remove(path);
    download_status = valid ? DL_STATUS_DONE : DL_STATUS_FAILED;
}

static void failed(unsigned handle, void *unused, int http_status)
{
    if ((int)handle != request) return;
    request = -1;
    Web_ArchiveProgress(NULL, 0);
    download_status = DL_STATUS_FAILED;
}

static void progress(unsigned handle, void *unused, int percent)
{
    if ((int)handle != request) return;
    Web_ArchiveProgress(download_path, percent);
    if (legacyHacks)
        legacyHacks->cl_downloadCount = (int)((long long)legacyHacks->cl_downloadSize * percent / 100);
}

void DL_InitDownload(void) {}

void DL_CancelDownload(void)
{
    if (request >= 0) {
        emscripten_async_wget2_abort(request);
        Web_ArchiveProgress(NULL, 0);
    }
    request = -1;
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
    request = emscripten_async_wget2(archive_url, path, "GET", "", NULL,
                                     completed, failed, progress);
    pending = request >= 0;
    download_status = pending ? DL_STATUS_IN_PROGRESS : DL_STATUS_FAILED;
    if (pending) Web_ArchiveProgress(download_path, 0);
    return pending;
}

/* CL_Frame polls once more after the callback so CL_WWWDownload can
 * install the archive or tell the server to fall back to UDP. */
int DL_InProgress(void) { return pending; }
void DL_DownloadLoop(void) { pending = request >= 0; }
dlStatus_t DL_GetStatus(void) { return download_status; }
int DL_DLIsMotd(void) { return 0; }
