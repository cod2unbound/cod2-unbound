#include "common_types.h"
#include "imports.h"
#if COD2_APPLE_SDK && COD2_WINDOWS_NATIVE
#include "PC/universal/windows_number.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif
#if COD2_SYSTEM_SDK
DWORD timeGetTime(void);
#else
__declspec(dllimport) DWORD __stdcall timeGetTime(void);
#endif
#ifdef __cplusplus
}
#endif

#if COD2_APPLE_SDK
static uint32_t sys_timeBase;
static pthread_once_t clockOnce = PTHREAD_ONCE_INIT;
static void Sys_InitClock(void)
{
    sys_timeBase = (uint32_t)timeGetTime();
}
#else
extern int sys_timeBase;
static qboolean initialized;
#endif

int Sys_Milliseconds(void)
{
#if COD2_APPLE_SDK
    pthread_once(&clockOnce, Sys_InitClock);
    return (int)((uint32_t)timeGetTime() - sys_timeBase);
#else
    if (!initialized) {
        sys_timeBase = timeGetTime();
        initialized = 1;
    }
    return timeGetTime() - sys_timeBase;
#endif
}

int Sys_MillisecondsRaw(void)
{
#if COD2_APPLE_SDK
    return (int)(uint32_t)timeGetTime();
#else
    return timeGetTime();
#endif
}

#if COD2_APPLE_SDK && !defined(DEDICATED)
#include "platform/macos_system.h"
#include "platform/frame_wait.h"
void Sys_WaitUntilMilliseconds(unsigned int target)
{
    uint64_t now = MacSystem_Nanoseconds();
    uint32_t tick = sys_timeBase + target;
#if COD2_WINDOWS_NATIVE
    /* The multimedia clock and performance counter have unrelated epochs.
     * Only whole ticks before the last are guaranteed to remain. */
    int32_t left = (int32_t)(tick - (uint32_t)timeGetTime());
    static uint32_t lastTarget;
    static uint64_t deadline;
    deadline = FrameWait_TickDeadline(now, left, tick == lastTarget ? deadline : 0);
    lastTarget = tick;
    if (deadline <= now) {
        extern void Win_SleepMs(unsigned int milliseconds);
        Win_SleepMs(0);
        return;
    }
#else
    uint64_t deadline = FrameWait_Deadline(now, tick);
#endif
    if (deadline > now)
        Sys_WaitForFrame(deadline);
}
#endif

#if COD2_RECONCILED
#include <math.h>
#endif
void Sys_SnapVector(float *v)
{
#if COD2_APPLE_SDK && COD2_WINDOWS_NATIVE
    /* Retail at 0x467f80 uses FISTP and then FILD, so zero has a positive sign. */
    for (int axis = 0; axis < 3; ++axis)
        v[axis] = (float)Q_WindowsScaleDoubleToInt(v[axis], 1);
#elif COD2_RECONCILED
    /* Windows 0x467f80 (fistp) and Linux (rint) round to nearest; Mac 0xaed28 truncates.
     * Follow Windows so movement and prediction match what most players run. */
    v[0] = (float)rint(v[0]);
    v[1] = (float)rint(v[1]);
    v[2] = (float)rint(v[2]);
#else
    v[0] = (float)(int)v[0];
    v[1] = (float)(int)v[1];
    v[2] = (float)(int)v[2];
#endif
}
