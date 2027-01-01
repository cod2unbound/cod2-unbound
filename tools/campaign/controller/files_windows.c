/* Keep full Unicode paths for the host. A mapped drive must reach the
   client by drive letter even when the containment check resolves it. */
#include "files.h"
#define WIN32_LEAN_AND_MEAN
#include "../win_long.h"
#include <stdio.h>
#include <string.h>

int SpWide(wchar_t *out, const char *path)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, SP_PATH) > 0;
}

int SpUtf8(char *out, const wchar_t *path)
{
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1, out, SP_PATH, NULL, NULL) > 0;
}

static int Plain(HANDLE file, int directory)
{
    BY_HANDLE_FILE_INFORMATION info;
    return GetFileType(file) == FILE_TYPE_DISK && GetFileInformationByHandle(file, &info) &&
           !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
           !!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

static int Resolve(wchar_t *path, wchar_t *out, int parent)
{
    for (;;) {
        HANDLE h = CreateFileW(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD n = GetFinalPathNameByHandleW(h, out, SP_PATH, VOLUME_NAME_NT);
            CloseHandle(h);
            if (!n || n >= SP_PATH) return 0;
            while (n && out[n-1] == L'\\') out[--n] = 0;
            return n > 0;
        }
        DWORD reason = GetLastError();
        if (!parent || (reason != ERROR_PATH_NOT_FOUND && reason != ERROR_FILE_NOT_FOUND)) return 0;
        wchar_t *p = wcsrchr(path, L'\\');
        if (!p || !p[1]) return 0;
        if (p == path+(path[1] == L':' ? 2 : 6)) ++p; /* Keep the drive root intact. */
        *p = 0;
    }
}

int SpRoots(const char *game, const char *output)
{
    wchar_t a[SP_PATH], b[SP_PATH], x[SP_PATH], y[SP_PATH];
    if (!SpAbsolute(game) || !SpAbsolute(output) || !SpFolderPath(a, SP_PATH, game) ||
        !SpFolderPath(b, SP_PATH, output) ||
        wcslen(b)+23 > 980) return 0;
    if (!Resolve(a, x, 0) || !Resolve(b, y, 1)) return 0;
    size_t n = wcslen(x);
    return _wcsnicmp(x, y, n) || (y[n] && y[n] != L'\\');
}

int SpEnsureDirectory(const char *path)
{
    wchar_t wide[SP_PATH];
    if (!SpAbsolute(path) || !SpFolderPath(wide, SP_PATH, path)) return 0;
    for (wchar_t *p = wide+(wide[1] == L':' ? 3 : 7);; ++p) {
        if (*p != L'\\' && *p) continue;
        wchar_t next = *p;
        *p = 0;
        DWORD attr = GetFileAttributesW(wide);
        if (attr == INVALID_FILE_ATTRIBUTES) {
            if (!CreateDirectoryW(wide, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return 0;
            attr = GetFileAttributesW(wide);
        }
        if (attr == INVALID_FILE_ATTRIBUTES) return 0;
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) return -1;
        if (!next) return (attr & FILE_ATTRIBUTE_REPARSE_POINT) ? -1 : 1;
        *p = next;
    }
}

int SpRegular(const char *path)
{
    wchar_t wide[SP_PATH];
    if (!SpDiskPath(wide, SP_PATH, path)) return 0;
    DWORD attr = GetFileAttributesW(wide);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

int SpExecutable(const char *path) { return SpRegular(path); }

int SpStamp(const char *home, int64_t *stamp)
{
    SpPath path;
    wchar_t wide[SP_PATH];
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!SpJoin(path, home, "campaign-local/current.sp") || !SpDiskPath(wide, SP_PATH, path) ||
        !GetFileAttributesExW(wide, GetFileExInfoStandard, &data) ||
        (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return 0;
    ULARGE_INTEGER t = {.LowPart = data.ftLastWriteTime.dwLowDateTime,
                        .HighPart = data.ftLastWriteTime.dwHighDateTime};
    uint64_t ticks = t.QuadPart - UINT64_C(116444736000000000);
    if (ticks > INT64_MAX/100) return 0;
    *stamp = ticks*100;
    return 1;
}

int SpLockProfile(SpLock *lock, const char *home)
{
    SpPath path;
    wchar_t wide[SP_PATH];
    if (!SpJoin(path, home, "playing.lock") || !SpDiskPath(wide, SP_PATH, path)) return -1;
    /* Deny other writers until the last inherited handle closes. A
       byte-range lock alone belongs to the controller process. */
    SECURITY_ATTRIBUTES attr = {sizeof(attr), NULL, TRUE};
    HANDLE h = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
                           &attr, OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_SHARING_VIOLATION ? 0 : -1;
    if (!Plain(h, 0)) { CloseHandle(h); return -1; }
    lock->handle = (intptr_t)h;
    return 1;
}

void SpUnlockProfile(SpLock *lock)
{
    CloseHandle((HANDLE)lock->handle);
}

int SpLocalFile(const char *path, SpBuffer *out, unsigned limit)
{
    wchar_t wide[SP_PATH];
    if (!SpDiskPath(wide, SP_PATH, path)) return -1;
    HANDLE h = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND ? 0 : -1;
    LARGE_INTEGER size;
    int ok = Plain(h, 0) && GetFileSizeEx(h, &size) && size.QuadPart >= 0 && size.QuadPart <= limit;
    while (ok) {
        char block[16384];
        DWORD n;
        if (!ReadFile(h, block, sizeof(block), &n, NULL) || out->size + n > limit) { ok = 0; break; }
        if (!n) break;
        SpBytes(out, block, n);
        if (out->failed) ok = 0;
    }
    CloseHandle(h);
    if (!ok) return -1;
    SpBytes(out, "", 1);
    if (out->failed) return -1;
    --out->size;
    return 1;
}

int SpWriteLocal(const char *path, const void *bytes, size_t size)
{
    wchar_t wide[SP_PATH], tmp[SP_PATH];
    if (!SpDiskPath(wide, SP_PATH, path) || wcslen(wide)+32 >= SP_PATH || size > UINT32_MAX) return 0;
    for (unsigned i = 0; i < 128; ++i) {
        swprintf(tmp, SP_PATH, L"%ls.%lu.%u.tmp", wide, GetCurrentProcessId(), i);
        if (!SpExtendPath(tmp, SP_PATH, 0)) return 0;
        HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS) continue;
            return 0;
        }
        DWORD n;
        int ok = WriteFile(h, bytes, (DWORD)size, &n, NULL) && n == size && FlushFileBuffers(h);
        if (CloseHandle(h) && ok && MoveFileExW(tmp, wide, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return 1;
        DeleteFileW(tmp);
        return 0;
    }
    return 0;
}

int SpNewRun(SpPath run, const char *output)
{
    wchar_t wide[SP_PATH];
    for (unsigned i = 0; i < 128; ++i) {
        char name[64];
        snprintf(name, sizeof(name), "campaign-%lu-%lu-%u", GetCurrentProcessId(), GetTickCount(), i);
        if (!SpJoin(run, output, name) || !SpFolderPath(wide, SP_PATH, run)) return 0;
        if (CreateDirectoryW(wide, NULL)) return 1;
        if (GetLastError() != ERROR_ALREADY_EXISTS) return 0;
    }
    return 0;
}

void SpCollectRuns(const char *output)
{
    SpPath pattern, name;
    wchar_t wide[SP_PATH];
    if (!SpJoin(pattern, output, "campaign-*") || !SpDiskPath(wide, SP_PATH, pattern)) return;
    WIN32_FIND_DATAW entry;
    HANDLE list = FindFirstFileW(wide, &entry);
    if (list == INVALID_HANDLE_VALUE) return;
    do {
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            !(entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && SpUtf8(name, entry.cFileName))
            SpCollectEntry(output, name);
    } while (FindNextFileW(list, &entry));
    FindClose(list);
}

static void Retire(const wchar_t *path, unsigned depth)
{
    size_t n = wcslen(path);
    if (depth > 32 || n+MAX_PATH+2 >= SP_PATH) return;
    HANDLE h = CreateFileW(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    if (!Plain(h, 1)) { CloseHandle(h); return; }
    wchar_t child[SP_PATH];
    wcscpy(child, path);
    wcscpy(child+n, L"\\*");
    WIN32_FIND_DATAW entry;
    HANDLE list = FindFirstFileW(child, &entry);
    if (list != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(entry.cFileName, L".") || !wcscmp(entry.cFileName, L"..")) continue;
            int folder = !!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
            wcscpy(child, path);
            child[n] = L'\\';
            wcscpy(child+n+1, entry.cFileName);
            if (!SpExtendPath(child, SP_PATH, folder)) continue;
            if (!folder) DeleteFileW(child);
            else if (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) RemoveDirectoryW(child);
            else Retire(child, depth+1);
        } while (FindNextFileW(list, &entry));
        FindClose(list);
    }
    CloseHandle(h);
    RemoveDirectoryW(path);
}

void SpRetireRun(const char *run)
{
    const char *leaf = strrchr(run, '/');
    wchar_t wide[SP_PATH];
    if (leaf && !strncmp(leaf, "/campaign-", 10) && SpFolderPath(wide, SP_PATH, run)) Retire(wide, 0);
}
