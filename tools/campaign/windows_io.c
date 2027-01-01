/* The worker protocol interleaves length-delimited binary records and
   text. Do not translate line endings or interpret a byte as EOF. */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "location.h"

/* These paths live for one worker invocation. Keep each conversion
   separate: replay can read a slot while publishing to the profile. */
const char *SpPathEnv(const char *name)
{
    static struct {
        const char *name;
        const wchar_t *wide;
        char value[4096];
    } paths[] = {
        {"COD2_CAMPAIGN_HOME", L"COD2_CAMPAIGN_HOME", {0}},
        {"COD2_CAMPAIGN_PROFILE", L"COD2_CAMPAIGN_PROFILE", {0}},
        {"COD2_CAMPAIGN_READ_SLOT", L"COD2_CAMPAIGN_READ_SLOT", {0}},
        {"COD2_CAMPAIGN_RESUME", L"COD2_CAMPAIGN_RESUME", {0}}
    };
    for (size_t i = 0; i < sizeof(paths)/sizeof(paths[0]); ++i) {
        if (strcmp(name, paths[i].name)) continue;
        if (paths[i].value[0]) return paths[i].value;
        const wchar_t *path = _wgetenv(paths[i].wide);
        if (!path) return NULL;
        if (!*path || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1,
                                           paths[i].value, sizeof(paths[i].value), NULL, NULL))
            exit(2);
        return paths[i].value;
    }
    exit(2);
}

__attribute__((constructor)) static void BinaryStreams(void)
{
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
        _setmode(_fileno(stdout), _O_BINARY) < 0)
        exit(2);
}

#ifdef CAMPAIGN_WINDOW
/* Filesystem startup normally asks the multiplayer credential service.
   A private offline campaign neither needs nor stores a network identity. */
#include "win32/win_paths.h"
int Win_ReadCDKey(char key[21])
{
    key[0] = 0;
    return 0;
}

int Win_WriteCDKey(const char key[21])
{
    (void)key;
    return 0;
}
#endif
