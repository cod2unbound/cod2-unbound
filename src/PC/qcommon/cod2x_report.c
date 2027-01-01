/* CoD2x's error and crash reports (CoD2x shared/error.cpp, shared/exception.cpp,
   shared/logger.cpp), split by where the fault is. Only a fault in CoD2x-layer code,
   the units linked between Cod2x_LayerStart and Cod2x_LayerStop
   (cmake/cod2x-layer.cmake), is reported to CoD2x, in the form its service
   receives. Every other fault goes to the report receiver of crash_handler.h and
   is never sent to CoD2x. */
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#include "cod2x.h"
#include "cod2x_json.h"
#include <dirent.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#if defined(_WIN32) && !defined(CURL_STATICLIB)
#define CURL_STATICLIB
#endif
#include <curl/curl.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <unistd.h>
#endif

#define COD2X_ERROR_URL "https://master.cod2x.me/api/telemetry/cod2x-errors"
#define COD2X_EXCEPTION_URL "https://master.cod2x.me/api/telemetry/cod2x-exceptions"
/* An error report repeats only after a day, unless it was not delivered. */
#define COD2X_ERROR_REPEAT_MS (24ULL * 60 * 60 * 1000)
#define COD2X_FATAL_WAIT_MS 3000
#define COD2X_PENDING_SUFFIX ".pending.json"
#if defined(COD2_CODX_147) && COD2_CODX_147 && defined(__linux__)
#include "cod2x_history147.h"
#endif
#define COD2X_PENDING_MAX_AGE_DAYS 14
#define COD2X_PENDING_MAX_SIZE (8 * 1024 * 1024)
#define COD2X_RESEND_MAX_REPORTS 10
#define COD2X_RESEND_WAIT_MS 15000
#define COD2X_LOG_CAPACITY 50
#define COD2X_LOG_LENGTH 512

extern void Cod2x_LayerStart(void);
extern void Cod2x_LayerStop(void);
extern void Sys_InstallCrashHandler(const char *appName, const char *version, const char *buildDate,
                                    const char *cmdline);
/* crash_handler.c */
extern const char *Sys_CrashDirectory(void);
extern const char *Sys_Cod2xReportType(void);
extern size_t Sys_Cod2xSystemInfo(char *out, size_t size);
extern size_t Sys_Cod2xIdentity(char *out, size_t size);
extern size_t Sys_Cod2xLogLines(char *out, size_t size);
extern void Sys_CrashReceive(const char *path, const char *reason);

/* 1 when address is code of the CoD2x layer. If the build did not lay the layer
   out as one run (a CoD2x function outside it, or engine code inside), nothing
   counts as CoD2x's, so nothing is sent to CoD2x by mistake. */
int Cod2x_InLayer(const void *address)
{
    uintptr_t start = (uintptr_t)&Cod2x_LayerStart, stop = (uintptr_t)&Cod2x_LayerStop;
    uintptr_t value = (uintptr_t)address, layer = (uintptr_t)&Cod2x_InLayer,
              engine = (uintptr_t)&Sys_InstallCrashHandler;
    if (start >= stop || layer < start || layer >= stop || (engine >= start && engine < stop))
        return 0;
    return value >= start && value < stop;
}

/* ---- The CoD2x logger: the last lines, carried in every report ---- */
static struct {
    size_t head, count;
    time_t times[COD2X_LOG_CAPACITY];
    char lines[COD2X_LOG_CAPACITY][COD2X_LOG_LENGTH + 1];
} cod2xLog;
static volatile int cod2xLogLock;

/* A crash handler gives up after a few tries rather than wait on a lock. */
static int Cod2x_LogLock(int tries)
{
    while (__sync_lock_test_and_set(&cod2xLogLock, 1)) {
        if (tries >= 0 && tries-- == 0)
            return 0;
#if defined(_WIN32)
        Sleep(0);
#else
        sched_yield();
#endif
    }
    return 1;
}

void Cod2x_Log(const char *format, ...)
{
    char line[COD2X_LOG_LENGTH + 1];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    Cod2x_LogLock(-1);
    cod2xLog.times[cod2xLog.head] = time(NULL);
    memcpy(cod2xLog.lines[cod2xLog.head], line, sizeof(line));
    cod2xLog.head = (cod2xLog.head + 1) % COD2X_LOG_CAPACITY;
    if (cod2xLog.count < COD2X_LOG_CAPACITY)
        ++cod2xLog.count;
    __sync_lock_release(&cod2xLogLock);
}

/* Newest first, each line with its age against the newest: "<seconds>s: text". */
size_t Cod2x_LoggerRecent(char *out, size_t size)
{
    size_t used = 0, n, index;
    time_t newest;
    if (!size)
        return 0;
    out[0] = '\0';
    if (!Cod2x_LogLock(1000))
        return 0;
    index = (cod2xLog.head + COD2X_LOG_CAPACITY - 1) % COD2X_LOG_CAPACITY;
    newest = cod2xLog.times[index];
    for (n = 0; n < cod2xLog.count; ++n) {
        int written = snprintf(out + used, size - used, "%lds: %s\n", (long)(newest - cod2xLog.times[index]),
                               cod2xLog.lines[index]);
        if (written < 0 || (size_t)written >= size - used) {
            out[used] = '\0';
            break;
        }
        used += (size_t)written;
        index = (index + COD2X_LOG_CAPACITY - 1) % COD2X_LOG_CAPACITY;
    }
    __sync_lock_release(&cod2xLogLock);
    return used;
}

/* ---- JSON text ---- */
void Cod2x_ReportTextAdd(Cod2xReportText *text, const char *format, ...)
{
    va_list args;
    int needed;
    va_start(args, format);
    needed = vsnprintf(NULL, 0, format, args);
    va_end(args);
    if (needed < 0)
        return;
    if (text->length + (size_t)needed + 1 > text->size) {
        size_t size = (text->size ? text->size : 4096);
        char *grown;
        while (text->length + (size_t)needed + 1 > size)
            size *= 2;
        grown = (char *)realloc(text->text, size);
        if (!grown)
            return;
        text->text = grown;
        text->size = size;
    }
    va_start(args, format);
    vsnprintf(text->text + text->length, text->size - text->length, format, args);
    va_end(args);
    text->length += (size_t)needed;
}

void Cod2x_ReportTextString(Cod2xReportText *text, const char *value)
{
    const unsigned char *p = (const unsigned char *)(value ? value : "");
    const unsigned char *end = p + strlen((const char *)p);
    Cod2x_ReportTextAdd(text, "\"");
    for (; *p; ++p) {
        if (*p == '"' || *p == '\\')
            Cod2x_ReportTextAdd(text, "\\%c", *p);
        else if (*p == '\b')
            Cod2x_ReportTextAdd(text, "\\b");
        else if (*p == '\f')
            Cod2x_ReportTextAdd(text, "\\f");
        else if (*p == '\n')
            Cod2x_ReportTextAdd(text, "\\n");
        else if (*p == '\r')
            Cod2x_ReportTextAdd(text, "\\r");
        else if (*p == '\t')
            Cod2x_ReportTextAdd(text, "\\t");
        else if (*p < 0x20)
            Cod2x_ReportTextAdd(text, "\\u%04x", *p);
        else if (*p < 0x80)
            Cod2x_ReportTextAdd(text, "%c", *p);
        else {
            size_t bytes = *p >= 0xc2 && *p <= 0xdf ? 2 :
                           *p >= 0xe0 && *p <= 0xef ? 3 :
                           *p >= 0xf0 && *p <= 0xf4 ? 4 : 0;
            int valid = bytes && (size_t)(end - p) >= bytes;
            for (size_t i = 1; valid && i < bytes; ++i)
                valid = p[i] >= 0x80 && p[i] <= 0xbf;
            if (valid && ((*p == 0xe0 && p[1] < 0xa0) || (*p == 0xed && p[1] >= 0xa0) ||
                          (*p == 0xf0 && p[1] < 0x90) || (*p == 0xf4 && p[1] >= 0x90)))
                valid = 0;
            if (valid) {
                Cod2x_ReportTextAdd(text, "%.*s", (int)bytes, (const char *)p);
                p += bytes - 1;
            } else {
                /* Legacy game strings can contain single-byte characters.
                   Preserve their byte values as Unicode escapes. */
                Cod2x_ReportTextAdd(text, "\\u%04x", *p);
            }
        }
    }
    Cod2x_ReportTextAdd(text, "\"");
}

/* "field":["line",...], from text split at line ends; empty lines are left out. */
void Cod2x_ReportTextLines(Cod2xReportText *text, const char *field, const char *lines)
{
    const char *p = lines ? lines : "";
    int first = 1;
    Cod2x_ReportTextAdd(text, "\"%s\":[", field);
    while (*p) {
        const char *start = p;
        char *line;
        size_t length;
        while (*p && *p != '\n' && *p != '\r')
            ++p;
        length = (size_t)(p - start);
        if (length) {
            line = malloc(length + 1);
            if (!line)
                break;
            memcpy(line, start, length);
            line[length] = '\0';
            Cod2x_ReportTextAdd(text, first ? "" : ",");
            Cod2x_ReportTextString(text, line);
            free(line);
            first = 0;
        }
        while (*p == '\n' || *p == '\r')
            ++p;
    }
    Cod2x_ReportTextAdd(text, "]");
}

/* A top-level string value of a JSON reply ("error" or "message"). */
static int Cod2x_ReplyString(const char *body, const char *key, char *out, size_t size)
{
    char path[32];
    snprintf(path, sizeof(path), "$.%s", key);
    return Cod2x_JsonString(body, path, out, size);
}

/* ---- Sending ---- */
/* History and each in-flight attempt retain their own delivery reference.
   A late answer must never change a newer attempt's suppression state. */
typedef struct {
    int references, delivered;
} Cod2xDelivery;

static void Cod2x_DeliveryRelease(Cod2xDelivery *delivery)
{
    if (delivery && __atomic_sub_fetch(&delivery->references, 1, __ATOMIC_ACQ_REL) == 0)
        free(delivery);
}

typedef struct {
    char *json;
    char pending[1100];
    int exception, timeout;
    volatile int finished;
    Cod2xDelivery *delivered;
    Cod2xCrashSent sent;
    char reply[16384];
    size_t replyLength;
} Cod2xPost;

static size_t Cod2x_ReportReply(char *data, size_t size, size_t count, void *user)
{
    Cod2xPost *post = (Cod2xPost *)user;
    size_t length = size * count, room = sizeof(post->reply) - 1 - post->replyLength;
    memcpy(post->reply + post->replyLength, data, length < room ? length : room);
    post->replyLength += length < room ? length : room;
    post->reply[post->replyLength] = '\0';
    return length;
}

/* POSTs JSON as CoD2x's client does (HttpClient::postJson): HTTP/1.1 with Host,
   Content-Type: application/json and Content-Length, nothing else. Returns the
   curl result; status and reply are the server's. */
static CURLcode Cod2x_PostSend(Cod2xPost *post, const char *target, long *status)
{
    char address[512];
    const char *url = Cod2x_ServiceURL(target, address, sizeof(address));
    struct curl_slist *headers = NULL;
    CURL *curl = curl_easy_init();
    CURLcode result;
    *status = 0;
    if (!curl)
        return CURLE_FAILED_INIT;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept:");
    headers = curl_slist_append(headers, "Expect:");
    curl_easy_setopt(curl, CURLOPT_URL, url);
    /* Only https leaves this machine; a test stand-in may be plain http. */
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, url == address ? "http,https" : "https");
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, post->json);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)strlen(post->json));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)post->timeout);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, Cod2x_ReportReply);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, post);
    result = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return result;
}

static void Cod2x_ReportSend(Cod2xPost *post)
{
    long status = 0;
    CURLcode result = Cod2x_PostSend(post, post->exception ? COD2X_EXCEPTION_URL : COD2X_ERROR_URL, &status);
    if (result != CURLE_OK) {
        Cod2x_Log(post->exception ? "[EXCEPTION] Failed to send report: %s" : "[ERROR] Failed to send report: %s",
                  curl_easy_strerror(result));
        if (post->sent)
            post->sent(0, curl_easy_strerror(result));
        return;
    }
    if (!post->exception) {
        if (status >= 200 && status < 300) {
            Cod2x_Log("[ERROR] Report sent successfully (HTTP %d)", (int)status);
            if (post->delivered)
                __atomic_store_n(&post->delivered->delivered, 1, __ATOMIC_RELEASE);
        } else {
            Cod2x_Log("[ERROR] Report rejected by endpoint (HTTP %d)", (int)status);
        }
        return;
    }
    /* Delivered, or refused for good (4xx other than 408 and 429): the pending
       file goes. */
    if ((status >= 200 && status < 300) || (status >= 400 && status < 500 && status != 408 && status != 429))
        remove(post->pending);
    if (status >= 200 && status < 300) {
        Cod2x_Log("[EXCEPTION] Report sent successfully (HTTP %d)", (int)status);
        if (post->sent)
            post->sent(1, "");
    } else {
        char message[128] = "", error[160];
        if (post->reply[0] == '{' && !Cod2x_ReplyString(post->reply, "error", message, sizeof(message)))
            Cod2x_ReplyString(post->reply, "message", message, sizeof(message));
        snprintf(error, sizeof(error), "HTTP %d%s%s", (int)status, message[0] ? ": " : "", message);
        Cod2x_Log("[EXCEPTION] Report rejected by endpoint: %s", error);
        if (post->sent)
            post->sent(0, error);
    }
}

#if defined(_WIN32)
static DWORD WINAPI Cod2x_ReportThread(LPVOID data)
#else
static void *Cod2x_ReportThread(void *data)
#endif
{
    Cod2xPost *post = (Cod2xPost *)data;
    Cod2x_ReportSend(post);
    Cod2x_DeliveryRelease(post->delivered);
    free(post->json);
    post->json = NULL;
    /* The waiting side may have gone; whoever comes second frees the post. */
    if (__sync_lock_test_and_set(&post->finished, 1))
        free(post);
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

static void Cod2x_Sleep(int milliseconds)
{
#if defined(_WIN32)
    Sleep((DWORD)milliseconds);
#else
    usleep((useconds_t)milliseconds * 1000);
#endif
}

static unsigned long long Cod2x_ReportTicks(void)
{
#if defined(_WIN32)
    return GetTickCount64();
#else
    struct timespec ticks;
    clock_gettime(CLOCK_MONOTONIC, &ticks);
    return (unsigned long long)ticks.tv_sec * 1000 + (unsigned long long)ticks.tv_nsec / 1000000;
#endif
}

/* Sends on its own thread and waits at most wait ms (0: does not wait). */
static void Cod2x_PostStart(char *json, int timeout, int wait, Cod2xDelivery *delivered)
{
    Cod2xPost *post = (Cod2xPost *)calloc(1, sizeof(*post));
    unsigned long long deadline;
#if !defined(_WIN32)
    pthread_t thread;
    pthread_attr_t attributes;
#endif
    if (!post || !json) {
        free(post);
        free(json);
        return;
    }
    post->json = json;
    post->timeout = timeout;
    post->delivered = delivered;
    if (delivered)
        __atomic_add_fetch(&delivered->references, 1, __ATOMIC_RELAXED);
#if defined(_WIN32)
    {
        HANDLE thread = CreateThread(NULL, 0, Cod2x_ReportThread, post, 0, NULL);
        if (!thread) {
            Cod2x_DeliveryRelease(post->delivered);
            free(json);
            free(post);
            return;
        }
        CloseHandle(thread);
    }
#else
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&thread, &attributes, Cod2x_ReportThread, post) != 0) {
        pthread_attr_destroy(&attributes);
        Cod2x_DeliveryRelease(post->delivered);
        free(json);
        free(post);
        return;
    }
    pthread_attr_destroy(&attributes);
#endif
    deadline = Cod2x_ReportTicks() + (wait > 0 ? (unsigned)wait : 0);
    while (Cod2x_ReportTicks() < deadline && !__atomic_load_n(&post->finished, __ATOMIC_ACQUIRE))
        Cod2x_Sleep(10);
    if (__sync_lock_test_and_set(&post->finished, 1))
        free(post);
}

static void Cod2x_ReportPost(char *json, int timeout, int wait, Cod2xDelivery *delivered)
{
    Cod2x_PostStart(json, timeout, wait, delivered);
}

/* A crash or freeze report of CoD2x-layer code, sent at once (CoD2x's Windows
   client): pending is deleted once delivered or refused for good; sent hears the
   outcome on the sending thread. Waits at most wait ms. */
void Cod2x_ReportCrash(const char *json, const char *pending, int timeout, int wait, Cod2xCrashSent sent)
{
    Cod2xPost *post;
    unsigned long long deadline;
    if (!Cod2x_ReportConsent())
        return;
    post = (Cod2xPost *)calloc(1, sizeof(*post));
    if (!post)
        return;
    post->json = json ? strdup(json) : NULL;
    post->exception = 1;
    post->timeout = timeout;
    post->sent = sent;
    snprintf(post->pending, sizeof(post->pending), "%s", pending ? pending : "");
    if (!post->json) {
        free(post);
        return;
    }
#if defined(_WIN32)
    {
        HANDLE thread = CreateThread(NULL, 0, Cod2x_ReportThread, post, 0, NULL);
        if (!thread) {
            free(post->json);
            free(post);
            return;
        }
        CloseHandle(thread);
    }
#else
    {
        pthread_t thread;
        if (pthread_create(&thread, NULL, Cod2x_ReportThread, post) != 0) {
            free(post->json);
            free(post);
            return;
        }
        pthread_detach(thread);
    }
#endif
    deadline = Cod2x_ReportTicks() + (wait > 0 ? (unsigned)wait : 0);
    while (Cod2x_ReportTicks() < deadline && !__atomic_load_n(&post->finished, __ATOMIC_ACQUIRE))
        Cod2x_Sleep(10);
    if (__sync_lock_test_and_set(&post->finished, 1))
        free(post);
}

/* ---- GETs (CoD2x HttpClient::get), for vMix ---- */
typedef struct {
    Cod2xGet *get;
    int timeout;
} Cod2xGetJob;

static size_t Cod2x_GetReply(char *data, size_t size, size_t count, void *user)
{
    Cod2xGet *get = (Cod2xGet *)user;
    size_t length = size * count;
    char *grown = (char *)realloc(get->body, get->length + length + 1);
    if (!grown)
        return 0;
    memcpy(grown + get->length, data, length);
    get->body = grown;
    get->length += length;
    get->body[get->length] = '\0';
    return length;
}

#if defined(_WIN32)
static DWORD WINAPI Cod2x_GetThread(LPVOID data)
#else
static void *Cod2x_GetThread(void *data)
#endif
{
    Cod2xGetJob *job = (Cod2xGetJob *)data;
    Cod2xGet *get = job->get;
    CURL *curl = curl_easy_init();
    CURLM *multi = curl_multi_init();
    CURLcode result = CURLE_FAILED_INIT;
    struct curl_slist *headers = curl_slist_append(NULL, "Accept:");
    /* Give libcurl a parseable connection URL, then override its request target
       below: CoD2x includes the original path and fragment on the wire. */
    char *wire = (char *)malloc(strlen(get->url) * 3 + 1), *w = wire;
    const char *p;
    headers = curl_slist_append(headers, "Content-Length: 0");
    {
        CURLU *parsed = curl_url();
        char *host = NULL;
        if (parsed && !curl_url_set(parsed, CURLUPART_URL, get->url, CURLU_NON_SUPPORT_SCHEME) &&
            !curl_url_get(parsed, CURLUPART_HOST, &host, 0)) {
            size_t length = strlen(host) + sizeof("Host: ");
            char *header = malloc(length);
            if (header) {
                snprintf(header, length, "Host: %s", host);
                headers = curl_slist_append(headers, header);
                free(header);
            }
        }
        curl_free(host);
        curl_url_cleanup(parsed);
    }
    if (wire) {
        for (p = get->url; *p; ++p) {
            if (*p == '#' || *p == ' ')
                w += sprintf(w, "%%%02X", (unsigned char)*p);
            else
                *w++ = *p;
        }
        *w = '\0';
    }
    if (curl && multi && wire) {
        curl_easy_setopt(curl, CURLOPT_URL, wire);
        {
            const char *scheme = strstr(get->url, "://");
            const char *path = scheme ? strchr(scheme + 3, '/') : NULL;
            curl_easy_setopt(curl, CURLOPT_REQUEST_TARGET, path ? path : "/");
        }
        curl_easy_setopt(curl, CURLOPT_HTTPAUTH, (long)CURLAUTH_NONE);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
        curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)job->timeout);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, (long)job->timeout);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, Cod2x_GetReply);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, get);
        if (curl_multi_add_handle(multi, curl) == CURLM_OK) {
            int running = 1;
            result = CURLE_OK;
            while (running) {
                int remaining;
                CURLMsg *message;
                if (__atomic_load_n(&get->cancel, __ATOMIC_ACQUIRE)) {
                    result = CURLE_ABORTED_BY_CALLBACK;
                    break;
                }
                if (curl_multi_perform(multi, &running) != CURLM_OK) {
                    result = CURLE_RECV_ERROR;
                    break;
                }
                while ((message = curl_multi_info_read(multi, &remaining)) != NULL)
                    if (message->msg == CURLMSG_DONE)
                        result = message->data.result;
                if (running)
                    curl_multi_poll(multi, NULL, 0, 10, NULL);
            }
            curl_multi_remove_handle(multi, curl);
        }
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &get->status);
    }
    if (multi)
        curl_multi_cleanup(multi);
    if (curl)
        curl_easy_cleanup(curl);
    curl_slist_free_all(headers);
    free(wire);
    free(job);
    if (result != CURLE_OK) {
        get->failed = 1;
        snprintf(get->error, sizeof(get->error), "%s", curl_easy_strerror(result));
    }
    __atomic_store_n(&get->done, 1, __ATOMIC_RELEASE);
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

int Cod2x_GetStart(Cod2xGet *get, int timeout)
{
    Cod2xGetJob *job = (Cod2xGetJob *)calloc(1, sizeof(*job));
    if (!job)
        return 0;
    job->get = get;
    job->timeout = timeout;
#if defined(_WIN32)
    {
        HANDLE thread = CreateThread(NULL, 0, Cod2x_GetThread, job, 0, NULL);
        if (thread) {
            CloseHandle(thread);
            return 1;
        }
    }
#else
    {
        pthread_t thread;
        if (pthread_create(&thread, NULL, Cod2x_GetThread, job) == 0) {
            pthread_detach(thread);
            return 1;
        }
    }
#endif
    free(job);
    return 0;
}

/* ---- The console's text, kept for crash reports (CoD2x console.cpp) ---- */
/* No build of ours fills it, so a report's console part says "(no logs)": the console
   repeats what a player types, and a password typed there (rcon login, password,
   a connect link) left with the report. CoD2x's own client sends the text. */
#define COD2X_CONSOLE_MIRROR 65536
static char consoleMirror[COD2X_CONSOLE_MIRROR];
static size_t consoleMirrorLength;
static volatile long consoleMirrorSequence;
static volatile int consoleMirrorWriter;

/* Keeps the newest 64 KB; a reader sees an even sequence when no write is under way. */
void Cod2x_ConsoleMirror(const char *text, size_t length)
{
    size_t room;
    if (!text || !length)
        return;
    while (__sync_lock_test_and_set(&consoleMirrorWriter, 1)) {
#if defined(_WIN32)
        YieldProcessor();
#else
        sched_yield();
#endif
    }
    __sync_fetch_and_add(&consoleMirrorSequence, 1);
    if (length >= COD2X_CONSOLE_MIRROR - 1) {
        text += length - (COD2X_CONSOLE_MIRROR - 1);
        length = COD2X_CONSOLE_MIRROR - 1;
        consoleMirrorLength = 0;
    }
    room = COD2X_CONSOLE_MIRROR - 1 - consoleMirrorLength;
    if (length > room) {
        size_t drop = length - room;
        if (drop >= consoleMirrorLength) {
            consoleMirrorLength = 0;
        } else {
            memmove(consoleMirror, consoleMirror + drop, consoleMirrorLength - drop);
            consoleMirrorLength -= drop;
        }
    }
    memcpy(consoleMirror + consoleMirrorLength, text, length);
    consoleMirrorLength += length;
    consoleMirror[consoleMirrorLength] = '\0';
    __sync_fetch_and_add(&consoleMirrorSequence, 1);
    __sync_lock_release(&consoleMirrorWriter);
}

/* Non-main-thread prints must not wait on the console window. */
void Cod2x_ConsoleMirrorText(const char *message)
{
    char chunk[512];
    size_t used = 0;
    for (; message && *message; ++message) {
        if (used + 2 >= sizeof(chunk)) {
            Cod2x_ConsoleMirror(chunk, used);
            used = 0;
        }
        if (*message == '\n' && message[1] == '\r') {
            chunk[used++] = '\r'; chunk[used++] = '\n';
            ++message;
        } else if (*message == '\n' || *message == '\r') {
            chunk[used++] = '\r'; chunk[used++] = '\n';
        } else if (message[0] == '^' && message[1] && message[1] != '^') {
            ++message;
        } else {
            chunk[used++] = *message;
        }
    }
    Cod2x_ConsoleMirror(chunk, used);
}

/* The kept console text, or "(no logs)" when there is none or it could not be read. */
size_t Cod2x_ConsoleLogs(char *out, size_t size)
{
    int tries;
    if (!out || size < 2)
        return 0;
    for (tries = 0; tries < 8; ++tries) {
        long before = __atomic_load_n(&consoleMirrorSequence, __ATOMIC_ACQUIRE);
        size_t length, kept, offset;
        if (before & 1)
            continue;
        __sync_synchronize();
        kept = consoleMirrorLength;
        length = kept < size - 1 ? kept : size - 1;
        offset = kept - length;
        memcpy(out, consoleMirror + offset, length);
        out[length] = '\0';
        __sync_synchronize();
        if (__atomic_load_n(&consoleMirrorSequence, __ATOMIC_ACQUIRE) == before) {
            if (offset) {
                char *newline = memchr(out, '\n', length);
                if (newline) {
                    size_t skip = (size_t)(newline - out) + 1;
                    length -= skip;
                    memmove(out, out + skip, length);
                    out[length] = '\0';
                }
            }
            if (length)
                return length;
            break;
        }
    }
    return (size_t)snprintf(out, size, "(no logs)\r\n");
}

/* ---- Error reports (cod2x-errors) ---- */

/* The calling thread's stack, one "  N  0xADDRESS  module+0xOFFSET (symbol)" a line. */
static void Cod2x_CallerStack(char *out, size_t size, int skip)
{
    void *frames[64];
    size_t used = 0;
    int count, i, number = 0;
#if defined(_WIN32)
    count = (int)RtlCaptureStackBackTrace(0, 64, frames, NULL);
#else
    count = backtrace(frames, 64);
#endif
    out[0] = '\0';
    for (i = skip; i < count; ++i) {
        char module[260] = "<unknown>", symbol[256] = "<no symbol>";
        uintptr_t address = (uintptr_t)frames[i], offset = address;
        int written;
#if defined(_WIN32)
        HMODULE handle = NULL;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)frames[i], &handle) &&
            handle && GetModuleFileNameA(handle, module, sizeof(module))) {
            const char *name = strrchr(module, '\\');
            if (name)
                memmove(module, name + 1, strlen(name));
            offset = address - (uintptr_t)handle;
        }
#else
        Dl_info info;
        if (dladdr(frames[i], &info) && info.dli_fname) {
            const char *name = strrchr(info.dli_fname, '/');
            snprintf(module, sizeof(module), "%s", name ? name + 1 : info.dli_fname);
            offset = address - (uintptr_t)info.dli_fbase;
            if (info.dli_sname)
                snprintf(symbol, sizeof(symbol), "%s+0x%lx", info.dli_sname,
                         (unsigned long)(address - (uintptr_t)info.dli_saddr));
        }
#endif
        written = snprintf(out + used, size - used, "  %d  0x%08lx  %s+0x%lx (%s)\n", number++, (unsigned long)address,
                           module, (unsigned long)offset, symbol);
        if (written < 0 || (size_t)written >= size - used)
            break;
        used += (size_t)written;
    }
}

static char *Cod2x_ErrorJson(const char *kind, const char *message, const char *stack)
{
    char logger[8192];
    char system[4096], identity[512];
    char logs[64 * 1024];
    Cod2xReportText text = {NULL, 0, 0};
    Cod2x_LoggerRecent(logger, sizeof(logger));
    Sys_Cod2xSystemInfo(system, sizeof(system));
    Sys_Cod2xIdentity(identity, sizeof(identity));
    Sys_Cod2xLogLines(logs, sizeof(logs));
    Cod2x_ReportTextAdd(&text, "{\"version\":");
    Cod2x_ReportTextString(&text, COD2X_RELEASE);
    Cod2x_ReportTextAdd(&text, ",\"type\":\"%s\",%s\"errorInfo\":{\"kind\":\"%s\",\"message\":", Sys_Cod2xReportType(),
                  identity, kind);
    Cod2x_ReportTextString(&text, message);
    Cod2x_ReportTextAdd(&text, ",");
    Cod2x_ReportTextLines(&text, "stack", stack);
    Cod2x_ReportTextAdd(&text, "},\"systemInfo\":%s,", system);
    Cod2x_ReportTextLines(&text, "loggerLines", logger);
    Cod2x_ReportTextAdd(&text, ",");
    Cod2x_ReportTextLines(&text, "logLines", logs);
    Cod2x_ReportTextAdd(&text, "}");
    return text.text;
}

#if defined(EXCEPTION_TEST) && EXCEPTION_TEST && !defined(_WIN32)
static int exceptionTestMode;
#endif

int Cod2x_ReportConsent(void)
{
#if defined(EXCEPTION_TEST) && EXCEPTION_TEST && !defined(_WIN32)
    if (exceptionTestMode > 0)
        return 0;
#endif
#if defined(COD2X_REPORT_CONSENT_ENV)
    static int consent = -1;
    if (consent < 0) {
        const char *value = getenv(COD2X_REPORT_CONSENT_ENV);
        consent = value && !strcmp(value, "1");
    }
    return consent;
#else
    return 1;
#endif
}

/* A fatal error (Sys_Error). site: where the error was raised. CoD2x waits up to
   3 seconds for the report before the game goes. */
void Cod2x_ReportFatal(const char *message, const void *site)
{
    char stack[8192];
    if (!Cod2x_InLayer(site)) {
        Sys_CrashReceive(NULL, message);
        return;
    }
#if defined(DEBUG) && DEBUG && !(defined(ERROR_TEST) && ERROR_TEST)
    return;
#endif
    if (!Cod2x_ReportConsent())
        return;
    Cod2x_CallerStack(stack, sizeof(stack), 2);
    Cod2x_ReportPost(Cod2x_ErrorJson("fatal", message, stack), 5000, COD2X_FATAL_WAIT_MS, NULL);
}

/* An error CoD2x-layer code reports and the game goes on ("cod2x-update",
   "zpam-update"): the same message again only after a day, unless the earlier
   one was not delivered. */
void Cod2x_ReportError(const char *kind, const char *message)
{
#if defined(DEBUG) && DEBUG && !(defined(ERROR_TEST) && ERROR_TEST)
    return;
#endif
    typedef struct ReportHistory {
        char *message;
        unsigned long long sent;
        Cod2xDelivery *delivery;
        struct ReportHistory *next;
    } ReportHistory;
    static ReportHistory *reports;
    ReportHistory *record;
    Cod2xDelivery *delivery;
    unsigned long long now;
#if defined(_WIN32)
    now = GetTickCount64();
#else
    struct timespec ticks;
    clock_gettime(CLOCK_MONOTONIC, &ticks);
    now = (unsigned long long)ticks.tv_sec * 1000 + (unsigned long long)ticks.tv_nsec / 1000000;
#endif
    if (!Cod2x_ReportConsent())
        return;
    if (!message)
        message = "";
    for (record = reports; record && strcmp(record->message, message); record = record->next)
        ;
    if (record && __atomic_load_n(&record->delivery->delivered, __ATOMIC_ACQUIRE) &&
        now - record->sent < COD2X_ERROR_REPEAT_MS)
        return;
    delivery = calloc(1, sizeof(*delivery));
    if (!delivery)
        return;
    delivery->references = 1;
    if (!record) {
        record = calloc(1, sizeof(*record));
        if (!record || !(record->message = strdup(message))) {
            free(record);
            free(delivery);
            return;
        }
        record->next = reports;
        reports = record;
    }
    Cod2x_DeliveryRelease(record->delivery);
    record->delivery = delivery;
    record->sent = now;
    Cod2x_ReportPost(Cod2x_ErrorJson(kind, message, ""), 5000, 0, delivery);
}

/* ---- Crash reports left by the crash handler (cod2x-exceptions) ---- */
static int Cod2x_NameOrder(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* Sends the reports a crash left behind, the oldest first, at most ten a start. */
static void Cod2x_ResendPending(const char *directory, const char *prefix, int markResent)
{
    char **names = NULL;
    size_t count = 0, capacity = 0, i;
    int sent = 0;
    size_t prefixLength = strlen(prefix), suffixLength = strlen(COD2X_PENDING_SUFFIX);
    time_t now = time(NULL);
    struct dirent *entry;
    DIR *folder = opendir(directory);
    if (!folder)
        return;
    while ((entry = readdir(folder)) != NULL) {
        size_t length = strlen(entry->d_name);
        /* The native client stores the two Windows report kinds under separate prefixes. */
        if (!strcmp(prefix, "cod2x_") && strncmp(entry->d_name, "cod2x_crash.", 12) &&
            strncmp(entry->d_name, "cod2x_freeze.", 13))
            continue;
        if (length >= prefixLength + suffixLength && !strncmp(entry->d_name, prefix, prefixLength) &&
            !strcmp(entry->d_name + length - suffixLength, COD2X_PENDING_SUFFIX)) {
            if (count == capacity) {
                size_t next = capacity ? capacity * 2 : 64;
                char **grown = realloc(names, next * sizeof(*names));
                if (!grown)
                    goto list_failed;
                names = grown;
                capacity = next;
            }
            names[count] = strdup(entry->d_name);
            if (!names[count])
                goto list_failed;
            ++count;
        }
    }
    closedir(folder);
    qsort(names, (size_t)count, sizeof(names[0]), Cod2x_NameOrder);
    for (i = 0; i < count; ++i) {
        char path[1100];
        struct stat info;
        FILE *file;
        char *json;
        size_t extra = markResent ? strlen("\"resent\":true,") : 0;
        if (!names[i] || sent >= COD2X_RESEND_MAX_REPORTS) {
            free(names[i]);
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", directory, names[i]);
        if (stat(path, &info) != 0) {
            free(names[i]);
            continue;
        }
        if (now > info.st_mtime && now - info.st_mtime > COD2X_PENDING_MAX_AGE_DAYS * 86400) {
            remove(path);
            free(names[i]);
            continue;
        }
        json = info.st_size > 0 && info.st_size <= COD2X_PENDING_MAX_SIZE
                   ? (char *)malloc((size_t)info.st_size + extra + 1)
                   : NULL;
        if (!json && info.st_size > 0 && info.st_size <= COD2X_PENDING_MAX_SIZE) {
            /* Memory pressure is not evidence that the pending report is bad. */
            free(names[i]);
            continue;
        }
        file = json ? fopen(path, "rb") : NULL;
        if (!file || fread(json + extra, 1, (size_t)info.st_size, file) != (size_t)info.st_size ||
            json[extra] != '{') {
            if (file)
                fclose(file);
            free(json);
            remove(path);
            free(names[i]);
            continue;
        }
        fclose(file);
        json[extra + (size_t)info.st_size] = '\0';
        if (markResent) {
            json[0] = '{';
            memcpy(json + 1, "\"resent\":true,", extra);
        }
        Cod2x_Log("[EXCEPTION] Sending pending report %s", names[i]);
        {
            Cod2xPost post;
            memset(&post, 0, sizeof(post));
            post.json = json;
            post.exception = 1;
            post.timeout = COD2X_RESEND_WAIT_MS;
            snprintf(post.pending, sizeof(post.pending), "%s", path);
            Cod2x_ReportSend(&post);
        }
        free(json);
        free(names[i]);
        ++sent;
    }
    free(names);
    return;

list_failed:
    /* Do not send a subset in the wrong chronological order on allocation
       failure. All reports remain available for the next start. */
    closedir(folder);
    for (i = 0; i < count; ++i)
        free(names[i]);
    free(names);
}

#if defined(__APPLE__) && !defined(DEDICATED)
static void Cod2x_CleanupReports(const char *prefix)
{
    const char *directory = Sys_CrashDirectory();
    DIR *folder = opendir(directory);
    struct dirent *entry;
    char **names = NULL;
    size_t count = 0, prefixLength = strlen(prefix);
    int complete = 1;
    if (!folder)
        return;
    while ((entry = readdir(folder)) != NULL) {
        size_t length = strlen(entry->d_name);
        char path[1100];
        struct stat info;
        if (length < prefixLength + 4 || strncmp(entry->d_name, prefix, prefixLength) ||
            strcmp(entry->d_name + length - 4, ".log"))
            continue;
        snprintf(path, sizeof(path), "%s/%s", directory, entry->d_name);
        if (stat(path, &info) || !S_ISREG(info.st_mode))
            continue;
        char *name = strdup(entry->d_name);
        char **grown = name ? realloc(names, (count + 1) * sizeof(*grown)) : NULL;
        if (!grown) { free(name); complete = 0; break; }
        names = grown;
        names[count++] = name;
    }
    closedir(folder);
    if (count > 1)
        qsort(names, count, sizeof(*names), Cod2x_NameOrder);
    for (size_t i = 0; i < count; ++i) {
        if (complete && i + 20 < count) {
            char path[1100];
            snprintf(path, sizeof(path), "%s/%s", directory, names[i]);
            remove(path);
        }
        free(names[i]);
    }
    free(names);
}
#endif

#if defined(_WIN32)
static DWORD WINAPI Cod2x_ResendThread(LPVOID unused)
#else
static void *Cod2x_ResendThread(void *unused)
#endif
{
    (void)unused;
    /* Not while the game is still starting. */
    Cod2x_Sleep(10000);
    if (!Cod2x_ReportConsent()) {
#if defined(_WIN32)
        return 0;
#else
        return NULL;
#endif
    }
#if defined(_WIN32)
    {
        char exe[MAX_PATH] = "", prefix[MAX_PATH + 1];
        const char *name;
        GetModuleFileNameA(NULL, exe, sizeof(exe));
        name = strrchr(exe, '\\');
        snprintf(prefix, sizeof(prefix), "%s.", name ? name + 1 : exe);
        Cod2x_ResendPending(Sys_CrashDirectory(), prefix, 1);
    }
    return 0;
#else
#if defined(__APPLE__) && !defined(DEDICATED)
    Cod2x_ResendPending(Sys_CrashDirectory(), "cod2x_", 1);
#else
    Cod2x_ResendPending(Sys_CrashDirectory(), "cod2x_crash.", 0);
#endif
    return NULL;
#endif
}

#if defined(EXCEPTION_TEST) && EXCEPTION_TEST && !defined(_WIN32)
static void Cod2x_ExceptionAlternateStack(void *memory, size_t size)
{
    stack_t stack = {0};
    stack.ss_sp = memory;
    stack.ss_size = size;
    sigaltstack(&stack, NULL);
}

static void *Cod2x_ExceptionNullThread(void *unused)
{
    static char alternate[65536];
    (void)unused;
    Cod2x_ExceptionAlternateStack(alternate, sizeof(alternate));
    *(volatile int *)(uintptr_t)0 = 0xdead;
    return NULL;
}

static __attribute__((noinline)) void Cod2x_ExceptionRecurse(unsigned depth)
{
    volatile char frame[8192];
    frame[0] = (char)depth;
    frame[sizeof(frame) - 1] = (char)depth;
    Cod2x_ExceptionRecurse(depth + 1);
    (void)frame[0];
}

static void *Cod2x_ExceptionTestThread(void *unused)
{
    static char alternate[65536];
    (void)unused;
    Cod2x_ExceptionAlternateStack(alternate, sizeof(alternate));
    Cod2x_Sleep(3000);
    switch (exceptionTestMode) {
    case 1: *(volatile int *)(uintptr_t)0 = 0xdead; break;
    case 2: abort(); break;
    /* ARM integer division does not trap. Deliver the diagnostic signal explicitly. */
    case 3: raise(SIGFPE); break;
    case 4: raise(SIGILL); break;
    case 5: Cod2x_ExceptionRecurse(0); break;
    case 6: {
        pthread_t second;
        if (pthread_create(&second, NULL, Cod2x_ExceptionNullThread, NULL) == 0)
            pthread_join(second, NULL);
        break;
    }
    default: Cod2x_Log("[EXCEPTION_TEST] unknown mode %d", exceptionTestMode); break;
    }
    return NULL;
}

static int Cod2x_ExceptionTestStart(void)
{
    const char *mode = getenv("COD2X_EXCEPTION_TEST");
    char path[1100];
    exceptionTestMode = mode ? atoi(mode) : 0;
    snprintf(path, sizeof(path), "%s/cod2x_crash_test_init.log", Sys_CrashDirectory());
    FILE *marker = fopen(path, "wb");
    if (marker) {
        fprintf(marker, "exception_init ran; mode=%d\n", exceptionTestMode);
        fclose(marker);
    }
    if (exceptionTestMode <= 0)
        return 0;
    pthread_t worker;
    if (pthread_create(&worker, NULL, Cod2x_ExceptionTestThread, NULL) == 0)
        pthread_detach(worker);
    return 1;
}
#endif

void Cod2x_ReportInit(void)
{
    static int started;
#if !defined(_WIN32)
    pthread_t thread;
#endif
    if (started)
        return;
    started = 1;
#if defined(__APPLE__) && !defined(DEDICATED)
    {
        extern void Sys_CrashSetDirectory(const char *path);
        char home[1024];
        if (Cod2x_DvarText("fs_homepath", home, sizeof(home)) && home[0])
            Sys_CrashSetDirectory(home);
    }
#endif
#if defined(EXCEPTION_TEST) && EXCEPTION_TEST && !defined(_WIN32)
    if (Cod2x_ExceptionTestStart())
        return;
#endif
#if defined(__APPLE__) && !defined(DEDICATED)
    Cod2x_CleanupReports("cod2x_crash.");
    Cod2x_CleanupReports("cod2x_freeze.");
#elif defined(COD2_CODX_147) && COD2_CODX_147 && defined(__linux__)
    CrashTrim147(Sys_CrashDirectory(),".log");
    CrashTrim147(Sys_CrashDirectory(),".log" COD2X_PENDING_SUFFIX);
#endif
    /* Read now, not from a signal handler. */
    Cod2x_ReportConsent();
    curl_global_init(CURL_GLOBAL_DEFAULT);
#if defined(_WIN32)
    {
        HANDLE thread = CreateThread(NULL, 0, Cod2x_ResendThread, NULL, 0, NULL);
        if (thread)
            CloseHandle(thread);
    }
#else
    if (pthread_create(&thread, NULL, Cod2x_ResendThread, NULL) == 0)
        pthread_detach(thread);
#endif
}
#endif
