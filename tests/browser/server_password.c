#include "web/server_password.h"
#include <assert.h>
#include <stdio.h>

static char name[32], value[128];
static int sets;

static void set(const char *dvar, const char *text)
{
    ++sets;
    strcpy(name, dvar);
    strcpy(value, text);
}

int main(void)
{
    char longest[129];

    /* A start without a password leaves the setting alone. */
    Web_ApplyServerPassword(set);
    assert(sets == 0);

    assert(Web_KeepServerPassword("two words"));
    Web_ApplyServerPassword(set);
    assert(sets == 1 && !strcmp(name, "password") && !strcmp(value, "two words"));
    for (size_t i = 0; i < sizeof(webServerPassword); ++i)
        assert(!webServerPassword[i]);
    Web_ApplyServerPassword(set);
    assert(sets == 1);

    assert(!Web_KeepServerPassword(""));
    assert(!Web_KeepServerPassword("a;quit"));
    assert(!Web_KeepServerPassword("a\"b"));
    assert(!Web_KeepServerPassword("a\\b"));
    assert(!Web_KeepServerPassword("a\nb"));
    assert(!Web_KeepServerPassword("caf\xc3\xa9"));
    memset(longest, 'a', 128);
    longest[128] = 0;
    assert(!Web_KeepServerPassword(longest));
    longest[127] = 0;
    assert(Web_KeepServerPassword(longest));
    Web_ApplyServerPassword(set);
    assert(sets == 2 && !strcmp(value, longest));
    puts("PASS server password hand-over");
    return 0;
}
