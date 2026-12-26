/* See confined.h. */
#include "confined.h"

#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <sandbox.h>
#endif

#if defined(__EMSCRIPTEN__)
#define READ_AHEAD (256 * 1024)
#endif

#if defined(_WIN32)
/* The path as the system holds it, whatever the code page. Only a file on a disk. */
FILE *Confined_Open(int argument, char **argv)
{
    FILE *file = NULL;
    HANDLE handle;
    int count, descriptor;
    wchar_t **words = CommandLineToArgvW(GetCommandLineW(), &count);

    (void)argv;
    if (!words || argument >= count)
        return NULL;
    handle = CreateFileW(words[argument], GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LocalFree(words);
    if (handle == INVALID_HANDLE_VALUE)
        return NULL;
    if (GetFileType(handle) == FILE_TYPE_DISK && (descriptor = _open_osfhandle((intptr_t)handle, _O_RDONLY)) >= 0)
        return _fdopen(descriptor, "rb");
    CloseHandle(handle);
    return file;
}

/* No child process, no more memory than this, and gone when the caller's handle is. */
int Confined_GiveUpRights(size_t memory, size_t output, int seconds)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    HANDLE job = CreateJobObjectW(NULL, NULL);

    (void)output; /* the caller stops reading there, and ends the program when it takes too long */
    (void)seconds;
    if (!job)
        return 0;
    memset(&limits, 0, sizeof(limits));
    limits.BasicLimitInformation.LimitFlags =
        JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    limits.BasicLimitInformation.ActiveProcessLimit = 1;
    limits.ProcessMemoryLimit = memory;
    return SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) &&
           AssignProcessToJobObject(job, GetCurrentProcess());
}
#else
FILE *Confined_Open(int argument, char **argv)
{
    struct stat info;
    FILE *file;
    int descriptor = open(argv[argument], O_RDONLY | O_NONBLOCK | O_CLOEXEC); /* a pipe with nobody behind it must not wait */

    if (descriptor < 0)
        return NULL;
    if (fstat(descriptor, &info) || !S_ISREG(info.st_mode)) {
        close(descriptor);
        return NULL;
    }
    file = fdopen(descriptor, "rb");
#if defined(__EMSCRIPTEN__)
    /* Every read goes out to the browser there, and one takes most of a millisecond whatever its size. The room is
     * our own because this C library takes no other size without it; it lasts as long as the program. */
    if (file) {
        char *readAhead = malloc(READ_AHEAD);

        if (readAhead)
            setvbuf(file, readAhead, _IOFBF, READ_AHEAD);
    }
#endif
    return file;
}

#if defined(__EMSCRIPTEN__)
/* A page's worker holds the recording and nothing else of the player's: there are no other files, and the browser
 * gives it no processes. The memory's limit is set when the program is linked, and the page ends a worker that takes
 * too long. */
int Confined_GiveUpRights(size_t memory, size_t output, int seconds)
{
    (void)memory;
    (void)output;
    (void)seconds;
    return 1;
}
#else
static int Limit(int what, rlim_t most)
{
    struct rlimit limit;

    if (getrlimit(what, &limit))
        return 0;
    if (limit.rlim_max == RLIM_INFINITY || limit.rlim_max > most)
        limit.rlim_max = most;
    limit.rlim_cur = limit.rlim_max;
    return !setrlimit(what, &limit);
}

/* The recording and the standard output are open; from here on nothing else can be. */
int Confined_GiveUpRights(size_t memory, size_t output, int seconds)
{
#if defined(__linux__)
    /* On top of what is taken at the start: a translation layer for another processor alone takes half a gigabyte. */
    unsigned long long pages = 0;
    rlim_t inUse;
    FILE *statm = fopen("/proc/self/statm", "r");

    if (!statm || fscanf(statm, "%llu", &pages) != 1 || pages > (1ull << 36))
        pages = 0;
    if (statm)
        fclose(statm);
    inUse = (rlim_t)pages * (rlim_t)sysconf(_SC_PAGESIZE);
#endif
    int done = Limit(RLIMIT_CORE, 0) && Limit(RLIMIT_CPU, seconds + 5) && Limit(RLIMIT_FSIZE, output) &&
               Limit(RLIMIT_NOFILE, 0);
#if defined(__linux__)
    done = done && Limit(RLIMIT_AS, inUse + memory);
#else
    (void)memory; /* a Mac takes no limit for it */
#endif
#if defined(__APPLE__)
    char *error = NULL;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    /* The named profile for this, "pure-computation", ends the process on macOS 27; this one says the same. */
    done = done && !sandbox_init("(version 1)(deny default)", 0, &error);
#pragma clang diagnostic pop
#endif
    return done;
}
#endif
#endif

void Confined_Begin(void)
{
#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
#endif
}

int Confined_Write(const char *text, size_t length)
{
#if defined(_WIN32)
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    return fwrite(text, 1, length, stdout) == length && !fflush(stdout);
}
