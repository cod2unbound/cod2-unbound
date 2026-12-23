/* The early boxes' wording before the game's text file is loaded: every WIN_ message the start-up code
 * names (REFERENCES, taken from its sources by game_link.sh) has words of its own, not its internal name. */
#include "common_types.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern const char *Win_LocalizeRef(const char *ref);

FILE *FS_FileOpen(const char *filename, const char *mode) { return NULL; }
size_t FS_FileRead(void *buffer, size_t size, size_t count, FILE *stream) { return 0; }
int FS_FileClose(FILE *stream) { return 0; }
int FS_FileSeek(FILE *file, long offset, int origin) { return 0; }
qboolean SEH_GetLanguageIndexForName(const char *name, language_t *lang) { return 0; }
void Com_BeginParseSession(const char *name) {}
void Com_EndParseSession(void) {}
const char *Com_Parse(const char **buf) { assert(!*buf); return ""; }
char *va(const char *format, ...)
{
    static char buffer[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return buffer;
}

static int Words(const char *ref, const char *expected)
{
    const char *text = Win_LocalizeRef(ref);
    int right = text && *text && strcmp(text, ref) && strcmp(text, "Call of Duty 2") && (!expected || !strcmp(text, expected));
    if (!right)
        printf("FAIL: %s reads \"%s\"\n", ref, text ? text : "(nothing)");
    return right;
}

int main(void)
{
    static const char *const refs[] = { REFERENCES };
    int failures = 0, count = sizeof(refs) / sizeof(*refs);
    for (int i = 0; i < count; ++i)
        failures += !Words(refs[i], NULL);
    failures += !Words("WIN_COMPUTER_CHANGE_TITLE", "Set Optimal Settings?");
    if (!failures)
        printf("PASS: all %d early messages have their English wording without the text file\n", count);
    return failures != 0;
}
