/* Drives the shared web download code (dl_main.c, compiled beside this file)
 * through one download from web_fault_server.py and prints what happened.
 *
 * usage: web_download <url> <local file> <announced size> <seconds>
 * environment: WEB_DL_DISK_FREE  free bytes the disk reports (unset: unknown)
 *              WEB_DL_NO_FTP     1: libcurl refuses ftp, as the Windows build's does
 *              WEB_DL_CA         a certificate file the test's https server uses (only
 *                                this program trusts it, nothing on the computer)
 *              WEB_DL_ZPAM       1: start the download as CoD2x's own zPAM download
 *              WEB_DL_ROOT       the game's writable folder (default: the file's folder)
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <curl/curl.h>
#include "common_types.h"
#include "www_download.h"

static LegacyHacks hacks;
static LegacyHacks *hacksPointer = &hacks;
void *imp_legacyHacks = &hacksPointer;

void Com_Printf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    fputs("engine: ", stdout);
    vprintf(fmt, args);
    va_end(args);
    fflush(stdout);
}

void Com_DPrintf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    fputs("engine (developer): ", stdout);
    vprintf(fmt, args);
    va_end(args);
    fflush(stdout);
}

int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list args;
    int n;
    va_start(args, fmt);
    n = vsnprintf(dest, (size_t)size, fmt, args);
    va_end(args);
    return n;
}

/* The engine's own file layer, src/PC/qcommon/com_fileaccess.c, is linked in
   when it has these; the stand-ins serve older code that it lacks. */
__attribute__((weak)) FILE *FS_FileOpen(const char *filename, const char *mode)
{
    return fopen(filename, mode);
}

static char gameRoot[1024];

void Sys_LoadingProgress(void) {}
char *Dvar_GetString(const char *name)
{
    if (strcmp(name, "fs_homepath")) {
        fprintf(stderr, "unexpected dvar %s\n", name);
        abort();
    }
    return gameRoot;
}

int FS_CreatePath(char *path)
{
    (void)path;
    return 0;
}

int I_strnicmp(const char *s0, const char *s1, size_t n)
{
    return strncasecmp(s0, s1, n);
}

static unsigned long long Now(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (unsigned long long)now.tv_sec * 1000 + (unsigned long long)now.tv_nsec / 1000000;
}

static unsigned long long started;

int Sys_Milliseconds(void)
{
    return (int)(Now() - started);
}

long long Sys_DiskFreeBytes(const char *path)
{
    const char *value = getenv("WEB_DL_DISK_FREE");
    (void)path;
    return value ? atoll(value) : -1;
}

/* Present only in the code with failure reasons, and in the CoD2x edition. */
const char *DL_FailureReason(void) __attribute__((weak));
void DL_Cod2xExpectZip(void) __attribute__((weak));

/* The Windows build's libcurl has no ftp: refuse it the same way. */
CURL *test_curl_easy_init(void)
{
    CURL *easy = curl_easy_init();
    if (easy && getenv("WEB_DL_NO_FTP"))
        curl_easy_setopt(easy, CURLOPT_PROTOCOLS_STR, "http,https");
    if (easy && getenv("WEB_DL_CA"))
        curl_easy_setopt(easy, CURLOPT_CAINFO, getenv("WEB_DL_CA"));
    return easy;
}

int main(int argc, char **argv)
{
    const char *names[] = {"idle", "in progress", "done", "failed", "cancelled"};
    struct stat info;
    dlStatus_t status;
    int seconds;
    int began;
    long long largest = 0;
    int watch = getenv("WEB_DL_WATCH") ? atoi(getenv("WEB_DL_WATCH")) : 0;
    int calls = 0, first = 0, last = 0;

    if (argc != 5) {
        fprintf(stderr, "usage: web_download <url> <local file> <announced size> <seconds>\n");
        return 2;
    }
    started = Now();
    hacks.cl_downloadSize = atoi(argv[3]);
    seconds = atoi(argv[4]);
    if (getenv("WEB_DL_ROOT")) {
        snprintf(gameRoot, sizeof(gameRoot), "%s", getenv("WEB_DL_ROOT"));
    } else {
        char *slash;
        snprintf(gameRoot, sizeof(gameRoot), "%s", argv[2]);
        slash = strrchr(gameRoot, '/');
        if (slash)
            *slash = '\0';
    }
    if (getenv("WEB_DL_ZPAM") && DL_Cod2xExpectZip)
        DL_Cod2xExpectZip();
    began = DL_BeginDownload(argv[2], argv[1], 1);
    status = DL_GetStatus();
    while (began && status == DL_STATUS_IN_PROGRESS && Sys_Milliseconds() < seconds * 1000) {
        DL_DownloadLoop();
        if (watch && hacks.cl_downloadCount == watch) {
            last = Sys_Milliseconds();
            if (!calls++) first = last;
        }
        status = DL_GetStatus();
        /* The most the file held at any time: never more than it may. */
        if (lstat(argv[2], &info) == 0 && S_ISREG(info.st_mode) && info.st_size > largest)
            largest = info.st_size;
        if (status == DL_STATUS_IN_PROGRESS) {
            struct timespec pause = {0, 5 * 1000000};
            nanosleep(&pause, NULL);
        }
    }
    if (lstat(argv[2], &info) == 0 && S_ISREG(info.st_mode) && info.st_size > largest)
        largest = info.st_size;
    if (watch)
        printf("WATCH calls=%d ms=%d\n", calls, last - first);
    printf("RESULT began=%d status=%s milliseconds=%d count=%d in_progress=%d largest=%lld file=%s size=%lld "
           "reason=%s\n",
           began, names[status], Sys_Milliseconds(), hacks.cl_downloadCount, DL_InProgress(), largest,
           lstat(argv[2], &info) == 0 ? (S_ISREG(info.st_mode) ? "present" : "link") : "absent",
           lstat(argv[2], &info) == 0 ? (long long)info.st_size : -1,
           DL_FailureReason ? DL_FailureReason() : "(none in this code)");
    if (DL_InProgress())
        DL_CancelDownload();
    return 0;
}
