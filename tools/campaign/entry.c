/* Reuse the port's data relocation code. Do not enter the multiplayer
   command-line parser, profile startup, server, updater or event loop. */
#define main MultiplayerEntry
#include "unix/linux_common.c"
#undef main
#include <stdlib.h>
#include <unistd.h>
#include "PC/qcommon/crash_handler.h"
extern int SpClient(const char *data, const char *home, int check);

int main(int argc, char **argv)
{
    const char *home = getenv("COD2_CAMPAIGN_HOME");
    if (argc < 2 || argc > 3 || (argc == 3 && strcmp(argv[2], "--check")) ||
        argv[1][0] != '/' || !home || *home != '/' || strlen(home) >= 160 ||
        strlen(argv[1]) >= 160 || !strcmp(argv[1], home)) {
        fprintf(stderr, "Set COD2_CAMPAIGN_HOME to a private folder and run campaign_client /path/to/game [--check]\n");
        return 2;
    }
    if (setenv("HOME", home, 1) || setenv("CFFIXED_USER_HOME", home, 1) || chdir(home))
        return 2;
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    Sys_InstallCrashHandler("Campaign", COD2_RELEASE_VERSION, __DATE__, "Local scene");
    Mac_RaiseOpenFileLimit();
    Linux_FixupDataPointers();
    return SpClient(argv[1], home, argc == 3);
}
