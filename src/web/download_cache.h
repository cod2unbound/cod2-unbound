/* Private WasmFS staging area. The shell holds cod2-player-home for the
 * entire game session. No cache operation runs outside that lock. */
#ifndef WEB_DOWNLOAD_CACHE_H
#define WEB_DOWNLOAD_CACHE_H

#include "tools/shadergen/sha256.h"
#include <dirent.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define PART_DIR "/opfs/server-parts-v1"
#define PART_LIMIT (512 * 1024 * 1024)
#define PART_COUNT 64

typedef struct {
    int64_t started;
    int total;
    char tag[259]; /* 256 opaque characters and the two quotes */
} PartInfo;

typedef struct {
    char path[128], meta[128];
    PartInfo info;
    int offset;
    netadr_t server;
} DownloadPart;

static void Part_Paths(DownloadPart *part, const char *key)
{
    snprintf(part->path, sizeof(part->path), PART_DIR "/%s.part", key);
    snprintf(part->meta, sizeof(part->meta), PART_DIR "/%s.meta", key);
}

static void Part_Discard(DownloadPart *part)
{
    remove(part->meta);
    remove(part->path);
    part->info = (PartInfo){0};
    part->offset = 0;
}

static int Part_ValidTag(const char *tag)
{
    size_t n = strnlen(tag, sizeof(((PartInfo *)0)->tag));
    if (n < 3 || n > 258 || tag[0] != '"' || tag[n-1] != '"') return 0;
    for (size_t i = 1; i < n-1; ++i)
        if (tag[i] < '!' || tag[i] == '"' || tag[i] > '~') return 0;
    return 1;
}

static int Part_Read(DownloadPart *part)
{
    struct stat st;
    FILE *f = fopen(part->meta, "rb");
    if (!f) return 0;
    int ok = fread(&part->info, sizeof(part->info), 1, f) == 1 && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok || !Part_ValidTag(part->info.tag) || part->info.total <= 0 ||
        part->info.total > PART_LIMIT || stat(part->path, &st) || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || st.st_size >= part->info.total) return 0;
    part->offset = (int)st.st_size;
    return 1;
}

/* FS_CompareIwds can change the local filename after another server
 * installs a same-named archive. Resume the remote resource, then install
 * under the name selected for this connection. The response still has to
 * match the saved ETag and range before we append any data. */
static void Part_Select(DownloadPart *part, const netadr_t *server, const char *url)
{
    *part = (DownloadPart){0};
    if (!server || !server->port || (mkdir(PART_DIR, 0700) && errno != EEXIST)) return;
    part->server = *server;
    Sha256 hash;
    unsigned char digest[32];
    char key[65];
    Sha256_Init(&hash);
    Sha256_Update(&hash, server->ip, sizeof(server->ip));
    Sha256_Update(&hash, &server->port, sizeof(server->port));
    Sha256_Update(&hash, url, strlen(url) + 1);
    Sha256_Final(&hash, digest);
    Sha256_ToHex(digest, key);
    Part_Paths(part, key);
    if (!Part_Read(part)) Part_Discard(part);
}

typedef struct {
    int64_t started;
    int bytes;
    char key[65];
} PartEntry;

static int Part_OldestFirst(const void *lhs, const void *rhs)
{
    const PartEntry *a = lhs, *b = rhs;
    if (a->started != b->started) return a->started < b->started ? -1 : 1;
    return strcmp(a->key, b->key);
}

/* Reserve a slot and its full size, or reclaim a measured shortage from
 * other interrupted transfers. Never include the active file in the pool. */
static int Part_Trim(const DownloadPart *active, int reserve, int shortage)
{
    if (reserve < 0 || reserve > PART_LIMIT || shortage < 0 || shortage > PART_LIMIT) return 0;
    DIR *dir = opendir(PART_DIR);
    if (!dir) return 0;
    PartEntry entries[PART_COUNT];
    int64_t used = 0;
    int count = 0;
    struct dirent *entry;
    for (;;) {
        errno = 0;
        entry = readdir(dir);
        if (!entry) break;
        const char *name = entry->d_name;
        if (strspn(name, "0123456789abcdef") != 64 ||
            (strcmp(name+64, ".part") && strcmp(name+64, ".meta"))) continue;
        char key[65];
        memcpy(key, name, 64);
        key[64] = 0;
        DownloadPart other = {0};
        Part_Paths(&other, key);
        if (!strcmp(other.path, active->path)) continue;
        if (!strcmp(name+64, ".meta")) {
            if (access(other.path, F_OK) && errno == ENOENT) remove(other.meta);
            continue;
        }
        if (!Part_Read(&other)) {
            Part_Discard(&other);
            continue;
        }
        if (count == PART_COUNT) {
            closedir(dir);
            return 0;
        }
        PartEntry *item = &entries[count++];
        item->started = other.info.started;
        item->bytes = other.offset;
        strcpy(item->key, key);
        used += item->bytes;
    }
    int failed = errno;
    closedir(dir);
    /* Keep valid prefixes if clearing all of them still would not help. */
    if (failed || used < shortage) return 0;
    int64_t limit = shortage ? used - shortage : PART_LIMIT - reserve;
    qsort(entries, count, sizeof(entries[0]), Part_OldestFirst);
    for (int i = 0; i < count && (used > limit || (reserve && count-i >= PART_COUNT)); ++i) {
        DownloadPart old = {0};
        Part_Paths(&old, entries[i].key);
        if (remove(old.path)) return 0;
        remove(old.meta);
        used -= entries[i].bytes;
    }
    return 1;
}

static int Part_Reserve(const DownloadPart *active, int total)
{
    return total > 0 && Part_Trim(active, total, 0);
}

static int Part_Begin(DownloadPart *part, int total, const char *tag)
{
    if (!part->path[0] || !Part_ValidTag(tag) || total <= 0 || total > PART_LIMIT) return 0;
    FILE *meta = fopen(part->meta, "wb");
    if (!meta) return 0;
    part->info = (PartInfo){.started = time(NULL), .total = total};
    strcpy(part->info.tag, tag);
    int ok = fwrite(&part->info, sizeof(part->info), 1, meta) == 1;
    if (fclose(meta) || !ok) {
        Part_Discard(part);
        return 0;
    }
    return 1;
}
#endif
