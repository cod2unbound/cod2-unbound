/* See archive.h. */
#include "archive.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include <zlib.h>

#define MOST_LIST (32u << 20)
#define TAIL 65535 /* where the engine looks for the end of an archive */

struct mapArchive_s {
    FILE *file;
    int packed, over;
    unsigned int left; /* bytes of the archive that are still to be read */
    z_stream stream;
    unsigned char input[1 << 16];
};

static unsigned int Number(const unsigned char *at, int bytes)
{
    unsigned int value = 0;

    while (bytes--)
        value = value << 8 | at[bytes];
    return value;
}

static int SameName(const unsigned char *a, const char *b, unsigned int length)
{
    unsigned int i;

    if (strlen(b) != length)
        return 0;
    for (i = 0; i < length; ++i)
        if (tolower(a[i] == '\\' ? '/' : a[i]) != tolower((unsigned char)b[i]))
            return 0;
    return 1;
}

static int ReadAt(FILE *file, long at, void *buffer, size_t length)
{
    return !fseek(file, at, SEEK_SET) && fread(buffer, 1, length, file) == length;
}

/* Where the file of that name lies: its method, its packed size and the place of its first byte. */
static int Find(FILE *file, const char *name, int *packed, unsigned int *length, long *start)
{
    unsigned char *tail = NULL, *list = NULL, head[30];
    long size, tailAt, listAt;
    unsigned int listSize, count, i;
    int end, found = 0;

    if (fseek(file, 0, SEEK_END) || (size = ftell(file)) < 22 || size > 0x7ffffff0)
        return 0;
    tailAt = size > TAIL ? size - TAIL : 0;
    if (!(tail = malloc(TAIL)) || !ReadAt(file, tailAt, tail, (size_t)(size - tailAt)))
        goto done;
    for (end = (int)(size - tailAt) - 22; end >= 0 && Number(tail + end, 4) != 0x06054b50; --end)
        ;
    if (end < 0)
        goto done;
    count = Number(tail + end + 10, 2);
    listSize = Number(tail + end + 12, 4);
    /* The list ends at the end record; bytes in front of the archive move every place in it by as much. */
    if (listSize > MOST_LIST || (listAt = tailAt + end - (long)listSize) < 0 ||
        Number(tail + end + 16, 4) > (unsigned int)listAt || !(list = malloc(listSize ? listSize : 1)) ||
        !ReadAt(file, listAt, list, listSize))
        goto done;
    listAt -= (long)Number(tail + end + 16, 4);
    for (i = 0, end = 0; i < count && (unsigned int)end + 46 <= listSize; ++i) {
        const unsigned char *entry = list + end;
        unsigned int nameSize = Number(entry + 28, 2), next = 46 + nameSize + Number(entry + 30, 2) + Number(entry + 32, 2);
        unsigned int method = Number(entry + 10, 2), at = Number(entry + 42, 4);

        if (Number(entry, 4) != 0x02014b50 || next > listSize - (unsigned int)end)
            goto done;
        if (SameName(entry + 46, name, nameSize)) {
            *length = Number(entry + 20, 4);
            *packed = method == 8;
            if ((method && method != 8) || at > (unsigned int)size || (long)at + listAt > size - 30 ||
                !ReadAt(file, (long)at + listAt, head, sizeof(head)) || Number(head, 4) != 0x04034b50 || (head[6] & 1))
                goto done;
            *start = (long)at + listAt + 30 + (long)Number(head + 26, 2) + (long)Number(head + 28, 2);
            found = *start <= size && *length <= (unsigned int)(size - *start);
            goto done;
        }
        end += (int)next;
    }
done:
    free(tail);
    free(list);
    return found;
}

mapArchive_t *MapArchive_Open(FILE *file, const char *name)
{
    mapArchive_t *archive;
    unsigned char ident[4];
    int packed = 0;
    unsigned int length = 0;
    long start = 0;

    if (ReadAt(file, 0, ident, 4) && !memcmp(ident, "IBSP", 4))
        length = 0x7fffffff; /* to the end of the file */
    else if (!Find(file, name, &packed, &length, &start))
        return NULL;
    if (!(archive = calloc(1, sizeof(*archive))))
        return NULL;
    archive->file = file;
    archive->left = length;
    archive->packed = packed;
    if (fseek(file, start, SEEK_SET) || (packed && inflateInit2(&archive->stream, -MAX_WBITS) != Z_OK)) {
        free(archive);
        return NULL;
    }
    return archive;
}

int MapArchive_Read(void *context, void *buffer, int length)
{
    mapArchive_t *archive = context;
    z_stream *stream = &archive->stream;

    if (!archive->packed) {
        size_t want = (unsigned int)length < archive->left ? (size_t)length : archive->left;

        want = fread(buffer, 1, want, archive->file);
        archive->left -= (unsigned int)want;
        return (int)want;
    }
    stream->next_out = buffer;
    stream->avail_out = (uInt)length;
    while (stream->avail_out && !archive->over) {
        uInt before = stream->avail_out;
        int result;

        if (!stream->avail_in && archive->left) {
            size_t want = archive->left < sizeof(archive->input) ? archive->left : sizeof(archive->input);

            stream->avail_in = (uInt)fread(archive->input, 1, want, archive->file);
            stream->next_in = archive->input;
            archive->left = stream->avail_in == want ? archive->left - (unsigned int)want : 0;
        }
        result = inflate(stream, Z_SYNC_FLUSH);
        /* Nothing more comes out: the end, a fault, or an archive that stops too early. */
        archive->over = result != Z_OK || (stream->avail_out == before && !stream->avail_in && !archive->left);
    }
    return length - (int)stream->avail_out;
}

void MapArchive_Close(mapArchive_t *archive)
{
    if (archive->packed)
        inflateEnd(&archive->stream);
    free(archive);
}
