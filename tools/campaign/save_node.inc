/* Node workers use the caller's private profile through NODERAWFS.
   Node has no directory-descriptor API. Validate each fixed component
   before opening and use an exclusive writer file for the rotation. */
#include <emscripten.h>
#include <limits.h>
typedef struct { char path[PATH_MAX]; int locked; } SaveDir;

static void Leaf(const SaveDir *dir, const char *name, char *path)
{
    strcpy(path, dir->path);
    strcat(path, "/");
    strcat(path, name);
}

static void CloseDir(SaveDir *dir)
{
    if (dir->locked) {
        char lock[PATH_MAX];
        Leaf(dir, "writer.lock", lock);
        unlink(lock);
    }
}

static int Directory(SaveDir *dir, const char *home, int create)
{
    dir->locked = 0;
    struct stat st;
    if (strlen(home) > PATH_MAX - 48 || lstat(home, &st) || !S_ISDIR(st.st_mode)) {
        errno = EIO;
        return 0;
    }
    snprintf(dir->path, sizeof(dir->path), "%s/" PROFILE, home);
    if (create && mkdir(dir->path, 0700) && errno != EEXIST) return 0;
    if (lstat(dir->path, &st)) return 0;
    if (!S_ISDIR(st.st_mode)) {
        errno = EIO;
        return 0;
    }
    if (create) {
        char lock[PATH_MAX];
        Leaf(dir, "writer.lock", lock);
        int fd = open(lock, O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd < 0) return 0;
        close(fd);
        dir->locked = 1;
    }
    return 1;
}

static int OpenSave(SaveDir *dir, const char *name)
{
    char path[PATH_MAX];
    Leaf(dir, name, path);
    struct stat st;
    if (lstat(path, &st)) return -1;
    if (!S_ISREG(st.st_mode)) {
        errno = EIO;
        return -1;
    }
    return open(path, O_RDONLY);
}

static int Archive(SaveDir *dir, const char *name)
{
    char current[PATH_MAX], archive[PATH_MAX];
    Leaf(dir, CURRENT, current);
    Leaf(dir, name, archive);
    if (!link(current, archive)) return 1;
    if (errno == EEXIST) return 0;
    int copy = open(archive, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (copy < 0) return 0;
    int source = OpenSave(dir, CURRENT);
    int ok = CopyVerified(source, copy);
    if (source >= 0) close(source);
    if (close(copy)) ok = 0;
    if (!ok) unlink(archive);
    return ok;
}

#if SP_BROWSER_WINDOW
#include "browser/store.inc"
#else
EM_JS(int, NodeStore, (const char *folder, const unsigned char *data, size_t size, int rotate), {
    const fs = require('fs');
    const base = UTF8ToString(folder) + '/';
    const temp = base + 'pending.sp', backup = base + 'backup.sp', current = base + 'current.sp';
    function remove(path) {
        try { fs.unlinkSync(path); } catch (e) { if (e.code !== 'ENOENT') throw e; }
    }
    try {
        remove(temp);
        const fd = fs.openSync(temp, 'wx', 384);
        try {
            fs.writeFileSync(fd, HEAPU8.subarray(data, data + size));
            fs.fsyncSync(fd);
        } finally { fs.closeSync(fd); }
        if (rotate) {
            remove(backup);
            try { fs.linkSync(current, backup); }
            catch (e) {
                fs.copyFileSync(current, backup, fs.constants.COPYFILE_EXCL);
                const fd = fs.openSync(backup, 'r+');
                try { fs.fsyncSync(fd); } finally { fs.closeSync(fd); }
                if (!fs.readFileSync(current).equals(fs.readFileSync(backup))) throw e;
            }
            fs.renameSync(backup, base + 'previous.sp');
        }
        fs.renameSync(temp, current);
        return 1;
    } catch (e) {
        try { remove(temp); remove(backup); } catch (ignored) {}
        return 0;
    }
})

static int Store(SaveDir *dir, const SpBuffer *file, int rotate)
{
    return NodeStore(dir->path, file->data, file->size, rotate);
}
#endif
