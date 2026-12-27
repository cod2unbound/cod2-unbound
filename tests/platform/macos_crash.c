#include "PC/qcommon/crash_handler.h"
#include <signal.h>

/* The record of the last minute has a test of its own (tests/matches/last_minute.py). */
void LastMinute_Crash(void) {}
void LastMinute_Freeze(void) {}

int main(int argc, char **argv)
{
    Sys_InstallCrashHandler("macOS platform probe", "test", "native-arm64", "crash probe");
    (void)argv;
    raise(argc > 1 ? SIGTRAP : SIGABRT);
    return 1;
}
