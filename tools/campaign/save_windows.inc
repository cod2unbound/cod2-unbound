/* Pin the private directories against rename and reject reparse points.
   The temporary lock is released by Windows even if a writer crashes. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include "win_long.h"

typedef struct {
    HANDLE root, folder, lock;
    wchar_t path[1024];
} SaveDir;

static int Plain(HANDLE handle, int directory)
{
    BY_HANDLE_FILE_INFORMATION info;
    return handle != INVALID_HANDLE_VALUE && GetFileType(handle) == FILE_TYPE_DISK &&
        GetFileInformationByHandle(handle, &info) &&
        !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        !!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

static void CloseDir(SaveDir *dir)
{
    if (dir->lock != INVALID_HANDLE_VALUE) CloseHandle(dir->lock);
    if (dir->folder != INVALID_HANDLE_VALUE) CloseHandle(dir->folder);
    if (dir->root != INVALID_HANDLE_VALUE) CloseHandle(dir->root);
}

static HANDLE Pin(const wchar_t *path)
{
    return CreateFileW(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
}

static void Leaf(const SaveDir *dir, const char *name, wchar_t *path)
{
    wcscpy(path, dir->path);
    wchar_t *p = path + wcslen(path);
    *p++ = L'\\';
    while (*name) *p++ = *name++;
    *p = 0;
    /* Directory caps the base at 980, leaving space for the prefix. */
    SpExtendPath(path, 1024, 0);
}

static int Directory(SaveDir *dir, const char *home, int create)
{
    *dir = (SaveDir){INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE, {0}};
    errno = EIO;
    wchar_t root[1024];
    if (!SpFolderPath(root, 1024, home)) return 0;
    DWORD length;
    if (SpAbsolute(home)) {
        length = (DWORD)wcslen(root);
        wcscpy(dir->path, root);
    } else length = GetFullPathNameW(root, 1024, dir->path, NULL);
    if (!length || length > 980) return 0;
    dir->root = Pin(dir->path);
    if (!Plain(dir->root, 1)) goto fail;
    wcscat(dir->path, L"\\campaign-local");
    if (!SpExtendPath(dir->path, 1024, 1)) goto fail;
    if (create && !CreateDirectoryW(dir->path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        goto fail;
    dir->folder = Pin(dir->path);
    if (dir->folder == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND)
        errno = ENOENT;
    if (!Plain(dir->folder, 1)) goto fail;
    if (create) {
        wchar_t lock[1024];
        Leaf(dir, "writer.lock", lock);
        dir->lock = CreateFileW(lock, GENERIC_WRITE | DELETE, 0, NULL, CREATE_NEW,
                               FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (dir->lock == INVALID_HANDLE_VALUE) goto fail;
    }
    return 1;
fail:
    CloseDir(dir);
    return 0;
}

static int OpenSave(SaveDir *dir, const char *name)
{
    wchar_t path[1024];
    Leaf(dir, name, path);
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        errno = GetLastError() == ERROR_FILE_NOT_FOUND ? ENOENT : EIO;
        return -1;
    }
    int fd = Plain(h, 0) ? _open_osfhandle((intptr_t)h, _O_RDONLY | _O_BINARY) : -1;
    if (fd < 0) {
        CloseHandle(h);
        errno = EIO;
    }
    return fd;
}

static int Archive(SaveDir *dir, const char *name)
{
    wchar_t current[1024], archive[1024];
    Leaf(dir, CURRENT, current);
    Leaf(dir, name, archive);
    if (CreateHardLinkW(archive, current, NULL)) return 1;
    DWORD error = GetLastError();
    if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS) {
        errno = EEXIST;
        return 0;
    }
    int copy = _wopen(archive, _O_BINARY | _O_RDWR | _O_CREAT | _O_EXCL, _S_IREAD | _S_IWRITE);
    if (copy < 0) return 0;
    int source = OpenSave(dir, CURRENT);
    int ok = CopyVerified(source, copy);
    if (source >= 0) close(source);
    if (close(copy)) ok = 0;
    if (!ok) DeleteFileW(archive);
    return ok;
}

static int Store(SaveDir *dir, const SpBuffer *file, int rotate)
{
    wchar_t temp[1024], current[1024], backup[1024], previous[1024];
    Leaf(dir, TEMP, temp);
    Leaf(dir, CURRENT, current);
    Leaf(dir, BACKUP, backup);
    Leaf(dir, PREVIOUS, previous);
    DeleteFileW(temp);
    HANDLE h = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD n;
    int ok = WriteFile(h, file->data, file->size, &n, NULL) && n == file->size && FlushFileBuffers(h);
    if (!CloseHandle(h)) ok = 0;
    DWORD flags = MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH;
    if (ok && rotate) {
        DeleteFileW(backup);
        ok = Archive(dir, BACKUP) && MoveFileExW(backup, previous, flags);
        DeleteFileW(backup);
    }
    if (ok) ok = MoveFileExW(temp, current, flags);
    if (!ok) DeleteFileW(temp);
    return ok;
}
