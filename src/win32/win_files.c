#include "cod2_platform.h"
#if COD2_WINDOWS_NATIVE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>
#include "win_paths.h"
#include "win_files.h"

struct Win_Directory {
    HANDLE find;
    WIN32_FIND_DATAW data;
    struct Win_DirectoryEntry entry;
    int first;
};

static void FileError(void)
{
    DWORD error = GetLastError();
    errno = (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) ? ENOENT :
        (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS) ? EEXIST : EACCES;
}

/* Free bytes for this account on the disk that holds the file's folder, or -1
 * when it cannot be read. Used before a server download is written. */
long long Sys_DiskFreeBytes(const char *path)
{
    char folder[1024];
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    size_t length;
    ULARGE_INTEGER available;
    wchar_t *os;
    BOOL ok;

    if (backslash && (!slash || backslash > slash))
        slash = backslash;
    length = slash ? (size_t)(slash - path) : 0;
    if (!length || length >= sizeof(folder))
        return -1;
    memcpy(folder, path, length);
    folder[length] = '\0';
    os = Win_OSPath(folder, 1);
    if (!os)
        return -1;
    ok = GetDiskFreeSpaceExW(os, &available, NULL, NULL);
    free(os);
    return ok ? (long long)available.QuadPart : -1;
}

Win_Directory *Win_OpenDirectory(const char *path)
{
    wchar_t *folder = Win_OSPath(path, 0);
    if (!folder) return NULL;
    size_t length = wcslen(folder);
    wchar_t *pattern = realloc(folder, (length + 3) * sizeof(*pattern));
    if (!pattern) { free(folder); return NULL; }
    wcscpy(pattern + length, length && pattern[length - 1] == L'\\' ? L"*" : L"\\*");
    Win_Directory *directory = malloc(sizeof(*directory));
    if (directory) {
        directory->find = FindFirstFileW(pattern, &directory->data);
        directory->first = 1;
        if (directory->find == INVALID_HANDLE_VALUE) {
            FileError();
            free(directory);
            directory = NULL;
        }
    }
    free(pattern);
    return directory;
}

struct Win_DirectoryEntry *Win_ReadDirectory(Win_Directory *directory)
{
    for (;;) {
        if (directory->first) directory->first = 0;
        else if (!FindNextFileW(directory->find, &directory->data)) {
            if (GetLastError() != ERROR_NO_MORE_FILES) FileError();
            return NULL;
        }
        if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, directory->data.cFileName,
                                -1, directory->entry.d_name, sizeof(directory->entry.d_name), NULL, NULL))
            return &directory->entry;
    }
}

int Win_CloseDirectory(Win_Directory *directory)
{
    int ok = FindClose(directory->find);
    free(directory);
    return ok ? 0 : -1;
}

/* Reject writes through existing hard links as well as reparse points. */
static int SafeFile(const wchar_t *path)
{
    BY_HANDLE_FILE_INFORMATION info;
    HANDLE file = CreateFileW(path, FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    int ok = GetFileInformationByHandle(file, &info) && info.nNumberOfLinks == 1 &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY));
    CloseHandle(file);
    return ok;
}

#if defined(COD2_CODX_147) && COD2_CODX_147
static FILE *HistoryStream(HANDLE file, int flags, const char *mode);

#endif
FILE *Win_FileOpen(const char *path, const char *mode)
{
    int writing = mode[0] != 'r' || strchr(mode, '+') != NULL;
    wchar_t *filename = Win_OSPath(path, writing);
    wchar_t *wideMode = Win_UTF16(mode);
    FILE *file = NULL;
    if (filename && wideMode) {
#if defined(COD2_CODX_147) && COD2_CODX_147
        /* A running client keeps the old archive handle when another
           installation atomically replaces its copy of the IWD. */
        const wchar_t *ext = wcsrchr(filename,L'.');
        if (!strcmp(mode, "wbx")) {
            /* Older CRTs can ignore the exclusive marker. A config backup
               must never truncate a name already in use. */
            HANDLE h = CreateFileW(filename, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
            if (h == INVALID_HANDLE_VALUE) FileError();
            else file = HistoryStream(h, _O_WRONLY, "wb");
        } else if (ext && !_wcsicmp(ext,L".iwd") && !strcmp(mode,"rb")) {
            HANDLE h = CreateFileW(filename,GENERIC_READ,FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
            if (h == INVALID_HANDLE_VALUE) FileError();
            else file = HistoryStream(h,_O_RDONLY,"rb");
        } else
#endif
        if (!writing || SafeFile(filename)) file = _wfopen(filename, wideMode);
        else errno = EACCES;
    }
    free(filename);
    free(wideMode);
    return file;
}

int Win_OpenWrite(const char *path)
{
    wchar_t *filename = Win_OSPath(path, 1);
    int file = -1;
    if (filename) {
        if (SafeFile(filename)) file = _wopen(filename, _O_CREAT | _O_TRUNC | _O_WRONLY | _O_BINARY,
                                              _S_IREAD | _S_IWRITE);
        else errno = EACCES;
        free(filename);
    }
    return file;
}

int Win_Stat(const char *path, struct stat *status)
{
    wchar_t *filename = Win_OSPath(path, 0);
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!filename) return -1;
    int ok = GetFileAttributesExW(filename, GetFileExInfoStandard, &data);
    if (!ok) FileError();
    memset(status, 0, sizeof(*status));
    if (ok && (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        BY_HANDLE_FILE_INFORMATION info;
        HANDLE folder = CreateFileW(filename, FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (folder != INVALID_HANDLE_VALUE) {
            if (GetFileInformationByHandle(folder, &info)) {
                status->st_dev = info.dwVolumeSerialNumber;
                status->st_ino = info.nFileIndexLow ^ info.nFileIndexHigh;
            }
            CloseHandle(folder);
        }
    }
    free(filename);
    if (!ok) return -1;
    status->st_mode = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? _S_IFDIR : _S_IFREG;
    status->st_mode |= _S_IREAD;
    if (!(data.dwFileAttributes & FILE_ATTRIBUTE_READONLY)) status->st_mode |= _S_IWRITE;
    status->st_size = ((uint64_t)data.nFileSizeHigh << 32) | data.nFileSizeLow;
    ULARGE_INTEGER time;
    time.LowPart = data.ftLastWriteTime.dwLowDateTime;
    time.HighPart = data.ftLastWriteTime.dwHighDateTime;
    if (time.QuadPart >= 116444736000000000ULL)
        status->st_mtime = (time.QuadPart - 116444736000000000ULL) / 10000000;
    return 0;
}

int Win_Access(const char *path, int mode)
{
    struct stat status;
    if (Win_Stat(path, &status)) return -1;
    if (!(mode & 2) || (status.st_mode & _S_IWRITE)) return 0;
    errno = EACCES;
    return -1;
}

int Win_Mkdir(const char *path)
{
    wchar_t *directory = Win_OSPath(path, 1);
    if (!directory) return -1;
    int ok = CreateDirectoryW(directory, NULL);
    if (!ok) FileError();
    free(directory);
    return ok ? 0 : -1;
}

int Win_Rmdir(const char *path)
{
    wchar_t *directory = Win_OSPath(path, 1);
    if (!directory) return -1;
    int ok = RemoveDirectoryW(directory);
    if (!ok) FileError();
    free(directory);
    return ok ? 0 : -1;
}

int Win_Remove(const char *path)
{
    wchar_t *filename = Win_OSPath(path, 1);
    if (!filename) return -1;
    int ok = DeleteFileW(filename);
    if (!ok) FileError();
    free(filename);
    return ok ? 0 : -1;
}

int Win_Move(const char *from, const char *to, unsigned long flags)
{
    wchar_t *source = Win_OSPath(from, 1), *target = Win_OSPath(to, 1);
    int ok = source && target && MoveFileExW(source, target, flags);
    if (source && target && !ok) FileError();
    free(source);
    free(target);
    return ok;
}

int Win_Rename(const char *from, const char *to)
{
    return Win_Move(from, to, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
}

int Win_MakeWritable(const char *path)
{
    wchar_t *filename = Win_OSPath(path, 1);
    if (!filename) return 0;
    DWORD attributes = GetFileAttributesW(filename);
    int ok = attributes != INVALID_FILE_ATTRIBUTES && SafeFile(filename) &&
        (!(attributes & FILE_ATTRIBUTE_READONLY) || SetFileAttributesW(filename, attributes & ~FILE_ATTRIBUTE_READONLY));
    free(filename);
    return ok;
}

static wchar_t *recordPaths[8];
static int recordPathCount;

int Win_PrepareRecords(const char *parent, const char *folder, const char *const *names, int count)
{
    if (count > (int)(sizeof(recordPaths) / sizeof(recordPaths[0])) ||
        (parent && Win_Mkdir(parent) && errno != EEXIST) || (Win_Mkdir(folder) && errno != EEXIST))
        return 0;
    wchar_t *root = Win_OSPath(folder, 1);
    if (!root) return 0;
    for (int i = 0; i < count; ++i) {
        wchar_t *name = Win_UTF16(names[i]);
        size_t size = wcslen(root) + (name ? wcslen(name) : 0) + 2;
        wchar_t *path = name ? malloc(size * sizeof(*path)) : NULL;
        if (path) swprintf(path, size, L"%ls\\%ls", root, name);
        free(name);
        if (!path || !SafeFile(path)) {
            free(path);
            break;
        }
        recordPaths[recordPathCount++] = path;
    }
    free(root);
    return recordPathCount > 0;
}

/* One that is not there, or the one written longest ago. */
int Win_OldestRecord(void)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    FILETIME oldest = {0};
    int found = 0;
    for (int i = 0; i < recordPathCount; ++i) {
        if (!GetFileAttributesExW(recordPaths[i], GetFileExInfoStandard, &data)) return i;
        if (!i || CompareFileTime(&data.ftLastWriteTime, &oldest) < 0) {
            oldest = data.ftLastWriteTime;
            found = i;
        }
    }
    return found;
}

void *Win_OpenRecord(int index)
{
    HANDLE file = CreateFileW(recordPaths[index], GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    return file == INVALID_HANDLE_VALUE ? NULL : file;
}

void Win_WriteRecord(void *file, const char *data, int length)
{
    DWORD written;
    WriteFile(file, data, (DWORD)length, &written, NULL);
}

void Win_CloseRecord(void *file)
{
    CloseHandle(file);
}

static HANDLE OpenHistoryFile(const char *path, DWORD access, DWORD share, DWORD disposition)
{
    wchar_t *name = Win_OSPath(path, !!(access & GENERIC_WRITE));
    if (!name) {
        SetLastError(ERROR_ACCESS_DENIED);
        return INVALID_HANDLE_VALUE;
    }
    HANDLE file = CreateFileW(name, access, share, NULL, disposition, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    DWORD error = GetLastError();
    free(name);
    if (file == INVALID_HANDLE_VALUE) {
        SetLastError(error);
        return file;
    }
    BY_HANDLE_FILE_INFORMATION info;
    if (GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info) ||
        info.nNumberOfLinks != 1 || (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        CloseHandle(file);
        SetLastError(ERROR_ACCESS_DENIED);
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

/* Takes ownership of file, even if creating the stream fails. */
static FILE *HistoryStream(HANDLE file, int flags, const char *mode)
{
    int fd = _open_osfhandle((intptr_t)file, flags | _O_BINARY);
    if (fd < 0) {
        CloseHandle(file);
        return NULL;
    }
    FILE *stream = _fdopen(fd, mode);
    if (!stream) _close(fd);
    return stream;
}

void Win_RewriteMatchHistory(int (*writeHistory)(FILE *, FILE *, const char *), const char *reason)
{
    const char *history = "main/stats/matches.jsonl";
    char temporary[96];
    if ((Win_Mkdir("main") && errno != EEXIST) || (Win_Mkdir("main/stats") && errno != EEXIST))
        return;
    HANDLE lock = OpenHistoryFile("main/stats/.matches.lock", GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_ALWAYS);
    if (lock == INVALID_HANDLE_VALUE) return;
    OVERLAPPED range = {0};
    FILE *input = NULL;
    if (!LockFileEx(lock, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &range)) goto done;

    HANDLE file = OpenHistoryFile(history, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING);
    if (file != INVALID_HANDLE_VALUE) {
        input = HistoryStream(file, _O_RDONLY, "rb");
        if (!input) goto done;
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        goto done;
    }
    snprintf(temporary, sizeof(temporary), "main/stats/.matches-%lu-%llu.tmp",
             (unsigned long)GetCurrentProcessId(), (unsigned long long)GetTickCount64());
    file = OpenHistoryFile(temporary, GENERIC_WRITE, 0, CREATE_NEW);
    if (file == INVALID_HANDLE_VALUE) goto done;
    FILE *output = HistoryStream(file, _O_WRONLY, "wb");
    int complete = output && writeHistory(input, output, reason);
    if (output && fclose(output)) complete = 0;
    if (input) {
        fclose(input);
        input = NULL;
    }
    if (complete)
        Win_Move(temporary, history, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    Win_Remove(temporary);
done:
    if (input) fclose(input);
    CloseHandle(lock);
}
#endif
