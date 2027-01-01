/* Windows implementation of the native platform interface in platform/macos_system.h. */
#include "cod2_platform.h"
#if COD2_WINDOWS_NATIVE
#include "platform/macos_system.h"
#include "win_paths.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

void Win_SleepMs(unsigned int milliseconds)
{
    Sleep(milliseconds);
}

uint64_t MacSystem_Nanoseconds(void)
{
    static LARGE_INTEGER frequency;
    LARGE_INTEGER now;
    if (!frequency.QuadPart)
        QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    return (uint64_t)((double)now.QuadPart * 1e9 / (double)frequency.QuadPart);
}

void MacSystem_ObserveFrame(int engineTime)
{
    (void)engineTime;
}

#if defined(COD2_WIN_QPC_WAIT) && !defined(DEDICATED)
#include "win_frame_wait.h"
#include <stdlib.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

/* Only the main thread uses this timer. A failed clock or timer returns
 * the rest of the run to the original event loop, including Sleep(0). */
static HANDLE frameTimer;
static uint64_t frameFrequency;
static int frameTimerFailed;
static winFrameClock_t frameClock;

static void Win_CloseFrameTimer(void)
{
    if (frameTimer)
        CloseHandle(frameTimer);
    frameTimer = NULL;
}

static int Win_FrameTimerFailure(void)
{
    Win_CloseFrameTimer();
    frameTimerFailed = 1;
    return -1;
}

int Win_FrameWait(int cap, int budget, int rawMsec)
{
    LARGE_INTEGER counter;
    if (cap <= 0 || frameTimerFailed) {
        frameClock = (winFrameClock_t){0};
        return -1;
    }
    if (!frameTimer) {
        if (!QueryPerformanceFrequency(&counter) || counter.QuadPart < 10000 ||
            counter.QuadPart > 10000000000LL)
            return Win_FrameTimerFailure();
        frameFrequency = (uint64_t)counter.QuadPart;
        frameTimer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                            TIMER_MODIFY_STATE | SYNCHRONIZE);
        if (!frameTimer || atexit(Win_CloseFrameTimer))
            return Win_FrameTimerFailure();
    }
    if (!QueryPerformanceCounter(&counter) || counter.QuadPart < 0)
        return Win_FrameTimerFailure();
    uint64_t now = (uint64_t)counter.QuadPart, ticks;
    switch (WinFrame_Plan(&frameClock, frameFrequency, now, cap, budget, rawMsec, &ticks)) {
    case WIN_FRAME_READY:
        return 1;
    case WIN_FRAME_ORIGINAL:
        return -1;
    case WIN_FRAME_POLL:
        YieldProcessor();
        return 0;
    case WIN_FRAME_SLEEP: {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(ticks * 10000000 / frameFrequency);
        if (!SetWaitableTimer(frameTimer, &due, 0, NULL, NULL, FALSE) ||
            WaitForSingleObject(frameTimer, 50) != WAIT_OBJECT_0 ||
            !QueryPerformanceCounter(&counter) || counter.QuadPart < 0)
            return Win_FrameTimerFailure();
        if ((uint64_t)counter.QuadPart < now) {
            frameClock = (winFrameClock_t){0};
            return -1;
        }
        WinFrame_Observe(&frameClock, frameFrequency, now + ticks, (uint64_t)counter.QuadPart);
        return 0;
    }
    }
    return -1;
}
#endif

char *MacSystem_HomePath(void)
{
    return (char *)WIN_USER_ROOT;
}

uint64_t MacSystem_MemoryBytes(void)
{
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    return GlobalMemoryStatusEx(&status) ? status.ullTotalPhys : 0;
}

float MacSystem_CPUFrequencyGHz(void)
{
    HKEY key;
    DWORD mhz = 0, size = sizeof(mhz);
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                      0, KEY_READ, &key) == ERROR_SUCCESS) {
        RegQueryValueExA(key, "~MHz", NULL, NULL, (LPBYTE)&mhz, &size);
        RegCloseKey(key);
    }
    return (float)mhz / 1000.0f;
}

static DWORD Win_PageProtection(int prot)
{
    if (prot & 2)
        return PAGE_READWRITE;
    return prot & 1 ? PAGE_READONLY : PAGE_NOACCESS;
}

void *Win_MapPages(size_t length, int prot)
{
    void *base = VirtualAlloc(NULL, length, MEM_COMMIT | MEM_RESERVE, Win_PageProtection(prot));
    return base ? base : (void *)-1;
}

int Win_UnmapPages(void *address)
{
    return VirtualFree(address, 0, MEM_RELEASE) ? 0 : -1;
}

int Win_ProtectPages(void *address, size_t length, int prot)
{
    DWORD old;
    return VirtualProtect(address, length, Win_PageProtection(prot), &old) ? 0 : -1;
}

/* Mac power and splash calls in shared code. Windows has no equivalent to make. */
int UpdateSystemActivity(int activity)
{
    (void)activity;
    return 0;
}

void CMacGameEngine_DrawSplashScreen(const char *fileName)
{
    (void)fileName;
}

#if !defined(__x86_64__) && !defined(DEDICATED)
void *__ZTIl = 0;
#endif

#if !defined(DEDICATED) && !(defined(COD2_CODX) && COD2_CODX)
/* SDL's relative mouse mode already reads raw input on Windows. CoD2x's raw
   input modes are in win_rawmouse.c. */
void MacRawMouse_Init(void) {}
void MacRawMouse_Shutdown(void) {}
void MacRawMouse_SetActive(int active) { (void)active; }
int MacRawMouse_Available(void) { return 0; }
int MacRawMouse_Read(int *dx, int *dy) { (void)dx; (void)dy; return 0; }
#endif

void Sys_OpenURL(const char *url, int activate)
{
    (void)activate;
    ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
}

/* An http or https address, checked by the caller. 1 when Windows took it. */
int Sys_OpenWebPage(const char *address)
{
    return (INT_PTR)ShellExecuteA(NULL, "open", address, NULL, NULL, SW_SHOWNORMAL) > 32;
}

uintptr_t MacSystem_ImageOffset(const void *address)
{
    return (uintptr_t)address - (uintptr_t)GetModuleHandleA(NULL);
}

int MacSystem_CaptureStack(void **frames, int count, int skip)
{
    void *stack[62];
    int captured;
    if (count <= 0)
        return 0;
    if (count > 62 - skip - 1)
        count = 62 - skip - 1;
    captured = CaptureStackBackTrace((DWORD)(skip + 1), (DWORD)count, stack, NULL);
    memcpy(frames, stack, (size_t)captured * sizeof(*frames));
    return captured;
}

#if defined(COD2_CODX) && COD2_CODX
/* com_autoaffinity, CoD2x src/mss32/affinity.cpp. */
int Sys_Cod2xProcessorCount(void)
{
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return (int)info.dwNumberOfProcessors;
}

int Sys_Cod2xSetAffinity(unsigned long long mask, unsigned long *error)
{
    if (SetProcessAffinityMask(GetCurrentProcess(), (DWORD_PTR)mask))
        return 1;
    *error = GetLastError();
    return 0;
}
#endif
#endif
