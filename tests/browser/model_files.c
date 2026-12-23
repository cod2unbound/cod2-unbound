/* See model_files.py. The damaged model and animation files of tests/lp64/xanim,
 * against the browser's 32-bit build. A page has no child processes, so every
 * load runs in this one and comes back with a jump where the native test ends
 * its child. */
#include "common_types.h"
#include "imports.h"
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
#define fork() setjmp(child_end)
#define _exit(code) longjmp(child_end, (code) + 1)
#define waitpid(child, status, options) ((void)(*(status) = (child) - 1))
#define freopen(name, mode, stream) (stream)
#define alarm(seconds) ((void)0)
#define WIFSIGNALED(status) 0
#define WIFEXITED(status) 1
#define WEXITSTATUS(status) (status)
#define main native_main
#include "../lp64/xanim/model_files.c"
#undef main

int main(void)
{
    char *none[] = {"model_files", NULL};
    quiet = 1;
    return native_main(1, none);
}
