/* Controller and save paths use drive letters. Pass long absolute paths
   to the filesystem without changing the strings sent to the game. */
#ifndef CAMPAIGN_WIN_LONG_H
#define CAMPAIGN_WIN_LONG_H
#include "location.h"
#include <windows.h>
#include <wchar.h>

static inline int SpDiskPath(wchar_t *out, int capacity, const char *path)
{
    int absolute = SpAbsolute(path);
    int prefix = absolute ? 4 : 0;
    if (capacity <= prefix || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1,
                                                   out+prefix, capacity-prefix)) return 0;
    if (absolute) {
        wmemcpy(out, L"\\\\?\\", 4);
        for (wchar_t *p = out+4; *p; ++p) if (*p == L'/') *p = L'\\';
        /* Extended names bypass the normal resolution of dot components. */
        const wchar_t *part = out+7;
        for (;;) {
            const wchar_t *end = wcschr(part, L'\\');
            size_t length = end ? (size_t)(end-part) : wcslen(part);
            if ((length == 1 && part[0] == L'.') || (length == 2 && !wcsncmp(part, L"..", 2))) return 0;
            if (!end) break;
            part = end+1;
        }
    }
    return 1;
}

static inline int SpEnterRun(const char *home)
{
    wchar_t path[4096];
    if (!SpAbsolute(home) || !SpDiskPath(path, 4096, home)) return 0;
    if (SetCurrentDirectoryW(path)) return 1;
    if (GetLastError() != ERROR_FILENAME_EXCED_RANGE) return 0;
    /* A longPathAware process still needs system policy to allow a
       long current directory. Use the same folder's short name where
       available. The profile and environment keep their full names. */
    wchar_t alias[MAX_PATH + 4];
    DWORD length = GetShortPathNameW(path, alias, MAX_PATH + 4);
    return length > 4 && length < MAX_PATH + 4 && !wcsncmp(alias, L"\\\\?\\", 4) &&
           SetCurrentDirectoryW(alias+4);
}
#endif
