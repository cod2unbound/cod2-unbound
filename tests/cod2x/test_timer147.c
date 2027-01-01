#include <assert.h>
#include <stdio.h>
#include <string.h>
#define WINAPI
#define NTAPI
#define TRUE 1
#define FALSE 0
typedef unsigned int ULONG, DWORD;
typedef int LONG, BOOL;
typedef unsigned char BOOLEAN;
typedef void *HANDLE, *HMODULE;
static int enabled, period = 1, changes, failNext, powerCalls;
static float value;
static ULONG held;
static int timeBeginPeriod(int n) { assert(n == 1 && !period); period = 1; return 0; }
static int timeEndPeriod(int n) { assert(n == 1 && period); period = 0; return 0; }
static int Dvar_GetBool(const char *n) { assert(!strcmp(n, "com_timerResolution")); return enabled; }
float Dvar_GetFloat(const char *n) { assert(!strcmp(n, "com_timerResolutionValue")); return value; }
void Com_Printf(const char *f, ...) { (void)f; }
static LONG query(ULONG *slow, ULONG *fast, ULONG *actual)
{
    *slow = 156250; *fast = 5000; *actual = held ? held + 1 : 10000;
    return 0;
}
static LONG set(ULONG interval, BOOLEAN on, ULONG *actual)
{
    ++changes;
    assert(on ? !held : held == interval);
    if (on && failNext) { failNext = 0; return 1; }
    *actual = held;
    held = on ? interval : 0;
    return 0;
}
static HANDLE GetCurrentProcess(void) { return &enabled; }
static BOOL power(HANDLE who, int kind, void *data, DWORD size)
{
    assert(who == &enabled && kind == 4 && size == 12);
    ULONG policy[3];
    memcpy(policy, data, size);
    assert(policy[0] == 1 && policy[1] == (powerCalls ? 1 : 5) && !policy[2]);
    return powerCalls++;
}
static HMODULE GetModuleHandleA(const char *name) { (void)name; return &changes; }
static void *GetProcAddress(HMODULE module, const char *name)
{
    assert(module == &changes);
    if (!strcmp(name, "NtQueryTimerResolution")) return query;
    if (!strcmp(name, "NtSetTimerResolution")) return set;
    assert(!strcmp(name, "SetProcessInformation"));
    return power;
}
#include "win32/win_cod2x_timer147.inc"

#include "win32/win_cod2x_cores147.h"
static void TestCores(void)
{
    uint64_t top = UINT64_C(1)<<63, mask[4];
    ProcessorCore147 cores[] = {{3,2},{12,2},{16,0},{top,0}};
    Win_Cod2xMasks(cores,4,top|31,mask);
    assert(mask[0] == (top|31) && mask[1] == 15 && mask[2] == (top|21) && mask[3] == 5);
    Win_Cod2xMasks(cores,4,15,mask);
    assert(!mask[1] && mask[2] == 5 && !mask[3]);
    Win_Cod2xMasks(cores,4,21,mask);
    assert(mask[1] == 5 && !mask[2] && !mask[3]);
    Win_Cod2xMasks(cores,4,3,mask);
    assert(mask[0] == 3 && !mask[1] && !mask[2] && !mask[3]);
    Win_Cod2xMasks(cores,4,19,mask);
    assert(mask[0] == 19 && !mask[1] && mask[2] == 17 && !mask[3]);
    Win_Cod2xMasks(cores,2,31,mask);
    assert(mask[0] == 31 && !mask[1] && !mask[2] && !mask[3]);
    assert(Win_Cod2xElapsedUs(UINT64_C(500000000000123),10000000) == UINT64_C(50000000000012));
    assert(!Win_Cod2xElapsedUs(1,0));
    assert(Win_Cod2xBehind(100,101) && !Win_Cod2xBehind(1,UINT32_MAX));
    assert(!Win_Cod2xBehind(UINT32_MAX,0));
}

int main(void)
{
    TestCores();
    float requested, actual;
    enabled = 1; value = .5f;
    Win_Cod2xTimerInit();
    assert(powerCalls == 2 && held == 5000 && period);
    Win_Cod2xTimerFrame();
    assert(changes == 1);
    value = .54f; Win_Cod2xTimerFrame();
    assert(Win_Cod2xTimerRead(&requested, &actual) && requested == .54f && actual == .5401f);
    value = 16; Win_Cod2xTimerFrame();
    assert(held == 156250 && !period);
    enabled = 0; Win_Cod2xTimerFrame();
    assert(!held && period);
    enabled = 1; failNext = 1; Win_Cod2xTimerFrame();
    assert(!held && period);
    value = 2; Win_Cod2xTimerFrame();
    assert(held == 20000 && !period);
    assert(Win_Cod2xTimerApply(0) && period && !held);
    puts("Windows timer changes, bounds, fallback and shutdown passed");
    return 0;
}
