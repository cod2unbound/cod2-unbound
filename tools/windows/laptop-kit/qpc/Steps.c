/* Run the three extracted loops without opening a game, window or socket. */
#define WIN32_LEAN_AND_MEAN
#define SDL_MAIN_HANDLED
#include <windows.h>
#include <mmsystem.h>
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>

void prepare_old(int), prepare_fixed(int), prepare_candidate(int);
int frame_old(void), frame_fixed(void), frame_candidate(void);
int fixed_failed(void), candidate_failed(void);

static int pumpFailed;
static unsigned markers;

/* Same pump cadence and queue bound as IN_Frame in unix/linux_input.c.
 * Do not interpret or record any input. The marker checks each warmup. */
void pump_events(void)
{
    static int pumped;
    static Uint32 last;
    Uint32 now = SDL_GetTicks();
    if (!pumped || last != now) {
        SDL_PumpEvents();
        last = now;
        pumped = 1;
    }
    for (int i = 0; i < 256; ++i) {
        SDL_Event event;
        int n = SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT);
        if (n < 0)
            pumpFailed = 1;
        if (n <= 0)
            break;
        if (event.type == SDL_USEREVENT)
            ++markers;
    }
}

static uint64_t thread_time(void)
{
    FILETIME start, end, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &start, &end, &kernel, &user))
        return 0;
    return (((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime)
         + (((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime);
}

static volatile LONG stopWorker, running;

static DWORD WINAPI worker(LPVOID unused)
{
    (void)unused;
    uint32_t value = 1;
    InterlockedExchange(&running, 1);
    while (!InterlockedCompareExchange(&stopWorker, 0, 0)) {
        for (int j = 0; j < 65536; ++j)
            value = value * 1664525u + 1013904223u;
    }
    return value;
}

static const char *power_source(void)
{
    SYSTEM_POWER_STATUS p;
    if (GetSystemPowerStatus(&p)) {
        if (p.ACLineStatus == 1) return "AC";
        if (p.ACLineStatus == 0) return "battery";
    }
    return "unknown";
}

static int blocks(FILE *csv, int load, LONGLONG hz)
{
    static const int caps[] = {60, 125, 250, 333};
    static void (*const prepare[])(int) = {prepare_old, prepare_fixed, prepare_candidate};
    static int (*const frame[])(void) = {frame_old, frame_fixed, frame_candidate};
    for (int k = 0; k < 4; ++k) {
        for (int b = 0; b < 6; ++b) {
            char variant = "ACDDCA"[b];
            int which = variant == 'A' ? 0 : variant == 'C' ? 1 : 2;
            prepare[which](caps[k]);
            SDL_Event event = {0};
            event.type = SDL_USEREVENT;
            unsigned before = markers;
            if (SDL_PushEvent(&event) != 1)
                return 2;
            for (int i = 0; i < 32; ++i)
                frame[which]();
            if (markers != before + 1)
                return 2;
            LARGE_INTEGER times[1001];
            int steps[1000];
            const char *power = power_source();
            uint64_t start = thread_time();
            if (!QueryPerformanceCounter(&times[0]))
                return 2;
            for (int i = 0; i < 1000; ++i) {
                steps[i] = frame[which]();
                if (!QueryPerformanceCounter(&times[i + 1]))
                    return 2;
            }
            uint64_t end = thread_time();
            if (pumpFailed || (which == 1 && fixed_failed()) || (which == 2 && candidate_failed()) ||
                end <= start || times[1000].QuadPart <= times[0].QuadPart)
                return 2;
            double seconds = (double)(times[1000].QuadPart - times[0].QuadPart) / hz;
            printf("CAP %d %d %d %c thread_pct=%.3f power=%s/%s\n", load, caps[k], b + 1, variant,
                   (end - start) / (100000.0 * seconds), power, power_source());
            for (int i = 0; i < 1000; ++i)
                fprintf(csv, "%d,%d,%d,%c,%lld,%d\n", load, caps[k], b + 1, variant,
                        times[i + 1].QuadPart - times[i].QuadPart, steps[i]);
            if (ferror(csv) || fflush(csv))
                return 2;
        }
    }
    return 0;
}

static int measure(FILE *csv)
{
    LARGE_INTEGER hz;
    if (!QueryPerformanceFrequency(&hz) || hz.QuadPart <= 0)
        return 2;
    printf("A=v0.6.3 C=FIXED_REVISION+ticks D=ENGINE_REVISION+phase QPC_Hz=%lld\n", hz.QuadPart);
    fprintf(csv, "load,cap,block,wait,interval_qpc_ticks,step_ms\n");
    if (blocks(csv, 0, hz.QuadPart))
        return 2;
    HANDLE busy = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    if (!busy)
        return 2;
    while (!InterlockedCompareExchange(&running, 0, 0))
        Sleep(1);
    int result = blocks(csv, 1, hz.QuadPart);
    InterlockedExchange(&stopWorker, 1);
    if (WaitForSingleObject(busy, 5000) != WAIT_OBJECT_0)
        result = 2;
    CloseHandle(busy);
    return result;
}

int main(void)
{
    DWORD session;
    if (GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &session) || !session ||
        session != WTSGetActiveConsoleSessionId() || GetSystemMetrics(SM_REMOTESESSION)) {
        fprintf(stderr, "Run on the local Windows console.\n");
        return 77;
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
        return 2;
    int result = 2;
    if (timeBeginPeriod(1) == TIMERR_NOERROR) {
        FILE *csv = fopen("intervals.csv", "wb");
        if (csv) {
            result = measure(csv);
            if (fclose(csv)) result = 2;
        }
        timeEndPeriod(1);
    }
    SDL_Quit();
    if (result)
        fprintf(stderr, "Could not measure the event queue, timer, thread time or intervals.\n");
    return result;
}
