#include "win_cod2x_cores147.h"
extern int Dvar_GetInt(const char *);
extern void Dvar_SetIntByName(const char *, int);

/* Read the documented processor-core records through the optional API so
   the fallback on a system without group support stays usable. */
typedef struct {
    DWORD relation, size;
    BYTE flags, efficiency, reserved[20];
    WORD groups;
    struct { DWORD_PTR mask; WORD group, reserved[3]; } processors[1];
} CpuRecord147;
typedef BOOL (WINAPI *CpuQuery147)(int, void *, DWORD *);
typedef BOOL (WINAPI *CpuGroups147)(HANDLE, USHORT *, USHORT *);
static struct {
    DWORD_PTR original;
    DWORD priority;
    uint64_t mask[4];
    int lastMask, lastPriority;
    HANDLE timer;
    LARGE_INTEGER start, speed;
    DWORD epoch;
    volatile LONG mode, lastTick;
} cpu147;

static void Win_Cod2xProcessors(void)
{
    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    CpuGroups147 groups = (CpuGroups147)(void *)GetProcAddress(kernel,"GetProcessGroupAffinity");
    CpuQuery147 query = (CpuQuery147)(void *)GetProcAddress(kernel,"GetLogicalProcessorInformationEx");
    DWORD_PTR available = 0;
    USHORT count = 1, group = 0;
    if (!GetProcessAffinityMask(GetCurrentProcess(),&cpu147.original,&available) ||
        (groups && (!groups(GetCurrentProcess(),&count,&group) || count != 1)))
        return;
    cpu147.mask[0] = available;
    DWORD bytes = 0;
    if (!query || query(0,NULL,&bytes) || !bytes || bytes > 1048576)
        return;
    BYTE *data = malloc(bytes);
    if (!data) return;
    ProcessorCore147 core[512];
    int used = 0;
    if (query(0,data,&bytes)) {
        for (DWORD pos = 0; pos+sizeof(CpuRecord147) <= bytes && used < 512;) {
            CpuRecord147 record;
            memcpy(&record,data+pos,sizeof(record));
            if (record.size < sizeof(record) || record.size > bytes-pos)
                break;
            if (!record.relation && record.groups == 1 && record.processors[0].group == group) {
                core[used].threads = record.processors[0].mask;
                core[used++].performance = record.efficiency;
            }
            pos += record.size;
        }
        Win_Cod2xMasks(core,used,available,cpu147.mask);
    }
    free(data);
}

static long long Win_Cod2xNowUs(void)
{
    LARGE_INTEGER t;
    if (!cpu147.speed.QuadPart || !QueryPerformanceCounter(&t))
        return -1;
    return (long long)Win_Cod2xElapsedUs((uint64_t)(t.QuadPart-cpu147.start.QuadPart),cpu147.speed.QuadPart);
}

/* Both clocks use the same epoch. Reading the clock also works on the
   sound and networking threads, without consulting the dvar table. */
unsigned int Win_Cod2xClock(unsigned int coarse)
{
    LONG mode = InterlockedCompareExchange(&cpu147.mode,0,0);
    if (!mode && !cpu147.lastTick)
        return coarse;
    long long now = mode ? Win_Cod2xNowUs() : -1;
    DWORD tick = now < 0 ? coarse : cpu147.epoch+(DWORD)(now/1000);
    /* Keep time monotonic across mode changes, including the 49-day wrap. */
    for (;;) {
        LONG last = InterlockedCompareExchange(&cpu147.lastTick,0,0);
        if (Win_Cod2xBehind(tick,(DWORD)last))
            return (DWORD)last;
        if (InterlockedCompareExchange(&cpu147.lastTick,(LONG)tick,last) == last)
            return tick;
    }
}

int Win_Cod2xWaitTick(void)
{
    LONG mode = cpu147.mode;
    if (!mode)
        return 0;
    long long now = Win_Cod2xNowUs(), deadline = now-now%1000+1000;
    if (now < 0) return 0;
    if (mode == 2 && cpu147.timer && deadline-now > 250) {
        LARGE_INTEGER due;
        due.QuadPart = -10*(deadline-now-150);
        if (SetWaitableTimer(cpu147.timer,&due,0,NULL,NULL,FALSE))
            WaitForSingleObject(cpu147.timer,2);
    }
    for (int tries = 0; tries < 100000; ++tries) {
        now = Win_Cod2xNowUs();
        if (now < 0) return 0;
        if (now >= deadline) return 1;
        YieldProcessor();
    }
    return 0;
}

static void Win_Cod2xCpuFrame(void)
{
    int mode = Dvar_GetInt("com_affinity"), priority = Dvar_GetInt("com_priority");
    if ((unsigned)mode > 3 || !cpu147.mask[mode]) mode = 0;
    if (cpu147.lastMask != mode) {
        cpu147.lastMask = mode;
        if (cpu147.mask[mode] && !SetProcessAffinityMask(GetCurrentProcess(),(DWORD_PTR)cpu147.mask[mode]))
            Com_Printf("Could not change processor selection (%lu).\n",GetLastError());
    }
    if (cpu147.lastPriority != priority) {
        cpu147.lastPriority = priority;
        DWORD wanted = priority == 2 ? HIGH_PRIORITY_CLASS : priority == 1 ? ABOVE_NORMAL_PRIORITY_CLASS : cpu147.priority;
        if (wanted && !SetPriorityClass(GetCurrentProcess(),wanted))
            Com_Printf("Could not change process priority (%lu).\n",GetLastError());
    }
    int sleep = Dvar_GetInt("com_frameSleepType");
    if (!cpu147.speed.QuadPart || (unsigned)sleep > 2)
        sleep = 0;
    if (cpu147.mode != sleep)
        InterlockedExchange(&cpu147.mode,sleep);
}

static void Win_Cod2xCpuInit(void)
{
    cpu147.priority = GetPriorityClass(GetCurrentProcess());
    cpu147.lastMask = cpu147.lastPriority = -1;
    Win_Cod2xProcessors();
    if (!QueryPerformanceFrequency(&cpu147.speed) || !QueryPerformanceCounter(&cpu147.start))
        cpu147.speed.QuadPart = 0;
    cpu147.epoch = timeGetTime();
    /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION was added after the base SDK. */
    cpu147.timer = CreateWaitableTimerExW(NULL,NULL,2,TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (!cpu147.timer)
        cpu147.timer = CreateWaitableTimerW(NULL,FALSE,NULL);
    if (Dvar_GetInt("com_affinity") && (!*previousVersion || Win_Cod2xCompareVersions(previousVersion,"1.4.6.8") <= 0))
        Dvar_SetIntByName("com_affinity",0);
    Win_Cod2xCpuFrame();
}

static void Win_Cod2xCpuStop(void)
{
    InterlockedExchange(&cpu147.mode,0);
    if (cpu147.timer) CloseHandle(cpu147.timer);
    if (cpu147.priority) SetPriorityClass(GetCurrentProcess(),cpu147.priority);
    if (cpu147.original) SetProcessAffinityMask(GetCurrentProcess(),cpu147.original);
    cpu147.timer = NULL;
    cpu147.priority = cpu147.original = 0;
}

long long Win_Cod2xSampleTime(void)
{
    return Win_Cod2xNowUs();
}

unsigned Win_Cod2xAvailableModes(void)
{
    unsigned result = 1;
    for (unsigned i = 1; i < 4; ++i)
        if (cpu147.mask[i]) result |= 1u<<i;
    return result;
}
