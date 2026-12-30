/* Reuse the port's data relocation code. Do not enter the multiplayer
   command-line parser, profile startup, server, updater or event loop. */
#ifdef _WIN32
#include <stdio.h>
#include <string.h>
#include "win32/win_paths.h"
#else
#define main MultiplayerEntry
#include "unix/linux_common.c"
#undef main
#endif
#include "location.h"
#include <stdlib.h>
#include <unistd.h>
#include "PC/qcommon/crash_handler.h"
extern int SpClient(const char *data, const char *home, int check);

int main(int argc, char **argv)
{
    const char *home = getenv("COD2_CAMPAIGN_HOME");
    if (argc < 2 || argc > 3 || (argc == 3 && strcmp(argv[2], "--check")) ||
        !SpAbsolute(argv[1]) || !SpAbsolute(home) || strlen(home) >= 160 ||
        strlen(argv[1]) >= 160 || !strcmp(argv[1], home)) {
        fprintf(stderr, "Set COD2_CAMPAIGN_HOME to a private folder and run campaign_client /path/to/game [--check]\n");
        return 2;
    }
#ifdef _WIN32
    char options[400];
    if (strpbrk(home, "\"\r\n") || strpbrk(argv[1], "\"\r\n")) return 2;
    snprintf(options, sizeof(options), "+set fs_basepath \"%s\" +set fs_homepath \"%s\"", argv[1], home);
    if (!Win_ConfigurePaths(options) || _putenv_s("HOME", home) ||
        _putenv_s("CFFIXED_USER_HOME", home) || chdir(home)) return 2;
#else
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
