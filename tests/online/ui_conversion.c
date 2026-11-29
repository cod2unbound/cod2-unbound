#include "common_types.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

char *va(const char *format, ...)
{
    static char text[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    return text;
}
#include "ui_conversion_source.h"
int main(void)
{
    char count[64];
    const char *plain = "Connecting";
    snprintf(count, sizeof(count), "%d", 123);
    assert(UI_ReplaceConversionString(plain, count) == plain);
    assert(!strcmp(UI_ReplaceConversionString("Awaiting connection...&&1", count),
                   "Awaiting connection...123"));
    assert(!strcmp(UI_ReplaceConversionString("&&1 servers (&&1)", count),
                   "123 servers (123)"));
    assert(!strcmp(UI_ReplaceConversionString("&&1% complete", "50"), "50% complete"));
    assert(!strcmp(UI_ReplaceConversionString("&&2 servers (&&1)", count), "&&2 servers (123)"));
    puts("online: LP64 connection text conversions passed");
    return 0;
}
