/* Fetch runs on the page even when the game worker is waiting for the
 * mod's shutdown callbacks. Only the game runs script code. */
#include "PC/qcommon/cod2x_http.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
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
                         const char *headers, int timeout, size_t limit);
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
    if (!done || !r->maxReceive || r->maxReceive > MAX_RECEIVE || !Cod2x_HttpValidUrl(r->url))
        return 0;
    for (int i = 0; i < MAX_REQUESTS; ++i) {
        Request *job = &requests[i];
        if (job->done)
            continue;
        atomic_store(&job->ready, 0);
        if (!Web_HttpStart(&job->ready, job->lengths, r->url, r->method, r->body,
                           r->bodyLength, r->headers, r->timeoutMs, r->maxReceive))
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
