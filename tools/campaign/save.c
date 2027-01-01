/* Private campaign storage for the offline probe. No game filesystem calls. */
#include "save.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <sys/file.h>
#else
#include <io.h>
#endif
#include <sys/stat.h>
#include <unistd.h>
#include "checksum.h"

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
    VERSION = 35, MAP = 12, CONTENT = MAP + SP_MAP_BYTES,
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

/* Some player folders do not support hard links. Keep both descriptors
   open until the exclusive copy has been synced and read back in full. */
static int CopyVerified(int source, int copy)
{
    struct stat st;
    if (source < 0 || fstat(source, &st) || !S_ISREG(st.st_mode)) return 0;
    unsigned char data[16384], check[sizeof(data)];
    int count;
    while ((count = read(source, data, sizeof(data))) > 0) {
        for (int n = 0; n < count;) {
            int sent = write(copy, data+n, count-n);
            if (sent <= 0) return 0;
            n += sent;
        }
    }
    if (count < 0) return 0;
#ifdef _WIN32
    if (_commit(copy)) return 0;
#else
    if (fsync(copy)) return 0;
#endif
    if (lseek(source, 0, SEEK_SET) || lseek(copy, 0, SEEK_SET)) return 0;
    while ((count = read(source, data, sizeof(data))) > 0)
        if (read(copy, check, count) != count || memcmp(data, check, count)) return 0;
    return !count && !read(copy, check, 1);
}

#if defined(_WIN32)
#include "save_windows.inc"
#elif defined(__EMSCRIPTEN__)
#include "save_node.inc"
#else
#include "save_posix.inc"
#endif

static SpResult ReadAt(SaveDir *dir, const char *name, const char *map,
                       const unsigned char *content, SpSave *out, const SpBuffer *expected)
{
    int fd = OpenSave(dir, name);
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
    if (SpChecksum(p, size - 4) != SpWord(p + size - 4) || !ValidMap((char *)p + MAP))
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
    SaveDir dir;
    if (!Directory(&dir, home, 0))
        return errno == ENOENT ? SP_MISSING : SP_IO;
    SpResult result = ReadAt(&dir, previous ? PREVIOUS : CURRENT, map, content, out, NULL);
    CloseDir(&dir);
    return result;
}

/* A new game or a verified slot may replace an incompatible checkpoint.
   Keep the original under a unique name before allowing either operation.
   Linking leaves Continue intact even if loading or the next write fails. */
SpResult SpArchiveCurrent(const char *home)
{
    SaveDir dir;
    if (!Directory(&dir, home, 1)) return SP_IO;
    int fd = OpenSave(&dir, CURRENT);
    struct stat st;
    int plain = fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode);
    if (fd >= 0) close(fd);
    time_t now = time(NULL);
    struct tm *when = gmtime(&now);
    char date[16], name[28];
    int ok = 0;
    if (plain && when && strftime(date, sizeof(date), "%Y%m%d-%H%M%S", when) == 15) {
        for (int i = 0; i < 100; ++i) {
            snprintf(name, sizeof(name), "saved-%s-%02d.sp", date, i);
            ok = Archive(&dir, name);
            if (ok || errno != EEXIST) break;
        }
    }
    CloseDir(&dir);
    return ok ? SP_OK : SP_IO;
}

static int Replace(SaveDir *dir, const SpBuffer *file, int recover)
{
    SpResult prior = ReadAt(dir, CURRENT, NULL, NULL, NULL, NULL);
    /* Recovery may only republish the exact generation just replayed.
       A concurrent publisher may have rotated it while the VM was running. */
    if (prior == SP_IO || (recover && ReadAt(dir, PREVIOUS, NULL, NULL, NULL, file) != SP_OK))
        return 0;
    return Store(dir, file, !recover && prior == SP_OK);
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
    SpNumber(&file, SpChecksum(file.data, file.size));
    SaveDir dir;
    int ok = !file.failed && Directory(&dir, home, 1);
    if (ok) {
        ok = Replace(&dir, &file, recover);
        CloseDir(&dir);
    }
    SpClear(&file);
    return ok ? SP_OK : SP_IO;
}

SpResult SpPublish(const char *home, const SpSave *save)
{
    return Publish(home, save, 0);
}

/* Bookmark only a published checkpoint. The live state and its input
   tail can be ahead of it, particularly during a deferred save. */
SpResult SpKeepCheckpoint(const char *home, unsigned slot, const SpSave *running)
{
    if (!home || !slot || slot > SP_SLOTS || !running || !running->state.size)
        return SP_CHOICE;
    char folder[4096];
    int n = snprintf(folder,sizeof(folder),"%s/slot-%u",home,slot);
    if (n < 0 || (size_t)n >= sizeof(folder)) return SP_IO;
    SpSave saved = {0};
    SpResult r = SpReadSave(home,0,running->map,running->content,&saved);
    if (r == SP_OK && (!saved.state.size || saved.progress.size != running->progress.size ||
        memcmp(saved.progress.data,running->progress.data,saved.progress.size) ||
        saved.inputs.size > running->inputs.size ||
        (saved.inputs.size && memcmp(saved.inputs.data,running->inputs.data,saved.inputs.size))))
        r = SP_DIVERGED;
    if (r == SP_OK) r = SpPublish(folder,&saved);
    SpDiscard(&saved);
    return r;
}

SpResult SpRecover(const char *home, const SpSave *save)
{
    return Publish(home, save, 1);
}
