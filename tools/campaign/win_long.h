/* Controller and save paths use drive letters. Pass long absolute paths
   to the filesystem without changing the strings sent to the game. */
#ifndef CAMPAIGN_WIN_LONG_H
#define CAMPAIGN_WIN_LONG_H
#include "location.h"
#include <windows.h>
#include <wchar.h>

/* Keep ordinary paths in argv, the current directory and module names.
   Recheck after appending a leaf, which can itself cross the limit. */
static inline int SpExtendPath(wchar_t *path, size_t capacity, int folder)
{
    size_t n = wcslen(path);
    if (n < (folder ? MAX_PATH-12 : MAX_PATH) || path[1] != L':') return 1;
    if (n+4 >= capacity) return 0;
    wmemmove(path+4, path, n+1);
    wmemcpy(path, L"\\\\?\\", 4);
    return 1;
}

static inline int SpDiskName(wchar_t *out, int capacity, const char *path, int folder)
{
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, capacity)) return 0;
    if (SpAbsolute(path)) {
        for (wchar_t *p = out; *p; ++p) if (*p == L'/') *p = L'\\';
        /* Extended names bypass the normal resolution of dot components. */
        const wchar_t *part = out+3;
        for (;;) {
            const wchar_t *end = wcschr(part, L'\\');
            size_t length = end ? (size_t)(end-part) : wcslen(part);
            if ((length == 1 && part[0] == L'.') || (length == 2 && !wcsncmp(part, L"..", 2))) return 0;
            if (!end) break;
            part = end+1;
        }
        return SpExtendPath(out, capacity, folder);
    }
    return 1;
}

static inline int SpDiskPath(wchar_t *out, int capacity, const char *path)
{
    return SpDiskName(out, capacity, path, 0);
}

static inline int SpFolderPath(wchar_t *out, int capacity, const char *path)
{
    return SpDiskName(out, capacity, path, 1);
}

static inline int SpEnterRun(const char *home)
{
    wchar_t path[4096];
    if (!SpAbsolute(home) || !SpFolderPath(path, 4096, home)) return 0;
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
