/* FS_Read (src/PC/universal/com_files.c) and the readers that size a read
 * from the file's own length. FS_Read loops until its count reaches zero and
 * hands the count to the system read as an unsigned number, so a negative
 * count read the rest of the file into the caller's buffer, from a loose file
 * or from an IWD. It now reads nothing for a count below zero.
 *
 * Five loaders read a fixed header, compare it with the expected word and
 * then read the file's length minus the header into a stack buffer, ending it
 * with a zero at that length:
 *   Com_LoadVolumeFalloffCurve      soundaliases/<name>.vfcurve  SNDCURVE
 *   Com_LoadSoundAliasFile          soundaliases/volumemodgroups.def
 *   G_ParseHitLocDmgTable           info/mp_lochit_dmgtable      LOCDMGTABLE
 *   BG_LoadWeaponDefInternal        weapons/<folder>/<name>      WEAPONFILE
 *   G_ParseWeaponAccurayGraphs      accuracy/<dir>/<graph>       WEAPONACCUFILE
 * A file shorter than its header is read only in part, so the compare also
 * looks at whatever the stack held. When that matched, the length went
 * negative and the zero was written before the buffer. Each case here first
 * leaves the expected word on the stack, the way an earlier call can, and
 * then loads a file that holds only the start of it. Such a file is now
 * refused with the message for a file that is not of that kind. Files with a
 * full header read their contents exactly as before.
 *
 * Every case runs in its own process, so one sanitizer report does not hide
 * the others. */
#include "common_types.h"
#include "imports.h"
#include <limits.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define TEST_HANDLE 1
#define ZIP_HANDLE 2

fileHandleData_t fsh[74];
struct saLoadObjGlob_type saLoadObjGlob;
float g_fHitLocDamageMult[19];

static jmp_buf errorJump;
static char lastError[256];
static char printed[2048];
static char parsedText[256];
static int parsedSeen;
static unsigned int zipReadLength;
static int zipReads;

/* The file the loaders open, whatever name they ask for. */
static const byte *fileData;
static size_t fileSize;
static char openedName[128];
static int closed;

void Com_Error(int code, const char *fmt, ...)
{
    va_list ap;
    (void)code;
    va_start(ap, fmt);
    vsnprintf(lastError, sizeof(lastError), fmt, ap);
    va_end(ap);
    longjmp(errorJump, 1);
}

void Com_Printf(const char *fmt, ...)
{
    va_list ap;
    size_t used = strlen(printed);
    va_start(ap, fmt);
    vsnprintf(printed + used, sizeof(printed) - used, fmt, ap);
    va_end(ap);
}

int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list ap;
    int length;
    va_start(ap, fmt);
    length = vsnprintf(dest, (size_t)size, fmt, ap);
    va_end(ap);
    return length;
}

long unztell(unzFile file)
{
    (void)file;
    return 0;
}

int unzReadCurrentFile(unzFile file, voidp buf, unsigned len)
{
    (void)file;
    (void)buf;
    zipReadLength = len;
    ++zipReads;
    if (len > INT_MAX) {
        fprintf(stderr, "archive read of %u bytes\n", len);
        abort();
    }
    return 0;
}

/* Opens the test's file on a real stream, as the game opens a loose file. */
static int open_test_file(const char *name, int *handle)
{
    char path[1024];
    const char *tmp = getenv("TMPDIR");
    FILE *stream;
    int fd;

    snprintf(openedName, sizeof(openedName), "%s", name);
    snprintf(path, sizeof(path), "%s/cod2-read-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    fd = mkstemp(path);
    if (fd < 0 || write(fd, fileData, fileSize) != (ssize_t)fileSize) {
        perror("test file");
        exit(2);
    }
    close(fd);
    stream = fopen(path, "rb");
    unlink(path);
    if (!stream) {
        perror("test file");
        exit(2);
    }
    memset(&fsh[TEST_HANDLE], 0, sizeof(fsh[TEST_HANDLE]));
    fsh[TEST_HANDLE].handleFiles.file.o = stream;
    fsh[TEST_HANDLE].fileSize = (int)fileSize;
    *handle = TEST_HANDLE;
    return (int)fileSize;
}

int FS_FOpenFileRead(const char *filename, int *file, int uniqueFILE)
{
    (void)uniqueFILE;
    return open_test_file(filename, file);
}

int FS_FOpenFileByMode(const char *filename, int *file, int mode)
{
    (void)mode;
    return open_test_file(filename, file);
}

void FS_FCloseFile(int h)
{
    if (h == TEST_HANDLE && fsh[h].handleFiles.file.o) {
        fclose(fsh[h].handleFiles.file.o);
        fsh[h].handleFiles.file.o = NULL;
        ++closed;
    }
}

/* The sound alias file itself is read whole; the test only needs the
 * volume groups file that is read before it. */
int FS_ReadFile(const char *qpath, void **buffer)
{
    static char aliases[] = "name,file\n";
    (void)qpath;
    *buffer = aliases;
    return (int)sizeof(aliases) - 1;
}

void FS_FreeFile(void *buffer) { (void)buffer; }
void Cmd_AddCommand(const char *name, void (*function)(void)) { (void)name; (void)function; }
void *Hunk_AllocLowInternal(int size) { return calloc(1, (size_t)size); }
unsigned int Scr_AllocString(const char *str, int flag) { (void)str; (void)flag; return 1; }

/* Where each loader hands its text on, the case ends: what it read is kept. */
static void keep_text(const char *text)
{
    snprintf(parsedText, sizeof(parsedText), "%s", text);
    parsedSeen = 1;
    longjmp(errorJump, 2);
}

void Com_BeginParseSession(const char *name) { (void)name; }
void Com_EndParseSession(void) {}
const char *Com_Parse(const char **data) { keep_text(*data); return ""; }
int Info_Validate(const char *s) { keep_text(s); return 0; }

void Sys_LoadingProgress(void) {}
#include "file_read_source.h"

extern Bool Com_LoadVolumeFalloffCurve(const char *name, SndCurve *curve);
extern void Com_LoadSoundAliasFile(const char *loadspec, const char *loadspecCurGame, const char *sourceFile);
extern void G_ParseHitLocDmgTable(void);
extern WeaponDef *BG_LoadWeaponDefInternal(const char *folder, const char *name);
extern Bool G_ParseWeaponAccurayGraphs(WeaponDef *weapDef);

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static void __attribute__((noinline)) keep_area(volatile char *area)
{
    __asm__ volatile("" : : "r"(area) : "memory");
}

/* Leaves the header word on the stack below this frame, every 16 bytes, so
 * a buffer there starts with it wherever the compiler placed the buffer. */
static void __attribute__((noinline)) leave_on_stack(const char *word)
{
    volatile char area[64 * 1024];
    size_t length = strlen(word);
    size_t i, j;

    for (i = 0; i + 16 <= sizeof(area); i += 16)
        for (j = 0; j < 16; ++j)
            area[i + j] = j < length ? word[j] : 0;
    keep_area(area);
}

struct outcome {
    int result;
    int error;
    int parsed;
};

enum loader { CURVE, VOLUME_GROUPS, HITLOC, WEAPON, ACCURACY };

static const char *const headers[] = {"SNDCURVE", "VOLUMEMODGROUPS", "LOCDMGTABLE", "WEAPONFILE",
                                      "WEAPONACCUFILE"};

static struct outcome __attribute__((noinline)) load(enum loader which)
{
    struct outcome r;
    int jumped;

    memset(&r, 0, sizeof(r));
    lastError[0] = printed[0] = parsedText[0] = '\0';
    parsedSeen = closed = 0;
    jumped = setjmp(errorJump);
    if (jumped) {
        r.error = jumped == 1;
        r.parsed = parsedSeen;
        return r;
    }
    switch (which) {
    case CURVE: {
        SndCurve curve;
        r.result = Com_LoadVolumeFalloffCurve("test", &curve);
        break;
    }
    case VOLUME_GROUPS:
        Com_LoadSoundAliasFile("", "", "test.csv");
        break;
    case HITLOC:
        G_ParseHitLocDmgTable();
        break;
    case WEAPON:
        r.result = BG_LoadWeaponDefInternal("mp", "test_mp") != NULL;
        break;
    case ACCURACY: {
        static WeaponDef def;
        static char graph[] = "test";
        memset(&def, 0, sizeof(def));
        def.accuracyGraphName[0] = graph;
        r.result = G_ParseWeaponAccurayGraphs(&def);
        break;
    }
    }
    return r;
}

static int refused(enum loader which)
{
    static const char *const messages[] = {
        "does not appear to be a sndcurve file", "does not appear to be a volumemodgroups file",
        "does not appear to be a hitloc damage table", "does not appear to be a weapon file",
        "does not appear to be an ai weapon accuracy file"};
    return strstr(lastError, messages[which]) || strstr(printed, messages[which]);
}

/* A file holding only part of its header, after the whole word was left on
 * the stack. */
static void short_file(int which)
{
    static byte data[16];
    struct outcome r;
    size_t keep = strlen(headers[which]) - 3;

    memcpy(data, headers[which], keep);
    fileData = data;
    fileSize = keep;
    leave_on_stack(headers[which]);
    r = load((enum loader)which);
    CHECK(!r.parsed && !r.result);
    CHECK(refused((enum loader)which));
}

/* A file holding exactly its header and nothing else. */
static void header_only(int which)
{
    static byte data[16];
    struct outcome r;

    memcpy(data, headers[which], strlen(headers[which]));
    fileData = data;
    fileSize = strlen(headers[which]);
    r = load((enum loader)which);
    CHECK(!refused((enum loader)which));
    CHECK(r.parsed && parsedText[0] == '\0');
}

/* A file as the game ships it: the header, then the text that is parsed. */
static void genuine(int which)
{
    static byte data[128];
    static const char body[] = "\\head\\1.5\\neck\\1";
    struct outcome r;
    size_t length = strlen(headers[which]);

    memcpy(data, headers[which], length);
    memcpy(data + length, body, sizeof(body) - 1);
    fileData = data;
    fileSize = length + sizeof(body) - 1;
    r = load((enum loader)which);
    CHECK(!refused((enum loader)which));
    CHECK(r.parsed && strcmp(parsedText, body) == 0);
}

/* A file whose header is wrong is refused as before. */
static void wrong_header(int which)
{
    static byte data[32];
    struct outcome r;

    memset(data, 'X', sizeof(data));
    fileData = data;
    fileSize = sizeof(data);
    r = load((enum loader)which);
    CHECK(!r.parsed && refused((enum loader)which));
}

/* FS_Read with a negative count into a 64-byte buffer, from a loose file
 * with 4 KB in it: nothing is read and the file position does not move. */
static void negative_count(int count)
{
    static byte data[4096];
    byte *buffer = malloc(64);
    int handle;

    memset(data, 0x5a, sizeof(data));
    fileData = data;
    fileSize = sizeof(data);
    open_test_file("negative", &handle);
    CHECK(FS_Read(buffer, count, handle) == 0);
    CHECK(ftell(fsh[handle].handleFiles.file.o) == 0);
    CHECK(FS_Read(buffer, 64, handle) == 64 && buffer[63] == 0x5a);
    FS_FCloseFile(handle);
    free(buffer);
}

/* The same from a file inside an IWD: the archive is not asked to read. */
static void negative_count_archive(int count)
{
    byte buffer[64];

    memset(&fsh[ZIP_HANDLE], 0, sizeof(fsh[ZIP_HANDLE]));
    fsh[ZIP_HANDLE].zipFile = (pack_t *)(uintptr_t)1;
    zipReads = 0;
    CHECK(FS_Read(buffer, count, ZIP_HANDLE) == 0);
    CHECK(zipReads == 0);
    CHECK(FS_Read(buffer, 64, ZIP_HANDLE) == 0);
    CHECK(zipReads == 1 && zipReadLength == 64);
}

/* Zero and ordinary counts read as before, in pieces up to the end. */
static void ordinary_counts(int unused)
{
    static byte data[100];
    byte buffer[128];
    int handle, i;

    (void)unused;
    for (i = 0; i < (int)sizeof(data); ++i)
        data[i] = (byte)i;
    fileData = data;
    fileSize = sizeof(data);
    open_test_file("ordinary", &handle);
    CHECK(FS_Read(buffer, 0, handle) == 0);
    CHECK(FS_Read(buffer, 40, handle) == 40 && buffer[39] == 39);
    CHECK(FS_Read(buffer, 60, handle) == 60 && buffer[0] == 40 && buffer[59] == 99);
    CHECK(FS_Read(buffer, 10, handle) == 0);
    FS_FCloseFile(handle);
}

struct test {
    const char *name;
    void (*run)(int argument);
    int argument;
};

int main(void)
{
    static const struct test tests[] = {
        {"count -1", negative_count, -1},
        {"count -4096", negative_count, -4096},
        {"most negative count", negative_count, INT_MIN},
        {"count -1 from an archive", negative_count_archive, -1},
        {"most negative count from an archive", negative_count_archive, INT_MIN},
        {"zero and ordinary counts", ordinary_counts, 0},
        {"short sndcurve file", short_file, CURVE},
        {"short volumemodgroups file", short_file, VOLUME_GROUPS},
        {"short hitloc damage table", short_file, HITLOC},
        {"short weapon file", short_file, WEAPON},
        {"short accuracy graph", short_file, ACCURACY},
        {"sndcurve header only", header_only, CURVE},
        {"volumemodgroups header only", header_only, VOLUME_GROUPS},
        {"hitloc header only", header_only, HITLOC},
        {"weapon header only", header_only, WEAPON},
        {"accuracy header only", header_only, ACCURACY},
        {"genuine sndcurve", genuine, CURVE},
        {"genuine volumemodgroups", genuine, VOLUME_GROUPS},
        {"genuine hitloc damage table", genuine, HITLOC},
        {"genuine weapon file", genuine, WEAPON},
        {"genuine accuracy graph", genuine, ACCURACY},
        {"wrong sndcurve header", wrong_header, CURVE},
        {"wrong volumemodgroups header", wrong_header, VOLUME_GROUPS},
        {"wrong hitloc header", wrong_header, HITLOC},
        {"wrong weapon header", wrong_header, WEAPON},
        {"wrong accuracy header", wrong_header, ACCURACY},
    };
    int failed = 0;
    size_t i;

    for (i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        int status;
        pid_t child;

        fflush(stdout);
        fflush(stderr);
        child = fork();
        if (child < 0) {
            perror("fork");
            return 2;
        }
        if (!child) {
            tests[i].run(tests[i].argument);
            _exit(failures ? 1 : 0);
        }
        if (waitpid(child, &status, 0) != child) {
            perror("waitpid");
            return 2;
        }
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
            printf("  ok   %s\n", tests[i].name);
        } else {
            printf("  FAIL %s (%s %d)\n", tests[i].name, WIFEXITED(status) ? "exit" : "signal",
                   WIFEXITED(status) ? WEXITSTATUS(status) : WTERMSIG(status));
            ++failed;
        }
    }
    fflush(stdout);
    if (failed) {
        fprintf(stderr, "%d of %zu cases failed\n", failed, sizeof(tests) / sizeof(tests[0]));
        return 1;
    }
    return 0;
}
