/* CL_ReadDemoMessage (src/PC/client_mp/cl_main_mp.c) reads a recording one
 * message at a time: a sequence number, a length, then that many bytes into a
 * fixed MAX_MSGLEN buffer through FS_Read (src/PC/universal/com_files.c). A
 * length of -1 ends playback and one past the buffer raises an error, but the
 * test was signed, so any other negative length became the byte count of the
 * read and the rest of the file went into the buffer. Such a length is now
 * refused with the same error before anything is read. Every case runs in its
 * own process, so one sanitizer report does not hide the others. Recordings
 * as the game writes them (CL_WriteDemoMessage, CL_StopRecord_f) read exactly
 * as before. */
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

#define DEMO_HANDLE 1

clientConnection_t clientConnections[1];
const clientConnection_t *clc = &clientConnections[0];
struct clientStatic_t cls;
fileHandleData_t fsh[74];

static jmp_buf errorJump;
static char lastError[256];
static char printed[1024];
static int completed;
static int parsed;
static int parsedSize[8];
static int parsedAck[8];
static byte parsedFirst[8];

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

void CL_DemoCompleted(void) { ++completed; }
void CL_DemoMessageRead(void) {} /* notes the end of a map's first message for the jumps */

void MSG_Init(msg_t *buf, byte *data, int length)
{
    memset(buf, 0, sizeof(*buf));
    buf->data = data;
    buf->maxsize = length;
}

int unzReadCurrentFile(unzFile file, voidp buf, unsigned len)
{
    (void)file;
    (void)buf;
    (void)len;
    fprintf(stderr, "unexpected read from an archive\n");
    abort();
}

void CL_ParseServerMessage(msg_t *msg)
{
    if (parsed < 8) {
        parsedSize[parsed] = msg->cursize;
        parsedAck[parsed] = clientConnections[0].reliableAcknowledge;
        parsedFirst[parsed] = msg->cursize > msg->readcount ? msg->data[msg->readcount] : 0;
    }
    ++parsed;
}

void Sys_LoadingProgress(void) {}
#include "demo_source.h"

/* A recording built in memory, as CL_WriteDemoMessage lays it out. */
static byte *file;
static size_t fileSize, fileCapacity;

static void put(const void *data, size_t size)
{
    if (fileSize + size > fileCapacity) {
        fileCapacity = (fileSize + size) * 2;
        file = realloc(file, fileCapacity);
    }
    memcpy(file + fileSize, data, size);
    fileSize += size;
}

static void put_int(int value) { put(&value, 4); }

static void put_fill(size_t count, byte value)
{
    while (count--)
        put(&value, 1);
}

/* One message: sequence, length, the acknowledgement and payload bytes. */
static void put_message(int sequence, int ack, int payload, byte fill)
{
    put_int(sequence);
    put_int(4 + payload);
    put_int(ack);
    put_fill((size_t)payload, fill);
}

static void put_end(void)
{
    put_int(-1);
    put_int(-1);
}

static void start(void) { fileSize = 0; }

struct outcome {
    int parsed;
    int completed;
    int error;
    int truncated;
    long position;
};

/* Plays the recording until playback ends or raises an error, at most
 * `reads` messages, and reports what the reader did. */
static struct outcome play(int reads)
{
    struct outcome result;
    char path[1024];
    const char *tmp = getenv("TMPDIR");
    FILE *stream;
    int fd;

    snprintf(path, sizeof(path), "%s/cod2-demo-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    fd = mkstemp(path);
    if (fd < 0 || write(fd, file, fileSize) != (ssize_t)fileSize) {
        perror("demo file");
        exit(2);
    }
    close(fd);
    stream = fopen(path, "rb");
    unlink(path);
    if (!stream) {
        perror("demo file");
        exit(2);
    }

    memset(&fsh[DEMO_HANDLE], 0, sizeof(fsh[DEMO_HANDLE]));
    fsh[DEMO_HANDLE].handleFiles.file.o = stream;
    fsh[DEMO_HANDLE].fileSize = (int)fileSize;
    memset(clientConnections, 0, sizeof(clientConnections));
    clientConnections[0].demofile = DEMO_HANDLE;
    clientConnections[0].demoplaying = 1;
    lastError[0] = printed[0] = '\0';
    completed = parsed = 0;

    memset(&result, 0, sizeof(result));
    if (setjmp(errorJump)) {
        result.error = 1;
    } else {
        while (reads-- && !completed)
            CL_ReadDemoMessage();
    }
    result.parsed = parsed;
    result.completed = completed;
    result.truncated = strstr(printed, "Demo file was truncated.") != NULL;
    result.position = ftell(stream);
    fclose(stream);
    return result;
}

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static int too_long_error(void)
{
    return strstr(lastError, "demoMsglen > MAX_MSGLEN") != NULL;
}

/* A recording the game wrote: three messages and the end marker. */
static void genuine(int unused)
{
    struct outcome r;

    (void)unused;
    start();
    put_message(100, 5, 40, 0x11);
    put_message(101, 6, 0, 0);
    put_message(102, 7, 900, 0x22);
    put_end();
    r = play(10);
    CHECK(!r.error && r.completed == 1 && !r.truncated);
    CHECK(r.parsed == 3);
    CHECK(parsedSize[0] == 44 && parsedSize[1] == 4 && parsedSize[2] == 904);
    CHECK(parsedAck[0] == 5 && parsedAck[1] == 6 && parsedAck[2] == 7);
    CHECK(parsedFirst[0] == 0x11 && parsedFirst[2] == 0x22);
    CHECK(r.position == (long)fileSize);
}

static void end_marker(int unused)
{
    struct outcome r;

    (void)unused;
    start();
    put_end();
    r = play(10);
    CHECK(!r.error && r.completed == 1 && r.parsed == 0 && !r.truncated);
}

/* The longest message the buffer holds still plays. */
static void longest(int unused)
{
    struct outcome r;

    (void)unused;
    start();
    put_message(1, 3, MAX_MSGLEN - 4, 0x33);
    put_end();
    r = play(10);
    CHECK(!r.error && r.completed == 1 && r.parsed == 1);
    CHECK(parsedSize[0] == MAX_MSGLEN && parsedFirst[0] == 0x33);
}

static void too_long(int unused)
{
    struct outcome r;

    (void)unused;
    start();
    put_int(1);
    put_int(MAX_MSGLEN + 1);
    put_fill(MAX_MSGLEN + 4096, 0x44);
    r = play(10);
    CHECK(r.error && too_long_error());
    CHECK(r.parsed == 0 && r.position == 8);
}

/* A negative length other than -1, with more than a buffer of data after it. */
static void negative(int length)
{
    struct outcome r;

    start();
    put_message(1, 2, 16, 0x55);
    put_int(2);
    put_int(length);
    put_fill(MAX_MSGLEN + 4096, 0x66);
    put_end();
    r = play(10);
    CHECK(r.error && too_long_error());
    CHECK(r.parsed == 1 && r.position == 8 + 20 + 8);
}

/* A length past the end of the file is a truncated recording, as before. */
static void past_end(int unused)
{
    struct outcome r;

    (void)unused;
    start();
    put_message(1, 2, 16, 0x77);
    put_int(2);
    put_int(100);
    put_fill(10, 0x88);
    r = play(10);
    CHECK(!r.error && r.truncated && r.completed == 1 && r.parsed == 1);
}

/* The file ends inside a sequence number or a length: playback ends. */
static void cut_header(int unused)
{
    struct outcome r;

    (void)unused;
    start();
    put_message(1, 2, 16, 0x77);
    put_int(2);
    put_fill(2, 0);
    r = play(10);
    CHECK(!r.error && !r.truncated && r.completed == 1 && r.parsed == 1);

    start();
    put_message(1, 2, 16, 0x77);
    put_fill(3, 0);
    r = play(10);
    CHECK(!r.error && !r.truncated && r.completed == 1 && r.parsed == 1);
}

/* A message shorter than its acknowledgement reaches the parser as before,
 * with nothing read past it. */
static void short_message(int unused)
{
    struct outcome r;

    (void)unused;
    start();
    put_int(1);
    put_int(2);
    put_fill(2, 0x99);
    put_end();
    r = play(10);
    CHECK(!r.error && r.completed == 1 && r.parsed == 1 && parsedSize[0] == 2);
}

struct test {
    const char *name;
    void (*run)(int length);
    int length;
};

int main(void)
{
    static const struct test tests[] = {
        {"genuine recording", genuine, 0},
        {"end marker", end_marker, 0},
        {"longest message", longest, 0},
        {"length past the buffer", too_long, 0},
        {"length -2", negative, -2},
        {"length -65536", negative, -65536},
        {"most negative length", negative, INT_MIN},
        {"length past the end of the file", past_end, 0},
        {"file ends inside a header", cut_header, 0},
        {"message shorter than its acknowledgement", short_message, 0},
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
            tests[i].run(tests[i].length);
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
