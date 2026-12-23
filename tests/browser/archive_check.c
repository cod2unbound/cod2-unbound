/* Run with archive_check.py. A downloaded archive is read once in full before it is kept. */
#include "common_types.h"
#include "www_download.h"
#include <assert.h>
#include <emscripten.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

LegacyHacks *legacyHacks;
int fs_numServerReferencedIwds, fs_serverReferencedIwds[1024];
char *fs_serverReferencedIwdNames[1024];
unsigned int Com_BlockChecksum(const void *data, int size) { (void)data; return size; }
int NetHardening_ValidUrl(const char *url) { return url != NULL; }
qboolean FS_CreatePath(char *path) { (void)path; return 0; }
FILE *FS_FileOpen(const char *path, const char *mode) { return fopen(path, mode); }
int FS_FileSeek(FILE *f, long off, int whence) { return fseek(f, off, whence); }
int FS_FileClose(FILE *f) { return fclose(f); }
size_t FS_FileRead(void *p, size_t size, size_t n, FILE *f) { return fread(p, size, n, f); }

static int said(void) { return EM_ASM_INT({ const last = Module.said || 0; Module.said = 0; return last; }); }

/* The game's own transfer puts the finished file in place with this call. */
static int keep(const char *name, const char *destination)
{
    char copy[64];
    FILE *from = fopen(name, "rb"), *to;
    int c;
    snprintf(copy, sizeof(copy), "%s.tmp", name);
    to = fopen(copy, "wb");
    assert(from && to);
    while ((c = fgetc(from)) != EOF) fputc(c, to);
    fclose(from);
    fclose(to);
    int kept = DL_InstallArchive(copy, destination);
    assert(kept == !access(destination, F_OK) && kept == !!access(copy, F_OK));
    assert(said() == (kept ? 0 : -8));
    remove(kept ? destination : copy);
    return kept;
}

int main(int argc, char **argv)
{
    EM_ASM({ Module.archiveProgress = (path, percent) => { Module.said = percent; if (percent === 101) Module.checks = (Module.checks || 0) + 1; }; });
    if (argc > 1) {
        double start = emscripten_get_now();
        int kept = DL_InstallArchive(argv[1], "timed.iwd");
        printf("%s after %.0f ms\n", kept ? "kept" : "refused", emscripten_get_now() - start);
        return 0;
    }
    assert(keep("good.iwd", "map.iwd"));
    assert(EM_ASM_INT({ return Module.checks; }) == 1); /* the page heard that it was being read */
    static const char *wrong[] = {"packed.iwd", "stored.iwd", "short.iwd", "endless.iwd", "page.iwd"};
    for (unsigned i = 0; i < sizeof(wrong) / sizeof(*wrong); ++i) {
        assert(!keep(wrong[i], "map.iwd"));
        assert(keep("good.iwd", "map.iwd"));
    }
    /* Cut off, it has no list of its entries: never kept. */
    assert(!keep("short.iwd", "map.iwd") && !keep("page.iwd", "map.iwd"));
    /* The same wrong bytes twice are the server's own file, other wrong bytes are not. */
    assert(!keep("packed.iwd", "map.iwd") && !keep("stored.iwd", "map.iwd") && !keep("packed.iwd", "map.iwd"));
    assert(keep("packed.iwd", "map.iwd"));
    /* Another kind of file is not read. */
    assert(keep("page.iwd", "motd.txt"));
    puts("Downloaded archives: whole ones kept, damaged ones refused, the same file twice kept");
    return 0;
}
