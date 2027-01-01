/* Open only fixed leaf names below a real, caller-supplied profile root.
   Serialize publishers on the directory so a stale temporary is harmless. */
typedef int SaveDir;
static int Directory(SaveDir *result, const char *home, int create)
{
    int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    int root = open(home, flags);
    if (root < 0)
        return 0;
    if (create && mkdirat(root, PROFILE, 0700) && errno != EEXIST) {
        close(root);
        return 0;
    }
    int dir = openat(root, PROFILE, flags);
    int err = errno;
    close(root);
    errno = err;
    if (dir < 0) return 0;
    if (create && flock(dir, LOCK_EX)) {
        close(dir);
        return 0;
    }
    *result = dir;
    return 1;
}


static void CloseDir(SaveDir *dir) { close(*dir); }

static int OpenSave(SaveDir *dir, const char *name)
{
    return openat(*dir, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
}

static int Archive(SaveDir *dir, const char *name)
{
    if (!linkat(*dir, CURRENT, *dir, name, 0)) return !fsync(*dir);
    if (errno == EEXIST) return 0;
    int copy = openat(*dir, name, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (copy < 0) return 0;
    int source = OpenSave(dir, CURRENT);
    int ok = CopyVerified(source, copy);
    if (source >= 0) close(source);
    if (close(copy) || fsync(*dir)) ok = 0;
    if (!ok) unlinkat(*dir, name, 0);
    return ok;
}

static int Store(SaveDir *folder, const SpBuffer *file, int rotate)
{
    int dir = *folder;
    unlinkat(dir, TEMP, 0);
    int fd = openat(dir, TEMP, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0)
        return 0;
    size_t n = 0;
    while (n < file->size) {
        ssize_t sent = write(fd, file->data + n, file->size - n);
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent <= 0)
            break;
        n += sent;
    }
    int ok = n == file->size && !fsync(fd);
    if (close(fd))
        ok = 0;
    if (ok && rotate) {
        unlinkat(dir, BACKUP, 0);
        ok = Archive(folder, BACKUP) && !renameat(dir, BACKUP, dir, PREVIOUS);
        unlinkat(dir, BACKUP, 0);
    }
    if (ok)
        ok = !renameat(dir, TEMP, dir, CURRENT);
    if (!ok)
        unlinkat(dir, TEMP, 0);
    else
        (void)fsync(dir);
    return ok;
}
