#ifndef COD2X_FIELDS147_H
#define COD2X_FIELDS147_H

#include "cod2x_data147.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

/* A channel is published whole. A failed append leaves it unpublishable.
   Split records before decoding so escaped delimiters remain data. */
typedef struct {
    char text[COD2X_DATA_LIMIT+1];
    int length, failed;
} Cod2xFields;

static inline void FieldsClear(Cod2xFields *b)
{
    b->text[0] = 0;
    b->length = b->failed = 0;
}

static inline void FieldsPrint(Cod2xFields *b, const char *format, ...)
{
    if (b->failed)
        return;
    va_list args;
    va_start(args, format);
    int n = vsnprintf(b->text+b->length, sizeof(b->text)-b->length, format, args);
    va_end(args);
    if (n < 0 || n > COD2X_DATA_LIMIT-b->length)
        b->failed = 1;
    else
        b->length += n;
}

static inline void FieldsText(Cod2xFields *b, const char *text)
{
    static const char digits[] = "0123456789abcdef";
    for (const unsigned char *p = (const unsigned char *)text; *p && !b->failed; ++p) {
        int escape = *p < 32 || *p >= 127 || strchr("\"%;|,:~+\\/$", *p);
        if (b->length > COD2X_DATA_LIMIT-(escape ? 3 : 1)) {
            b->failed = 1;
            return;
        }
        if (escape) {
            b->text[b->length++] = '~';
            b->text[b->length++] = digits[*p >> 4];
            b->text[b->length++] = digits[*p & 15];
        } else
            b->text[b->length++] = *p == ' ' ? '+' : (char)*p;
    }
    b->text[b->length] = 0;
}

static inline int FieldDigit(int c)
{
    if (c >= '0' && c <= '9')
        return c-'0';
    if (c >= 'A' && c <= 'F')
        return c-'A'+10;
    return c >= 'a' && c <= 'f' ? c-'a'+10 : -1;
}

static inline int FieldDecode(const char *text, char *out, size_t cap)
{
    if (!cap)
        return 0;
    *out = 0;
    size_t n = 0;
    while (*text) {
        int c = (unsigned char)*text++;
        if (c == '~') {
            int a = FieldDigit(*text);
            if (a < 0 || FieldDigit(text[1]) < 0)
                return 0;
            c = 16*a+FieldDigit(text[1]);
            text += 2;
        } else if (c == '+')
            c = ' ';
        if (!c || n+1 >= cap)
            return 0;
        out[n++] = (char)c;
        out[n] = 0;
    }
    return 1;
}
#endif
