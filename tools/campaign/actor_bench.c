#include "actor.h"
#include <inttypes.h>
#include <string.h>
#ifndef _WIN32
#include <sys/resource.h>
#endif
#include <time.h>

static int Step(SpHost *host)
{
    return ActorTick(host->context);
}

/* Deliberate upper-bound workload. Instantiate every actor record once,
   including spawners, at its own position. No wave timing is inferred. */
int ActorBenchmark(Nav *g, unsigned ticks, FILE *log)
{
    SpSquad squad;
    SpHost *h = g->world->host;
    if (!ActorInit(&squad, g, h->count, 1, log))
        return 2;
    for (unsigned i = 1; i < h->count; i++) {
        const char *cls = SpRead(g->world->records+i, "classname");
        if (!cls || strncmp(cls, "actor_", 6))
            continue;
        int team = !strncmp(cls, "actor_axis_", 11) ? NAV_AXIS :
                   !strncmp(cls, "actor_ally_", 11) ? NAV_ALLY : 0;
        SpSoldier *a = ActorAdd(&squad, h->entities[i].pose.id, team, 0);
        if (!a)
            return 2;
        a->fireAt = i%6;
    }
    if (!squad.count || !ticks)
        return 2;
    h->context = &squad;
    double sum = 0, worst = 0;
    for (unsigned i = 0; i < ticks; i++) {
        struct timespec start, end;
        if (clock_gettime(CLOCK_MONOTONIC, &start) ||
            !SpAdvance(h, SP_TICK_MS, Step, NULL, NULL) ||
            clock_gettime(CLOCK_MONOTONIC, &end))
            return 2;
        double ms = 1000.*(end.tv_sec-start.tv_sec)+(end.tv_nsec-start.tv_nsec)/1e6;
        sum += ms;
        if (ms > worst)
            worst = ms;
    }
    h->context = NULL;
    long peak = 0;
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage))
        return 2;
    peak = usage.ru_maxrss;
#ifdef __linux__
    peak *= 1024;
#endif
#endif
    printf("{\"actors\":%u,\"ticks\":%u,\"decisions\":%u,\"shots\":%u,\"moves\":%u,"
           "\"deaths\":%u,\"digest\":\"%016" PRIx64 "\",\"mean_ms\":%.4f,\"max_ms\":%.4f,"
           "\"peak_rss_bytes\":%ld}\n", squad.count, ticks, squad.decisions, squad.shots,
           squad.moves, squad.deaths, squad.digest, sum/ticks, worst, peak);
    return 0;
}
