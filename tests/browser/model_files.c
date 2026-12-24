/* See model_files.py. The damaged model and animation files of tests/lp64/xanim,
 * against the browser's 32-bit build. A page has no child processes, so every
 * load runs in this one and comes back with a jump where the native test ends
 * its child. The texts a mod brings go through the browser's own table. */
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

/* ---- a mod's texts, through the browser's own table ---- */

CStringEdPackage *TheStringPackage;
static const char *text_file;
void *Z_MallocInternal(int size) { return calloc(1, size); }
void Z_FreeInternal(void *block) { free(block); }
unsigned char *SE_LoadFileData(const char *name) { (void)name; return (unsigned char *)text_file; }
void SE_FreeFileDataAfterLoad(unsigned char *data) { (void)data; }
extern void SE_Init(void);
extern void SE_ShutDown(void);
extern const char *SE_Load(const char *name, int forceEnglish);
extern const char *SE_GetString(const char *reference);

static int texts, wrong;
static void Text(const char *what, const char *file, int forceEnglish, const char *want)
{
    SE_Init();
    text_file = file;
    const char *error = SE_Load("localizedstrings/mod.str", forceEnglish);
    const char *got = SE_GetString("MOD_A");
    texts++;
    if (error || !got || strcmp(got, want)) {
        printf("FAIL text: %s (%s, %.40s)\n", what, error ? error : "no error", got ? got : "nothing");
        wrong++;
    }
}

static void Texts(void)
{
    static char longText[6001], longFile[6100];
    memset(longText, 'x', 6000);
    snprintf(longFile, sizeof longFile, "REFERENCE A\nLANG_GERMAN \"%s\"\nENDMARKER\n", longText);
    Text("one foreign language", "REFERENCE A\nLANG_FRENCH \"Bonjour\"\nENDMARKER\n", 0, "Bonjour");
    Text("the last language wins", "REFERENCE A\nLANG_ENGLISH \"Hello\"\nLANG_FRENCH \"Bonjour\"\nENDMARKER\n", 0, "Bonjour");
    Text("English after another", "REFERENCE A\nLANG_FRENCH \"Bonjour\"\nLANG_ENGLISH \"Hello\"\nENDMARKER\n", 0, "Hello");
    Text("the same as in English", "REFERENCE A\nLANG_ENGLISH \"Hello\"\nLANG_FRENCH \"#same\"\nENDMARKER\n", 0, "Hello");
    Text("English only", "REFERENCE A\nLANG_ENGLISH \"Hello\"\nLANG_FRENCH \"Bonjour\"\nENDMARKER\n", 1, "Hello");
    Text("a long text", longFile, 0, longText);
    SE_ShutDown();
    printf("texts: %d of %d\n", texts - wrong, texts);
}

int main(void)
{
    char *none[] = {"model_files", NULL};
    quiet = 1;
    int failed = native_main(1, none);
    Texts();
    return failed || wrong;
}
