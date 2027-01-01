#include <assert.h>
#include <stdio.h>
#include "PC/stringed/strings147.h"

static const char *lookup(const char *key)
{
    if (!strcmp(key, "ORDER")) return "&&2/&&1/&&2/&&3";
    if (!strcmp(key, "TWICE")) return "&&1 &&1";
    if (!strcmp(key, "NAME")) return "^2&&1 won";
    if (!strcmp(key, "NEST")) return "(&&1)";
    if (!strcmp(key, "TEAM")) return "the &&2 team";
    if (!strcmp(key, "HINT")) return "Use [&&1]";
    if (!strcmp(key, "CYCLE")) return "&&1";
    if (!strcmp(key, "BAD")) return NULL;
    return key;
}

static void check(const char *input, const char *expect)
{
    char output[1024];
    assert(StringRender147(output, input, lookup, 0));
    if (strcmp(output, expect))
        fprintf(stderr, "got %s expected %s\n", output, expect);
    assert(!strcmp(output, expect));
}

int main(void)
{
    check("ORDER\x15\x15two", "two//two/");
    check("TWICE\x15word", "word word");
    check("NEST\x17TWICE\x15hello\x18", "(hello hello)");
    check("NEST\x14TEAM\x15red", "(the red team)");
    check("NEST\x15^1&&2^7 Fred\x15mate", "(^1mate^7 Fred)");
    check("NEST\x15one\x15two", "(one)two");
    check("NAME\x15@+$2Tom", "^2@+$2Tom^7^2 won");
    check("NAME\x15^1Tom", "^2^1Tom won");
    check("CYCLE\x14" "CYCLE", "");
    check("\x15@+\x15plain", "@+plain");
    check("HINT", "Use []");
    char output[1024], input[1024] = "TWICE\x15";
    assert(StringRender147(output, "HINT", lookup, 1) && !strcmp(output, "Use [&&1]"));
    check("BAD", "BAD");
    check("NEST\x17" "BAD\x18", "(BAD)");
    char many[256] = "TWICE";
    for (int i = 0; i < 32; ++i)
        strcat(many, "\x15x");
    strcat(many, "\x17NEST\x15unwanted\x18");
    check(many, "x xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
    assert(!StringRender147(output, "NEST\x17TWICE", lookup, 0));
    assert(!StringRender147(output, "NEST\x16x", lookup, 0));
    for (int i = 0; i < 320; ++i)
        strcat(input, "語");
    assert(StringRender147(output, input, lookup, 0));
    assert(strlen(output) == 1021 && Cod2x_IsUtf8(output));
    puts("PASS repeated, nested, missing and empty arguments, style restore, hints, cycles and UTF-8 bounds");
}
