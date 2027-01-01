#include "records.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void SpFormat(SpBuffer *out, const char *format, ...)
{
    if (out->failed) return;
    char line[2048];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof(line)) out->failed = 1;
    else SpBytes(out, line, n);
}

int SpTokenValid(const char *p, unsigned limit, const char *extra)
{
    if (!p || !*p) return 0;
    for (; *p; ++p) {
        if (!limit--) return 0;
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
            (*p >= '0' && *p <= '9') || *p == '_' || strchr(extra, *p)) continue;
        return 0;
    }
    return 1;
}

void SpLower(char *p)
{
    for (; *p; ++p)
        if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
}
