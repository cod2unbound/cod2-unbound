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

#if COD2_APPLE_SDK
#include "platform/macos_system.h"
void Sys_WaitUntilMilliseconds(unsigned int target)
{
    uint64_t now = MacSystem_Nanoseconds();
#if COD2_LINUX_CLIENT
    /* timeGetTime rounds at the half millisecond. Aim for the first
     * instant it reports the target, including across 32-bit wrap. */
    const uint64_t offset = 500000;
#else
    const uint64_t offset = 0;
#endif
    uint64_t whole = (now + offset) / 1000000;
    int32_t remaining = (int32_t)(sys_timeBase + target - (uint32_t)whole);
    if (remaining <= 0)
        return;
    uint64_t deadline = (whole + remaining) * 1000000 - offset;
#if COD2_LINUX_CLIENT
    extern void LinuxSystem_WaitForFrame(uint64_t deadline);
    LinuxSystem_WaitForFrame(deadline);
#else
    /* Continue pumping input and packets at least every half millisecond. */
    if (deadline > now + 500000)
        deadline = now + 500000;
    MacSystem_WaitUntil(deadline);
#endif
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
