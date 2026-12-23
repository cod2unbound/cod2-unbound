/* See map_files.py. The damaged picture files of tests/lp64/renderer, against
 * the browser's 32-bit build. A page has no child processes, so every load
 * runs in this one and comes back with a jump where the native test ends its
 * child. */
#include "common_types.h"
#include "imports.h"
#include "cod2_host.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* musl's own rlimit collides with the engine's declarations. */
#define _SYS_WAIT_H
/* The engine declares jmp_buf itself, so <setjmp.h> cannot be included. */
extern int setjmp(jmp_buf place) __attribute__((returns_twice));
extern void longjmp(jmp_buf place, int value) __attribute__((noreturn));
static jmp_buf child_end;
static void Waited(int child, int *status)
{
    if (status) *status = child - 1;
}
#define fork() setjmp(child_end)
#define _exit(code) longjmp(child_end, (code) + 1)
#define waitpid(child, status, options) Waited(child, status)
#define alarm(seconds) ((void)0)
#define WIFSIGNALED(status) 0
#define WIFEXITED(status) 1
#define WEXITSTATUS(status) (status)
/* The browser reads every slice of a volume and wants all of its bytes. */
#define PICTURE_KINDS 3
#define main native_main
#include "../lp64/renderer/image_files.c"
#undef main

/* The page hands whole DXT levels to WebGL. As there, a level the texture does
 * not have is left out: sides that are no powers of two bring one too many. */
void Host_UploadDxtLevel(void *texture, unsigned int level, const void *data, unsigned int bytes)
{
    struct Level *to = &levels[0][level];
    if (level >= (unsigned)levelCount) return;
    if (bytes != (unsigned)(to->row * to->rows)) {
        fprintf(stderr, "OUTSIDE: level %u of %u bytes\n", level, bytes);
        _exit(3);
    }
    memcpy(to->at, data, bytes);
}

int main(void)
{
    char *none[] = {"map_pictures", NULL};
    return native_main(1, none);
}
