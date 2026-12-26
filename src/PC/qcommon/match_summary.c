#include "cod2_platform.h"
#if COD2_RECONCILED && !defined(DEDICATED)
#include "match_summary.h"
#include "frame_activity.h"
#include "common_types.h"
#if defined(COD2_CODX) && COD2_CODX
#include "cod2x.h"
#endif
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#if defined(_WIN32)
#define gmtime_r(timer, result) (gmtime_s((result), (timer)) ? NULL : (result))
#endif
#if COD2_WINDOWS_NATIVE
#include "win32/win_files.h"
#endif
#include "cod2_host.h"
#if defined(__APPLE__)
#include <mach/mach.h>
#endif

extern const dvar_t *fs_homepath;
extern const dvar_t *com_maxfps;
extern const clientConnection_t *clc;
extern const dvar_t *Dvar_RegisterBool_mac(const char *name, int value, int flags);
extern void Dvar_AddFlags(const dvar_t *dvar, int flags);
extern const char *CL_GetConfigString(int index);
extern char *Info_ValueForKey(const char *info, const char *key);
extern char *NET_AdrToString(netadr_t address);

static FrameActivity frameActivity;
static const char *const activityNames[FRAME_ACTIVITY_COUNT] = {
    "programUpload", "textureUpload", "textureCreate", "targetCreate",
    "resolve", "screenCopy", "present", "videoRestart", "draw"
};
enum { MATCH_HITCH_LIMIT = 8, MATCH_HITCH_BYTES = 704, MATCH_SAMPLE_FRAMES = 32 };
typedef struct {
    uint64_t at, frame;
    int msec;
    FrameActivity renderer;
    int window;        /* MatchSummary_Window when the frame ended; -1 not known */
    unsigned memoryMB; /* MatchSummary_MemoryMB then; 0 not known */
#if COD2_MAC_D3D9
    double gpuMS;      /* MatchSummary_GpuMS for the frame; -1 not known */
#endif
} MatchHitch;

enum { MATCH_HISTOGRAM_LIMIT = 10000, MATCH_RECORD_LIMIT = 200, MATCH_LINE_LIMIT = 8192 };
static int matchEnabled;
static struct {
    int active;
    uint64_t started, frames, underCap, capFrames, pingSum, pingSamples, packets, lost, snapshots;
    uint64_t histogram[MATCH_HISTOGRAM_LIMIT + 1];
    int frameMax, cap, pingMax;
    uint64_t hitchCount;
    MatchHitch hitches[MATCH_HITCH_LIMIT];
    /* Taken every MATCH_SAMPLE_FRAMES frames: how often the window was not on screen
     * or did not have the keyboard, and what the game held in memory. A match whose
     * frames were never shown, or whose memory grew, can then be told from the record. */
    uint64_t windowSamples, windowHidden, windowInactive;
    unsigned memoryStartMB, memoryPeakMB;
    FrameActivity renderer;
    char map[64], mode[32], address[256], serverInfo[8192], systemInfo[8192];
} match;

static uint64_t MatchSummary_Milliseconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}

/* Bit 0: the game's window is on screen; bit 1: it has the keyboard. -1 where the
 * platform does not say. */
static int MatchSummary_Window(void)
{
#if defined(__APPLE__)
    extern int MacDisplay_WindowState(void);
    return MacDisplay_WindowState();
#elif COD2_HOSTED
#include "match_summary/01.inc"
#else
    return -1;
#endif
}

/* What the game holds in memory, in megabytes, as Activity Monitor counts it (the
 * physical footprint). 0 where the platform does not say. */
static unsigned MatchSummary_MemoryMB(void)
{
#if defined(__APPLE__)
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &count) != KERN_SUCCESS)
        return 0;
    return (unsigned)(info.phys_footprint >> 20);
#else
    return 0;
#endif
}

#if COD2_MAC_D3D9
/* How long the graphics card worked during the preceding frame, in milliseconds: the work
 * that finished since the last call. -1 when none did, which is not the same as no work. */
static double MatchSummary_GpuMS(void)
{
    extern double MacD3D9_TakeGpuMS(void);
    return MacD3D9_TakeGpuMS();
}
#endif

void MatchSummary_Init(void)
{
    /* Startup +set is consumed before client initialization. Freeze the local
       privacy choice so neither a server nor an imported cfg can enable it. */
    const dvar_t *privacy = Dvar_RegisterBool_mac("cl_matchSummaries", 1, 0x1000);
    matchEnabled = privacy->current.enabled;
    Dvar_AddFlags(privacy, 0x40);
    memset(&match, 0, sizeof(match));
    memset(&frameActivity, 0, sizeof(frameActivity));
#if !COD2_HOSTED
    cod2_frame_activity = matchEnabled ? &frameActivity : NULL;
#endif
}

static void MatchSummary_Begin(void)
{
    memset(&match, 0, sizeof(match));
    match.active = 1;
    match.started = MatchSummary_Milliseconds();
    match.cap = com_maxfps->current.integer;
#if defined(COD2_CODX) && COD2_CODX
    match.cap = Cod2x_FrameFPS(match.cap);
#endif
    snprintf(match.serverInfo, sizeof(match.serverInfo), "%s", CL_GetConfigString(0));
    snprintf(match.systemInfo, sizeof(match.systemInfo), "%s", CL_GetConfigString(1));
    snprintf(match.map, sizeof(match.map), "%s", Info_ValueForKey(match.serverInfo, "mapname"));
    snprintf(match.mode, sizeof(match.mode), "%s", Info_ValueForKey(match.serverInfo, "g_gametype"));
    snprintf(match.address, sizeof(match.address), "%s", NET_AdrToString(clc->serverAddress));
    match.memoryStartMB = match.memoryPeakMB = MatchSummary_MemoryMB();
}

void MatchSummary_Frame(int rawMsec, int frameBudgetMsec, int capFPS)
{
    /* rawMsec measures the preceding engine frame. Consume its renderer work
     * here, before Cbuf_Execute/rendering begins the next frame. Reset even
     * outside a match so loading and demo work cannot leak into live samples. */
    FrameActivity activity;
    for (int i = 0; i < FRAME_ACTIVITY_COUNT; ++i) {
        activity.count[i] = __atomic_exchange_n(&frameActivity.count[i], 0, __ATOMIC_RELAXED);
        activity.usec[i] = __atomic_exchange_n(&frameActivity.usec[i], 0, __ATOMIC_RELAXED);
    }
#if COD2_MAC_D3D9
    double gpuMS = MatchSummary_GpuMS();
#endif
    if (!match.active || clc->state != CA_ACTIVE || clc->demoplaying || rawMsec < 0)
        return;
    ++match.frames;
    for (int i = 0; i < FRAME_ACTIVITY_COUNT; ++i) {
        match.renderer.count[i] += activity.count[i];
        match.renderer.usec[i] += activity.usec[i];
    }
    if (match.frames % MATCH_SAMPLE_FRAMES == 1) {
        int window = MatchSummary_Window();
        unsigned memoryMB = MatchSummary_MemoryMB();
        if (window >= 0) {
            ++match.windowSamples;
            if (!(window & 1))
                ++match.windowHidden;
            if (!(window & 2))
                ++match.windowInactive;
        }
        if (memoryMB > match.memoryPeakMB)
            match.memoryPeakMB = memoryMB;
    }
    if (rawMsec > 100) {
        uint64_t at = MatchSummary_Milliseconds() - match.started;
        int window = MatchSummary_Window();
        unsigned memoryMB = MatchSummary_MemoryMB();
        /* Every hitch goes to the existing engine log, except in a browser, which slows a hidden page down on
         * purpose. Keep the first eight in the bounded match record too, with an explicit omitted count. */
#if !COD2_HOSTED
        fprintf(stderr, "CoD2 slow frame: matchMS=%llu frame=%llu msec=%d",
                (unsigned long long)at, (unsigned long long)match.frames, rawMsec);
        for (int i = 0; i < FRAME_ACTIVITY_COUNT; ++i) {
            if (activity.count[i])
                fprintf(stderr, " %s=%u/%.3fms", activityNames[i], activity.count[i], activity.usec[i] / 1000.0);
        }
        if (window >= 0)
            fprintf(stderr, " window=%s%s", window & 1 ? "shown" : "hidden", window & 2 ? "" : ",inactive");
        if (memoryMB)
            fprintf(stderr, " memoryMB=%u", memoryMB);
#if COD2_MAC_D3D9
        if (gpuMS >= 0)
            fprintf(stderr, " gpu=%.1fms", gpuMS);
        else
            fputs(" gpu=unknown", stderr);
#endif
        fputc('\n', stderr);
#endif
        if (memoryMB > match.memoryPeakMB)
            match.memoryPeakMB = memoryMB;
        if (match.hitchCount < MATCH_HITCH_LIMIT)
            match.hitches[match.hitchCount] = (MatchHitch){at, match.frames, rawMsec, activity, window, memoryMB};
#if COD2_MAC_D3D9
        if (match.hitchCount < MATCH_HITCH_LIMIT)
            match.hitches[match.hitchCount].gpuMS = gpuMS;
#endif
        ++match.hitchCount;
    }
    ++match.histogram[rawMsec < MATCH_HISTOGRAM_LIMIT ? rawMsec : MATCH_HISTOGRAM_LIMIT];
    if (rawMsec > match.frameMax)
        match.frameMax = rawMsec;
    match.cap = capFPS;
    if (capFPS > 0) {
        ++match.capFrames;
        if (rawMsec <= frameBudgetMsec)
            ++match.underCap;
    }
}

void MatchSummary_Snapshot(int ping, int pingMeasured, int intermission)
{
    if (!matchEnabled || clc->demoplaying)
        return;
    if (!match.active) {
        if (intermission)
            return;
        MatchSummary_Begin();
    }
    ++match.snapshots;
    if (pingMeasured && ping >= 0) {
        match.pingSum += (unsigned)ping;
        ++match.pingSamples;
        if (ping > match.pingMax)
            match.pingMax = ping;
    }
    if (intermission)
        MatchSummary_Finish("intermission");
}

void MatchSummary_Packet(int dropped)
{
    if (!match.active || clc->demoplaying)
        return;
    ++match.packets;
    if (dropped > 0)
        match.lost += (unsigned)dropped;
}

static int MatchSummary_Quantile(uint64_t rank)
{
    uint64_t count = 0;
    int i;
    for (i = 0; i < MATCH_HISTOGRAM_LIMIT; ++i) {
        count += match.histogram[i];
        if (count >= rank)
            return i;
    }
    /* Overflow quantiles use the observed maximum: a finite upper bound. */
    return match.frameMax;
}

static void MatchSummary_String(FILE *file, const char *value)
{
    const unsigned char *p;
    fputc('"', file);
    for (p = (const unsigned char *)value; *p; ++p) {
        if (*p == '"' || *p == '\\')
            fprintf(file, "\\%c", *p);
        else if (*p < 32 || *p >= 127)
            fprintf(file, "\\u%04x", *p);
        else
            fputc(*p, file);
    }
    fputc('"', file);
}

static void MatchSummary_Renderer(FILE *file, const FrameActivity *activity)
{
    int count = 0;
    fputc('{', file);
    for (int i = 0; i < FRAME_ACTIVITY_COUNT; ++i) {
        if (!activity->count[i])
            continue;
        if (count++) fputc(',', file);
        fprintf(file, "\"%s\":[%u,%.3f]", activityNames[i], activity->count[i], activity->usec[i] / 1000.0);
    }
    fputc('}', file);
}

static void MatchSummary_Record(FILE *file, const char *reason)
{
    long recordStart = ftell(file);
    static const char *hints[] = { "g_competitive", "sv_maxfps", "g_maxfps", "sv_pure", "gamename", "shortversion", "protocol", "mod", "fs_game", "zpam_version" };
    struct timespec now;
    struct tm utc;
    char stamp[32];
    uint64_t elapsed = MatchSummary_Milliseconds() - match.started;
    int i, count = 0;
    clock_gettime(CLOCK_REALTIME, &now);
    gmtime_r(&now.tv_sec, &utc);
    strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ", &utc);
    fprintf(file, "{\"schemaVersion\":1,\"endedAt\":\"%s\",\"endReason\":", stamp);
    MatchSummary_String(file, reason);
    fputs(",\"map\":", file); MatchSummary_String(file, match.map);
    fputs(",\"mode\":", file); MatchSummary_String(file, match.mode);
    fprintf(file, ",\"durationSeconds\":%.3f,\"serverAddress\":", (double)elapsed / 1000.0);
    MatchSummary_String(file, match.address);
    fputs(",\"ruleHints\":{", file);
    for (i = 0; i < (int)(sizeof(hints) / sizeof(hints[0])); ++i) {
        char hint[64];
        const char *value = Info_ValueForKey(match.serverInfo, hints[i]);
        if (!*value)
            value = Info_ValueForKey(match.systemInfo, hints[i]);
        if (!*value)
            continue;
        snprintf(hint, sizeof(hint), "%s", value);
        if (count++) fputc(',', file);
        MatchSummary_String(file, hints[i]); fputc(':', file); MatchSummary_String(file, hint);
    }
    fprintf(file, "},\"frameCount\":%llu,\"frameTimeP50MS\":", (unsigned long long)match.frames);
    if (match.frames) {
        fprintf(file, "%d,\"frameTimeP99MS\":%d,\"frameTimeMaxMS\":%d",
                MatchSummary_Quantile(match.frames / 2 + match.frames % 2),
                MatchSummary_Quantile(match.frames - match.frames / 100), match.frameMax);
    } else {
        fputs("null,\"frameTimeP99MS\":null,\"frameTimeMaxMS\":null", file);
    }
    fprintf(file, ",\"frameTimeHistogramLimitMS\":%d,\"framesUnderCap\":", MATCH_HISTOGRAM_LIMIT);
    if (match.capFrames) fprintf(file, "%llu", (unsigned long long)match.underCap);
    else fputs("null", file);
    fprintf(file, ",\"capSampleFrames\":%llu,\"capFPS\":%d,\"pingAverageMS\":", (unsigned long long)match.capFrames, match.cap);
    if (match.pingSamples) {
        fprintf(file, "%.3f,\"pingMaximumMS\":%d", (double)match.pingSum / (double)match.pingSamples, match.pingMax);
    } else {
        fputs("null,\"pingMaximumMS\":null", file);
    }
    fprintf(file, ",\"pingSamples\":%llu,\"packetsReceived\":%llu,\"packetsLost\":%llu,\"packetLossPercent\":",
            (unsigned long long)match.pingSamples, (unsigned long long)match.packets, (unsigned long long)match.lost);
    if (match.packets) fprintf(file, "%.3f", 100.0 * (double)match.lost / (double)(match.packets + match.lost));
    else fputs("null", file);
    fprintf(file, ",\"packetLossSource\":\"netchan sequence gaps\",\"snapshotsReceived\":%llu", (unsigned long long)match.snapshots);
    fputs(",\"rendererActivity\":", file);
    MatchSummary_Renderer(file, &match.renderer);
    if (match.windowSamples)
        fprintf(file, ",\"windowSamples\":%llu,\"windowHiddenSamples\":%llu,\"windowInactiveSamples\":%llu",
                (unsigned long long)match.windowSamples, (unsigned long long)match.windowHidden,
                (unsigned long long)match.windowInactive);
    if (match.memoryStartMB) {
        unsigned endMB = MatchSummary_MemoryMB();
        if (endMB > match.memoryPeakMB)
            match.memoryPeakMB = endMB;
        fprintf(file, ",\"memoryStartMB\":%u,\"memoryEndMB\":%u,\"memoryPeakMB\":%u", match.memoryStartMB, endMB,
                match.memoryPeakMB);
    }
    /* Leave room for escaped server metadata in the existing 8192-byte record
     * limit. A hitch is at most MATCH_HITCH_BYTES even at maximum counter widths. */
    long used = ftell(file) - recordStart;
    unsigned kept = used >= 0 && used < MATCH_LINE_LIMIT - 256 ?
        (unsigned)(MATCH_LINE_LIMIT - 256 - used) / MATCH_HITCH_BYTES : 0;
    if (kept > MATCH_HITCH_LIMIT) kept = MATCH_HITCH_LIMIT;
    if (kept > match.hitchCount) kept = (unsigned)match.hitchCount;
    fprintf(file, ",\"hitchCount\":%llu,\"hitchesOmitted\":%llu,\"hitches\":[",
            (unsigned long long)match.hitchCount,
            (unsigned long long)(match.hitchCount - kept));
    for (unsigned i = 0; i < kept; ++i) {
        const MatchHitch *hitch = &match.hitches[i];
        if (i) fputc(',', file);
        fprintf(file, "{\"atMS\":%llu,\"frame\":%llu,\"msec\":%d,\"renderer\":",
                (unsigned long long)hitch->at, (unsigned long long)hitch->frame, hitch->msec);
        MatchSummary_Renderer(file, &hitch->renderer);
        if (hitch->window >= 0)
            fprintf(file, ",\"windowShown\":%s,\"windowActive\":%s", hitch->window & 1 ? "true" : "false",
                    hitch->window & 2 ? "true" : "false");
        if (hitch->memoryMB)
            fprintf(file, ",\"memoryMB\":%u", hitch->memoryMB);
#if COD2_MAC_D3D9
        if (hitch->gpuMS >= 0)
            fprintf(file, ",\"gpuMS\":%.1f", hitch->gpuMS);
        else
            fputs(",\"gpuMS\":null", file);
#endif
        fputc('}', file);
    }
    fputs("]}\n", file);
}

/* Callers hold the history lock until the replacement is published. */
static int MatchSummary_CopyHistory(FILE *input, FILE *output, const char *reason)
{
    char (*lines)[MATCH_LINE_LIMIT] = malloc(MATCH_RECORD_LIMIT * MATCH_LINE_LIMIT);
    unsigned count = 0, i, keep;
    if (!lines) return 0;
    if (input) {
        while (fgets(lines[count % MATCH_RECORD_LIMIT], MATCH_LINE_LIMIT, input)) {
            size_t length = strlen(lines[count % MATCH_RECORD_LIMIT]);
            if (length && lines[count % MATCH_RECORD_LIMIT][length - 1] == '\n')
                ++count;
            else {
                int c;
                while ((c = fgetc(input)) != EOF && c != '\n') {}
            }
        }
        if (ferror(input)) {
            free(lines);
            return 0;
        }
    }
    keep = count < MATCH_RECORD_LIMIT - 1 ? count : MATCH_RECORD_LIMIT - 1;
    for (i = count - keep; i < count; ++i)
        fputs(lines[i % MATCH_RECORD_LIMIT], output);
    MatchSummary_Record(output, reason);
    free(lines);
    return !ferror(output);
}

#if COD2_WINDOWS_NATIVE || COD2_HOSTED
void MatchSummary_Finish(const char *reason)
{
    if (!matchEnabled || !match.active) return;
    match.active = 0;
#if COD2_HOSTED
    Host_RewriteMatchHistory(fs_homepath->current.string, MatchSummary_CopyHistory, reason);
#else
    Win_RewriteMatchHistory(MatchSummary_CopyHistory, reason);
#endif
}
#else
void MatchSummary_Finish(const char *reason)
{
    char temporary[96];
    FILE *input, *output;
    struct stat status;
    int homeFD, mainFD, statsFD, lockFD, fd, complete;
    if (!matchEnabled || !match.active)
        return;
    match.active = 0;
    homeFD = open(fs_homepath->current.string, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (homeFD < 0) return;
    mkdirat(homeFD, "main", 0700);
    mainFD = openat(homeFD, "main", O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    close(homeFD);
    if (mainFD < 0) return;
    mkdirat(mainFD, "stats", 0700);
    statsFD = openat(mainFD, "stats", O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    close(mainFD);
    if (statsFD < 0) return;
    /* This inode stays in place when the history is atomically replaced. Hold
       its lock from the initial read through retention and publication. */
    lockFD = openat(statsFD, ".matches.lock", O_RDWR | O_CREAT | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (lockFD < 0) {
        close(statsFD);
        return;
    }
    if (fstat(lockFD, &status) || !S_ISREG(status.st_mode) ||
        fchmod(lockFD, 0600) || flock(lockFD, LOCK_EX)) {
        close(lockFD); close(statsFD); return;
    }
    fd = openat(statsFD, "matches.jsonl", O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0 && errno != ENOENT) {
        close(lockFD); close(statsFD); return;
    }
    if (fd >= 0 && (fstat(fd, &status) || !S_ISREG(status.st_mode))) {
        close(fd); close(lockFD); close(statsFD); return;
    }
    input = fd < 0 ? NULL : fdopen(fd, "r");
    if (fd >= 0 && !input) {
        close(fd); close(lockFD); close(statsFD); return;
    }
    snprintf(temporary, sizeof(temporary), ".matches-%ld-%llu.tmp", (long)getpid(), (unsigned long long)MatchSummary_Milliseconds());
    fd = openat(statsFD, temporary, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    output = fd < 0 ? NULL : fdopen(fd, "w");
    if (output) {
        complete = MatchSummary_CopyHistory(input, output, reason);
        if (fclose(output)) complete = 0;
        if (complete) renameat(statsFD, temporary, statsFD, "matches.jsonl");
    } else if (fd >= 0) {
        close(fd);
    }
    if (fd >= 0) unlinkat(statsFD, temporary, 0);
    if (input) fclose(input);
    close(lockFD);
    close(statsFD);
}
#endif
#endif
