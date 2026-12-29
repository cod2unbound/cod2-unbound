/* Only the engine waits are real. Times are integer microseconds. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define COD2_X64 1
#define COD2_LINUX_D3D9 1
#define COD2_WIN32_D3D9 1
#define COD2_WINDOWS_NATIVE 0
#define COD2_RECONCILED 1
#define COD2_SYSTEM_SDK 1
#define R_LOG(...) ((void)0)

typedef int qboolean;
typedef unsigned char byte;
typedef struct {
    int gpuSync, gpuSyncDelay, flushGpuQueryIssued, deviceLost;
    void *flushGpuQuery;
} DxGlobals;
static int now, drawDone, fence;
static DxGlobals dx = { .gpuSync = 3, .flushGpuQuery = &fence };
static DxGlobals *dx_g = &dx;

static uint32_t rdtsc_lo(void) { return (uint32_t)now * 2400u; }
static void WinSleep(int ms) { now += ms * 1000; }

int Win_D3D9_GpuFencePending(void *query)
{
    assert(query == &fence);
    return now < fence;
}

int Win_D3D9_IssueGpuFence(void *query)
{
    assert(query == &fence && now >= fence);
    fence = drawDone;
    return 1;
}

#include "waits.h"

int main(int argc, char **argv)
{
    assert(argc == 2);
    int limit = atoi(argv[1]);
    assert(limit == 1 || limit == 2);
    int ready[600];
    for (int i = 0; i < 600; ++i) {
        int sample = now;
        RB_AdaptiveGpuSyncWait();
        now += 2000; /* CPU commands after the input sample */
        int start = i && ready[i - 1] > now ? ready[i - 1] : now;
        drawDone = start + 13000;
        end_draw();
        assert(dx.flushGpuQueryIssued && fence == drawDone);
        ready[i] = (drawDone > now ? drawDone : now) + 1000; /* gamma and blit */
        printf("%d %d %d\n", sample, now, ready[i]);
        /* Model the latency signal at GPU completion. DXVK calls
         * SyncFrameLatency after submitting Present, before returning. */
        if (i >= limit && now < ready[i - limit])
            now = ready[i - limit];
    }
}
