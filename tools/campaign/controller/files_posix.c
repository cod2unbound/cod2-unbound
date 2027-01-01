/* The controller and each live client share the profile lock.
   All files read from a run folder are regular files with bounded sizes. */
#include "files.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

int SpRoots(const char *game, const char *output)
{
    if (*game != '/' || *output != '/' || strlen(game) >= 160 ||
        strlen(output) + sizeof("/campaign-XXXXXXXX") > 160) return 0;
    char data[PATH_MAX], resolved[PATH_MAX], parent[SP_PATH];
    if (!realpath(game, data)) return 0;
    strcpy(parent, output);
    while (!realpath(parent, resolved)) {
        char *p = strrchr(parent, '/');
        if (errno != ENOENT || !p || !strcmp(p, "/..") || !strcmp(p, "/.")) return 0;
        p[p == parent] = 0;
    }
    size_t n = strlen(data);
    return n > 1 && (strncmp(data, resolved, n) || (resolved[n] && resolved[n] != '/'));
}

int SpEnsureDirectory(const char *path)
{
    struct stat s;
    if (!lstat(path, &s)) return S_ISDIR(s.st_mode) ? 1 : -1;
    if (errno == ENOTDIR) return -1;
    if (errno != ENOENT || !*path || strlen(path) >= SP_PATH) return 0;
    char parent[SP_PATH];
    strcpy(parent, path);
    char *p = strrchr(parent, '/');
    if (!p) return 0;
    if (p != parent) {
        *p = 0;
        if (stat(parent, &s)) {
            int result = SpEnsureDirectory(parent);
            if (result != 1) return result;
        }
    }
    if (mkdir(path, 0700) && errno != EEXIST) return 0;
    if (lstat(path, &s)) return 0;
    return S_ISDIR(s.st_mode) ? 1 : -1;
}

int SpRegular(const char *path)
{
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode);
}

int SpExecutable(const char *path)
{
    return SpRegular(path) && !access(path, X_OK);
}

int SpStamp(const char *home, int64_t *stamp)
{
    SpPath path;
    struct stat st;
    if (!SpJoin(path, home, "campaign-local/current.sp") || lstat(path, &st) || !S_ISREG(st.st_mode)) return 0;
#ifdef __APPLE__
    struct timespec when = st.st_mtimespec;
#else
    struct timespec when = st.st_mtim;
#endif
    if (when.tv_sec < 0 || when.tv_sec > (INT64_MAX - when.tv_nsec)/1000000000) return 0;
    *stamp = (int64_t)when.tv_sec * 1000000000 + when.tv_nsec;
    return 1;
}

int SpLockProfile(SpLock *lock, const char *home)
{
    SpPath path;
    if (!SpJoin(path, home, "playing.lock")) return -1;
    int fd = open(path, O_CLOEXEC | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_RDWR, 0600);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) { close(fd); return -1; }
    if (flock(fd, LOCK_EX | LOCK_NB)) {
        int result = errno == EWOULDBLOCK ? 0 : -1;
        close(fd);
        return result;
    }
    /* flock belongs to the open file description. Give the client an
       inheritable descriptor outside stdio, even if stdin was closed.
       Only the last close releases the profile after a controller crash. */
    lock->handle = fcntl(fd, F_DUPFD, 3);
    close(fd);
    if (lock->handle < 0) return -1;
    return 1;
}

void SpUnlockProfile(SpLock *lock)
{
    close((int)lock->handle);
}

int SpLocalFile(const char *path, SpBuffer *out, unsigned limit)
{
    int fd = open(path, O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | O_RDONLY);
    if (fd < 0) return errno == ENOENT ? 0 : -1;
    struct stat st;
    int ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 && st.st_size <= limit;
    while (ok) {
        char block[16384];
        ssize_t n = read(fd, block, sizeof(block));
        if (n < 0 && errno == EINTR) continue;
        if (!n) break;
        if (n < 0 || out->size + n > limit) { ok = 0; break; }
        SpBytes(out, block, n);
        if (out->failed) ok = 0;
    }
    close(fd);
    if (!ok) return -1;
    SpBytes(out, "", 1);
    if (out->failed) return -1;
    --out->size;
    return 1;
}

int SpWriteLocal(const char *path, const void *bytes, size_t size)
{
    SpPath tmp;
    if (strlen(path) + sizeof(".XXXXXX") > sizeof(tmp)) return 0;
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path);
    int fd = mkstemp(tmp);
    if (fd < 0) return 0;
    size_t written = 0;
    while (written < size) {
        ssize_t n = write(fd, (const char *)bytes + written, size-written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        written += n;
    }
    int ok = written == size && !fsync(fd);
    if (close(fd) || !ok || rename(tmp, path)) {
        unlink(tmp);
        return 0;
    }
    return 1;
}

int SpNewRun(SpPath run, const char *output)
{
    return SpJoin(run, output, "campaign-XXXXXX") && mkdtemp(run);
}

void SpCollectRuns(const char *output)
{
    DIR *dir = opendir(output);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        struct stat st;
        if (!strncmp(entry->d_name, "campaign-", 9) &&
            !fstatat(dirfd(dir), entry->d_name, &st, AT_SYMLINK_NOFOLLOW) && S_ISDIR(st.st_mode))
            SpCollectEntry(output, entry->d_name);
    }
    closedir(dir);
}

static void Retire(int parent, const char *name, unsigned depth)
{
    if (depth > 32) return;
    int fd = openat(parent, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_DIRECTORY);
    if (fd < 0) {
        if (depth) unlinkat(parent, name, 0);
        return;
    }
    DIR *dir = fdopendir(fd);
    if (!dir) { close(fd); return; }
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        Retire(fd, entry->d_name, depth+1);
    }
    closedir(dir);
    unlinkat(parent, name, AT_REMOVEDIR);
}

void SpRetireRun(const char *run)
{
    const char *leaf = strrchr(run, '/');
    if (leaf && !strncmp(leaf, "/campaign-", 10)) Retire(AT_FDCWD, run, 0);
}
