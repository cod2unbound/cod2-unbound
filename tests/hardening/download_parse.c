/* A transfer over the game connection (CL_ParseDownload, src/PC/client_mp/
 * cl_parse_mp.c) with a server that sends what it should not:
 * - a block that is negative or larger than the server's 2,048-byte block size;
 * - more bytes than the size it announced;
 * - an end before the announced size, or a file that is not a game archive;
 * and a client whose disk has no room or refuses a write. Each ends the download with a reason
 * before anything is installed, the block is not acknowledged and the partial
 * file goes. An ordinary transfer installs the file and records it. */
#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/net_hardening.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static clientConnection_t connection;
static clientConnection_t *connectionPointer = &connection;
byte **clc_ptr = (byte **)&connectionPointer;
static LegacyHacks legacy;
static LegacyHacks *legacyPointer = &legacy;
byte **download_ui_ptr = (byte **)&legacyPointer;
#if COD2_IS_PATCH_13
struct clientStatic_t cls;
#endif

/* The server's message, as a list of values the reads take in turn. */
static struct {
    int kind; /* 's' short, 'l' long, 'd' data of n bytes */
    int value;
    unsigned char fill;
} script[16];
static int scriptCount, scriptAt;

static unsigned char file[16384];
static int streaming;
static int fileSize, fileOpen, writeFails, placeFails, renamed, removed, recorded, errors, nextdls, stopdls;
static char lastError[512];

short MSG_ReadShort(msg_t *msg)
{
    (void)msg;
    CHECK(scriptAt < scriptCount && script[scriptAt].kind == 's');
    return (short)script[scriptAt++].value;
}
int MSG_ReadLong(msg_t *msg)
{
    (void)msg;
    CHECK(scriptAt < scriptCount && script[scriptAt].kind == 'l');
    return script[scriptAt++].value;
}
char *MSG_ReadString(msg_t *msg) { (void)msg; return ""; }
void MSG_ReadData(msg_t *msg, void *data, int len)
{
    (void)msg;
    CHECK(scriptAt < scriptCount && script[scriptAt].kind == 'd' && len >= 0);
    if (len > 0)
        memset(data, script[scriptAt].fill, (size_t)len);
    if (len >= 4 && script[scriptAt].fill == 'P')
        memcpy(data, "PK\3\4", 4);
    ++scriptAt;
}
/* One large buffer at a time, as the parser uses it. */
static void *largeBuffer;
void LargeLocal_LargeLocal(const LargeLocal *self, int size)
{
    (void)self;
    CHECK(largeBuffer == NULL);
    static byte storage[MAX_MSGLEN];
    CHECK(size > 0 && (size_t)size <= sizeof(storage));
    largeBuffer = storage;
}
void *LargeLocal_GetBuf(const LargeLocal *self) { (void)self; return largeBuffer; }
void ZN10LargeLocalD1Ev(LargeLocal *self)
{
    (void)self;
    largeBuffer = NULL;
}
void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void Com_Error(int code, const char *fmt, ...)
{
    va_list ap;
    (void)code;
    va_start(ap, fmt);
    vsnprintf(lastError, sizeof(lastError), fmt, ap);
    va_end(ap);
    ++errors;
}
char *va(const char *fmt, ...)
{
    static char text[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    return text;
}
void I_strncpyz(char *dest, const char *src, int destsize) { snprintf(dest, (size_t)destsize, "%s", src); }
void CL_AddReliableCommand(const char *command)
{
    if (!strncmp(command, "nextdl", 6))
        ++nextdls;
    else if (!strcmp(command, "stopdl"))
        ++stopdls;
}
static fileHandle_t OpenNew(void)
{
    fileSize = 0;
    fileOpen = 1;
    return 5;
}
fileHandle_t FS_SV_FOpenFileWrite(const char *name) { (void)name; return OpenNew(); }
fileHandle_t FS_SV_FOpenDownloadWrite(const char *name) { (void)name; return OpenNew(); }
int FS_Write(const void *buffer, int len, fileHandle_t h)
{
    CHECK(h == 5 && fileOpen);
    if (writeFails)
        return 0;
    if (streaming) {
        /* Validate every byte without keeping a second 128 MiB copy. */
        byte expected[2048];
        int number = fileSize / 2048;
        memset(expected, number ? (number % 67) : 'P', sizeof(expected));
        if (!number) {
            memcpy(expected, "PK\3\4", 4);
            memcpy(file, buffer, 4);
        }
        CHECK(len > 0 && len <= 2048 && !memcmp(buffer, expected, (size_t)len));
        fileSize += len;
    } else if (len > 0 && fileSize + len <= (int)sizeof(file)) {
        memcpy(file + fileSize, buffer, (size_t)len);
        fileSize += len;
    }
    return len;
}
void FS_FCloseFile(fileHandle_t h) { CHECK(h == 5); fileOpen = 0; }
int FS_SV_Rename(const char *from, const char *to) { (void)from; (void)to; renamed += !placeFails; return !placeFails; }
void FS_SV_RemoveDownload(const char *name) { (void)name; ++removed; }
void FS_RecordDownload(const char *name) { (void)name; ++recorded; }
void FS_IwdArrived(void) {}
/* The checks the real one (qcommon/files.c) makes, on the file written here. */
const char *FS_SV_DownloadProblem(const char *name, int expected)
{
    (void)name;
    if (fileSize <= 0)
        return "the file is empty";
    if (expected > 0 && fileSize != expected)
        return "the file is not the size the server announced";
    if (fileSize < 4 || memcmp(file, "PK\3\4", 4))
        return "not a game file";
    return NULL;
}
char *Dvar_GetString(const char *name) { (void)name; return "/game/home"; }
int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    int length;
    va_list ap;
    va_start(ap, fmt);
    length = vsnprintf(dest, (size_t)size, fmt, ap);
    va_end(ap);
    return length;
}
static long long freeBytes;
long long Sys_DiskFreeBytes(const char *path) { CHECK(!strcmp(path, "/game/home/")); return freeBytes; }
int CL_ClearStaticDownload(void) { return 0; }
void CL_WritePacket(void) {}
void CL_NextDownload(void) {}
void CL_ParseWWWDownload(msg_t *msg) { (void)msg; CHECK(0); }

#include "download_parse_source.h"

static void start(int announced)
{
    memset(&connection, 0, sizeof(connection));
    snprintf(connection.downloadName, sizeof(connection.downloadName), "main/zz_custom.iwd");
    snprintf(connection.downloadTempName, sizeof(connection.downloadTempName), "main/zz_custom.iwd.tmp");
    fileSize = fileOpen = writeFails = placeFails = renamed = removed = recorded = errors = nextdls = stopdls = 0;
    lastError[0] = '\0';
    freeBytes = -1; /* not known */
    (void)announced;
}

/* One svc_download message: block, (announced size for block 0), length, data. */
static void block(int number, int announced, int length, unsigned char fill)
{
    msg_t msg;
    memset(&msg, 0, sizeof(msg));
    scriptCount = scriptAt = 0;
    script[scriptCount++] = (typeof(script[0])){'s', number, 0};
    if (number == 0)
        script[scriptCount++] = (typeof(script[0])){'l', announced, 0};
    script[scriptCount++] = (typeof(script[0])){'s', length, 0};
    if (length > 0 && length <= 2048)
        script[scriptCount++] = (typeof(script[0])){'d', length, fill};
    CL_ParseDownload(&msg);
}

static void expect_refused(const char *what, int acknowledged)
{
    if (!(errors == 1 && renamed == 0 && recorded == 0 && removed >= 1 && stopdls == 1 && nextdls == acknowledged)) {
        fprintf(stderr, "%s: errors %d, installed %d, recorded %d, removed %d, stopdl %d, acknowledged %d of %d\n",
                what, errors, renamed, recorded, removed, stopdls, nextdls, acknowledged);
        ++failures;
    }
}

int main(void)
{
    /* An ordinary transfer of 5,000 bytes: three blocks and the end. */
    start(5000);
    block(0, 5000, 2048, 'P');
    block(1, 0, 2048, 'x');
    block(2, 0, 904, 'x');
    block(3, 0, 0, 0);
    CHECK(errors == 0 && renamed == 1 && recorded == 1 && nextdls == 4 && fileSize == 5000);

    /* Cross both the signed transition and block zero on the wire. The
     * second zero has no size field. Finish with a partial block and EOF. */
    const int full = 65537, total = full * 2048 + 37;
    start(total);
    streaming = 1;
    for (int n = 0; n <= full && !failures; ++n) {
        block(n, total, n < full ? 2048 : 37, n ? n % 67 : 'P');
        CHECK(scriptAt == scriptCount && !errors && nextdls == n + 1 && !renamed);
    }
    block(full + 1, 0, 0, 0);
    streaming = 0;
    CHECK(!fileOpen && !errors && !removed && !stopdls && renamed == 1 && recorded == 1);
    CHECK(fileSize == total && nextdls == full + 2 && connection.downloadCount == total);
    if (!failures) printf("PASS %s parser: %d bytes through both block-number wraps\n",
                          COD2_IS_PATCH_13 ? "1.3" : "1.0 layout", total);

    /* A negative block. */
    start(5000);
    block(0, 5000, 2048, 'P');
    block(1, 0, -5, 0);
    expect_refused("negative block", 1);

    /* A block larger than the server's block size. */
    start(9000);
    block(0, 9000, 2048, 'P');
    block(1, 0, 4000, 'x');
    expect_refused("oversized block", 1);

    /* More than announced. */
    start(3000);
    block(0, 3000, 2048, 'P');
    block(1, 0, 2048, 'x');
    expect_refused("past the announced size", 1);
    CHECK(fileSize <= 3000);

    /* The disk refuses the write: that block is not acknowledged. */
    start(5000);
    block(0, 5000, 2048, 'P');
    writeFails = 1;
    block(1, 0, 2048, 'x');
    expect_refused("write refused", 1);
#if COD2_IS_PATCH_13
    CHECK(strstr(lastError, "Could not save main/zz_custom.iwd."));

    /* No room for the size the server names first: not a byte is kept. */
    start(5000);
    freeBytes = 4999;
    block(0, 5000, 2048, 'P');
    expect_refused("no room", 0);
    CHECK(!fileSize && strstr(lastError, "Not enough room for main/zz_custom.iwd."));

    /* The disk fills up on the way. */
    start(5000);
    freeBytes = 5000;
    block(0, 5000, 2048, 'P');
    writeFails = 1;
    freeBytes = 100;
    block(1, 0, 2048, 'x');
    expect_refused("no room on the way", 1);
    CHECK(strstr(lastError, "Not enough room for main/zz_custom.iwd."));

#endif
    /* The end before the announced size. */
    start(5000);
    block(0, 5000, 2048, 'P');
    block(1, 0, 0, 0);
    expect_refused("short file", 2);

    /* Not a game archive. */
    start(4096);
    block(0, 4096, 2048, 'h');
    block(1, 0, 2048, 'h');
    block(2, 0, 0, 0);
    expect_refused("not an archive", 3);

    /* Whole and right, but it cannot be put at its name. */
    start(2048);
    placeFails = 1;
    block(0, 2048, 2048, 'P');
    block(1, 0, 0, 0);
    expect_refused("not saved", 2);

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
