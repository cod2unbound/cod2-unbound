/* No rendering, game data, sockets or on-disk writes during a timed block. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdint.h>

void prepare_old(int cap);
void prepare_candidate(int cap);
void frame_old(void);
void frame_candidate(void);
#if defined(COD2_WIN_QPC_WAIT)
int candidate_failed(void);
#endif

static uint64_t thread_time(void)
{
    FILETIME start, end, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &start, &end, &kernel, &user))
        return 0;
    return (((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime)
         + (((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime);
}

static int measure(void)
{
    static const int caps[] = {60, 125, 250, 333};
    LARGE_INTEGER hz, times[1001];
    if (!QueryPerformanceFrequency(&hz) || hz.QuadPart <= 0)
        return 2;
    printf("A=v0.6.3 B=ENGINE_REVISION QPC_Hz=%lld\n", hz.QuadPart);
    FILE *csv = fopen("intervals.csv", "wb");
    if (!csv)
        return 2;
    fprintf(csv, "cap,block,wait,interval_qpc_ticks\n");
    for (unsigned k = 0; k < sizeof caps / sizeof caps[0]; ++k) {
        for (int block = 0; block < 4; ++block) {
            char variant = "ABBA"[block];
            void (*frame)(void) = variant == 'A' ? frame_old : frame_candidate;
            (variant == 'A' ? prepare_old : prepare_candidate)(caps[k]);
            for (int i = 0; i < 32; ++i)
                frame();
            uint64_t start = thread_time();
            for (int i = 0; i <= 1000; ++i) {
                if (i)
                    frame();
                if (!QueryPerformanceCounter(&times[i]))
                    return 2;
            }
            uint64_t end = thread_time();
#if defined(COD2_WIN_QPC_WAIT)
            if (variant == 'B' && candidate_failed()) {
                fprintf(stderr, "The performance counter or high resolution timer is unavailable.\n");
                return 2;
            }
#endif
            double elapsed = (double)(times[1000].QuadPart - times[0].QuadPart) / hz.QuadPart;
            if (end > start && elapsed > 0)
                printf("CAP %d %d %c thread_pct=%.3f\n", caps[k], block + 1, variant,
                       (end - start) / (100000.0 * elapsed));
            for (int i = 1; i <= 1000; ++i)
                fprintf(csv, "%d,%d,%c,%lld\n", caps[k], block + 1, variant,
                        times[i].QuadPart - times[i - 1].QuadPart);
            if (ferror(csv) || fflush(csv))
                return 2;
        }
    }
    return fclose(csv) ? 2 : 0;
}

int main(void)
{
    DWORD session;
    SYSTEM_POWER_STATUS power;
    if (GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &session) || !session ||
        session != WTSGetActiveConsoleSessionId() || GetSystemMetrics(SM_REMOTESESSION) ||
        !GetSystemPowerStatus(&power) || power.ACLineStatus != 1) {
        fprintf(stderr, "Use a physical Windows PC on AC power at the local console.\n");
        return 77;
    }
    if (timeBeginPeriod(1) != TIMERR_NOERROR)
        return 2;
    int result = measure();
    timeEndPeriod(1);
    return result;
}
