/* Reuse the port's data relocation code. Do not enter the multiplayer
   command-line parser, profile startup, server, updater or event loop. */
#ifdef _WIN32
#include <stdio.h>
#include <string.h>
#include <direct.h>
#include "win32/win_paths.h"
#else
#define main MultiplayerEntry
#include "unix/linux_common.c"
#undef main
#endif
#include "location.h"
#include "client_lock.h"
#include <stdlib.h>
#include <unistd.h>
#include "PC/qcommon/crash_handler.h"
extern int SpClient(const char *data, const char *home, int check);

#ifdef _WIN32
int wmain(int argc, wchar_t **argv)
{
    if (!SpKeepClientLock()) return 2;
    const char *home = SpPathEnv("COD2_CAMPAIGN_HOME");
    if (argc < 2 || argc > 3 || (argc == 3 && wcscmp(argv[2], L"--check")) ||
        !SpAbsolute(home) || strpbrk(home, "\"\r\n")) return 2;
    char *data = Win_UTF8(argv[1]);
    if (!SpAbsolute(data) || strpbrk(data, "\"\r\n") || !strcmp(data, home)) {
        free(data);
        return 2;
    }
    /* A drive root ends in a backslash. Quoting it again as command text
       would escape the closing quote and join it to the home option. */
    int ok = Win_ConfigureFolders(data, home);
    free(data);
    wchar_t *directory = Win_UTF16(home);
    if (!ok || !directory || _wputenv_s(L"HOME", directory) ||
        _wputenv_s(L"CFFIXED_USER_HOME", directory) || _wchdir(directory)) {
        free(directory);
        return 2;
    }
    free(directory);
#else
int main(int argc, char **argv)
{
    if (!SpKeepClientLock()) return 2;
    const char *home = SpPathEnv("COD2_CAMPAIGN_HOME");
    if (argc < 2 || argc > 3 || (argc == 3 && strcmp(argv[2], "--check")) ||
        !SpAbsolute(argv[1]) || !SpAbsolute(home) || strlen(home) >= 160 ||
        strlen(argv[1]) >= 160 || !strcmp(argv[1], home)) {
        fprintf(stderr, "Set COD2_CAMPAIGN_HOME to a private folder and run campaign_client /path/to/game [--check]\n");
        return 2;
    }
    if (setenv("HOME", home, 1) || setenv("CFFIXED_USER_HOME", home, 1) || chdir(home))
        return 2;
#endif
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    Sys_InstallCrashHandler("Campaign", COD2_RELEASE_VERSION, __DATE__, "Local scene");
#ifdef _WIN32
    return SpClient(WIN_DATA_ROOT, WIN_USER_ROOT, argc == 3);
#else
#ifdef __APPLE__
    Mac_RaiseOpenFileLimit();
#endif
#if COD2_LINUX_CLIENT
    signal(SIGPIPE, SIG_IGN);
#endif
    Linux_FixupDataPointers();
#if SP_BROWSER_WINDOW
    extern int SpBrowserClient(int);
    return SpBrowserClient(argc == 3);
#else
    return SpClient(argv[1], home, argc == 3);
#endif
#endif
}
