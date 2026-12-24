/* Damaged archives. The archive reader (src/PC/zlib/unzip.c, whole file) and
 * the parts of src/PC/universal/com_files.c that list an archive and read from
 * it: FS_LoadIwd, FS_ListFilteredIwdFile, FS_Read, FS_Seek, FS_ReadFile.
 *
 *   good      an ordinary archive, stored and compressed: the list, the
 *             checksums, the lengths and every byte.
 *   case 1-4  archives whose headers do not agree with what they hold.
 *   bytes     a good archive with every byte changed in turn, ten ways.
 *   random    a good archive with up to eight changes, or cut short.
 *
 * Whatever the archive says, each call has to come back, stay inside its
 * buffers and give names and lengths the rest of the game can use. With
 * arguments, prints what it finds in those archives instead, so two versions
 * can be compared on real ones. */
#include "common_types.h"
#include "imports.h"
#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

/* The engine's headers bring their own zlib types, so zlib.h cannot be used. */
extern int deflateInit2_(z_streamp z, int level, int method, int bits, int memory, int strategy, const char *version, int size);
extern int deflate(z_streamp z, int flush);
extern int deflateEnd(z_streamp z);
extern unsigned long crc32(unsigned long crc, const unsigned char *data, unsigned int size);
extern const char *zlibVersion(void);

extern unzFile unzOpen(const char *path);
extern int unzClose(unzFile file);
extern int unzOpenCurrentFile(unzFile file);
extern int unzCloseCurrentFile(unzFile file);
extern int unzReadCurrentFile(unzFile file, voidp buf, unsigned int len);
extern int unzGetGlobalInfo(unzFile file, unz_global_info *info);
extern int unzGoToFirstFile(unzFile file);
extern int unzGoToNextFile(unzFile file);
extern int unzGetCurrentFileInfoPosition(unzFile file, unsigned long *pos);
extern int unzSetCurrentFileInfoPosition(unzFile file, unsigned long pos);
extern int unzGetCurrentFileInfo(unzFile file, unz_file_info *info, char *name, uLong nameSize,
                                 double *extra, uLong extraSize, char *comment, uLong commentSize);
extern long unztell(unzFile file);

#define TEST_HANDLE 1
/* The most the stand-in for the game's memory gives, as the real one stops
 * with a message when a file does not fit. */
#define TEST_MEMORY (8 << 20)

fileHandleData_t fsh[74];
int fs_packFiles, fs_checksumFeed, fs_loadStack, com_fileAccessed;
static jmp_buf errorJump;
static pack_t *mounted;
static int listed;

void Com_Error(int code, const char *fmt, ...)
{
    (void)code;
    (void)fmt;
    longjmp(errorJump, 1);
}

FILE *FS_FileOpen(const char *name, const char *mode) { return fopen(name, mode); }
size_t FS_FileRead(void *ptr, size_t size, size_t count, FILE *file) { return fread(ptr, size, count, file); }
int FS_FileClose(FILE *file) { return fclose(file); }
int FS_FileSeek(FILE *file, long offset, int origin) { return fseek(file, offset, origin); }
void *Z_MallocInternal(int size) { return calloc(1, size ? size : 1); }
void Z_FreeInternal(void *ptr) { free(ptr); }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int I_strnicmp(const char *a, const char *b, int n) { return strncasecmp(a, b, n); }
unsigned int Com_BlockChecksum(const void *data, int size) { return (unsigned int)crc32(0, data, size); }
unsigned int Com_BlockChecksumKey(void *data, int size, int key) { return (unsigned int)crc32(key, data, size); }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }

char *I_strlwr(char *text)
{
    for (char *c = text; *c; ++c)
        if (*c >= 'A' && *c <= 'Z')
            *c += 32;
    return text;
}

int ___tolower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

Bool I_islower(int c)
{
    return c >= 'a' && c <= 'z';
}

qboolean Com_FilterPath(const char *filter, const char *name, int casesensitive)
{
    (void)filter;
    (void)casesensitive;
    return name[0] != 0;
}

void *Hunk_AllocateTempMemoryInternal(int size)
{
    if (size < 1) {
        fprintf(stderr, "a buffer of %i bytes was asked for\n", size);
        abort();
    }
    if (size > TEST_MEMORY)
        Com_Error(1, "no memory");
    void *data = malloc(size);
    memset(data, 0xa5, size);
    return data;
}

static void FS_ListFilteredFilesAddOrCap(const char *name, const char **list, int *nfiles)
{
    (void)list;
    assert(strlen(name) < 256);
    ++*nfiles;
}

void FS_FCloseFile(fileHandle_t h)
{
    unzCloseCurrentFile(fsh[h].handleFiles.file.z);
    memset(&fsh[h], 0, sizeof(fsh[h]));
}

int FS_filelength(fileHandle_t f);
long int FS_HashFileName(const char *fname, int hashSize);
qboolean FS_FilenameCompare(const char *s1, const char *s2);

/* The archive half of the game's function of this name. */
static int FS_FOpenFileRead_Internal(const char *filename, fileHandle_t *file, qboolean unique, qboolean stream, qboolean only)
{
    (void)unique, (void)stream, (void)only;
    *file = 0;
    fileInPack_t *entry = mounted->hashTable[FS_HashFileName(filename, mounted->hashSize)];
    for (; entry; entry = (fileInPack_t *)(uintptr_t)entry->next) {
        if (FS_FilenameCompare(entry->name, filename))
            continue;
        *file = TEST_HANDLE;
        fsh[*file].handleFiles.file.z = mounted->handle;
        fsh[*file].zipFile = mounted;
        fsh[*file].zipFilePos = (int)entry->pos;
        unzSetCurrentFileInfoPosition(mounted->handle, entry->pos);
        unzOpenCurrentFile(mounted->handle);
        return FS_filelength(*file);
    }
    return -1;
}

#include "archive_source.h"

static unsigned char bytes[8192];
static size_t used;

static void put(unsigned value, int size)
{
    while (size-- > 0) {
        bytes[used++] = value & 255;
        value >>= 8;
    }
}

static void put_text(const char *text)
{
    memcpy(bytes + used, text, strlen(text));
    used += strlen(text);
}

typedef struct {
    const char *name, *data;
    int method;
    unsigned claimed;
    unsigned at, packed;
} entry_t;

static unsigned entry_crc(const entry_t *e)
{
    return (unsigned)crc32(0, (const unsigned char *)e->data, (unsigned)strlen(e->data));
}

/* An archive that lists `count` entries and says it lists `claimed`. */
static void make_archive(entry_t *entries, int count, int claimed)
{
    used = 0;
    for (int i = 0; i < count; ++i) {
        entry_t *e = &entries[i];
        unsigned char packed[2048];
        unsigned size = (unsigned)strlen(e->data);
        assert(size <= sizeof(packed));
        memcpy(packed, e->data, size);
        if (e->method) {
            z_stream z;
            memset(&z, 0, sizeof(z));
            assert(!deflateInit2_(&z, 9, 8, -15, 8, 0, zlibVersion(), (int)sizeof(z)));
            z.next_in = (void *)e->data;
            z.avail_in = size;
            z.next_out = (void *)packed;
            z.avail_out = sizeof(packed);
            assert(deflate(&z, 4) == 1);
            size = (unsigned)z.total_out;
            deflateEnd(&z);
        }
        e->at = (unsigned)used;
        e->packed = size;
        put(0x04034b50, 4), put(20, 2), put(0, 2), put(e->method, 2), put(0, 4), put(entry_crc(e), 4);
        put(size, 4), put(e->claimed, 4), put((unsigned)strlen(e->name), 2), put(0, 2);
        put_text(e->name);
        memcpy(bytes + used, packed, size);
        used += size;
    }
    unsigned start = (unsigned)used;
    for (int i = 0; i < count; ++i) {
        entry_t *e = &entries[i];
        put(0x02014b50, 4), put(20, 2), put(20, 2), put(0, 2), put(e->method, 2), put(0, 4), put(entry_crc(e), 4);
        put(e->packed, 4), put(e->claimed, 4), put((unsigned)strlen(e->name), 2);
        put(0, 2), put(0, 2), put(0, 2), put(0, 2), put(0, 4), put(e->at, 4);
        put_text(e->name);
    }
    unsigned length = (unsigned)used - start;
    put(0x06054b50, 4), put(0, 4), put(claimed, 2), put(claimed, 2), put(length, 4), put(start, 4), put(0, 2);
}

static pack_t *mount(const char *path, const unsigned char *data, size_t size)
{
    FILE *file = fopen(path, "wb");
    assert(file && fwrite(data, 1, size, file) == size && !fclose(file));
    return mounted = FS_LoadIwd(path, "Test.IWD", "main");
}

static void unmount(void)
{
    unzClose(mounted->handle);
    free(mounted->buildBuffer);
    free(mounted);
    mounted = NULL;
}

/* What the game does with an archive: list it, then open, read and seek in
 * each file, whole and in pieces. */
static void use_archive(void)
{
    for (int i = 0; i < mounted->numfiles; ++i) {
        const char *name = mounted->buildBuffer[i].name;
        char piece[64];
        void *data = NULL;
        fileHandle_t h;
        assert(name && strlen(name) < 256);
        FS_ListFilteredIwdFile(name, "", 0, 0, "", 0, 0, NULL, NULL, &listed);
        FS_ListFilteredIwdFile(name, "", 0, 0, "", 0, 1, NULL, NULL, &listed);
        if (!setjmp(errorJump)) {
            int length = FS_ReadFile(name, &data);
            if (data) {
                assert(length >= 0 && ((char *)data)[length] == 0);
                free(data);
            }
        } else if (fsh[TEST_HANDLE].zipFile) {
            FS_FCloseFile(TEST_HANDLE);
        }
        int length = FS_FOpenFileRead_Internal(name, &h, 1, 0, 0);
        if (!h)
            continue;
        assert(length >= 0);
        for (int turn = 0; turn < 64; ++turn) {
            int got = FS_Read(piece, sizeof(piece), h);
            assert(got >= 0 && got <= (int)sizeof(piece));
            if (!got)
                break;
        }
        FS_Seek(h, 3, 2);
        FS_Seek(h, 2, 0);
        FS_Seek(h, -1, 1);
        FS_Seek(h, 0, 2);
        FS_FCloseFile(h);
    }
}

static entry_t *good_entries(void)
{
    static char text[1200];
    static entry_t e[] = {
        {"Maps/One.txt", "stored text", 0, 11}, {"two.txt", text, 8, sizeof(text) - 1},
        {"empty.txt", "", 0, 0}, {"maps/", "", 0, 0}, {"two.txt", "the second of that name", 8, 23}};
    for (size_t i = 0; i < sizeof(text) - 1; ++i)
        text[i] = (char)('a' + i * i % 23 + (i % 7 == 0));
    return e;
}

static void expect(const char *name, const char *data, int length)
{
    void *read = NULL;
    assert(!setjmp(errorJump));
    assert(FS_ReadFile(name, &read) == length);
    assert(!memcmp(read, data, strlen(data)));
    for (int i = (int)strlen(data); i <= length; ++i)
        assert(((char *)read)[i] == 0);
    free(read);
}

static void good(const char *path)
{
    entry_t *e = good_entries();
    char out[32];
    fileHandle_t h;
    unsigned sums[3] = {entry_crc(&e[0]), entry_crc(&e[1]), entry_crc(&e[4])};
    fs_checksumFeed = 77;
    make_archive(e, 5, 5);
    mount(path, bytes, used);
    assert(mounted && mounted->numfiles == 5 && !strcmp(mounted->iwdBasename, "Test"));
    assert(!strcmp(mounted->buildBuffer[0].name, "maps/one.txt") && !strcmp(mounted->buildBuffer[3].name, "maps/"));
    assert(mounted->checksum == (int)crc32(0, (void *)sums, 12));
    assert(mounted->pure_checksum == (int)crc32(77, (void *)sums, 12));
    expect("maps/one.txt", "stored text", 11);
    expect("two.txt", "the second of that name", 23);
    expect("empty.txt", "", 0);
    unzSetCurrentFileInfoPosition(mounted->handle, mounted->buildBuffer[1].pos);
    assert(!unzOpenCurrentFile(mounted->handle));
    static char whole[1300];
    assert(unzReadCurrentFile(mounted->handle, (void *)whole, sizeof(whole)) == 1199 && !strcmp(whole, e[1].data));
    /* In pieces, after a seek, and at the end. */
    assert(FS_FOpenFileRead_Internal("maps/one.txt", &h, 1, 0, 0) == 11);
    assert(FS_Read(out, 7, h) == 7 && !memcmp(out, "stored ", 7));
    assert(FS_Read(out, 7, h) == 4 && !memcmp(out, "text", 4) && FS_Read(out, 7, h) == 0);
    assert(FS_Seek(h, 7, 2) == 0 && FS_Read(out, 4, h) == 4 && !memcmp(out, "text", 4));
    FS_FCloseFile(h);
    use_archive();
    unmount();
}

static void case_1(const char *path)
{
    entry_t less[] = {{"a.txt", "0123456789", 0, 1000}, {"none.txt", "", 0, 50}, {"b.txt", "0123456789", 8, 1000}};
    make_archive(less, 3, 3);
    mount(path, bytes, used);
    expect("a.txt", "0123456789", 1000);
    expect("none.txt", "", 50);
    expect("b.txt", "0123456789", 1000);
    unmount();
}

static void case_2(const char *path)
{
    for (int length = 254; length <= 400; length += length == 257 ? 143 : 1) {
        char text[401];
        memset(text, 'n', length);
        text[length] = 0;
        entry_t names[] = {{text, "abc", 0, 3}, {"after.txt", "def", 0, 3}};
        make_archive(names, 2, 2);
        mount(path, bytes, used);
        assert(mounted->numfiles == 2);
        assert(strlen(mounted->buildBuffer[0].name) == (size_t)(length < 255 ? length : 255));
        expect(mounted->buildBuffer[0].name, "abc", 3);
        expect("after.txt", "def", 3);
        unmount();
    }
}

static void case_3(const char *path)
{
    entry_t one[] = {{"a.txt", "abc", 0, 3}};
    make_archive(one, 1, 5);
    mount(path, bytes, used);
    assert(mounted->numfiles == 1);
    use_archive();
    unmount();
}

static void case_4(const char *path)
{
    fileHandle_t h;
    static const unsigned sizes[] = {0x80000000u, 0xffffffffu, 0xfffffffeu, 0x7fffffffu, 0x7ffffffeu, 0x40000001u, 0x40000000u};
    for (int method = 8; method >= 0; method -= 8) {
        for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
            entry_t big[] = {{"big.txt", "abc", method, sizes[i]}, {"after.txt", "def", 0, 3}};
            make_archive(big, 2, 2);
            mount(path, bytes, used);
            assert(mounted->numfiles == 2);
            use_archive();
            assert(FS_FOpenFileRead_Internal("big.txt", &h, 1, 0, 0) == (sizes[i] > 0x40000000u ? -1 : 0x40000000));
            if (h)
                FS_FCloseFile(h);
            expect("after.txt", "def", 3);
            unmount();
        }
    }
}

static int *step;

static void try_archive(const char *path, const unsigned char *data, size_t size)
{
    ++*step;
    alarm(10);
    if (mount(path, data, size)) {
        use_archive();
        unmount();
    }
}

static void every_byte(const char *path)
{
    unsigned char copy[sizeof(bytes)];
    make_archive(good_entries(), 5, 5);
    memcpy(copy, bytes, used);
    for (size_t at = 0; at < used; ++at) {
        for (int way = 0; way < 10; ++way) {
            copy[at] = way < 8 ? bytes[at] ^ (1 << way) : way == 8 ? 0 : 255;
            try_archive(path, copy, used);
        }
        copy[at] = bytes[at];
    }
}

static void random_damage(const char *path)
{
    unsigned char copy[sizeof(bytes)];
    unsigned state = 20261224;
    make_archive(good_entries(), 5, 5);
#define NEXT() (state ^= state << 13, state ^= state >> 17, state ^= state << 5)
    for (int turn = 0; turn < 200000; ++turn) {
        size_t size = used;
        memcpy(copy, bytes, used);
        for (int change = 1 + NEXT() % 8; change > 0; --change)
            copy[NEXT() % used] = (unsigned char)(NEXT() >> 8);
        if (NEXT() % 16 == 0)
            size = NEXT() % used;
        try_archive(path, copy, size);
    }
}

/* One line for each file of a real archive, and one for the archive. */
static int describe(const char *path)
{
    mounted = FS_LoadIwd(path, "x.iwd", "main");
    if (!mounted) {
        printf("%s: not an archive\n", path);
        return 0;
    }
    printf("%s: %i files, %08x, %08x\n", path, mounted->numfiles, mounted->checksum, mounted->pure_checksum);
    for (int i = 0; i < mounted->numfiles; ++i) {
        static unsigned char piece[32768];
        unsigned long sum = 0;
        long total = 0;
        int got;
        unzSetCurrentFileInfoPosition(mounted->handle, mounted->buildBuffer[i].pos);
        unzOpenCurrentFile(mounted->handle);
        fsh[TEST_HANDLE].handleFiles.file.z = mounted->handle;
        fsh[TEST_HANDLE].zipFile = mounted;
        while ((got = FS_Read(piece, sizeof(piece), TEST_HANDLE)) > 0) {
            sum = crc32(sum, piece, got);
            total += got;
        }
        printf("%s %i %li %08lx %i\n", mounted->buildBuffer[i].name, FS_filelength(TEST_HANDLE), total, sum, got);
        FS_FCloseFile(TEST_HANDLE);
    }
    unmount();
    return 0;
}

int main(int argc, char **argv)
{
    static const struct { const char *label; void (*run)(const char *); } groups[] = {
        {"good", good}, {"case 1", case_1}, {"case 2", case_2}, {"case 3", case_3}, {"case 4", case_4}, {"bytes", every_byte}, {"random", random_damage}};
    int failed = 0;
    if (argc > 1) {
        for (int i = 1; i < argc; ++i)
            describe(argv[i]);
        return 0;
    }
    step = mmap(NULL, sizeof(*step), PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
    assert(step != MAP_FAILED);
    for (size_t i = 0; i < sizeof(groups) / sizeof(groups[0]); ++i) {
        char path[] = "/tmp/cod2-archive-XXXXXX";
        int fd = mkstemp(path), status = 0;
        assert(fd >= 0);
        close(fd);
        fflush(stdout);
        *step = 0;
        pid_t child = fork();
        if (!child) {
            alarm(10);  /* and again for every damaged archive */
            groups[i].run(path);
            _exit(0);
        }
        assert(child > 0 && waitpid(child, &status, 0) == child);
        unlink(path);
        printf("archive: %s, %i damaged archives%s\n", groups[i].label, *step,
               !status ? "" : WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM ? ": the last one did not end" : ": failed");
        failed |= status != 0;
    }
    return failed;
}
