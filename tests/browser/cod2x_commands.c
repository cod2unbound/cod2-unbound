/* A CoD2x command keeps // inside a word and after a colon in the browser build, as on the desktop.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/PC/qcommon
 * -Isrc/web/seams -I. tests/browser/cod2x_commands.c -sERROR_ON_UNDEFINED_SYMBOLS=0
 * -o commands.js && node commands.js */
#include "PC/qcommon/cmd.c"
#include "PC/qcommon/cod2x_policy.c"
#include <assert.h>
#include <stdio.h>

static int warnings;
void Com_Printf(const char *format, ...) { (void)format; ++warnings; }

static void split(const char *line, int expected, const char *last)
{
    Cmd_TokenizeString(line);
    if (Cmd_Argc() != expected || strcmp(Cmd_Argv(expected - 1), last)) {
        printf("%s: %d words, last \"%s\"\n", line, Cmd_Argc(), Cmd_Argv(Cmd_Argc() - 1));
        assert(!"split as CoD2x splits it");
    }
}

int main(void)
{
    static char large[9000];

    split("set url http://example.invalid/maps", 3, "http://example.invalid/maps");
    split("set url //comment", 2, "url");
    split("say \"two words\" third", 3, "third");
    split("say one /* left out */ two", 3, "two");
    split("say \"a // b\"", 2, "a // b");
    split("say \"a \\\" b\"", 2, "a \" b");

    /* More text than the buffer holds is refused whole, with a line in the console. */
    memset(large, 'a', sizeof(large) - 1);
    assert(!warnings);
    Cmd_TokenizeString(large);
    assert(Cmd_Argc() == 0 && warnings == 1);

    printf("CoD2x command splitting: pass\n");
    return 0;
}
