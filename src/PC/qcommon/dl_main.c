#include "cod2_feature_config.h"
#include "www_download.h"

#if COD2_FEATURE_WWW_DOWNLOAD

#    include <string.h>
#if defined(COD2_X64)
#    include <ctype.h>
#endif
#    include <stdio.h>
#if defined(COD2_X64)
#    include "common_types.h"
#    include <errno.h>
#    include <stdlib.h>
extern void *imp_legacyHacks;
int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern int I_strnicmp(const char *s0, const char *s1, size_t n);
extern int Sys_Milliseconds(void);
/* zlib, as unzip.c uses it: every build links one that reads gzip data. */
extern int inflateInit2_(z_streamp strm, int windowBits, const char *version, int stream_size);
extern int inflate(z_streamp strm, int flush);
extern int inflateReset(z_streamp strm);
extern int inflateEnd(z_streamp strm);
extern const char *zlibVersion(void);
/* Free bytes on the disk that holds the file's folder, or -1 when unknown. */
extern long long Sys_DiskFreeBytes(const char *path);
#endif

void Com_Printf(const char *fmt, ...);
void Com_DPrintf(const char *fmt, ...);
#if defined(COD2_X64)
FILE *FS_FileOpen(const char *filename, const char *mode);
/* A new file inside the folder, created fresh and never through a link. */
FILE *FS_FileCreateNewInside(const char *root, const char *filename);
extern char *Dvar_GetString(const char *dvarName);
#endif
#if defined(COD2_X64)
int FS_CreatePath(char *path);
#else
void FS_CreatePath(const char *path);
#endif

#if (defined(__APPLE__) || defined(__linux__)) && defined(COD2_X64)
/* Native builds link the SDK libcurl; its prototypes take enum option types. */
#    include <curl/curl.h>
#    include <time.h>
#else
typedef void CURL;
typedef void CURLM;
typedef int CURLcode;
typedef int CURLMcode;

#    define CURLOPTTYPE_LONG 0
#    define CURLOPTTYPE_OBJECTPOINT 10000
#    define CURLOPTTYPE_FUNCTIONPOINT 20000
#    define CURLOPT_URL (CURLOPTTYPE_OBJECTPOINT + 2)
#    define CURLOPT_WRITEDATA (CURLOPTTYPE_OBJECTPOINT + 1)
#    define CURLOPT_WRITEFUNCTION (CURLOPTTYPE_FUNCTIONPOINT + 11)
#    define CURLOPT_FOLLOWLOCATION (CURLOPTTYPE_LONG + 52)
#    define CURLOPT_FAILONERROR (CURLOPTTYPE_LONG + 45)
#    define CURLOPT_NOPROGRESS (CURLOPTTYPE_LONG + 43)
#    define CURLOPT_CONNECTTIMEOUT (CURLOPTTYPE_LONG + 78)
#    define CURLOPT_USERAGENT (CURLOPTTYPE_OBJECTPOINT + 18)
#    define CURLINFO_RESPONSE_CODE 0x200002
#    if defined(COD2_X64) && COD2_X64
/* Header, range and result names for the web download (curl.h is not included
   here: its windows.h clashes with the engine's own Windows types). */
#        define CURLOPT_RANGE (CURLOPTTYPE_OBJECTPOINT + 7)
#        define CURLOPT_HTTPHEADER (CURLOPTTYPE_OBJECTPOINT + 23)
#        define CURLOPT_HEADERFUNCTION (CURLOPTTYPE_FUNCTIONPOINT + 79)
#        define CURLOPT_HEADERDATA (CURLOPTTYPE_OBJECTPOINT + 29)
#        define CURLINFO_CONTENT_LENGTH_DOWNLOAD_T 0x60000f
#        define CURLE_UNSUPPORTED_PROTOCOL 1
#        define CURLE_URL_MALFORMAT 3
#        define CURLE_COULDNT_RESOLVE_PROXY 5
#        define CURLE_COULDNT_RESOLVE_HOST 6
#        define CURLE_COULDNT_CONNECT 7
#        define CURLE_HTTP2 16
#        define CURLE_PARTIAL_FILE 18
#        define CURLE_HTTP_RETURNED_ERROR 22
#        define CURLE_WRITE_ERROR 23
#        define CURLE_OPERATION_TIMEDOUT 28
#        define CURLE_GOT_NOTHING 52
#        define CURLE_SEND_ERROR 55
#        define CURLE_RECV_ERROR 56
#        define CURLE_HTTP2_STREAM 92
#        define CURLOPT_PROTOCOLS_STR (CURLOPTTYPE_OBJECTPOINT + 318)
#        define CURLOPT_REDIR_PROTOCOLS_STR (CURLOPTTYPE_OBJECTPOINT + 319)
typedef long long curl_off_t;
struct curl_slist;
extern struct curl_slist *curl_slist_append(struct curl_slist *list, const char *string);
extern void curl_slist_free_all(struct curl_slist *list);
#    endif
#    if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
/* CoD2x's https download options. */
#        define CURLOPT_LOW_SPEED_LIMIT (CURLOPTTYPE_LONG + 19)
#        define CURLOPT_LOW_SPEED_TIME (CURLOPTTYPE_LONG + 20)
#        define CURLOPT_MAXREDIRS (CURLOPTTYPE_LONG + 68)
#    endif

#    define CURLE_OK 0
#    define CURLM_OK 0

extern CURL *curl_easy_init(void);
extern CURLcode curl_easy_setopt(CURL *handle, int option, ...);
extern CURLcode curl_easy_getinfo(CURL *handle, int info, ...);
extern void curl_easy_cleanup(CURL *handle);
extern const char *curl_easy_strerror(CURLcode);

extern CURLM *curl_multi_init(void);
extern CURLMcode curl_multi_add_handle(CURLM *multi, CURL *easy);
extern CURLMcode curl_multi_remove_handle(CURLM *multi, CURL *easy);
extern CURLMcode curl_multi_cleanup(CURLM *multi);
extern CURLMcode curl_multi_perform(CURLM *multi, int *running_handles);

typedef struct {
    int msg;
    CURL *easy_handle;
    union {
        void *whatever;
        CURLcode result;
    } data;
} CURLMsg;
#    define CURLMSG_DONE 1
extern CURLMsg *curl_multi_info_read(CURLM *multi, int *msgs_in_queue);
#endif

static CURLM *dl_multi = 0;
static CURL *dl_easy = 0;
static FILE *dl_fp = 0;
static int dl_running = 0;
static int dl_isMotd = 0;
static dlStatus_t dl_status = DL_STATUS_IDLE;
static int dl_debug = 0;
static char dl_localName[1024];
#if defined(COD2_X64)
/* 30 seconds without a header or data ends a transfer, on every platform. */
#    define DL_STALL_MSEC 30000
static int dl_lastActivity;
static int dl_eventTimeout;

/* A server's own files from its web address: one more try after a temporary
 * failure, continuing from the bytes already written when the web server allows
 * it, and a check of the finished file before the game uses it. The messages
 * between client and server stay as they are; a download that still fails falls
 * back to the game server, as before. */
static int dl_web;
static char dl_url[1024];
static char dl_reason[128];
static int dl_retried;
static int dl_retryAt;
static long long dl_resumeFrom;
/* The answer to a Range request was not surely the rest of the file begun, so
 * nothing of it is used, and the whole file is asked for, once per download. */
static int dl_rangeUnusable;
static int dl_wholeAsked;
static int dl_bodyStarted;
static int dl_expected;
static long long dl_webTotal;
static char dl_validator[256];
static struct curl_slist *dl_rangeHeaders;
static int dl_responseStatus;
static long long dl_responseStart;
static long long dl_responseLength;
static long long dl_responseTotal;
static char dl_responseValidator[256];
static int dl_responseWeak;
/* The version named by an answer, and by the one that began the file. */
typedef struct {
    char tag[256];
    char date[64];
} dlVersion_t;
static dlVersion_t dl_responseVersion;
static dlVersion_t dl_version;

/* A web server can compress a file nobody asked it to compress
 * (Content-Encoding: gzip). The file is saved decompressed, so every size and
 * check here is about the file itself; the answer's own lengths and ranges
 * count compressed bytes and are not used. libcurl does not decompress it: the
 * Windows build's has no zlib. */
enum { DL_CODING_NONE, DL_CODING_GZIP, DL_CODING_OTHER };
static int dl_responseCoding;
enum { DL_GZIP_OFF, DL_GZIP_READING, DL_GZIP_ENDED };
static int dl_gzip;
static z_stream dl_gzipStream;
static long long dl_gzipRead;

static void DL_EndGzip(void)
{
    if (dl_gzip != DL_GZIP_OFF)
        inflateEnd(&dl_gzipStream);
    dl_gzip = DL_GZIP_OFF;
}

static void DL_SetReason(const char *reason)
{
    Com_sprintf(dl_reason, sizeof(dl_reason), "%s", reason);
}

const char *DL_FailureReason(void)
{
    return dl_reason;
}

int DL_FailureIsLocal(void)
{
    return !strcmp(dl_reason, "not enough disk space")           ? DL_NO_ROOM
           : !strcmp(dl_reason, "the file could not be written") ? DL_NOT_WRITABLE
                                                                 : 0;
}

static long long DL_Number(const char *text)
{
    long long value = 0;
    if (*text < '0' || *text > '9')
        return -1;
    while (*text >= '0' && *text <= '9' && value < 0x7fffffffffffLL)
        value = value * 10 + (*text++ - '0');
    return value;
}

static size_t DL_HeaderCb(char *ptr, size_t size, size_t count, void *context)
{
    size_t length = size * count;
    char line[512];
    const char *value;
    size_t n = length < sizeof(line) - 1 ? length : sizeof(line) - 1;
    (void)context;
    dl_lastActivity = Sys_Milliseconds();

    memcpy(line, ptr, n);
    line[n] = '\0';
    while (n && (line[n - 1] == '\r' || line[n - 1] == '\n' || line[n - 1] == ' '))
        line[--n] = '\0';
    if (n >= 5 && !memcmp(line, "HTTP/", 5)) {
        /* Each answer, a redirect's included, starts with its status line. */
        value = strchr(line, ' ');
        dl_responseStatus = value ? (int)DL_Number(value + 1) : 0;
        dl_responseStart = -1;
        dl_responseLength = -1;
        dl_responseTotal = -1;
        dl_responseValidator[0] = '\0';
        dl_responseWeak = 0;
        memset(&dl_responseVersion, 0, sizeof(dl_responseVersion));
        dl_responseCoding = DL_CODING_NONE;
        return length;
    }
    value = strchr(line, ':');
    if (!value)
        return length;
    for (++value; *value == ' ' || *value == '\t'; ++value)
        ;
    if (!I_strnicmp(line, "Content-Length:", 15)) {
        dl_responseLength = DL_Number(value);
    } else if (!I_strnicmp(line, "Content-Range:", 14)) {
        /* "bytes first-last/total" */
        const char *slash = strchr(value, '/');
        if (!I_strnicmp(value, "bytes ", 6))
            dl_responseStart = DL_Number(value + 6);
        dl_responseTotal = slash ? DL_Number(slash + 1) : -1;
    } else if (!I_strnicmp(line, "Content-Encoding:", 17)) {
        /* The whole value: more than one coding is not read here. */
        if (*value && I_strnicmp(value, "identity", 9))
            dl_responseCoding = dl_responseCoding == DL_CODING_NONE &&
                                        (!I_strnicmp(value, "gzip", 5) || !I_strnicmp(value, "x-gzip", 7))
                                    ? DL_CODING_GZIP
                                    : DL_CODING_OTHER;
    } else if (!I_strnicmp(line, "ETag:", 5)) {
        Com_sprintf(dl_responseVersion.tag, sizeof(dl_responseVersion.tag), "%s", value);
        /* A weak tag cannot tie a range to the same file. */
        if (!strncmp(value, "W/", 2))
            dl_responseWeak = 1;
        else
            Com_sprintf(dl_responseValidator, sizeof(dl_responseValidator), "%s", value);
    } else if (!I_strnicmp(line, "Last-Modified:", 14)) {
        Com_sprintf(dl_responseVersion.date, sizeof(dl_responseVersion.date), "%s", value);
        if (!dl_responseValidator[0] && !dl_responseWeak)
            Com_sprintf(dl_responseValidator, sizeof(dl_responseValidator), "%s", value);
    }
    return length;
}

/* The game's messages carry a file's size as a signed 32-bit number: nothing
 * larger can be downloaded. */
#    define DL_MAX_FILE_BYTES 0x7fffffffLL

/* A byte count for the console and the Range header, without "%lld", which the
 * Windows C library may not read. */
static const char *DL_Bytes(long long value, char *text, size_t size)
{
    char digits[24];
    size_t n = 0, i;
    if (value < 0)
        value = 0;
    do {
        digits[n++] = (char)('0' + (int)(value % 10));
        value /= 10;
    } while (value && n < sizeof(digits));
    for (i = 0; i < n && i + 1 < size; ++i)
        text[i] = digits[n - 1 - i];
    text[i] = '\0';
    return text;
}

/* Whether the disk holding the download has room for this many more bytes. */
static int DL_HasRoom(long long bytes)
{
    long long available = Sys_DiskFreeBytes(dl_localName);
    return bytes <= 0 || available < 0 || available >= bytes;
}
#endif

#if defined(COD2_X64)
static long long dl_bytesRead;

static void DL_SetDisplayName(const char *remoteName)
{
    LegacyHacks *ui = *(LegacyHacks **)imp_legacyHacks;
    const char *schemeEnd = strchr(remoteName, ':');
    const char *authority = NULL;
    if (schemeEnd && schemeEnd[1] == '/' && schemeEnd[2] == '/')
        authority = schemeEnd + 3;

    if (authority) {
        const char *authorityEnd = authority + strcspn(authority, "/?#");
        const char *at = memchr(authority, '@', authorityEnd - authority);
        if (at) {
            const char *end = authorityEnd + strcspn(authorityEnd, "#");
            Com_sprintf(ui->cl_downloadName, sizeof(ui->cl_downloadName),
                        "%.*s://*:*%.*s%.*s", (int)(schemeEnd - remoteName), remoteName,
                        (int)(authorityEnd - at), at, (int)(end - authorityEnd), authorityEnd);
            return;
        }
    }
    Com_sprintf(ui->cl_downloadName, sizeof(ui->cl_downloadName), "%s", remoteName);
}

#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
/* CoD2x downloading.cpp: a file from an https server must start with "PK", so a host
   that answers with a web page and status 200 fails the download. */
static int dl_needsZip, dl_expectZip, dl_chunked;
static struct curl_slist *dl_headers;
extern int I_strnicmp(const char *s0, const char *s1, size_t n);

/* Called before DL_BeginDownload for a zPAM download from CoD2x's site, which gets
   the https rules even when a test sends it to a plain http stand-in. */
void DL_Cod2xExpectZip(void)
{
    dl_expectZip = 1;
}

static int DL_Cod2xZipStart(const char *path)
{
    unsigned char start[2];
    FILE *file = FS_FileOpen(path, "rb");
    size_t read = file ? fread(start, 1, sizeof(start), file) : 0;
    if (file)
        fclose(file);
    return read == 2 && start[0] == 'P' && start[1] == 'K';
}

static size_t DL_Cod2xHeader(char *data, size_t size, size_t count, void *context)
{
    size_t length = size * count;
    const char *value;
    long status = 0;
    (void)context;
    if (length >= 5 && !memcmp(data, "HTTP/", 5))
        dl_chunked = 0;
    curl_easy_getinfo(dl_easy, CURLINFO_RESPONSE_CODE, &status);
    if (status == 200 && length > 18 && !I_strnicmp(data, "Transfer-Encoding:", 18)) {
        value = data + 18;
        while (value < data + length && isspace((unsigned char)*value))
            ++value;
        const char *end = data + length;
        while (end > value && isspace((unsigned char)end[-1]))
            --end;
        if (end - value == 7 && !I_strnicmp(value, "chunked", 7)) {
            dl_chunked = 1;
            return 0;
        }
    }
    return length;
}

/* CoD2x's https downloader decides how a finished request ends, printing as it does. */
static void DL_Cod2xFinish(CURLcode result, long status)
{
    LegacyHacks *ui = *(LegacyHacks **)imp_legacyHacks;
    if (dl_chunked) {
        Com_Printf("DL_DownloadLoop: request terminated with failure: Chunked download is not supported\n");
        dl_status = DL_STATUS_FAILED;
    } else if (result == CURLE_OK && status != 200) {
        Com_Printf("DL_DownloadLoop: request terminated with failure: HTTP error %ld\n", status);
        dl_status = DL_STATUS_FAILED;
    } else if (result != CURLE_OK) {
        Com_Printf("DL_DownloadLoop: request terminated with failure: %s\n", curl_easy_strerror(result));
        dl_status = DL_STATUS_FAILED;
    } else if (!dl_bytesRead) {
        Com_Printf("DL_DownloadLoop: request terminated with failure: %s\n", "Received an empty file");
        dl_status = DL_STATUS_FAILED;
    } else if (!DL_Cod2xZipStart(dl_localName)) {
        Com_Printf("DL_DownloadLoop: request terminated with failure: %s\n", "Unexpected file content");
        dl_status = DL_STATUS_FAILED;
    } else if (dl_bytesRead != (long long)ui->cl_downloadSize) {
        /* Without a size from the server or the reply, a cut connection would look complete. */
        Com_Printf("DL_DownloadLoop: size does not match, expected %d bytes\n", ui->cl_downloadSize);
        dl_status = DL_STATUS_FAILED;
    }
}

#endif

#if defined(COD2_X64)
static int DL_FirstBody(const unsigned char *data, size_t length);

/* The most the file may hold: the size the game server announced, the size the
 * web server announced, or the largest size the game can take. */
static long long DL_FileLimit(void)
{
    if (dl_web && dl_expected > 0)
        return dl_expected;
    if (dl_web && dl_webTotal > 0 && dl_webTotal < DL_MAX_FILE_BYTES)
        return dl_webTotal;
    return DL_MAX_FILE_BYTES;
}

static void DL_RefusePastLimit(void)
{
    Com_Printf("DL_DownloadLoop: refusing data past the file's size\n");
    if (dl_web && !dl_reason[0])
        DL_SetReason(DL_FileLimit() == DL_MAX_FILE_BYTES ? "the file is too large to download"
                                                         : "the file is not the size the server announced");
}

/* Adds bytes to the file. Nothing is written past its limit: a reply without a
 * length, or a compressed one, cannot fill the disk. */
static size_t DL_StoreBytes(const void *data, size_t bytes)
{
    size_t written;
    if ((long long)bytes > DL_FileLimit() - dl_bytesRead) {
        DL_RefusePastLimit();
        return 0;
    }
    errno = 0;
    written = fwrite(data, 1, bytes, dl_fp);
    if (written != bytes && !dl_reason[0])
        DL_SetReason(errno == ENOSPC ? "not enough disk space" : "the file could not be written");
    dl_bytesRead += (long long)written;
    (*(LegacyHacks **)imp_legacyHacks)->cl_downloadCount = (int)dl_bytesRead;
    return written;
}

/* Adds what these compressed bytes hold to the file. */
static int DL_StoreGzip(unsigned char *data, size_t length)
{
    static const unsigned char archiveStart[4] = {'P', 'K', 3, 4};
    static unsigned char out[0x10000];
    const long long limit = DL_FileLimit();

    /* Compressed data can also go on without holding anything. Compression
     * that does not help adds far less than an eighth. */
    dl_gzipRead += (long long)length;
    if (dl_gzipRead > limit + limit / 8 + 0x10000) {
        DL_RefusePastLimit();
        return 0;
    }
    dl_gzipStream.next_in = data;
    dl_gzipStream.avail_in = (unsigned int)length;
    do {
        int result, i;
        size_t got;
        if (dl_gzip == DL_GZIP_ENDED) {
            /* gzip data can have more than one member, one after the other. */
            if (!dl_gzipStream.avail_in)
                break;
            inflateReset(&dl_gzipStream);
            dl_gzip = DL_GZIP_READING;
        }
        dl_gzipStream.next_out = out;
        dl_gzipStream.avail_out = sizeof(out);
        result = inflate(&dl_gzipStream, 2 /* Z_SYNC_FLUSH */);
        got = sizeof(out) - dl_gzipStream.avail_out;
        /* A web page in the archive's place is refused before it is written. */
        for (i = (int)dl_bytesRead; dl_bytesRead < 4 && i < 4 && i - dl_bytesRead < (long long)got; ++i) {
            if (out[i - dl_bytesRead] != archiveStart[i]) {
                DL_SetReason("not a game file");
                return 0;
            }
        }
        if (got && !dl_expected && !DL_HasRoom((long long)got)) {
            DL_SetReason("not enough disk space");
            return 0;
        }
        if (got && DL_StoreBytes(out, got) != got)
            return 0;
        if (result == 1 /* Z_STREAM_END */)
            dl_gzip = DL_GZIP_ENDED;
        else if (result == -5 /* Z_BUF_ERROR: it needs more data */)
            break;
        else if (result) {
            DL_SetReason("not a game file");
            return 0;
        }
    } while (dl_gzipStream.avail_in || !dl_gzipStream.avail_out);
    return 1;
}
#endif

static size_t DL_WriteCb(void *ptr, size_t size, size_t nmemb, void *stream)
{
#if defined(COD2_X64)
    if (size && nmemb) dl_lastActivity = Sys_Milliseconds();
    if (dl_web && !dl_bodyStarted) {
        dl_bodyStarted = 1;
        if (!DL_FirstBody((const unsigned char *)ptr, size * nmemb))
            return 0;
    }
    (void)stream;
    if (!dl_fp)
        return 0;
    if (nmemb && size > (size_t)DL_MAX_FILE_BYTES / nmemb)
        return 0;
    if (dl_gzip != DL_GZIP_OFF)
        return DL_StoreGzip((unsigned char *)ptr, size * nmemb) ? size * nmemb : 0;
    return DL_StoreBytes(ptr, size * nmemb);
#else
    return fwrite(ptr, size, nmemb, (FILE *)stream);
#endif
}

#if defined(COD2_X64)
/* Starts the file again from its first byte. */
static int DL_RestartFile(void)
{
    if (dl_fp)
        fclose(dl_fp);
    dl_fp = FS_FileCreateNewInside(Dvar_GetString("fs_homepath"), dl_localName);
    dl_bytesRead = 0;
    (*(LegacyHacks **)imp_legacyHacks)->cl_downloadCount = 0;
    if (!dl_fp)
        DL_SetReason("the file could not be written");
    return dl_fp != NULL;
}

/* Whether an answer names the version of the file begun. The request names it
 * too (If-Range), but a web server can answer with a part of another version
 * all the same. An answer may leave its version out. */
static int DL_SameVersion(void)
{
    if (dl_version.tag[0] && dl_responseVersion.tag[0]) {
        if (strcmp(dl_version.tag, dl_responseVersion.tag))
            return 0;
        if (strncmp(dl_version.tag, "W/", 2))
            return 1; /* the same file, whatever its date */
    }
    return !dl_version.date[0] || !dl_responseVersion.date[0] || !strcmp(dl_version.date, dl_responseVersion.date);
}

/* Whether a partial answer is the rest of the file begun: the same version, not
 * compressed (its range would count compressed bytes), it starts at the byte
 * asked for, has the same total, and its length ends where that file ends. */
static int DL_RangeIsTheRest(void)
{
    return DL_SameVersion() && dl_responseCoding == DL_CODING_NONE && dl_responseStart == dl_resumeFrom &&
           (dl_responseTotal <= 0 || dl_webTotal <= 0 || dl_responseTotal == dl_webTotal) &&
           (dl_responseTotal <= 0 || dl_responseLength < 0 || dl_responseLength == dl_responseTotal - dl_resumeFrom);
}

/* A partial answer to a request without a Range. The first request takes one
 * that says it is the whole file; the last one takes none. */
static int DL_PartIsTheWhole(void)
{
    return !dl_wholeAsked && dl_responseStart == 0 && dl_responseTotal > 0 && dl_responseLength == dl_responseTotal;
}

/* The first data of an answer: keep or restart the file, learn the size and
 * check that the disk can hold the rest. */
static int DL_FirstBody(const unsigned char *data, size_t length)
{
    long long total;

    if (dl_resumeFrom > 0 && dl_responseStatus == 206) {
        char at[24];
        if (!DL_RangeIsTheRest()) {
            dl_rangeUnusable = 1;
            return 0;
        }
        Com_Printf("DL_DownloadLoop: continuing at byte %s\n", DL_Bytes(dl_resumeFrom, at, sizeof(at)));
        total = dl_responseTotal;
    } else if (dl_responseStatus == 206 && !DL_PartIsTheWhole()) {
        DL_SetReason("not a game file");
        return 0;
    } else {
        if (dl_resumeFrom > 0) {
            /* The web server sent the whole file: it ignores ranges, or the file changed. */
            Com_Printf("DL_DownloadLoop: starting again from the first byte\n");
            if (!DL_RestartFile())
                return 0;
        }
        dl_resumeFrom = 0;
        total = dl_responseLength;
        Com_sprintf(dl_validator, sizeof(dl_validator), "%s", dl_responseValidator);
        dl_version = dl_responseVersion;
        if (dl_responseCoding != DL_CODING_NONE) {
            /* The answer's length is not the file's. A cut transfer starts over:
             * no byte of the file has a place in the compressed data. */
            total = dl_expected;
            dl_validator[0] = '\0';
        }
        if (dl_responseCoding == DL_CODING_GZIP && data[0] == 0x1f) {
            memset(&dl_gzipStream, 0, sizeof(dl_gzipStream));
            if (inflateInit2_(&dl_gzipStream, 15 + 16 /* gzip */, zlibVersion(), sizeof(dl_gzipStream))) {
                DL_SetReason("not a game file");
                return 0;
            }
            dl_gzip = DL_GZIP_READING;
            dl_gzipRead = 0;
            Com_Printf("DL_DownloadLoop: the web server sends the file compressed\n");
        }
        /* A game archive starts with a zip header; a web page in its place is
         * refused before it is written. */
        if (dl_gzip == DL_GZIP_OFF && length >= 4 && !(data[0] == 'P' && data[1] == 'K' && data[2] == 3 && data[3] == 4)) {
            DL_SetReason("not a game file");
            return 0;
        }
    }
    if (total > DL_MAX_FILE_BYTES) {
        Com_Printf("DL_DownloadLoop: the web server's file is larger than the game can download\n");
        DL_SetReason("the file is too large to download");
        return 0;
    }
    if (total > 0) {
        dl_webTotal = total;
        if (dl_expected > 0 && total != dl_expected) {
            /* %d: the Windows C library may not read "ll". */
            Com_Printf("DL_DownloadLoop: the web server's file has %d bytes, the game server's %d\n",
                       total > 0x7fffffff ? 0x7fffffff : (int)total, dl_expected);
            DL_SetReason("the file is not the size the server announced");
            return 0;
        }
        if (!DL_HasRoom(total - (long long)dl_bytesRead)) {
            DL_SetReason("not enough disk space");
            return 0;
        }
    }
    return 1;
}

/* A game archive is a zip file: it starts with a local file header. */
static int DL_GameArchiveStart(const char *path)
{
    unsigned char start[4];
    FILE *file = FS_FileOpen(path, "rb");
    size_t read = file ? fread(start, 1, sizeof(start), file) : 0;
    if (file)
        fclose(file);
    return read == 4 && start[0] == 'P' && start[1] == 'K' && start[2] == 3 && start[3] == 4;
}
#endif

static void DL_Teardown(void)
{
    if (dl_multi && dl_easy)
        curl_multi_remove_handle(dl_multi, dl_easy);
    if (dl_easy) {
        curl_easy_cleanup(dl_easy);
        dl_easy = 0;
    }
#if defined(COD2_X64)
    if (dl_rangeHeaders) {
        curl_slist_free_all(dl_rangeHeaders);
        dl_rangeHeaders = NULL;
    }
    dl_retryAt = 0;
    DL_EndGzip();
#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    if (dl_headers) {
        curl_slist_free_all(dl_headers);
        dl_headers = NULL;
    }
#endif
    if (dl_fp) {
#if defined(COD2_X64)
        /* Buffered writes can fail only when close flushes them. Do not let
         * the engine rename an incomplete file after a successful transfer. */
        errno = 0;
        if (fclose(dl_fp) != 0 && dl_status == DL_STATUS_DONE) {
            const char *reason = errno == ENOSPC ? "not enough disk space" : "the file could not be written";
            dl_status = DL_STATUS_FAILED;
            Com_Printf("DL_DownloadLoop: could not finish writing '%s'\n", dl_localName);
            DL_SetReason(reason);
        }
#else
        fclose(dl_fp);
#endif
        dl_fp = 0;
    }
    dl_running = 0;
}

void DL_InitDownload(void)
{
    if (dl_multi)
        return;
    dl_multi = curl_multi_init();
    Com_Printf("Client download subsystem initialized\n");
}

#if defined(COD2_X64)
/* One request for dl_url into dl_fp, from byte dl_resumeFrom. */
static int DL_StartRequest(void)
{
    dl_easy = curl_easy_init();
    if (!dl_easy) {
        Com_DPrintf("DL_BeginDownload: curl_easy_init failed\n");
        return 0;
    }

    /* Every address of the download, a redirect's included, is a web address:
     * no other kind of request leaves the game. A libcurl that cannot be held
     * to that downloads nothing. */
    if (curl_easy_setopt(dl_easy, CURLOPT_PROTOCOLS_STR, "http,https") != CURLE_OK ||
        curl_easy_setopt(dl_easy, CURLOPT_REDIR_PROTOCOLS_STR, "http,https") != CURLE_OK) {
        Com_Printf("DL_BeginDownload: this kind of address is not supported\n");
        if (dl_web)
            DL_SetReason("this kind of address is not supported");
        return 0;
    }
    curl_easy_setopt(dl_easy, CURLOPT_URL, dl_url);
    curl_easy_setopt(dl_easy, CURLOPT_WRITEFUNCTION, DL_WriteCb);
    curl_easy_setopt(dl_easy, CURLOPT_WRITEDATA, dl_fp);
    curl_easy_setopt(dl_easy, CURLOPT_FOLLOWLOCATION, (long)1);
    curl_easy_setopt(dl_easy, CURLOPT_FAILONERROR, (long)1);
    curl_easy_setopt(dl_easy, CURLOPT_NOPROGRESS, (long)1);
    curl_easy_setopt(dl_easy, CURLOPT_CONNECTTIMEOUT, (long)30);
    /* Original libwww: 30 seconds without an HTTP event, not 30 seconds for
     * the whole transfer, and not an average minimum transfer speed. */
    dl_eventTimeout = I_strnicmp(dl_url, "ftp:", 4) != 0;
    dl_lastActivity = Sys_Milliseconds();
    dl_responseStatus = 0;
    dl_responseStart = -1;
    dl_responseLength = -1;
    dl_responseTotal = -1;
    dl_responseValidator[0] = '\0';
    dl_responseWeak = 0;
    memset(&dl_responseVersion, 0, sizeof(dl_responseVersion));
    dl_responseCoding = DL_CODING_NONE;
    dl_bodyStarted = 0;
    curl_easy_setopt(dl_easy, CURLOPT_HEADERFUNCTION, DL_HeaderCb);
    curl_easy_setopt(dl_easy, CURLOPT_USERAGENT, "CoD2 wwwdl");
    if (dl_resumeFrom > 0) {
        /* The rest of the same file only: a web server whose file changed
         * since the first answer sends the new file whole. */
        char range[32];
        char ifRange[sizeof(dl_validator) + 16];
        DL_Bytes(dl_resumeFrom, range, sizeof(range) - 1);
        strcat(range, "-");
        curl_easy_setopt(dl_easy, CURLOPT_RANGE, range);
        Com_sprintf(ifRange, sizeof(ifRange), "If-Range: %s", dl_validator);
        dl_rangeHeaders = curl_slist_append(NULL, ifRange);
        curl_easy_setopt(dl_easy, CURLOPT_HTTPHEADER, dl_rangeHeaders);
    }
#if defined(COD2_CODX) && COD2_CODX
    if (dl_needsZip) {
        /* CoD2x's https downloader sends only Host, "User-Agent: CoD2x" and
           "Connection: close", follows at most 5 redirects and gives up after 30
           seconds without data. Certificates are checked here. */
        curl_easy_setopt(dl_easy, CURLOPT_USERAGENT, "CoD2x");
        dl_headers = curl_slist_append(NULL, "Accept:");
        dl_headers = curl_slist_append(dl_headers, "Connection: close");
        curl_easy_setopt(dl_easy, CURLOPT_HTTPHEADER, dl_headers);
        curl_easy_setopt(dl_easy, CURLOPT_MAXREDIRS, (long)5);
        curl_easy_setopt(dl_easy, CURLOPT_LOW_SPEED_LIMIT, (long)1);
        curl_easy_setopt(dl_easy, CURLOPT_LOW_SPEED_TIME, (long)30);
        curl_easy_setopt(dl_easy, CURLOPT_HEADERFUNCTION, DL_Cod2xHeader);
    }
#endif

    if (curl_multi_add_handle(dl_multi, dl_easy) != CURLM_OK) {
        Com_DPrintf("DL_BeginDownload: curl_multi_add_handle failed\n");
        return 0;
    }
    return 1;
}

/* A failed server download: the caller falls back to the game server. The
 * partial file is not left behind. */
static void DL_WebFailed(void)
{
    dl_status = DL_STATUS_FAILED;
    DL_Teardown();
    remove(dl_localName);
}

/* A finished server download is used only if it can be a game archive of the
 * announced size. */
static void DL_WebDone(void)
{
    const char *problem = NULL;

    dl_status = DL_STATUS_DONE;
    DL_Teardown();
    if (dl_status != DL_STATUS_DONE) {
        remove(dl_localName);
        return;
    }
    if (!dl_bytesRead)
        problem = "the file is empty";
    else if (!DL_GameArchiveStart(dl_localName))
        problem = "not a game file";
    else if (dl_expected > 0 && (long long)dl_bytesRead != dl_expected)
        problem = "the file is not the size the server announced";
    else if (dl_webTotal > 0 && (long long)dl_bytesRead != dl_webTotal)
        problem = "the connection was cut";
    if (problem) {
        Com_Printf("DL_DownloadLoop: refusing the downloaded file: %s\n", problem);
        DL_SetReason(problem);
        dl_status = DL_STATUS_FAILED;
        remove(dl_localName);
    }
}

/* Ends the request that failed and plans the next one a second from now. */
static void DL_TryAgain(void)
{
    curl_multi_remove_handle(dl_multi, dl_easy);
    curl_easy_cleanup(dl_easy);
    dl_easy = 0;
    DL_EndGzip();
    if (dl_rangeHeaders) {
        curl_slist_free_all(dl_rangeHeaders);
        dl_rangeHeaders = NULL;
    }
    dl_reason[0] = '\0';
    dl_retryAt = Sys_Milliseconds() + 1000;
    if (!dl_retryAt)
        dl_retryAt = 1;
}

/* One try failed. A temporary failure is tried once more, from the bytes
 * already written when the first answer named its version of the file. When the
 * web server cannot give the rest of that file, one last request asks for the
 * whole file. */
static void DL_WebTryFailed(CURLcode res, long http, int stalled)
{
    int temporary = 0;
    char text[96];

    if (dl_resumeFrom > 0 && !dl_wholeAsked && (dl_rangeUnusable || http == 416)) {
        Com_Printf("DL_DownloadLoop: the web server cannot continue the file, asking for all of it\n");
        dl_wholeAsked = 1;
        dl_rangeUnusable = 0;
        dl_resumeFrom = 0;
        if (!DL_RestartFile()) {
            DL_WebFailed();
            return;
        }
        DL_TryAgain();
        return;
    }

    if (stalled) {
        temporary = 1;
        DL_SetReason("no data for 30 seconds");
    } else if (res == CURLE_WRITE_ERROR && dl_reason[0]) {
        /* Refused here: no room, or the file is not the one announced. */
    } else if (res == CURLE_HTTP_RETURNED_ERROR || http >= 400) {
        temporary = http == 502 || http == 503 || http == 504;
        if (http == 404 || http == 410)
            DL_SetReason("not found");
        else if (http == 401 || http == 403)
            DL_SetReason("the web server refused it");
        else {
            Com_sprintf(text, sizeof(text), "the web server answered with error %ld", http);
            DL_SetReason(text);
        }
    } else {
        switch (res) {
        case CURLE_OPERATION_TIMEDOUT:
            temporary = 1;
            /* fall through */
        case CURLE_COULDNT_RESOLVE_PROXY:
        case CURLE_COULDNT_RESOLVE_HOST:
        case CURLE_COULDNT_CONNECT:
            DL_SetReason("the address did not answer");
            break;
        case CURLE_PARTIAL_FILE:
        case CURLE_GOT_NOTHING:
        case CURLE_SEND_ERROR:
        case CURLE_RECV_ERROR:
        case CURLE_HTTP2:
        case CURLE_HTTP2_STREAM:
            temporary = 1;
            DL_SetReason("the connection was cut");
            break;
        case CURLE_UNSUPPORTED_PROTOCOL:
        case CURLE_URL_MALFORMAT: /* a redirect to an address libcurl cannot read, as Windows' does */
            DL_SetReason("this kind of address is not supported");
            break;
        case CURLE_WRITE_ERROR:
            DL_SetReason("the file could not be written");
            break;
        default:
            DL_SetReason(curl_easy_strerror(res));
            break;
        }
    }

    if (!temporary || dl_retried) {
        DL_WebFailed();
        return;
    }

    dl_retried = 1;
    if (dl_bytesRead > 0 && dl_validator[0] && fflush(dl_fp) == 0) {
        char at[24];
        dl_resumeFrom = dl_bytesRead;
        Com_Printf("DL_DownloadLoop: trying again from byte %s\n", DL_Bytes(dl_resumeFrom, at, sizeof(at)));
    } else {
        if (!DL_RestartFile()) {
            DL_WebFailed();
            return;
        }
        dl_resumeFrom = 0;
        Com_Printf("DL_DownloadLoop: trying again\n");
    }
    DL_TryAgain();
}

/* A request ended. An answer to a Range request without a byte of the rest
 * leaves only the part already there: it is no better than a refusal. */
static void DL_WebTryEnded(CURLcode res, long http)
{
    if (res == CURLE_OK && dl_resumeFrom > 0 && !dl_bodyStarted)
        dl_rangeUnusable = 1;
    /* Compressed data says itself where it ends, also without a length. */
    if (res == CURLE_OK && dl_gzip == DL_GZIP_READING)
        res = CURLE_PARTIAL_FILE;
    if (res == CURLE_OK && !dl_rangeUnusable)
        DL_WebDone();
    else
        DL_WebTryFailed(res, http, 0);
}
#endif

int DL_BeginDownload(const char *localName, const char *remoteName, int debug)
{

    if (dl_running)
        DL_Teardown();

    dl_status = DL_STATUS_FAILED;
    dl_debug = debug;
    dl_isMotd = 0;
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    /* Only the caller's marker picks CoD2x's rules for its own zPAM files. A
       server's https address is an ordinary web download, with its checks. */
    dl_needsZip = dl_expectZip;
    dl_expectZip = 0;
    dl_chunked = 0;
#endif

    if (!localName || !remoteName) {
        Com_DPrintf("Empty download URL or empty local file name\n");
        return 0;
    }

    DL_InitDownload();
    if (!dl_multi)
        return 0;

#if defined(COD2_X64)
    /* The retail MOTD flag is not inferred from the download URL. */
#else
    dl_isMotd = (strstr(remoteName, "motd.txt") != 0);
#endif

    FS_CreatePath(localName);
    {
        size_t n = strlen(localName);
        if (n >= sizeof(dl_localName))
            n = sizeof(dl_localName) - 1;
        memcpy(dl_localName, localName, n);
        dl_localName[n] = '\0';
    }

#if defined(COD2_X64)
    {
        LegacyHacks *ui = *(LegacyHacks **)imp_legacyHacks;
        Com_sprintf(dl_url, sizeof(dl_url), "%s", remoteName);
        dl_reason[0] = '\0';
        dl_retried = 0;
        dl_retryAt = 0;
        dl_resumeFrom = 0;
        dl_rangeUnusable = 0;
        dl_wholeAsked = 0;
        dl_validator[0] = '\0';
        dl_webTotal = 0;
        dl_bytesRead = 0;
#if defined(COD2_CODX) && COD2_CODX
        /* zPAM's files from their own site keep their own rules. */
        dl_web = !dl_needsZip;
#else
        dl_web = 1;
#endif
        /* The size the game server announced with its redirect. */
        dl_expected = dl_web && ui->cl_downloadSize > 0 ? ui->cl_downloadSize : 0;
        if (dl_web && !DL_HasRoom(dl_expected)) {
            Com_Printf("DL_BeginDownload: not enough disk space for %d bytes\n", dl_expected);
            DL_SetReason("not enough disk space");
            return 0;
        }
    }

    /* The download's own new file: never an older file or a link of that name. */
    dl_fp = FS_FileCreateNewInside(Dvar_GetString("fs_homepath"), localName);
    if (!dl_fp) {
        Com_DPrintf("DL_BeginDownload: could not open '%s' for writing\n", localName);
        if (dl_web)
            DL_SetReason("the file could not be written");
        return 0;
    }

    if (!DL_StartRequest()) {
        DL_Teardown();
        if (dl_web)
            remove(dl_localName);
        return 0;
    }

    DL_SetDisplayName(remoteName);
    if (dl_debug)
        Com_DPrintf("DL_BeginDownload: %s -> %s\n",
                    (*(LegacyHacks **)imp_legacyHacks)->cl_downloadName, localName);
#else
    dl_fp = fopen(localName, "wb");
    if (!dl_fp) {
        Com_DPrintf("DL_BeginDownload: could not open '%s' for writing\n", localName);
        return 0;
    }

    dl_easy = curl_easy_init();
    if (!dl_easy) {
        fclose(dl_fp);
        dl_fp = 0;
        Com_DPrintf("DL_BeginDownload: curl_easy_init failed\n");
        return 0;
    }

    curl_easy_setopt(dl_easy, CURLOPT_URL, remoteName);
    curl_easy_setopt(dl_easy, CURLOPT_WRITEFUNCTION, DL_WriteCb);
    curl_easy_setopt(dl_easy, CURLOPT_WRITEDATA, dl_fp);
    curl_easy_setopt(dl_easy, CURLOPT_FOLLOWLOCATION, (long)1);
    curl_easy_setopt(dl_easy, CURLOPT_FAILONERROR, (long)1);
    curl_easy_setopt(dl_easy, CURLOPT_NOPROGRESS, (long)1);
    curl_easy_setopt(dl_easy, CURLOPT_CONNECTTIMEOUT, (long)30);
    curl_easy_setopt(dl_easy, CURLOPT_USERAGENT, "CoD2 wwwdl");

    if (curl_multi_add_handle(dl_multi, dl_easy) != CURLM_OK) {
        DL_Teardown();
        Com_DPrintf("DL_BeginDownload: curl_multi_add_handle failed\n");
        return 0;
    }

    if (dl_debug)
        Com_DPrintf("DL_BeginDownload: %s -> %s\n", remoteName, localName);
#endif

    dl_running = 1;
    dl_status = DL_STATUS_IN_PROGRESS;
    return 1;
}

void DL_DownloadLoop(void)
{
    int still_running = 0;
    int msgs_in_queue = 0;
    CURLMsg *m;

    if (!dl_running || !dl_multi)
        return;
#if defined(COD2_X64)
    if (dl_retryAt) {
        if (Sys_Milliseconds() - dl_retryAt < 0)
            return;
        dl_retryAt = 0;
        if (!DL_StartRequest()) {
            DL_WebFailed();
            return;
        }
    }
#endif

    if (curl_multi_perform(dl_multi, &still_running) != CURLM_OK) {
        dl_status = DL_STATUS_FAILED;
        DL_Teardown();
        return;
    }
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    if (dl_needsZip && dl_easy) {
        /* A download the client started learns its size from the reply. */
        curl_off_t length = -1;
        curl_easy_getinfo(dl_easy, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &length);
        (*(LegacyHacks **)imp_legacyHacks)->cl_downloadSize = length > 0 && length <= DL_MAX_FILE_BYTES ? (int)length : 0;
    }
#endif

    while ((m = curl_multi_info_read(dl_multi, &msgs_in_queue)) != 0) {
        if (m->msg == CURLMSG_DONE) {
            CURLcode res = m->data.result;
            long http_code = 0;
            if (dl_easy)
                curl_easy_getinfo(dl_easy, CURLINFO_RESPONSE_CODE, &http_code);

#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
            if (dl_needsZip) {
                dl_status = DL_STATUS_DONE;
                DL_Teardown();
                if (dl_status == DL_STATUS_DONE)
                    DL_Cod2xFinish(res, http_code);
                return;
            }
#endif
#if defined(COD2_X64)
            if (dl_web) {
                DL_WebTryEnded(res, http_code);
                return;
            }
#endif
            if (res == CURLE_OK) {
                dl_status = DL_STATUS_DONE;
            } else {
                Com_Printf("DL_DownloadLoop: transfer failed: %s (http %ld)\n",
                           curl_easy_strerror(res), http_code);
                dl_status = DL_STATUS_FAILED;
            }
            DL_Teardown();
            return;
        }
    }

#if defined(COD2_X64)
    if (still_running && dl_eventTimeout && Sys_Milliseconds() - dl_lastActivity >= DL_STALL_MSEC) {
        Com_Printf("DL_DownloadLoop: transfer failed: no data for 30 seconds\n");
        if (dl_web) {
            DL_WebTryFailed(CURLE_OK, 0, 1);
            return;
        }
        dl_status = DL_STATUS_FAILED;
        DL_Teardown();
        return;
    }
#endif
    if (!still_running) {
#if defined(COD2_X64)
        if (dl_web) {
            DL_WebTryEnded(CURLE_OK, 0);
            return;
        }
#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
        long status = 0;
        if (dl_easy)
            curl_easy_getinfo(dl_easy, CURLINFO_RESPONSE_CODE, &status);
#endif
        dl_status = DL_STATUS_DONE;
        DL_Teardown();
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
        if (dl_status == DL_STATUS_DONE && dl_needsZip)
            DL_Cod2xFinish(CURLE_OK, status);
#endif
    }
}

void DL_CancelDownload(void)
{
    if (dl_running || dl_easy || dl_fp)
        DL_Teardown();
    dl_status = DL_STATUS_CANCELLED;
    dl_isMotd = 0;
}

int DL_InProgress(void)
{
    return dl_running > 0;
}

int DL_DLIsMotd(void)
{
    return dl_isMotd;
}

dlStatus_t DL_GetStatus(void)
{
    return dl_status;
}

#endif
