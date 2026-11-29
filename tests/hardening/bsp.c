/* Com_LoadBsp (src/PC/qcommon/com_bsp_load_obj.c) must refuse a map whose
 * lumps lie outside the file, cut an entity lump that runs past the end, and
 * load every real map unchanged. Map paths given on the command line are read
 * from disk; without them only the built-in cases run. */
#include "common_types.h"
#include <limits.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

extern void Com_LoadBsp(const char *filename);
extern const dheader_t *Com_GetBsp(int *size, unsigned int *checksum);
extern void Com_CleanupBsp(void);

static unsigned char *file;
static int fileSize;
static jmp_buf onDrop;
static int dropped;
static int failures;
static const char *dropFormat;
static const char *dropName;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

int FS_FOpenFileRead(const char *filename, int *f, int unique)
{
    (void)filename;
    (void)unique;
    *f = 1;
    return fileSize;
}

int FS_Read(void *buffer, int len, int f)
{
    CHECK(f == 1 && len == fileSize);
    memcpy(buffer, file, (size_t)len);
    return len;
}

void FS_FCloseFile(fileHandle_t f)
{
    CHECK(f == 1);
}

void *Z_MallocGarbageInternal(int size)
{
    return malloc((size_t)size);
}

void Z_FreeInternal(void *ptr)
{
    free(ptr);
}

unsigned int Com_BlockChecksum(const void *buffer, int length)
{
    CHECK(length == fileSize && memcmp(buffer, file, (size_t)length) == 0);
    return 42;
}

void Com_Error(int code, const char *fmt, ...)
{
    va_list args;

    dropFormat = fmt;
    dropName = NULL;
    if (strstr(fmt, "%s")) {
        va_start(args, fmt);
        dropName = va_arg(args, const char *);
        va_end(args);
    }
    CHECK(code == ERR_DROP);
    dropped = 1;
    longjmp(onDrop, 1);
}

char *va(const char *fmt, ...)
{
    (void)fmt;
    return (char *)"test map";
}

/* Loads the current file; returns 1 when the loader refused it. */
static int load_named(const char *name)
{
    dropped = 0;
    if (setjmp(onDrop) == 0)
        Com_LoadBsp(name);
    return dropped;
}

static int load(void)
{
    return load_named("maps/mp/test.d3dbsp");
}

enum { SYNTH_SIZE = (int)sizeof(dheader_t) + 64 };
static unsigned char synth[SYNTH_SIZE];

static dheader_t *header(void)
{
    return (dheader_t *)synth;
}

static void reset_synth(void)
{
    int i;

    memset(synth, 'x', sizeof(synth));
    memset(synth, 0, sizeof(dheader_t));
    header()->ident = 0x50534249;
    header()->version = 4;
    /* Lumps with data, inside the file; the rest are empty. */
    header()->lumps[0] = (lump_t){ 16, (int)sizeof(dheader_t) };
    header()->lumps[4] = (lump_t){ 16, (int)sizeof(dheader_t) + 16 };
    header()->lumps[37] = (lump_t){ 32, (int)sizeof(dheader_t) + 32 };
    synth[SYNTH_SIZE - 1] = '\0';
    for (i = 0; i < 39; ++i) {
        if (!header()->lumps[i].filelen)
            header()->lumps[i].fileofs = 0x7ffffff0; /* empty lumps may point anywhere */
    }
    file = synth;
    fileSize = SYNTH_SIZE;
}

static void expect_refused(int lump, int filelen, int fileofs)
{
    reset_synth();
    header()->lumps[lump] = (lump_t){ filelen, fileofs };
    if (!load()) {
        fprintf(stderr, "lump %d (len %d, ofs %d) was accepted\n", lump, filelen, fileofs);
        ++failures;
    }
    /* The refused map is not left behind for later use. */
    CHECK(Com_GetBsp(NULL, NULL) == NULL);
    Com_CleanupBsp();
}

static void test_synthetic(void)
{
    const dheader_t *bsp;
    int size;
    unsigned int checksum;

    reset_synth();
    CHECK(!load());
    bsp = Com_GetBsp(&size, &checksum);
    CHECK(bsp && size == SYNTH_SIZE && checksum == 42);
    CHECK(bsp && memcmp(bsp, synth, sizeof(synth)) == 0);
    Com_CleanupBsp();

    /* A lump that ends exactly at the end of the file is fine. */
    reset_synth();
    header()->lumps[4] = (lump_t){ SYNTH_SIZE - (int)sizeof(dheader_t), (int)sizeof(dheader_t) };
    CHECK(!load());
    Com_CleanupBsp();

    expect_refused(4, SYNTH_SIZE, (int)sizeof(dheader_t));
    expect_refused(4, 1, SYNTH_SIZE);
    expect_refused(4, 16, INT_MAX);
    expect_refused(4, INT_MAX, 16);
    expect_refused(4, -1, 16);
    expect_refused(4, 16, -1);
    expect_refused(0, 17, SYNTH_SIZE - 16);
    expect_refused(38, 4, SYNTH_SIZE);

    /* The entity lump of some custom maps runs past the end: it is cut at the
       end of the file and its text still ends in a zero byte. */
    reset_synth();
    synth[SYNTH_SIZE - 1] = '}';
    header()->lumps[37] = (lump_t){ 4096, (int)sizeof(dheader_t) + 32 };
    CHECK(!load());
    bsp = Com_GetBsp(NULL, NULL);
    CHECK(bsp && bsp->lumps[37].filelen == SYNTH_SIZE - (int)sizeof(dheader_t) - 32);
    CHECK(bsp && ((const char *)bsp)[SYNTH_SIZE - 1] == '\0');
    Com_CleanupBsp();

    expect_refused(37, 16, SYNTH_SIZE);
    expect_refused(37, 16, -4);
    expect_refused(37, -16, 64);

    /* A refused map's name, which a server chooses, is shown as text and is
       never read as formatting directives. */
    {
        static const char name[] = "maps/mp/100%n%s%x.d3dbsp";
        reset_synth();
        header()->version = 5;
        CHECK(load_named(name));
        CHECK(dropFormat && strchr(dropFormat, '%') && !strstr(dropFormat, "100%"));
        CHECK(dropName == name);
        CHECK(Com_GetBsp(NULL, NULL) == NULL);
        Com_CleanupBsp();

        /* A file too short to hold the header is refused the same way. */
        reset_synth();
        fileSize = 100;
        CHECK(load());
        CHECK(Com_GetBsp(NULL, NULL) == NULL);
        Com_CleanupBsp();
    }
}

static int test_map(const char *path)
{
    FILE *f = fopen(path, "rb");
    const dheader_t *bsp;
    long size;
    int ok = 1;

    if (!f) {
        fprintf(stderr, "cannot open %s\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    file = malloc((size_t)size);
    fileSize = (int)size;
    if (fread(file, 1, (size_t)size, f) != (size_t)size)
        ok = 0;
    fclose(f);
    if (ok && load()) {
        fprintf(stderr, "%s was refused\n", path);
        ok = 0;
    }
    bsp = Com_GetBsp(NULL, NULL);
    /* Nothing in a real map is cut or changed. */
    if (ok && (!bsp || memcmp(bsp, file, (size_t)size) != 0)) {
        fprintf(stderr, "%s was changed by the loader\n", path);
        ok = 0;
    }
    Com_CleanupBsp();
    free(file);
    return ok;
}

int main(int argc, char **argv)
{
    int i;
    int maps = 0;

    test_synthetic();
    for (i = 1; i < argc; ++i) {
        if (test_map(argv[i]))
            ++maps;
        else
            ++failures;
    }
    if (argc > 1)
        printf("bsp: %d of %d maps load unchanged\n", maps, argc - 1);
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
