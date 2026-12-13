/* Fetch runs on the page even when the game worker is waiting for the
 * mod's shutdown callbacks. Only the game runs script code. */
#include "PC/qcommon/cod2x_http.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

enum { MAX_REQUESTS = 16, MAX_RECEIVE = 3 * 1024 * 1024 };

typedef struct {
    Cod2xHttpDone done;
    void *context;
    int lengths[2]; /* headers and body, excluding the two terminators */
    _Atomic unsigned ready;
} Request;

static Request requests[MAX_REQUESTS];

extern int Web_HttpStart(_Atomic unsigned *ready, int *lengths, const char *url,
                         const char *method, const void *body, size_t length,
                         const char *headers, int timeout, size_t limit, int matchService);
extern void Web_HttpCancel(_Atomic unsigned *ready);
extern int Web_HttpTake(_Atomic unsigned *ready, char *bytes);

int Cod2x_HttpValidUrl(const char *url)
{
    if (!url)
        return 0;
    int prefix = !strncasecmp(url, "https://", 8) ? 8 : !strncasecmp(url, "http://", 7) ? 7 : 0;
    if (!prefix || !url[prefix])
        return 0;
    for (const unsigned char *p = (const unsigned char *)url + prefix; *p; ++p)
        if (*p <= ' ' || *p > '~' || strchr("\"\x60<>\\", *p))
            return 0;
    return 1;
}

int Cod2x_HttpStart(const Cod2xHttpRequest *r, Cod2xHttpDone done, void *context)
{
    size_t limit = r->matchService ? MAX_RECEIVE : r->maxReceive;
    if (!done || !limit || limit > MAX_RECEIVE || !Cod2x_HttpValidUrl(r->url))
        return 0;
    for (int i = 0; i < MAX_REQUESTS; ++i) {
        Request *job = &requests[i];
        if (job->done)
            continue;
        atomic_store(&job->ready, 0);
        if (!Web_HttpStart(&job->ready, job->lengths, r->url, r->method, r->body,
                           r->bodyLength, r->headers, r->timeoutMs, limit, r->matchService))
            return 0;
        job->done = done;
        job->context = context;
        return 1;
    }
    return 0;
}

void Cod2x_HttpCancelFor(Cod2xHttpDone done)
{
    if (!done)
        return;
    for (int i = 0; i < MAX_REQUESTS; ++i)
        if (requests[i].done == done && !atomic_load(&requests[i].ready))
            Web_HttpCancel(&requests[i].ready);
}

void Cod2x_HttpFrameFor(Cod2xHttpDone done)
{
    if (!done)
        return;
    /* Detach finished requests in completion order before any callback can
     * launch another request or trigger nested shutdown. */
    Request *batch[MAX_REQUESTS];
    int count = 0;
    for (int i = 0; i < MAX_REQUESTS; ++i) {
        Request *job = &requests[i];
        if (job->done != done || !atomic_load(&job->ready))
            continue;
        int j = count++;
        while (j && (int)(job->ready - batch[j - 1]->ready) < 0) {
            batch[j] = batch[j - 1];
            --j;
        }
        batch[j] = job;
        job->done = NULL;
    }
    if (!count)
        return;

    Cod2xHttpResponse replies[MAX_REQUESTS] = {0};
    void *contexts[MAX_REQUESTS];
    for (int i = 0; i < count; ++i) {
        Request *job = batch[i];
        Cod2xHttpResponse *r = &replies[i];
        contexts[i] = job->context;
        r->headers = malloc(job->lengths[0] + job->lengths[1] + 2);
        int status = Web_HttpTake(&job->ready, r->headers);
        if (status > 0 && r->headers) {
            r->body = r->headers + job->lengths[0] + 1;
            r->length = job->lengths[1];
            r->status = status;
        } else {
            strcpy(r->error, !r->headers ? "Out of memory" :
                   status == -1 ? "Timeout" : status == -2 ? "Response too large" :
                   status == -3 ? "Cancelled" : "Failed to connect");
        }
    }
    for (int i = 0; i < count; ++i) {
        done(contexts[i], &replies[i]);
        free(replies[i].headers);
    }
}

void Cod2x_Sleep(int msec)
{
    usleep((unsigned)msec * 1000);
}

static uint64_t ClockMilliseconds(clockid_t clock)
{
    struct timespec now;
    clock_gettime(clock, &now);
    return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

uint64_t Cod2x_Milliseconds64(void)
{
    return ClockMilliseconds(CLOCK_MONOTONIC);
}

long long Cod2x_UtcMsec(void)
{
    return ClockMilliseconds(CLOCK_REALTIME);
}

void Cod2x_Iso8601(long long msec, char *out, size_t size)
{
    time_t seconds = msec / 1000;
    struct tm utc;
    gmtime_r(&seconds, &utc);
    snprintf(out, size, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
             utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour,
             utc.tm_min, utc.tm_sec, (int)(msec % 1000));
}
