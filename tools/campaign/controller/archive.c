/* Index once, then stream a bounded member directly from the engine's
   unzip reader. No archive member name is used as a filesystem path. */
#include "archive.h"
#include "common_types.h"
#include "tools/shadergen/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unzFile unzOpen(const char *);
extern int unzClose(unzFile);
extern int unzGetGlobalInfo(unzFile, unz_global_info *);
extern int unzGoToNextFile(unzFile);
extern int unzGetCurrentFileInfoPosition(unzFile, unsigned long *);
extern int unzSetCurrentFileInfoPosition(unzFile, unsigned long);
extern int unzGetCurrentFileInfo(unzFile, unz_file_info *, char *, uLong, double *, uLong, char *, uLong);
extern int unzOpenCurrentFile(unzFile);
extern int unzReadCurrentFile(unzFile, voidp, unsigned);
extern int unzCloseCurrentFile(unzFile);
extern uint32_t SpMemberCRC(const unsigned char *, size_t);

/* A half-full index keeps lookups cheap without depending on traversal
   order for output. Zero means absent, otherwise the index is one-based. */
static unsigned Slot(const SpStock *s, const char *key)
{
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)key; *p; ++p)
        hash = (hash ^ *p) * 16777619u;
    unsigned mask = 2 * s->capacity - 1, i = hash & mask;
    while (s->index[i] && strcmp(key, s->members[s->index[i]-1].key))
        i = (i + 1) & mask;
    return i;
}

const SpMember *SpFindMember(const SpStock *s, const char *key)
{
    unsigned i = s->capacity ? s->index[Slot(s, key)] : 0;
    return i ? s->members + i - 1 : NULL;
}

static SpMember *Insert(SpStock *s, const char *key)
{
    if (s->count == s->capacity) {
        if (s->capacity >= 262144) return NULL;
        unsigned capacity = s->capacity ? 2 * s->capacity : 1024;
        unsigned *index = calloc(2 * capacity, sizeof(*index));
        if (!index) return NULL;
        SpMember *members = realloc(s->members, capacity * sizeof(*members));
        if (!members) { free(index); return NULL; }
        free(s->index);
        s->index = index;
        s->members = members;
        s->capacity = capacity;
        for (unsigned i = 0; i < s->count; ++i)
            s->index[Slot(s, members[i].key)] = i + 1;
    }
    unsigned slot = Slot(s, key);
    if (!s->index[slot]) {
        char *name = strdup(key);
        if (!name) return NULL;
        s->members[s->count].key = name;
        s->index[slot] = ++s->count;
    }
    return s->members + s->index[slot] - 1;
}

static int IndexPack(SpStock *s, unsigned pack, Sha256 *digest)
{
    unzFile file = s->archives[pack];
    unz_global_info global;
    if (unzGetGlobalInfo(file, &global)) return 0;
    for (unsigned i = 0; i < global.number_entry; ++i) {
        char key[1024];
        unz_file_info info;
        if ((i && unzGoToNextFile(file)) ||
            unzGetCurrentFileInfo(file, &info, key, sizeof(key), NULL, 0, NULL, 0) ||
            !info.size_filename || info.size_filename >= sizeof(key) ||
            strlen(key) != info.size_filename) return 0;
        for (char *p = key; *p; ++p) {
            if (*p == '\\') *p = '/';
            if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
        }
        if (pack < s->numbered) {
            /* Same unambiguous representation as progress.stock. */
            unsigned char fields[12] = {0};
            for (int j = 0; j < 4; ++j) {
                fields[j] = info.crc >> (8*j);
                fields[4+j] = info.uncompressed_size >> (8*j);
            }
            Sha256_Update(digest, key, info.size_filename + 1);
            Sha256_Update(digest, fields, sizeof(fields));
        } else if (strncmp(key, "sound/", 6) &&
                   !(s->english && !strcmp(key, "localizedstrings/menu.str"))) {
            continue;
        }
        SpMember *m = Insert(s, key);
        if (!m || unzGetCurrentFileInfoPosition(file, &m->position)) return 0;
        m->archive = file;
        m->pack = pack;
        m->size = info.uncompressed_size;
        m->crc = info.crc;
        if (pack >= s->numbered && s->english && !strcmp(key, "localizedstrings/menu.str")) {
            if (s->languages == 100) return 0;
            s->strings[s->languages++] = *m;
        }
    }
    return 1;
}

void SpCloseStock(SpStock *s)
{
    for (unsigned i = 0; i < s->packs; ++i)
        if (s->archives[i]) unzClose(s->archives[i]);
    for (unsigned i = 0; i < s->count; ++i) free(s->members[i].key);
    free(s->members);
    free(s->index);
    *s = (SpStock){0};
}

int SpOpenStock(SpStock *s, const char *main)
{
    SpPackName names[SP_PACKS];
    int packs = SpListPacks(main, names, &s->numbered, &s->english);
    if (packs <= 0) return 0;
    s->packs = (unsigned)packs;
    Sha256 digest;
    Sha256_Init(&digest);
    for (unsigned i = 0; i < s->packs; ++i) {
        char path[4096];
        int n = snprintf(path, sizeof(path), "%s/%s", main, names[i].file);
        if (i < s->numbered) Sha256_Update(&digest, names[i].key, strlen(names[i].key));
        if (n < 0 || (size_t)n >= sizeof(path) ||
            !(s->archives[i] = unzOpen(path)) || !IndexPack(s, i, &digest)) {
            SpCloseStock(s);
            return 0;
        }
    }
    Sha256_Final(&digest, s->identity);
    return 1;
}

/* Model and sound metadata sometimes need only a short header. Check
   the checksum whenever the entire member is consumed. */
unsigned char *SpReadPrefix(const SpMember *m, unsigned bytes)
{
    if (!m) return NULL;
    if (bytes > m->size) bytes = m->size;
    if (bytes > 192 * SP_MIB || unzSetCurrentFileInfoPosition(m->archive, m->position) ||
        unzOpenCurrentFile(m->archive)) return NULL;
    unsigned char *data = malloc(bytes + 1);
    int ok = data && unzReadCurrentFile(m->archive, data, bytes) == (int)bytes;
    if (unzCloseCurrentFile(m->archive) || !ok ||
        (bytes == m->size && SpMemberCRC(data, bytes) != m->crc)) {
        free(data);
        return NULL;
    }
    data[bytes] = 0;
    return data;
}

unsigned char *SpReadMember(const SpMember *m, unsigned limit)
{
    return m && m->size <= limit ? SpReadPrefix(m, m->size) : NULL;
}
