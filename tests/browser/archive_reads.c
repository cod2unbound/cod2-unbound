/* Run with archive_reads.py. Use the actual archive reader and linked inflate. */
#include "PC/zlib/unzip.c"
#include <assert.h>

FILE *FS_FileOpen(const char *path, const char *mode) { return fopen(path, mode); }
int FS_FileSeek(FILE *f, long off, int whence) { return fseek(f, off, whence); }
int FS_FileClose(FILE *f) { return fclose(f); }
size_t FS_FileRead(void *p, size_t size, size_t n, FILE *f) { return fread(p, size, n, f); }

static int reads, shortRead;
ssize_t __real_pread(int fd, void *p, size_t n, off_t off);
ssize_t __wrap_pread(int fd, void *p, size_t n, off_t off)
{
    if (++reads == shortRead && n)
        --n;
    return __real_pread(fd, p, n, off);
}

static void verify(unzFile f, unsigned size)
{
    unsigned char data[4093], expected[4093];
    FILE *source = fopen("data.bin", "rb");
    assert(source);
    while (size) {
        unsigned n = size > sizeof(data) ? sizeof(data) : size;
        assert(unzReadCurrentFile(f, data, n) == (int)n);
        assert(fread(expected, 1, n, source) == n);
        assert(!memcmp(expected, data, n));
        size -= n;
    }
    assert(unzReadCurrentFile(f, data, sizeof(data)) == 0);
    assert(unzCloseCurrentFile(f) == UNZ_OK);
    fclose(source);
}

int main(void)
{
    unzFile f = unzOpen("good.iwd");
    assert(f && !retainedDirectoryBytes);
    unzWebFinishIndex(f);
    unsigned used = retainedDirectoryBytes;
    assert(used && used <= UNZ_DIRECTORY_BUDGET);
    unzWebFinishIndex(f);
    assert(retainedDirectoryBytes == used);
    unsigned long first;
    assert(unzGetCurrentFileInfoPosition(f, &first) == UNZ_OK);
    unsigned sizes[] = {720001, 720001, 7, 0, 900};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(*sizes); ++i) {
        if (i) assert(unzGoToNextFile(f) == UNZ_OK);
        reads = 0;
        assert(unzOpenCurrentFile(f) == UNZ_OK);
        verify(f, sizes[i]);
        if (i == 0 || i == 1) assert(reads == 3);
        if (i == 4) assert(reads == 1);
    }

    /* A short initial read must go through normal local-header validation.
     * A short refill must never supply stale bytes to the decompressor. */
    assert(unzSetCurrentFileInfoPosition(f, first) == UNZ_OK);
    reads = 0;
    shortRead = 1;
    assert(unzOpenCurrentFile(f) == UNZ_OK);
    verify(f, sizes[0]);
    reads = 0;
    shortRead = 2;
    assert(unzOpenCurrentFile(f) == UNZ_OK);
    unsigned char *large = malloc(sizes[0]);
    assert(large && unzReadCurrentFile(f, large, sizes[0]) == UNZ_ERRNO);
    free(large);
    unzCloseCurrentFile(f);
    shortRead = 0;

    unzFile second = unzReOpen("good.iwd", f);
    assert(second);
    unzClose(f);
    assert(!retainedDirectoryBytes);
    assert(unzSetCurrentFileInfoPosition(second, first) == UNZ_OK);
    assert(unzOpenCurrentFile(second) == UNZ_OK);
    verify(second, sizes[0]);
    unzClose(second);

    retainedDirectoryBytes = UNZ_DIRECTORY_BUDGET;
    f = unzOpen("good.iwd");
    assert(f);
    unzWebFinishIndex(f);
    assert(!((WebIndexedArchive *)f)->directory);
    assert(unzSetCurrentFileInfoPosition(f, first) == UNZ_OK);
    assert(unzOpenCurrentFile(f) == UNZ_OK);
    verify(f, sizes[0]);
    unzClose(f);
    assert(retainedDirectoryBytes == UNZ_DIRECTORY_BUDGET);
    retainedDirectoryBytes = 0;

    f = unzOpen("bad.iwd");
    assert(f);
    assert(unzOpenCurrentFile(f) == UNZ_BADZIPFILE);
    reads = 0;
    shortRead = 1;
    assert(unzOpenCurrentFile(f) == UNZ_BADZIPFILE);
    unzClose(f);
    puts("Archive entry reads and directory lifetime passed");
}
