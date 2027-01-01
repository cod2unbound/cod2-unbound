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

static inline int Cod2x_PrevChar(const char *text, int pos)
{
    int start = pos - 1;
    if (pos <= 0)
        return 0;
    while (start > 0 && pos - start < 4 && ((unsigned char)text[start] & 0xc0) == 0x80)
        --start;
    return start + Cod2x_CharBytes(text + start) == pos ? pos - start : 1;
}

static inline int Cod2x_CharCount(const char *text, int length)
{
    int count = 0;
    while (length > 0 && *text) {
        int n = Cod2x_CharBytes(text);
        length -= n;
        text += n;
        ++count;
    }
    return count;
}

/* Icon payloads and team colours occupy cells, not text columns. Decode
   UTF-8 only inside one run, so a control value cannot complete a name. */
static inline int Cod2x_KillfeedWidth(const short *cells, int count)
{
    char bytes[79];
    int width = 0, used = 0;
    for (int i = 0; i < count && i < 78; ++i) {
        unsigned value = (unsigned short)cells[i];
        unsigned type = value >> 8;
        if (type < 10 || type >= 0x40) {
            bytes[used++] = (char)value;
            continue;
        }
        bytes[used] = 0;
        width += Cod2x_CharCount(bytes, used);
        used = 0;
        if (type == 0x10 || type == 0x13)
            width += ((value & 255)+15)/16;
    }
    bytes[used] = 0;
    return width + Cod2x_CharCount(bytes, used);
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

/* This punctuation lets a chat binding survive writing and reparsing a
   config. Convert only after command splitting, never in the command buffer. */
static inline void Cod2x_BindPunctuation(char *text)
{
    char *dst = text;
    while (*text) {
        if ((unsigned char)text[0] == 0xcd && (unsigned char)text[1] == 0xbe) {
            *dst++ = ';';
            text += 2;
        } else {
            *dst++ = *text++;
        }
    }
    *dst = 0;
}

#define COD2X_PERCENT "\xef\xbc\x85"

/* Expand a whole client command or leave it to the old writer. A quoted
   argument keeps non-ASCII bytes together in the server command parser. */
static inline const char *Cod2x_ChatWire(const char *src, int prefix, int modern, char *out, size_t size)
{
    size_t i, used = 0;
    int quote = 0, percent = modern && strchr(src, '%') && Cod2x_IsUtf8(src);
    if (prefix && !strchr(src, '"')) {
        quote = percent;
        for (i = prefix; src[i]; ++i)
            if ((unsigned char)src[i] >= 128)
                quote = 1;
    }
    if (!quote && !percent)
        return src;
    for (i = 0; src[i]; ++i) {
        if (quote && i == (size_t)prefix) {
            if (used + 1 >= size)
                return src;
            out[used++] = '"';
        }
        if (percent && src[i] == '%') {
            if (used + 3 >= size)
                return src;
            memcpy(out + used, COD2X_PERCENT, 3);
            used += 3;
        } else {
            if (used + 1 >= size)
                return src;
            out[used++] = src[i];
        }
    }
    if (used + quote >= size)
        return src;
    if (quote)
        out[used++] = '"';
    out[used] = 0;
    return out;
}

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
