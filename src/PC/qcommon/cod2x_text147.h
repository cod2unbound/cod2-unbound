#ifndef COD2X_TEXT147_H
#define COD2X_TEXT147_H

#include <stddef.h>
#include <string.h>

/* Text can also come from legacy language packs. Decode one scalar or
   consume one legacy byte. Never read past a terminator. */
static inline int Cod2x_ReadScalar(const char *text, unsigned int *scalar)
{
    const unsigned char *s = (const unsigned char *)text;
    unsigned int c = s[0], value;
    int i, n;
    *scalar = c;
    if (c < 0xc2 || c > 0xf4)
        return c != 0;
    n = c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
    value = c & (0x7f >> n);
    for (i = 1; i < n; ++i) {
        if ((s[i] & 0xc0) != 0x80)
            return 1;
        value = (value << 6) | (s[i] & 63);
    }
    if ((n == 3 && value < 0x800) || (n == 4 && value < 0x10000) ||
        (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff)
        return 1;
    *scalar = value;
    return n;
}

static inline int Cod2x_CharBytes(const char *text)
{
    unsigned int c;
    return Cod2x_ReadScalar(text, &c);
}

static inline int Cod2x_IsUtf8(const char *text)
{
    while (*text) {
        int n = Cod2x_CharBytes(text);
        if (n == 1 && (unsigned char)*text >= 128)
            return 0;
        text += n;
    }
    return 1;
}

static inline int Cod2x_WholeBytes(const char *text, int limit)
{
    int used = 0;
    while (used < limit && text[used]) {
        int n = Cod2x_CharBytes(text + used);
        if (n > limit - used)
            break;
        used += n;
    }
    return used;
}

static inline int Cod2x_CodePair(char a, char b)
{
    if (b >= '0' && b <= '9')
        return a == '^' || a == '$' || a == '&' || a == '@';
    return (a == '$' && (b == '*' || b == '-')) ||
           (a == '&' && (b == '_' || b == '-')) ||
           (a == '@' && (b == '+' || b == '=' || b == '-'));
}

/* Deleting a pair may expose another pair, as in ^$19. Reduce in place. */
static inline void Cod2x_StripCodes(const char *src, char *out, size_t size)
{
    size_t used = 0;
    if (!size)
        return;
    while (*src) {
        int n = Cod2x_CharBytes(src);
        if (used && Cod2x_CodePair(out[used - 1], *src)) {
            --used;
            ++src;
            continue;
        }
        if ((size_t)n >= size - used)
            break;
        memmove(out + used, src, (size_t)n);
        used += n;
        src += n;
    }
    out[used] = 0;
}

#define COD2X_PERCENT "\xef\xbc\x85"

static inline void Cod2x_CleanName(const char *src, char *out)
{
    char visible[32];
    int utf8 = Cod2x_IsUtf8(src), used = 0, spaces = 0;
    while (*src) {
        const char *part = src;
        int n = Cod2x_CharBytes(src);
        if (*src == ' ') {
            if (!used || ++spaces > 3) {
                ++src;
                continue;
            }
        } else {
            spaces = 0;
        }
        if (*src == '&' && src[1] == '&') {
            const char *after = src + 2;
            while (*after == '&')
                ++after;
            if (*after >= '0' && *after <= '9') {
                src = after - 1;
                continue;
            }
        }
        if (*src == '%' || (*src >= 0x14 && *src <= 0x18)) {
            part = *src == '%' && utf8 ? COD2X_PERCENT : ".";
            ++src;
            n = (int)strlen(part);
        } else {
            if (Cod2x_CodePair(*src, src[1]))
                n = 2;
            src += n;
        }
        if (used + n > 31)
            break;
        memcpy(out + used, part, (size_t)n);
        used += n;
    }
    out[used] = 0;
    Cod2x_StripCodes(out, visible, sizeof(visible));
    if (!visible[0])
        memcpy(out, "UnnamedPlayer", sizeof("UnnamedPlayer"));
}

#endif
