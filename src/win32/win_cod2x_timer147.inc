/* Windows reports timer intervals in 100 ns units. The engine already owns
   a 1 ms multimedia request between Sys_Init and shutdown. Temporarily drop
   that request only when the user explicitly asks for a coarser clock. */
typedef LONG (NTAPI *TimerQuery)(ULONG *, ULONG *, ULONG *);
typedef LONG (NTAPI *TimerSet)(ULONG, BOOLEAN, ULONG *);
typedef BOOL (WINAPI *TimerPower)(HANDLE, int, void *, DWORD);
static TimerQuery queryInterval;
static TimerSet setInterval;
static ULONG heldInterval;
static int suspendedPeriod, lastEnabled = -1;
static float lastValue;

extern float Dvar_GetFloat(const char *name);
extern void Com_Printf(const char *, ...);

static int Win_Cod2xPeriod(int suspend)
{
    if (suspend == suspendedPeriod)
        return 1;
    if ((suspend ? timeEndPeriod(1) : timeBeginPeriod(1)) != 0)
        return 0;
    suspendedPeriod = suspend;
    return 1;
}

int Win_Cod2xTimerRead(float *requested, float *actual)
{
    ULONG slow, fast, current;
    if (!queryInterval || queryInterval(&slow, &fast, &current) != 0)
        return 0;
    *requested = heldInterval / 10000.0f;
    *actual = current / 10000.0f;
    return 1;
}

static int Win_Cod2xTimerApply(ULONG desired)
{
    ULONG current;
    if (desired != heldInterval) {
        if (heldInterval && setInterval(heldInterval, FALSE, &current) != 0)
            return 0;
        heldInterval = 0;
        if (!Win_Cod2xPeriod(desired > 10000))
            return 0;
        if (desired && setInterval(desired, TRUE, &current) != 0) {
            Win_Cod2xPeriod(0);
            return 0;
        }
        heldInterval = desired;
    }
    return Win_Cod2xPeriod(desired > 10000);
}

static void Win_Cod2xTimerFrame(void)
{
    ULONG slow, fast, current, desired = 0;
    int enabled = Dvar_GetBool("com_timerResolution");
    float value = Dvar_GetFloat("com_timerResolutionValue");
    if (lastEnabled == enabled && lastValue == value)
        return;
    lastEnabled = enabled;
    lastValue = value;
    if (!queryInterval || !setInterval || queryInterval(&slow, &fast, &current) != 0) {
        Com_Printf("Windows timer resolution is unavailable.\n");
        return;
    }
    if (enabled) {
        if (!(value >= .5f)) value = .5f;
        if (value > 16) value = 16;
        desired = (ULONG)(value * 10000 + .5f);
        if (desired < fast) desired = fast;
        if (desired > slow) desired = slow;
    }
    if (!Win_Cod2xTimerApply(desired)) {
        Com_Printf("Windows could not change the timer resolution.\n");
        return;
    }
    float requested, actual;
    if (Win_Cod2xTimerRead(&requested, &actual))
        Com_Printf("Timer request %.4f ms, current resolution %.4f ms.\n", requested, actual);
}

static void Win_Cod2xTimerInit(void)
{
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    queryInterval = nt ? (TimerQuery)(void *)GetProcAddress(nt, "NtQueryTimerResolution") : NULL;
    setInterval = nt ? (TimerSet)(void *)GetProcAddress(nt, "NtSetTimerResolution") : NULL;
    TimerPower power = kernel ? (TimerPower)(void *)GetProcAddress(kernel, "SetProcessInformation") : NULL;
    if (power) {
        /* ProcessPowerThrottling. Older systems only accept execution speed. */
        struct { ULONG version, control, state; } policy = {1, 1 | 4, 0};
        if (!power(GetCurrentProcess(), 4, &policy, sizeof(policy))) {
            policy.control = 1;
            power(GetCurrentProcess(), 4, &policy, sizeof(policy));
        }
    }
    lastEnabled = -1;
    Win_Cod2xTimerFrame();
}
