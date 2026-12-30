#if defined(__APPLE__) && defined(COD2_X64)
#include "macos_system.h"
#include "frame_wait.h"
#if !defined(COD2_ENGINE_ONLY)
#include "macos_home_adopt.h"
#endif

#include <dlfcn.h>
#include <execinfo.h>
#include <limits.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/sysctl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <IOKit/IOKitLib.h>

static pthread_once_t clockOnce = PTHREAD_ONCE_INIT;
static mach_timebase_info_data_t timebase;
static pthread_once_t homeOnce = PTHREAD_ONCE_INIT;
static char homePath[PATH_MAX];
static void (*observeFrame)(int);
static void (*observeWait)(uint64_t, uint64_t, uint64_t);
static pthread_once_t observerOnce = PTHREAD_ONCE_INIT;

static void MacSystem_InitObserver(void)
{
    /* No observer lookup or per-frame clocks unless explicitly requested. */
    if (getenv("COD2_FRAME_CSV")) {
        observeFrame = dlsym(RTLD_DEFAULT, "MacFrameProbe_Frame");
        observeWait = dlsym(RTLD_DEFAULT, "MacFrameProbe_Wait");
    }
}

void MacSystem_ObserveFrame(int engineTime)
{
    pthread_once(&observerOnce, MacSystem_InitObserver);
    if (observeFrame)
        observeFrame(engineTime);
}

static void MacSystem_InitClock(void)
{
    mach_timebase_info(&timebase);
}

uint64_t MacSystem_Nanoseconds(void)
{
    pthread_once(&clockOnce, MacSystem_InitClock);
    return (uint64_t)((__uint128_t)mach_absolute_time() * timebase.numer / timebase.denom);
}

void Sys_WaitForFrame(uint64_t deadline)
{
    static _Thread_local frameWait_t state;
    pthread_once(&observerOnce, MacSystem_InitObserver);
    uint64_t now = MacSystem_Nanoseconds();
    if (deadline <= now)
        return;
    /* Late event polls can overestimate the cost of the much shorter
     * final sleep. Limit the busy tail to 50 us on the Mach clock. */
    if (state.margin > 50000)
        state.margin = 50000;
    frameSlice_t slice = FrameWait_Plan(&state, now, deadline);
    if (observeWait)
        observeWait(now, slice.end, 0);
    uint64_t end = now;
    if (slice.wake > now) {
        int result = mach_wait_until((uint64_t)((__uint128_t)slice.wake * timebase.denom / timebase.numer));
        end = MacSystem_Nanoseconds();
        if (!result)
            FrameWait_Observe(&state, slice.wake, end);
    }
    while (end < slice.end)
        end = MacSystem_Nanoseconds();
    if (observeWait)
        observeWait(now, slice.end, end);
}

static void MacSystem_InitHome(void)
{
    const char *home = getenv("HOME");
    int length;
    if (!home || !home[0]) {
        struct passwd *user = getpwuid(getuid());
        if (user)
            home = user->pw_dir;
    }
    if (!home || !home[0])
        return;
#if !defined(COD2_ENGINE_ONLY)
    MacHome_AdoptOldName(home);
#endif
    length = snprintf(homePath, sizeof(homePath), "%s/Library/Application Support/CoD2 Unbound", home);
    if (length < 0 || length >= (int)sizeof(homePath))
        homePath[0] = '\0';
}

char *MacSystem_HomePath(void)
{
    pthread_once(&homeOnce, MacSystem_InitHome);
    return homePath[0] ? homePath : NULL;
}

static int sessionFile = -1;
static char sessionPath[PATH_MAX];

int MacSystem_BeginSession(void)
{
    char *home = MacSystem_HomePath();
    if (!home || snprintf(sessionPath, sizeof(sessionPath), "%s/.running", home) >= sizeof(sessionPath)) return -1;
    /* The engine may be launched directly before its writable home exists. */
    for (char *p = sessionPath + 1; *p; ++p) {
        if (*p != '/') continue;
        *p = 0;
        int result = mkdir(sessionPath, 0700);
        *p = '/';
        if (result && errno != EEXIST) return -1;
    }
    sessionFile = open(sessionPath, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (sessionFile < 0) return -1;
    if (flock(sessionFile, LOCK_EX | LOCK_NB)) {
        int busy = errno == EWOULDBLOCK;
        close(sessionFile); sessionFile = -1;
        return busy ? -2 : -1;
    }
    struct stat status;
    if (fstat(sessionFile, &status)) { close(sessionFile); sessionFile = -1; return -1; }
    return status.st_size != 0;
}

int MacSystem_MarkSession(void)
{
    if (sessionFile < 0) return 0;
    pid_t pid = getpid();
    return ftruncate(sessionFile, 0) == 0 && pwrite(sessionFile, &pid, sizeof(pid), 0) == sizeof(pid) && fsync(sessionFile) == 0;
}

void MacSystem_EndSession(void)
{
    if (sessionFile < 0) return;
    unlink(sessionPath);
    close(sessionFile);
    sessionFile = -1;
}

uint64_t MacSystem_MemoryBytes(void)
{
    uint64_t bytes = 0;
    size_t size = sizeof(bytes);
    sysctlbyname("hw.memsize", &bytes, &size, NULL, 0);
    return bytes;
}

float MacSystem_CPUFrequencyGHz(void)
{
    uint64_t hz = 0;
    size_t size = sizeof(hz);
    if (sysctlbyname("hw.cpufrequency_max", &hz, &size, NULL, 0) == 0 && hz)
        return (float)((double)hz / 1e9);

    /* Apple Silicon exposes cluster frequencies in kHz/voltage pairs. */
    io_registry_entry_t entry = IORegistryEntryFromPath(kIOMainPortDefault, "IODeviceTree:/arm-io/pmgr-child");
    if (!entry)
        entry = IORegistryEntryFromPath(kIOMainPortDefault, "IODeviceTree:/arm-io/pmgr");
    if (entry) {
        const CFStringRef keys[] = { CFSTR("voltage-states1-sram"), CFSTR("voltage-states5-sram") };
        for (int key = 0; key < 2; ++key) {
            CFTypeRef data = IORegistryEntryCreateCFProperty(entry, keys[key], NULL, 0);
            if (data && CFGetTypeID(data) == CFDataGetTypeID()) {
                const UInt8 *bytes = CFDataGetBytePtr(data);
                for (CFIndex i = 0; i + 8 <= CFDataGetLength(data); i += 8) {
                    uint32_t khz;
                    memcpy(&khz, bytes + i, sizeof(khz));
                    uint64_t frequency = (uint64_t)khz * 1000;
                    if (frequency > hz)
                        hz = frequency;
                }
            }
            if (data)
                CFRelease(data);
        }
        IOObjectRelease(entry);
    }
    return (float)((double)hz / 1e9);
}

uintptr_t MacSystem_ImageOffset(const void *address)
{
    Dl_info info;
    if (address && dladdr(address, &info) && info.dli_fbase)
        return (uintptr_t)address - (uintptr_t)info.dli_fbase;
    return (uintptr_t)address;
}

int MacSystem_CaptureStack(void **frames, int count, int skip)
{
    void *stack[64];
    int captured, available;
    if (count <= 0)
        return 0;
    memset(frames, 0, (size_t)count * sizeof(*frames));
    captured = backtrace(stack, 64);
    skip++; /* This helper's frame. */
    available = captured - skip;
    if (available <= 0)
        return 0;
    if (available > count)
        available = count;
    memcpy(frames, stack + skip, (size_t)available * sizeof(*frames));
    return available;
}
#endif

#if defined(__APPLE__) && defined(COD2_X64)
#include "macos_text.h"
/* The engine stores ANSI bytes, including DBCS for Asian languages. SDL text
 * and the macOS clipboard are UTF-8. Use the Windows encoding of the selected
 * game language at this boundary, never truncate Unicode scalar values. */
char *MacText_EncodeUTF8(const char *text, int language)
{
    unsigned int codepage = 1252;
    switch (language) {
    case 6: codepage = 1251; break;
    case 7: case 14: codepage = 1250; break;
    case 8: codepage = 949; break;
    case 9: codepage = 950; break;
    case 10: codepage = 932; break;
    case 11: codepage = 936; break;
    case 12: codepage = 874; break;
    }
    CFStringRef string = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    if (!string) return NULL;
    CFStringEncoding encoding = CFStringConvertWindowsCodepageToEncoding(codepage);
    CFIndex length = CFStringGetLength(string), used = 0;
    CFIndex capacity = CFStringGetMaximumSizeForEncoding(length, encoding);
    char *bytes = capacity >= 0 ? malloc((size_t)capacity + 1) : NULL;
    if (bytes) {
        CFStringGetBytes(string, CFRangeMake(0, length), encoding, '?', false,
            (UInt8 *)bytes, capacity, &used);
        bytes[used] = 0;
    }
    CFRelease(string);
    return bytes;
}


#endif
