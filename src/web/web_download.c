#include "common_types.h"
#include "www_download.h"
#include "PC/qcommon/net_hardening.h"
#include <errno.h>
#include <limits.h>
#include <emscripten.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static unsigned char chunk[65536];

#if COD2_FEATURE_WWW_DOWNLOAD
#ifdef WEB_WASMFS
#include "download_cache.h"
extern void *clc_ptr;
static DownloadPart part;
static int reserve_pending;
#endif

extern LegacyHacks *legacyHacks;
extern qboolean FS_CreatePath(char *path);
static FILE *archive;
static int last_percent;
static int pending;
static char download_path[1024];
static const char *stage;
static dlStatus_t download_status = DL_STATUS_IDLE;
static int archive_error;
enum { DL_NO_ROOM = -2, DL_NOT_INSTALLED = -3, DL_CANNOT_STORE = -9 };

int DL_CanRetryFromServer(void)
{
    if (download_status != DL_STATUS_FAILED) return 0;
    switch (archive_error) {
    case -4: case -5: case -6: case -7: /* unreachable, stalled, stale or interrupted */
    case -404: case -408: case -410: case -500: case -502: case -503: case -504:
        return 1;
    default:
        return 0;
    }
}

/* The last download ended because this browser cannot store it: -2 with no
 * room left, -9 when it makes no new file. The game server's own transfer
 * would end the same way, after filling what is left block by block. */
int DL_CannotStore(void)
{
    return download_status == DL_STATUS_FAILED &&
           (archive_error == DL_NO_ROOM || archive_error == DL_CANNOT_STORE) ? archive_error : 0;
}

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

static void Web_DropStage(int keep_partial)
{
#ifdef WEB_WASMFS
    if (stage == part.path) {
        if (!keep_partial || !Part_Read(&part)) Part_Discard(&part);
        return;
    }
#endif
    remove(stage);
}

/* A file of this name is in use when another page holds it (EACCES).
 * Anything else can be a full disk or a browser that stores nothing more
 * until it is restarted: both report a plain I/O error. */
static void Web_CannotStore(void)
{
    archive_error = errno == EACCES ? DL_NOT_INSTALLED : DL_CANNOT_STORE;
    download_status = DL_STATUS_FAILED;
    if (archive_error == DL_CANNOT_STORE) Web_DropStage(0);
    Web_ArchiveProgress(download_path, archive_error);
}

/* Keep file I/O on the game thread. The SDK wget helper buffers the whole
 * response on the page and its WasmFS write can leave the OPFS file locked. */
EMSCRIPTEN_KEEPALIVE int Web_WriteArchiveChunk(int size)
{
    if (!archive || size <= 0 || (size_t)size > sizeof(chunk)) return 0;
#ifdef WEB_WASMFS
    /* Reclaim any measured shortage first. A quota estimate can still
     * include files we just evicted for the slot or byte limit. Wait
     * for actual data so a failed request costs no slots either. */
    if (reserve_pending) {
        if (!Part_Reserve(&part, part.info.total)) return -1;
        reserve_pending = 0;
    }
#endif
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

/* Start over when a response cannot reuse the saved prefix.
 * Keep unverifiable files on the normal non-resumable path. */
EMSCRIPTEN_KEEPALIVE int Web_ResetArchive(int total)
{
    if (!archive) return 0;
    fclose(archive);
    remove(stage);
    stage = download_path;
#ifdef WEB_WASMFS
    if (part.path[0]) {
        Part_Discard(&part);
        if (total && Part_Begin(&part, total, (const char *)chunk)) stage = part.path;
    }
    reserve_pending = stage == part.path;
#endif
    archive = fopen(stage, "wb");
    if (!archive) {
        Web_CannotStore();
        return 0;
    }
    if (legacyHacks) legacyHacks->cl_downloadCount = 0;
    Web_ReportArchiveProgress(0);
    return 1;
}

EMSCRIPTEN_KEEPALIVE int Web_ReclaimDownloadSpace(int shortage)
{
#ifdef WEB_WASMFS
    return archive && part.path[0] && shortage > 0 && Part_Trim(&part, 0, shortage);
#else
    (void)shortage;
    return 0;
#endif
}

#if WEB_BUILD
#include <stdlib.h>

extern int fs_numServerReferencedIwds;
extern int fs_serverReferencedIwds[1024];
extern char *fs_serverReferencedIwdNames[1024];
extern unzFile unzOpen(const char *path);
extern int unzGetGlobalInfo(unzFile file, unz_global_info *info);
extern int unzGoToFirstFile(unzFile file);
extern int unzGoToNextFile(unzFile file);
extern int unzGetCurrentFileInfo(unzFile file, unz_file_info *info, char *name, uLong nameSize,
                                 double *extra, uLong extraSize, char *comment, uLong commentSize);
extern int unzOpenCurrentFile(unzFile file);
extern int unzReadCurrentFile(unzFile file, voidp buffer, unsigned int size);
extern int unzCloseCurrentFile(unzFile file);
extern int unzClose(unzFile file);
extern unsigned int Com_BlockChecksum(const void *buffer, int length);

static unsigned int requested_checksum;
static int have_checksum;

/* CL_BeginDownload preserves the remote name even when FS_CompareIwds adds
 * a checksum suffix to the local file. A redirect can disconnect the client
 * and clear the server list, so take a copy before starting the fetch. */
static void Web_RememberIwdVersion(void)
{
    have_checksum = 0;
    if (!legacyHacks) return;
    const char *remote = legacyHacks->cl_downloadName;
    size_t len = strlen(remote);
    if (len <= 4 || strcmp(remote + len - 4, ".iwd")) return;
    for (int i = 0; i < fs_numServerReferencedIwds; ++i) {
        const char *name = fs_serverReferencedIwdNames[i];
        if (name && strlen(name) == len - 4 && !memcmp(name, remote, len - 4)) {
            requested_checksum = fs_serverReferencedIwds[i];
            have_checksum = 1;
            return;
        }
    }
}

/* Same directory checksum as FS_LoadIwd, without mounting the staged file.
 * A mirror can serve an older IWD with the right name and byte count. */
static int Web_MatchesIwdVersion(const char *path)
{
    unzFile file = unzOpen(path);
    if (!file) return 0;
    unz_global_info info;
    unsigned int *crcs = NULL;
    int count = 0, match = 0;
    if (unzGetGlobalInfo(file, &info) || !info.number_entry ||
        info.number_entry > INT_MAX / sizeof(*crcs) || unzGoToFirstFile(file)) goto done;
    crcs = malloc(info.number_entry * sizeof(*crcs));
    if (!crcs) goto done;
    for (unsigned int i = 0; i < info.number_entry; ++i) {
        unz_file_info entry;
        if (i && unzGoToNextFile(file)) goto done;
        if (unzGetCurrentFileInfo(file, &entry, NULL, 0, NULL, 0, NULL, 0)) goto done;
        if (entry.uncompressed_size) crcs[count++] = entry.crc;
    }
    match = Com_BlockChecksum(crcs, count * sizeof(*crcs)) == requested_checksum;
done:
    free(crcs);
    unzClose(file);
    return match;
}

static unsigned int Web_Crc32(unsigned int crc, const unsigned char *data, int size)
{
    /* table[n] takes a byte n places before the last one, so that eight go in one step. */
    static unsigned int table[8][256];
    if (!table[0][1]) {
        for (unsigned int i = 0; i < 256; ++i) {
            unsigned int value = i;
            for (int bit = 0; bit < 8; ++bit) value = (value >> 1) ^ (0xedb88320u & (0u - (value & 1)));
            table[0][i] = value;
        }
        for (unsigned int i = 0; i < 256; ++i)
            for (int n = 1; n < 8; ++n) table[n][i] = (table[n - 1][i] >> 8) ^ table[0][table[n - 1][i] & 0xff];
    }
    crc = ~crc;
    for (; size >= 8; size -= 8, data += 8) {
        unsigned int low, high;
        memcpy(&low, data, 4);
        memcpy(&high, data + 4, 4);
        low ^= crc;
        crc = table[7][low & 0xff] ^ table[6][(low >> 8) & 0xff] ^ table[5][(low >> 16) & 0xff] ^ table[4][low >> 24] ^
              table[3][high & 0xff] ^ table[2][(high >> 8) & 0xff] ^ table[1][(high >> 16) & 0xff] ^ table[0][high >> 24];
    }
    while (size-- > 0) crc = (crc >> 8) ^ table[0][(crc ^ *data++) & 0xff];
    return ~crc;
}

/* The game never compares an entry with its own checksum: a byte lost on the way becomes a map
 * that cannot be loaded. Read every entry once before the file is kept. Some mods carry an entry
 * that is wrong on purpose and never used; a file that arrives the same way twice is the server's.
 * The game stands still for some seconds with a large file: the page says why. */
enum { ARCHIVE_CHECKING = 101 };
static int Web_ArchiveIntact(const char *path)
{
    static unsigned int refused;
    static unsigned char data[65536];
    unzFile file = unzOpen(path);
    unz_global_info info;
    unsigned int arrived = 0;
    int bad = 0;
    if (!file) return 0;
    Web_ArchiveProgress(path, ARCHIVE_CHECKING);
    if (unzGetGlobalInfo(file, &info) || !info.number_entry || unzGoToFirstFile(file)) {
        unzClose(file);
        return 0;
    }
    for (unsigned int i = 0; i < info.number_entry; ++i) {
        unz_file_info entry;
        unsigned int crc = 0;
        int size = -1;
        if ((i && unzGoToNextFile(file)) || unzGetCurrentFileInfo(file, &entry, NULL, 0, NULL, 0, NULL, 0)) {
            unzClose(file);
            return 0;
        }
        if (!entry.uncompressed_size) continue;
        /* Reading an entry stored with fewer bytes than it claims would never end. */
        if ((entry.compression_method || entry.compressed_size == entry.uncompressed_size) && !unzOpenCurrentFile(file)) {
            unsigned int left = entry.uncompressed_size;
            while (left && (size = unzReadCurrentFile(file, data, sizeof(data))) > 0) {
                crc = Web_Crc32(crc, data, size);
                left -= size;
            }
            if (left) size = -1;
            unzCloseCurrentFile(file);
        }
        bad |= size < 0 || crc != entry.crc;
        arrived = Web_Crc32(arrived, (const unsigned char *)&crc, sizeof(crc));
    }
    unzClose(file);
    if (!bad || arrived == refused) return 1;
    refused = arrived;
    return 0;
}
#endif

/* With hidden Content-Encoding, a clean EOF before Content-Length can
 * still be a complete IWD. Only the server's requested version qualifies.
 * Keep the normal final checks after closing the file. */
EMSCRIPTEN_KEEPALIVE int Web_CompleteIwd(void)
{
#if WEB_BUILD
    return archive && have_checksum && !fflush(archive) && Web_MatchesIwdVersion(stage);
#else
    return 0;
#endif
}

/* A mirror may answer 200 with a web page. A completed response without
 * the IWD signature is a wrong file, just like a checksum mismatch. */
static int Web_ArchiveHeader(FILE *file)
{
    unsigned char magic[2];
    if (!file) return DL_NOT_INSTALLED;
    size_t n = fread(magic, 1, sizeof(magic), file);
    if (ferror(file)) return DL_NOT_INSTALLED;
    return n == sizeof(magic) && magic[0] == 'P' && magic[1] == 'K' ? 1 : -6;
}

EMSCRIPTEN_KEEPALIVE void Web_FinishArchive(int result)
{
    if (!archive) return;
    if (fclose(archive) != 0) result = DL_NO_ROOM;
    archive = NULL;
    /* An interrupted file is kept for the next join. One that did not fit
     * goes, so that its own bytes do not take the room the player needs. */
    int keep_partial = result < 0 && result != DL_NO_ROOM;
    if (result == 1) {
        FILE *file = fopen(stage, "rb");
        result = Web_ArchiveHeader(file);
        if (file) fclose(file);
#if WEB_BUILD
        if (result == 1 && have_checksum && !Web_MatchesIwdVersion(stage)) result = -6;
        if (result == 1 && !Web_ArchiveIntact(stage)) result = -8;
#endif
        if (result != 1) keep_partial = 0;
    }
    int success = result == 1;
    if (success) Web_ReportArchiveProgress(100);
    else Web_DropStage(keep_partial);
    if (success) Web_ArchiveProgress(NULL, 0);
    else Web_ArchiveProgress(download_path, result < 0 ? result : -1);
    archive_error = success ? 0 : result;
    download_status = success ? DL_STATUS_DONE : DL_STATUS_FAILED;
}

EM_JS(void, Web_FetchArchive, (const char *url, unsigned char *buffer, int capacity,
                              int saved, int expected, const char *etag, int advertised), {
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
        let result = -1;
        let received = saved, total = expected, tag = UTF8ToString(etag);
        const signal = controller.signal;
        let retried = false, fullRequest = false, reclaimedFor = 0;
        const retry = async () => {
            if (retried || signal.aborted) return false;
            retried = true;
            await new Promise(resolve => setTimeout(resolve, 500));
            return !signal.aborted;
        };
        try {
            for (;;) {
                const resume = received > 0 && !!tag;
                const requestRange = resume && !fullRequest;
                const headers = requestRange ? {Range:'bytes=' + received + '-', 'If-Range':tag} : {};
                let response;
                try {
                    response = await fetch(address, {signal, headers, cache:'no-store'});
                } catch {
                    // A cross-origin host may allow GET but refuse the If-Range
                    // preflight. Try one plain GET even if an interrupted
                    // body already used the retry. Check the validator below.
                    if (requestRange && !signal.aborted && new URL(address).origin !== location.origin) {
                        fullRequest = true;
                        if (retried) continue;
                    }
                    if (await retry()) continue;
                    result = -4;
                    return;
                }
                if (signal.aborted) return;
                if (!retried && [408, 500, 502, 503, 504].includes(response.status)) {
                    // The error body can fail after headers arrive. Still retry the request.
                    try { await response.body?.cancel(); } catch {}
                    if (await retry()) continue;
                    return;
                }
                const partial = response.status === 206;
                // Fetch decodes the body, but Content-Length and Range count
                // encoded bytes. CORS can hide Content-Encoding. If the two
                // sizes disagree on a full CORS reply, stream it like a file
                // without a length and let the normal IWD check verify it.
                const coding = response.headers.get('Content-Encoding');
                const wire = response.headers.get('Content-Length');
                // A direct CoD2x download has no advertised size. Zero is
                // not a mismatch and must not prevent a validated resume.
                const useWireSize = coding ? coding.toLowerCase() === 'identity' :
                    partial || response.type !== 'cors' || wire === null ||
                    advertised <= 0 || Number(wire) === advertised;
                const header = useWireSize ? wire : null;
                const length = Number(header);
                const validator = useWireSize ? response.headers.get('ETag') || '' : '';
                if (partial && !requestRange) return;
                // A file host may cap each range. Accept only the next contiguous
                // bytes of this version, and stop writing at the advertised end.
                const range = partial && /^bytes ([0-9]+)-([0-9]+)[/]([0-9]+)$/i.exec(response.headers.get('Content-Range'));
                const end = range && Number(range[2]) + 1;
                const invalidRange = partial && (validator !== tag || !range ||
                    Number(range[1]) !== received || Number(range[3]) !== total ||
                    end <= received || end > total || (length && length !== end - received));
                // A host can serve a full file even when it cannot confirm
                // a saved prefix. Never append an unverified partial reply.
                if (requestRange && (response.status === 416 || invalidRange)) {
                    // A decoding failure can already have closed the body.
                    try { await response.body?.cancel(); } catch {}
                    if (signal.aborted) return;
                    // An interrupted body already used the retry. Give the
                    // mirror one plain GET for any unusable range. A full
                    // response with a new validator replaces the prefix below.
                    if (retried) {
                        fullRequest = true;
                        continue;
                    }
                    if (!_Web_ResetArchive(0)) return;
                    if (!await retry()) return;
                    received = total = 0;
                    tag = '';
                    continue;
                }
                if ((response.status !== 200 && !partial) || !response.body) {
                    result = -response.status;
                    return;
                }
                lastActivity = performance.now();
                let skip = 0;
                if (!partial && resume && validator === tag && (header === null || length === total)) {
                    // Some hosts ignore Range. The same strong ETag identifies
                    // the saved version even if this reply omits its length.
                    skip = received;
                } else if (!partial) {
                    received = 0;
                    total = length;
                    tag = Number.isSafeInteger(total) && total > 0 && total <= 2147483647 && /^"[!#-~]{1,256}"$/.test(validator) ? validator : '';
                    if (tag) stringToUTF8(tag, buffer, capacity);
                    if (!_Web_ResetArchive(tag ? total : 0)) return;
                }
                // A game redirect also gives a size. Use it for space planning
                // only. A mirror may repack the archive without changing its IWD checksum.
                const budget = total || (header === null ? advertised : 0);
                if (budget > reclaimedFor) {
                    let space;
                    try { space = await navigator.storage.estimate(); } catch {}
                    if (signal.aborted) return;
                    // 2 GiB is what Brave tells every site, whatever it allows (cod2_fs.js).
                    if (space && space.quota !== 2147483648 && budget - received > space.quota - space.usage) {
                        const shortage = Math.ceil(budget - received - (space.quota - space.usage));
                        // Estimates may lag across ranges. Never evict a second
                        // batch of partials for the same transfer.
                        if (reclaimedFor || shortage > 2147483647 || !_Web_ReclaimDownloadSpace(shortage)) {
                            result = -2;
                            return;
                        }
                        reclaimedFor = budget;
                    }
                }
                const reader = response.body.getReader();
                const beforeRead = received;
                let interrupted = false;
                for (;;) {
                    let part;
                    try { part = await reader.read(); }
                    catch { interrupted = true; break; }
                    if (signal.aborted) return;
                    if (part.done) break;
                    lastActivity = performance.now();
                    const start = Math.min(skip, part.value.length);
                    skip -= start;
                    const count = part.value.length - start;
                    if (!count) continue;
                    if (total && received + count > (partial ? end : total)) {
                        // A direct CoD2x GET can hide Content-Encoding and has
                        // no game size hint. Once decoded bytes exceed the wire
                        // length, stream to EOF and never resume at that offset.
                        if (partial || header === null || coding || response.type !== 'cors' || advertised > 0) return;
                        total = 0;
                        tag = '';
                    }
                    for (let offset = start; offset < part.value.length; offset += capacity) {
                        const bytes = part.value.subarray(offset, offset + capacity);
                        HEAPU8.set(bytes, buffer);
                        const written = _Web_WriteArchiveChunk(bytes.length);
                        if (written <= 0) {
                            // Below zero the older partial files could not be
                            // tidied. That is no sign of a full computer.
                            if (written === 0) result = -2;
                            return;
                        }
                    }
                    received += count;
                    if (total > 0) _Web_ReportArchiveProgress(Math.min(99, Math.floor(100 * received / total)));
                }
                // Gzip overhead can make an already packed file smaller
                // after decoding. A failed read or range still needs recovery.
                if (!interrupted && !partial && !coding && header !== null &&
                    response.type === 'cors' && advertised <= 0 &&
                    received > 0 && received < total && _Web_CompleteIwd()) {
                    result = 1;
                    break;
                }
                if (!interrupted && (!total || received === total)) {
                    result = 1;
                    break;
                }
                if (!interrupted && partial && received === end) continue;
                // A direct mirror may hide gzip behind CORS. Firefox can
                // deliver the 206 headers, then fail decoding at the first
                // read because the offset counts decoded bytes. Match the
                // fetch rejection path without appending an unreadable range.
                if (partial && interrupted && received === beforeRead && !signal.aborted &&
                    response.type === 'cors' && !coding && advertised <= 0) {
                    fullRequest = true;
                    if (retried) continue;
                }
                // A short body can still be fetched from the game server.
                // Keep invalid ranges and local failures out of this path.
                if (!await retry()) {
                    result = -7;
                    return;
                }
            }
        } catch {
            result = -1;
        } finally {
            clearTimeout(timer);
            if (Module.cod2ArchiveRequest === controller) {
                Module.cod2ArchiveRequest = null;
                // Explicit cancellation already detached this request.
                if (signal.aborted) result = -5;
                if (result !== 1) controller.abort();
                _Web_FinishArchive(result);
            }
        }
    })();
});

#endif

/* The server writes the low 16 bits of its block counter but expects the
 * full number in nextdl and retransdl. Once the file is open, 0xffff and
 * 0 are data block numbers too. Use the nearest sequence number so that
 * duplicates and the next few blocks stay ordered across a wrap. */
int DL_DownloadBlock(int wire, int expected)
{
    int delta = ((unsigned)wire - (unsigned)expected) & 0xffffu;
    if (delta >= 0x8000) delta -= 0x10000;
    if (delta > 0 && expected > INT_MAX - delta) return wire;
    return expected + delta;
}

/* Some OPFS backends cannot move a file. Copy only into a new destination.
 * A completed prior installation may be reused if its bytes match. */
static int install_error;
static int Web_InstallFile(const char *source, const char *destination)
{
    install_error = DL_NOT_INSTALLED;
    if (access(destination, F_OK) != 0 && errno == ENOENT && rename(source, destination) == 0) return 1;
    FILE *input = fopen(source, "rb");
    if (!input) return 0;
    FILE *output = fopen(destination, "wbx");
    int created = output != NULL;
    if (!output && errno == EEXIST) output = fopen(destination, "rb");
    int ok = output != NULL;
    if (!output && errno == EIO) install_error = DL_CANNOT_STORE;
    unsigned char existing[4096];
    while (ok) {
        size_t count = fread(chunk, 1, sizeof(existing), input);
        if (!count) {
            ok = !ferror(input);
            if (!created) ok = ok && fgetc(output) == EOF && !ferror(output);
            break;
        }
        if (created) {
            ok = fwrite(chunk, 1, count, output) == count;
            if (!ok) install_error = DL_NO_ROOM;
        }
        else ok = fread(existing, 1, count, output) == count && !memcmp(chunk, existing, count);
    }
    fclose(input);
    if (output && fclose(output) != 0) {
        ok = 0;
        if (created) install_error = DL_NO_ROOM;
    }
    if (ok) remove(source);
    else if (created) remove(destination);
    return ok;
}

/* A redirect failure can replace the game state before the normal
 * end-of-batch filesystem restart. Keep completed installs visible to
 * the next archive comparison, even if the server list is unchanged. */
static int archives_changed;

int DL_ArchivesChanged(int clear)
{
    int changed = archives_changed;
    if (clear) archives_changed = 0;
    return changed;
}

int DL_InstallArchive(const char *source, const char *destination)
{
#if COD2_FEATURE_WWW_DOWNLOAD
    int current = download_status == DL_STATUS_DONE && !strcmp(source, download_path);
#if WEB_BUILD
    /* The game's own transfer, a block at a time from the server. */
    size_t length = strlen(destination);
    if (!current && length > 4 && !strcmp(destination + length - 4, ".iwd")) {
        int intact = Web_ArchiveIntact(source);
        Web_ArchiveProgress(intact ? NULL : source, intact ? 0 : -8);
        if (!intact) return 0;
    }
#endif
    int ok = Web_InstallFile(current ? stage : source, destination);
    if (current) {
        if (!ok) {
            download_status = DL_STATUS_FAILED;
            archive_error = install_error;
            Web_ArchiveProgress(download_path, archive_error);
        }
        if (ok || install_error != DL_NOT_INSTALLED) Web_DropStage(0);
    }
#ifdef WEB_WASMFS
    /* A failed redirect can leave a resumable prefix. Once the game
     * connection installs that file, it no longer needs the prefix.
     * Another server can use the same local filename. */
    if (ok && !current && stage == part.path && part.offset && !strcmp(source, download_path)) {
        const clientConnection_t *conn = clc_ptr ? *(clientConnection_t **)clc_ptr : NULL;
        if (conn && conn->serverAddress.port == part.server.port &&
            !memcmp(conn->serverAddress.ip, part.server.ip, sizeof(part.server.ip)))
            Part_Discard(&part);
    }
#endif
#else
    int ok = Web_InstallFile(source, destination);
#endif
    if (ok) archives_changed = 1;
    return ok;
}

#if COD2_FEATURE_WWW_DOWNLOAD
void DL_InitDownload(void) {}

void DL_CancelDownload(void)
{
    if (archive) {
        EM_ASM({
            const request = Module.cod2ArchiveRequest;
            Module.cod2ArchiveRequest = null;
            request?.abort();
        });
        int flushed = fclose(archive) == 0;
        archive = NULL;
        Web_DropStage(flushed);
        Web_ArchiveProgress(NULL, 0);
    }
    pending = 0;
    archive_error = 0;
    download_status = DL_STATUS_CANCELLED;
}

int DL_BeginDownload(const char *path, const char *url, int debug)
{
    DL_CancelDownload();
    if (!path || !*path || strlen(path) >= sizeof(download_path) || !url || !NetHardening_ValidUrl(url)) return 0;
    strcpy(download_path, path);
    char archive_url[4096];
    if (!Web_ArchiveURL(url, archive_url, sizeof(archive_url))) return 0;
    int saved = 0, expected = 0;
    const char *tag = "";
    stage = download_path;
#ifdef WEB_WASMFS
    const clientConnection_t *conn = clc_ptr ? *(clientConnection_t **)clc_ptr : NULL;
    Part_Select(&part, conn ? &conn->serverAddress : NULL, url);
    reserve_pending = part.offset != 0;
    if (part.offset) {
        stage = part.path;
        saved = part.offset;
        expected = part.info.total;
        tag = part.info.tag;
    }
#endif
    errno = 0;
    if (FS_CreatePath(download_path) || !(archive = fopen(stage, saved ? "ab" : "wb"))) {
        Web_CannotStore();
        return 0;
    }
    if (legacyHacks) legacyHacks->cl_downloadCount = saved;
#if WEB_BUILD
    Web_RememberIwdVersion();
#endif
    pending = 1;
    last_percent = expected ? (int)((int64_t)saved * 100 / expected) : 0;
    download_status = DL_STATUS_IN_PROGRESS;
    Web_ArchiveProgress(download_path, last_percent);
    Web_FetchArchive(archive_url, chunk, sizeof(chunk), saved, expected, tag,
                     legacyHacks ? legacyHacks->cl_downloadSize : 0);
    return 1;
}

/* CL_Frame polls once more after the callback so CL_WWWDownload can
 * install the archive or tell the server to fall back to UDP. */
int DL_InProgress(void) { return pending; }
void DL_DownloadLoop(void) { pending = archive != NULL; }
dlStatus_t DL_GetStatus(void) { return download_status; }
int DL_DLIsMotd(void) { return 0; }
#endif
