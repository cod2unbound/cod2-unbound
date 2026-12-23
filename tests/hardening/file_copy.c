/* FS_CopyFile (com_files.c) and Com_CopyFinalStringEdFile
 * (com_sndalias_load_obj.c) size their read from the position at the end of
 * the file. That is -1 when the position cannot be told, as for a pipe, and
 * was read as a very large number. Sys_StreamedRead (mac_common.c) multiplies
 * two sizes. Each case runs in its own process. */
#include "common_types.h"
#include "imports.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static jmp_buf stopped;
static int errors, readCount = -1;
static int source; /* 0: an ordinary file, 1: a pipe, 2: an empty file */
static FILE *written;

void Com_Error(int code, const char *fmt, ...)
{
    (void)code;
    errors += strstr(fmt, "Short read") != NULL;
    longjmp(stopped, 1);
}
void Com_Printf(const char *fmt, ...) { (void)fmt; }
FILE *FS_FileOpen(const char *name, const char *mode)
{
    (void)name;
    if (mode[0] == 'w')
        return written = tmpfile();
    if (source == 1) {
        int ends[2];
        if (pipe(ends) || write(ends[1], "text", 4) != 4)
            exit(2);
        close(ends[1]);
        return fdopen(ends[0], "rb");
    }
    FILE *file = tmpfile();
    if (source == 0)
        fputs("contents", file);
    rewind(file);
    return file;
}
int FS_FileSeek(FILE *file, int offset, int origin) { return fseek(file, offset, origin); }
size_t FS_FileRead(void *out, size_t size, size_t count, FILE *file) { return fread(out, size, count, file); }
size_t FS_FileWrite(const void *from, size_t size, size_t count, FILE *file) { return fwrite(from, size, count, file); }
void FS_FileClose(FILE *file) { if (file != written) fclose(file); }
int FS_CreatePath(char *path) { (void)path; return 0; }
void FS_Remove(const char *path) { (void)path; }
int FS_Read(void *buffer, int length, int handle) { (void)buffer; (void)handle; return readCount = length; }

#include "file_copy_source.h"

static int copy_file(int which)
{
    char name[] = "file";
    errors = 0;
    if (!setjmp(stopped)) {
        if (which)
            Com_CopyFinalStringEdFile(name, name);
        else
            FS_CopyFile(name, name);
    }
    return errors;
}

static int run(int test)
{
    char text[16] = "";
    switch (test) {
    case 0: case 1:
        source = 1;
        return copy_file(test) == 1;
    case 2: case 3:
        source = 0;
        if (copy_file(test - 2) || ftell(written) != 8)
            return 0;
        rewind(written);
        return fread(text, 1, 15, written) == 8 && !strcmp(text, "contents");
    case 4: case 5:
        source = 2;
        return !copy_file(test - 4) && ftell(written) == 0;
    case 6:
        return Sys_StreamedRead(text, 0x10000, 0x10001, 1) == 0 && readCount == -1;
    case 7:
        return Sys_StreamedRead(text, -1, 1, 1) == 0 && readCount == -1;
    default:
        return Sys_StreamedRead(text, 65544, 1, 1) == 65544 && readCount == 65544 && Sys_StreamedRead(text, 4, 4, 1) == 16;
    }
}

int main(void)
{
    static const char *const names[] = {"copy of a pipe", "subtitle copy of a pipe", "copy", "subtitle copy", "empty copy",
                                        "empty subtitle copy", "read size over the limit", "negative read size", "ordinary read sizes"};
    int failures = 0;
    for (int i = 0; i < 9; ++i) {
        int status;
        pid_t child = fork();
        if (!child)
            _exit(!run(i));
        waitpid(child, &status, 0);
        if (status) {
            fprintf(stderr, "failed: %s\n", names[i]);
            ++failures;
        }
    }
    return failures != 0;
}
