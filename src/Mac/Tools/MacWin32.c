#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <sys/time.h>
#include <sys/stat.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <dirent.h>
#include <fnmatch.h>
#include <pthread.h>
#include <sched.h>

#include "common_types.h"
#include "imports.h"
#include "cod2_host.h"
#include "stubs/gcc40_compat.h"
#if COD2_APPLE_SDK
#include "platform/macos_system.h"
#include <errno.h>
#include <time.h>
#if defined(COD2_X64) && !defined(DEDICATED)
#include <SDL_messagebox.h>
#if defined(__APPLE__) && COD2_X64
#include <SDL.h>
extern int MacWindow_ShowStartupAlert(const SDL_MessageBoxData *message, int *result);
#endif
#if defined(__APPLE__) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
#include "platform/cod2x_native.h"
#endif
#endif
#endif

#if !defined(_M_X64)  /* x64: use real Win32 (Mac/POSIX emulation collides by name) */
MMRESULT timeBeginPeriod(int period)
{
    (void)period;
    return 0;
}

MMRESULT timeEndPeriod(int period)
{
    (void)period;
    return 0;
}

DWORD timeGetTime(void)
{
#if COD2_APPLE_SDK
#if defined(COD2_X64)
    return (uint32_t)((MacSystem_Nanoseconds() / 1000 + 500) / 1000);
#else
    return (uint32_t)(MacSystem_Nanoseconds() / 1000000);
#endif
#elif COD2_HOSTED
    /* The time of day jumps when the computer's clock is set. */
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (DWORD)((long long)now.tv_sec * 1000 + now.tv_nsec / 1000000);
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (DWORD)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
#endif
}
#endif

BOOL QueryPerformanceFrequency(void *lpFrequency)
{
    long long *freq = (long long *)lpFrequency;
#if COD2_APPLE_SDK
#if defined(COD2_X64)
    *freq = 1000000LL;
#else
    *freq = 1000000000LL;
#endif
#else
    *freq = 1000000LL;
#endif
    return 1;
}

#if !defined(_M_X64)  /* x64: use real Win32 (Mac/POSIX emulation collides by name) */
BOOL QueryPerformanceCounter(void *lpPerformanceCount)
{
#if COD2_APPLE_SDK
#if defined(COD2_X64)
    *(long long *)lpPerformanceCount = (long long)(MacSystem_Nanoseconds() / 1000);
#else
    *(long long *)lpPerformanceCount = (long long)MacSystem_Nanoseconds();
#endif
#elif COD2_HOSTED
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    *(long long *)lpPerformanceCount = (long long)now.tv_sec * 1000000LL + now.tv_nsec / 1000;
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    long long *counter = (long long *)lpPerformanceCount;
    *counter = (long long)tv.tv_sec * 1000000LL + tv.tv_usec;
#endif
    return 1;
}
#endif

#if !defined(_M_X64)  /* x64: use real Win32 (Mac/POSIX emulation collides by name) */
int MessageBoxA(void *hWnd, LPCSTR lpText, LPCSTR lpCaption, UINT uType)
{
#if defined(COD2_X64) && COD2_APPLE_SDK
    (void)hWnd;
    int messageType = uType & 0xf;
    int fallback = (messageType == 1 || messageType == 3) ? 2 : (messageType == 4 ? 7 : 1);
#if !defined(DEDICATED)
    SDL_MessageBoxButtonData buttons[3];
    int count = messageType == 3 ? 3 : ((messageType == 1 || messageType == 4) ? 2 : 1);
    buttons[0].flags = SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
    buttons[0].buttonid = (messageType == 3 || messageType == 4) ? 6 : 1;
    buttons[0].text = (messageType == 3 || messageType == 4) ? "Yes" : "OK";
    if (count == 3) {
        buttons[1] = (SDL_MessageBoxButtonData){0, 7, "No"};
        buttons[2] = (SDL_MessageBoxButtonData){SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 2, "Cancel"};
    } else if (count == 2) {
        buttons[1].flags = SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
        buttons[1].buttonid = fallback;
        buttons[1].text = messageType == 4 ? "No" : "Cancel";
        if ((uType & 0x300) == 0x100) {
            buttons[0].flags = 0;
            buttons[1].flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
        }
    } else {
        buttons[0].flags |= SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
    }
    Uint32 flags = (uType & 0xf0) == 0x10 ? SDL_MESSAGEBOX_ERROR :
        ((uType & 0xf0) == 0x30 ? SDL_MESSAGEBOX_WARNING : SDL_MESSAGEBOX_INFORMATION);
    SDL_MessageBoxData message = {
        flags, NULL, lpCaption ? lpCaption : "", lpText ? lpText : "", count, buttons, NULL
    };
    int result = fallback;
    /* Startup and profile-change prompts can both wait for user input. */
    if (pthread_main_np()) {
#if defined(__APPLE__) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
        Cod2xNative_BeginUserWait();
#endif
#if defined(__APPLE__) && COD2_X64
        /* Registering SDL's Cocoa app here would replace the URL handler
         * before the alert's modal loop begins dispatching events. */
        int shown = SDL_WasInit(SDL_INIT_VIDEO) ? SDL_ShowMessageBox(&message, &result) :
            MacWindow_ShowStartupAlert(&message, &result);
#else
        int shown = SDL_ShowMessageBox(&message, &result);
#endif
#if defined(__APPLE__) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
        Cod2xNative_EndUserWait();
#endif
        if (shown == 0)
            return result == -1 ? fallback : result;
    }
#endif
    fprintf(stderr, "MessageBox: %s\n", lpText ? lpText : "(null)");
    if (lpCaption && lpCaption[0])
        fprintf(stderr, "  Caption: %s\n", lpCaption);
    return fallback;
#else
    (void)hWnd;
    int messageType = uType & 0xf;

    fprintf(stderr, "MessageBox: %s\n", lpText ? lpText : "(null)");
    if (lpCaption && lpCaption[0])
        fprintf(stderr, "  Caption: %s\n", lpCaption);

    if (messageType == 0) {

        return 1;
    } else if (messageType == 1) {

        return 1;
    } else if (messageType == 4) {
#if COD2_HOSTED
        return Host_AskYesNo(lpText);
#else
        return 6;
#endif
    }
    return 1;
#endif
}
#endif

BOOL SetFileAttributesA(LPCSTR lpFileName, DWORD dwFileAttributes)
{
    return 0;
}

extern int MacFiles_access(const char *inPath, int inMode);

#if !(defined(_WIN32) && defined(__x86_64__))  /* same name as the real import there */
DWORD GetFileAttributesA(LPCSTR lpFileName)
{

    int r = MacFiles_access(lpFileName, 4);
    return (DWORD)(2 * ((r + 1) != 0) - 1);
}

BOOL SetThreadPriority(HANDLE hThread, int nPriority)
{

    return 1;
}
#endif

#if !defined(_M_X64)  /* x64: use real Win32 (Mac/POSIX emulation collides by name) */
DWORD GetCurrentThreadId(void)
{

#if defined(__linux__) && defined(COD2_X64)
    return (DWORD)gettid();
#elif COD2_WINDOWS_NATIVE
    return (DWORD)(uintptr_t)pthread_self();
#elif COD2_APPLE_SDK
    return (DWORD)pthread_mach_thread_np(pthread_self());
#else
    return (DWORD)pthread_main_np();
#endif
}
#endif

#if COD2_WINDOWS_NATIVE
extern void __stdcall Sleep(unsigned long milliseconds);
#endif

void WinSleep(DWORD dwMilliseconds)
{
#if COD2_WINDOWS_NATIVE
    /* The toolchain's nanosleep waits whole system-clock ticks (15.6 ms) even
     * with the 1 ms timer period the game requests at start, so the
     * r_gpuSync 3 poll's WinSleep(1) lasted a tick per frame. Windows' own
     * Sleep honours the period and yields at 0, as in the original game. */
    Sleep(dwMilliseconds);
#elif COD2_APPLE_SDK
    struct timespec remaining;
    remaining.tv_sec = dwMilliseconds / 1000;
    remaining.tv_nsec = (dwMilliseconds % 1000) * 1000000;
    while (nanosleep(&remaining, &remaining) == -1 && errno == EINTR) {
    }
#else
    usleep(dwMilliseconds * 1000);
#endif
}

LONG InterlockedExchangeAdd(volatile LONG *Addend, LONG Value)
{
#ifdef BYTE_MATCH_DARWIN
    extern int OTAtomicAdd32(int toAdd, int *dest);
    return OTAtomicAdd32(Value, (int *)Addend) - Value;
#else
    return cod2_sync_fetch_and_add_i32((volatile int *)Addend, Value);
#endif
}

LONG InterlockedCompareExchange(volatile LONG *Destination, LONG Exchange, LONG Comperand)
{
#ifdef BYTE_MATCH_DARWIN
    return OTCompareAndSwap32(Comperand, Exchange, (volatile unsigned int *)Destination) ? Comperand : Exchange;
#else
    return cod2_sync_val_compare_and_swap_i32((volatile int *)Destination, Comperand, Exchange);
#endif
}

LONG InterlockedExchange(volatile LONG *Target, LONG Value)
{
#ifdef BYTE_MATCH_DARWIN
    LONG old = *Target;
    return OTCompareAndSwap32(old, Value, (volatile unsigned int *)Target) ? old : Value;
#else
    return cod2_sync_lock_test_and_set_i32((volatile int *)Target, Value);
#endif
}

UINT MapVirtualKeyA(UINT uCode, UINT uMapType)
{

    switch (uCode) {
    case 0xba:
        return 0x3b;
    case 0x92:
    case 0xbb:
        return 0x3d;
    case 0xbc:
        return 0x2c;
    case 0xbd:
        return 0x2d;
    case 0xbe:
        return 0x2e;
    case 0xbf:
        return 0x2f;
    case 0xc0:
        return 0x60;
    case 0xdb:
        return 0x5b;
    case 0xdc:
        return 0x5c;
    case 0xdd:
        return 0x5d;
    case 0xde:
        return 0x27;
    default:
        return 0;
    }
}

LPVOID VirtualAlloc(LPVOID lpAddress, SIZE_T dwSize, DWORD flAllocationType, DWORD flProtect)
{
    if (lpAddress != NULL)
        return lpAddress;
    return calloc(1, dwSize);
}

BOOL VirtualFree(LPVOID lpAddress, SIZE_T dwSize, DWORD dwFreeType)
{
    if (lpAddress == NULL)
        return 1;
    if (dwFreeType == 0x8000)
        free(lpAddress);
    return 1;
}

#if !defined(_M_X64)  /* x64: use real Win32 (Mac/POSIX emulation collides by name) */
int GetSystemMetrics(int nIndex)
{

    if (nIndex == 0)
        return 1024;
    if (nIndex == 1)
        return 768;
    return 0;
}
#endif

/* Native Windows uses the file APIs in win_files.c on both architectures. */
#if !defined(_M_X64) && !COD2_WINDOWS_NATIVE
BOOL FindNextFileA(HANDLE hFindFile, LPWIN32_FIND_DATAA lpFindFileData);

typedef struct {
    DIR *dir;
    char dirpath[COD2_OSPATH];
    char pattern[260];
    int find_dirs;
} FFState;

HANDLE FindFirstFileA(LPCSTR lpFileName, LPWIN32_FIND_DATAA lpFindFileData)
{
    FFState *state;
    const char *slash;
    const char *wildcard;

    if (!lpFileName || !lpFindFileData)
        return (HANDLE)-1;

    memset(lpFindFileData, 0, sizeof(_WIN32_FIND_DATAA));

    state = (FFState *)calloc(1, sizeof(FFState));
    if (!state)
        return (HANDLE)-1;

    slash = strrchr(lpFileName, '/');
    if (slash) {
        int dirlen = (int)(slash - lpFileName);
        if (dirlen >= (int)sizeof(state->dirpath)) {
            free(state);
            return (HANDLE)-1;
        }
        memcpy(state->dirpath, lpFileName, dirlen);
        state->dirpath[dirlen] = '\0';
        strncpy(state->pattern, slash + 1, sizeof(state->pattern) - 1);
    } else {
        strcpy(state->dirpath, ".");
        strncpy(state->pattern, lpFileName, sizeof(state->pattern) - 1);
    }

    wildcard = strstr(state->pattern, "*");
    if (!wildcard) {

        struct stat st;
        if (stat(lpFileName, &st) != 0) {
            free(state);
            return (HANDLE)-1;
        }
        lpFindFileData->dwFileAttributes = S_ISDIR(st.st_mode) ? 0x10 : 0;
        slash = strrchr(lpFileName, '/');
        strncpy(lpFindFileData->cFileName, slash ? slash + 1 : lpFileName, 259);
        lpFindFileData->nFileSizeLow = (DWORD)(st.st_size & 0xFFFFFFFF);
        lpFindFileData->nFileSizeHigh = (DWORD)((int64_t)st.st_size >> 32);

        return (HANDLE)state;
    }

    state->dir = opendir(state->dirpath);
    if (!state->dir) {
        free(state);
        return (HANDLE)-1;
    }

    if (FindNextFileA((HANDLE)state, lpFindFileData))
        return (HANDLE)state;

    closedir(state->dir);
    free(state);
    return (HANDLE)-1;
}

BOOL FindNextFileA(HANDLE hFindFile, LPWIN32_FIND_DATAA lpFindFileData)
{
    FFState *state = (FFState *)hFindFile;
    struct dirent *entry;
    struct stat st;
    char fullpath[1024];

    if (!state || !lpFindFileData || !state->dir)
        return 0;

    while ((entry = readdir(state->dir)) != NULL) {

        if (entry->d_name[0] == '.' &&
            (entry->d_name[1] == '\0' ||
             (entry->d_name[1] == '.' && entry->d_name[2] == '\0')))
            continue;

        if (fnmatch(state->pattern, entry->d_name, FNM_CASEFOLD) != 0)
            continue;

        if (snprintf(fullpath, sizeof(fullpath), "%s/%s", state->dirpath, entry->d_name) >= sizeof(fullpath)) continue;
        memset(lpFindFileData, 0, sizeof(_WIN32_FIND_DATAA));

        if (stat(fullpath, &st) == 0) {
            lpFindFileData->dwFileAttributes = S_ISDIR(st.st_mode) ? 0x10 : 0;
            lpFindFileData->nFileSizeLow = (DWORD)(st.st_size & 0xFFFFFFFF);
            lpFindFileData->nFileSizeHigh = (DWORD)((int64_t)st.st_size >> 32);
        }
        strncpy(lpFindFileData->cFileName, entry->d_name, 259);
        return 1;
    }
    return 0;
}
#endif

void ZNSt6vectorI6FFItemSaIS0_EE13_M_insert_auxEN9__gnu_cxx17__normal_iteratorIPS0_S2_EERKS0_(void)
{
}
