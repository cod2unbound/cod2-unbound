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

int main(void)
{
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
