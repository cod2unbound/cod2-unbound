/* Private campaign storage for the offline probe. No game filesystem calls. */
#include "save.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

void SpBytes(SpBuffer *b, const void *src, size_t n)
{
    if (!n || b->failed)
        return;
    if (!src || n > SP_SAVE_LIMIT - b->size) {
        b->failed = 1;
        return;
    }
    if (b->size + n > b->capacity) {
        size_t cap = b->capacity ? b->capacity : 256;
        while (cap < b->size + n)
            cap *= 2;
        if (cap > SP_SAVE_LIMIT)
            cap = SP_SAVE_LIMIT;
        void *next = realloc(b->data, cap);
        if (!next) {
            b->failed = 1;
            return;
        }
        b->data = next;
        b->capacity = cap;
    }
    memcpy(b->data + b->size, src, n);
    b->size += n;
}

void SpNumber(SpBuffer *b, uint32_t v)
{
    unsigned char p[] = {v, v >> 8, v >> 16, v >> 24};
    SpBytes(b, p, sizeof(p));
}

uint32_t SpWord(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

void SpString(SpBuffer *b, const char *s)
{
    size_t n = s ? strlen(s) : 0;
    SpNumber(b, s ? n : UINT32_MAX);
    SpBytes(b, s, n);
}

void SpClear(SpBuffer *b)
{
    free(b->data);
    *b = (SpBuffer){0};
}

void SpDiscard(SpSave *save)
{
    SpClear(&save->progress);
    SpClear(&save->inputs);
    SpClear(&save->state);
    SpClear(&save->staged);
    *save = (SpSave){0};
}

const char *SpMessage(SpResult r)
{
    switch (r) {
    case SP_OK: return "Checkpoint ready.";
    case SP_MISSING: return "No checkpoint yet.";
    case SP_DAMAGED: return "This checkpoint is damaged.";
    case SP_VERSION: return "This checkpoint needs a different version of the game.";
    case SP_MAP: return "This checkpoint belongs to another mission.";
    case SP_CONTENT: return "The game files have changed.";
    case SP_CHOICE: return "That choice is not available here.";
    case SP_DIVERGED: return "The mission no longer matches this checkpoint.";
    default: return "Could not access the campaign profile.";
    }
}

#define PROFILE "campaign-local"
#define CURRENT "current.sp"
#define PREVIOUS "previous.sp"
#define TEMP "pending.sp"
#define BACKUP "backup.sp"
enum {
    VERSION = 27, MAP = 12, CONTENT = MAP + SP_MAP_BYTES,
    LENGTHS = CONTENT + SP_CONTENT_BYTES, HEADER = LENGTHS + 12
};
static const unsigned char magic[8] = {'S','P','L','O','C','A','L',0};

static int ValidMap(const char *s)
{
    size_t n = strnlen(s, SP_MAP_BYTES);
    if (!n || n == SP_MAP_BYTES || strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789_-") != n)
        return 0;
    for (size_t i = n + 1; i < SP_MAP_BYTES; ++i)
        if (s[i])
            return 0;
    return 1;
}

/* Open only fixed leaf names below a real, caller-supplied profile root.
   Serialize publishers on the directory so a stale temporary is harmless. */
static int Directory(const char *home, int create)
{
    int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    int root = open(home, flags);
    if (root < 0)
        return -1;
    if (create && mkdirat(root, PROFILE, 0700) && errno != EEXIST) {
        close(root);
        return -1;
    }
    int dir = openat(root, PROFILE, flags);
    int err = errno;
    close(root);
    errno = err;
    return dir;
}

static SpResult ReadAt(int dir, const char *name, const char *map,
                       const unsigned char *content, SpSave *out, const SpBuffer *expected)
{
    int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return errno == ENOENT ? SP_MISSING : SP_IO;
    struct stat st;
    SpResult result = SP_IO;
    unsigned char *p = NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode))
        goto done;
    if (st.st_size < HEADER + 4 || st.st_size > SP_SAVE_LIMIT) {
        result = SP_DAMAGED;
        goto done;
    }
    size_t size = st.st_size;
    p = malloc(size);
    if (!p)
        goto done;
    for (size_t n = 0; n < size;) {
        ssize_t got = read(fd, p + n, size - n);
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            goto done;
        n += got;
    }
    result = SP_DAMAGED;
    if (memcmp(p, magic, 8))
        goto done;
    if (SpWord(p + 8) != VERSION) {
        result = SP_VERSION;
        goto done;
    }
    if (crc32(0, p, size - 4) != SpWord(p + size - 4) || !ValidMap((char *)p + MAP))
        goto done;
    size_t a = SpWord(p + LENGTHS), b = SpWord(p + LENGTHS + 4), c = SpWord(p + LENGTHS + 8);
    size_t room = size - HEADER - 4;
    if (!a || a > room || b > room - a || c != room - a - b || (!c && b))
        goto done;
    if (map && strcmp(map, (char *)p + MAP)) {
        result = SP_MAP;
        goto done;
    }
    if (content && memcmp(content, p + CONTENT, SP_CONTENT_BYTES)) {
        result = SP_CONTENT;
        goto done;
    }
    if (expected && (expected->size != size || memcmp(expected->data, p, size))) {
        result = SP_DIVERGED;
        goto done;
    }
    if (out) {
        SpSave tmp = {0};
        memcpy(tmp.map, p + MAP, SP_MAP_BYTES);
        memcpy(tmp.content, p + CONTENT, SP_CONTENT_BYTES);
        SpBytes(&tmp.progress, p + HEADER, a);
        SpBytes(&tmp.inputs, p + HEADER + a, b);
        SpBytes(&tmp.state, p + HEADER + a + b, c);
        if (tmp.progress.failed || tmp.inputs.failed || tmp.state.failed) {
            SpDiscard(&tmp);
            result = SP_IO;
            goto done;
        }
        SpDiscard(out);
        *out = tmp;
    }
    result = SP_OK;
done:
    free(p);
    close(fd);
    return result;
}

SpResult SpReadSave(const char *home, int previous, const char *map,
                    const unsigned char *content, SpSave *out)
{
    int dir = Directory(home, 0);
    if (dir < 0)
        return errno == ENOENT ? SP_MISSING : SP_IO;
    SpResult result = ReadAt(dir, previous ? PREVIOUS : CURRENT, map, content, out, NULL);
    close(dir);
    return result;
}

static int Replace(int dir, const SpBuffer *file, int recover)
{
    if (flock(dir, LOCK_EX))
        return 0;
    SpResult prior = ReadAt(dir, CURRENT, NULL, NULL, NULL, NULL);
    /* Recovery may only republish the exact generation just replayed.
       A concurrent publisher may have rotated it while the VM was running. */
    if (prior == SP_IO || (recover && ReadAt(dir, PREVIOUS, NULL, NULL, NULL, file) != SP_OK))
        return 0;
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
    if (ok && !recover && prior == SP_OK) {
        unlinkat(dir, BACKUP, 0);
        ok = !linkat(dir, CURRENT, dir, BACKUP, 0) && !renameat(dir, BACKUP, dir, PREVIOUS);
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

static SpResult Publish(const char *home, const SpSave *save, int recover)
{
    const SpBuffer *parts[] = {&save->progress, &save->inputs, &save->state};
    if (!ValidMap(save->map) || !save->progress.size || (!save->state.size && save->inputs.size))
        return SP_DAMAGED;
    SpBuffer file = {0};
    SpBytes(&file, magic, 8);
    SpNumber(&file, VERSION);
    SpBytes(&file, save->map, SP_MAP_BYTES);
    SpBytes(&file, save->content, SP_CONTENT_BYTES);
    for (int i = 0; i < 3; ++i) {
        if (parts[i]->failed || parts[i]->size > SP_SAVE_LIMIT)
            file.failed = 1;
        SpNumber(&file, parts[i]->size);
    }
    for (int i = 0; i < 3; ++i)
        SpBytes(&file, parts[i]->data, parts[i]->size);
    SpNumber(&file, crc32(0, file.data, file.size));
    int dir = file.failed ? -1 : Directory(home, 1);
    int ok = dir >= 0 && Replace(dir, &file, recover);
    if (dir >= 0)
        close(dir);
    SpClear(&file);
    return ok ? SP_OK : SP_IO;
}

SpResult SpPublish(const char *home, const SpSave *save)
{
    return Publish(home, save, 0);
}

SpResult SpRecover(const char *home, const SpSave *save)
{
    return Publish(home, save, 1);
}
