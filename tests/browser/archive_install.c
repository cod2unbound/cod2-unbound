/* Exercise the normal move and the OPFS copy fallback in a disposable Wasm FS. The names do not end
 * in .iwd: the contents of an archive are checked before the move, and archive_check.c is about that. */
#include "common_types.h"
#include "www_download.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

LegacyHacks *legacyHacks = NULL;
unsigned int Com_BlockChecksum(const void *data, int size) { return size; }
FILE *FS_FileOpen(const char *path, const char *mode) { return fopen(path, mode); }
int FS_FileSeek(FILE *f, long off, int whence) { return fseek(f, off, whence); }
int FS_FileClose(FILE *f) { return fclose(f); }
size_t FS_FileRead(void *p, size_t size, size_t n, FILE *f) { return fread(p, size, n, f); }
static int force_copy;
int __real_rename(const char *source, const char *destination);

int __wrap_rename(const char *source, const char *destination)
{
    if (!force_copy) return __real_rename(source, destination);
    errno = EXDEV;
    return -1;
}

static void write_archive(const char *path, int marker)
{
    FILE *file = fopen(path, "wb");
    assert(file);
    for (int i = 0; i < 8193; ++i) assert(fputc('a', file) == 'a');
    assert(fputc(marker, file) == marker);
    assert(fclose(file) == 0);
}

static void check_archive(const char *path, int marker)
{
    FILE *file = fopen(path, "rb");
    assert(file);
    for (int i = 0; i < 8193; ++i) assert(fgetc(file) == 'a');
    assert(fgetc(file) == marker && fgetc(file) == EOF && !ferror(file));
    assert(fclose(file) == 0);
}

int main(void)
{
    const char *stage = "/tmp/server.tmp", *installed = "/tmp/server.kept";
    for (force_copy = 0; force_copy <= 1; ++force_copy) {
        write_archive(stage, 'A');
        assert(DL_InstallArchive(stage, installed));
        assert(DL_ArchivesChanged(0));
        assert(DL_ArchivesChanged(1));
        assert(!DL_ArchivesChanged(0));
        assert(access(stage, F_OK) != 0);
        check_archive(installed, 'A');
        assert(remove(installed) == 0);
    }

    force_copy = 1;
    write_archive(stage, 'B');
    write_archive(installed, 'A');
    assert(!DL_InstallArchive(stage, installed));
    assert(!DL_ArchivesChanged(0));
    check_archive(stage, 'B');
    check_archive(installed, 'A');

    write_archive(stage, 'A');
    assert(DL_InstallArchive(stage, installed));
    assert(access(stage, F_OK) != 0);
    check_archive(installed, 'A');

    write_archive(stage, 'C');
    assert(!DL_InstallArchive(stage, "/missing/server.kept"));
    assert(DL_ArchivesChanged(1)); /* failure did not forget the prior install */
    check_archive(stage, 'C');
    puts("Archive move, copy, existing contents and failed installation passed");
    return 0;
}
