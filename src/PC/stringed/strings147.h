#ifndef COD2X_STRINGS147_H
#define COD2X_STRINGS147_H

#include "PC/qcommon/cod2x_text147.h"

/* A message contains one format and up to 32 arguments. Each nested
   message owns its argument numbers. The shared budget also bounds
   repeated references to a parameter that itself contains references. */
typedef struct {
    const char *(*translate)(const char *);
    int work, keepKey;
} StringContext147;

typedef struct {
    char text[1024], shade[3], font[3];
    int length, rainbow, background, stopped;
} StringOutput147;

typedef struct {
    const char *text[33];
    unsigned char plain[33], used[33];
    int count;
} StringParts147;

static void StringAppend147(StringOutput147 *out, const char *s, int n)
{
    if (out->stopped)
        return;
    if (n > 1023-out->length) {
        out->stopped = 1;
        return;
    }
    memcpy(out->text+out->length, s, n);
    out->length += n;
    out->text[out->length] = 0;
}

static void StringStyle147(StringOutput147 *out, const char *code)
{
    if (code[0] == '^' && code[1] == '7') {
        out->shade[0] = out->font[0] = 0;
        out->rainbow = out->background = 0;
    } else if (code[1] >= '0' && code[1] <= '9')
        memcpy(out->shade, code, 2);
    else if (code[0] == '@') {
        memcpy(out->font, code, 2);
        if (code[1] == '-')
            out->font[0] = 0;
    } else if (code[0] == '$')
        out->rainbow = code[1] == '*';
    else if (code[0] == '&')
        out->background = code[1] == '_';
}

static void StringEmit147(StringContext147 *ctx, StringOutput147 *out, StringParts147 *parts,
                          int index, unsigned path, int isolate)
{
    if (out->stopped || ++ctx->work > 256)
        return;
    char shade[3], font[3];
    memcpy(shade, out->shade, 3);
    memcpy(font, out->font, 3);
    int rainbow = out->rainbow, background = out->background, styled = 0;
    parts->used[index] = 1;
    const char *s = parts->text[index];
    while (*s && !out->stopped) {
        if (s[0] == '&' && s[1] == '&' && s[2] >= '1' && s[2] <= '9') {
            int arg = s[2]-'0';
            if (arg <= parts->count && !(path & (1u<<arg)) && (!parts->plain[index] || arg > index))
                StringEmit147(ctx, out, parts, arg, path | (1u<<arg), parts->plain[arg]);
            else if (arg == 1 && ctx->keepKey && !parts->count)
                StringAppend147(out, s, 3);
            s += 3;
        } else {
            int bytes = Cod2x_CharBytes(s);
            if (Cod2x_CodePair(s[0], s[1])) {
                bytes = 2;
                styled |= s[0] != '^';
                StringStyle147(out, s);
            }
            StringAppend147(out, s, bytes);
            s += bytes;
        }
    }
    if (isolate && styled && !out->stopped) {
        StringAppend147(out, "^7", 2);
        if (*shade) StringAppend147(out, shade, 2);
        if (*font) StringAppend147(out, font, 2);
        if (rainbow) StringAppend147(out, "$*", 2);
        if (background) StringAppend147(out, "&_", 2);
        memcpy(out->shade, shade, 3);
        memcpy(out->font, font, 3);
        out->rainbow = rainbow;
        out->background = background;
    }
}

static int StringRead147(StringContext147 *ctx, StringOutput147 *out, const char **input, int depth)
{
    if (depth > 8)
        return 0;
    StringParts147 parts = {0};
    char arena[16384];
    int used = 0, index = 0;
    const char *p = *input;
    do {
        if (index >= 33) {
            /* Ignore surplus parameters but respect the enclosing message boundary. */
            int children = 0;
            while (*p && *p != 0x16) {
                if (*p == 0x17)
                    ++children;
                if (*p == 0x18) {
                    if (!children)
                        break;
                    --children;
                }
                ++p;
            }
            if (children)
                return 0;
            break;
        }
        int marker = (unsigned char)*p;
        if (marker == 0x14 || marker == 0x15 || marker == 0x17)
            ++p;
        const char *value;
        StringOutput147 nested = {0};
        char token[1024];
        if (marker == 0x17) {
            if (!StringRead147(ctx, &nested, &p, depth+1))
                return 0;
            value = nested.text;
            parts.plain[index] = 1;
        } else {
            int n = (int)strcspn(p, "\x14\x15\x16\x17\x18");
            if (n >= (int)sizeof(token))
                return 0;
            memcpy(token, p, n);
            token[n] = 0;
            p += n;
            parts.plain[index] = marker == 0x15;
            value = token;
            if (!parts.plain[index] && n >= 2 && n < 256) {
                value = ctx->translate(token);
                if (!value)
                    value = token;
            }
        }
        int n = Cod2x_WholeBytes(value, 1023);
        if (used+n+1 > (int)sizeof(arena))
            return 0;
        memcpy(arena+used, value, n);
        arena[used+n] = 0;
        parts.text[index++] = arena+used;
        used += n+1;
    } while (*p && *p != 0x18 && *p != 0x16);
    if ((depth && *p != 0x18) || (!depth && *p))
        return 0;
    *input = depth ? p+1 : p;
    parts.count = index-1;
    for (int i = 0; i < index; ++i)
        if (!parts.used[i])
            StringEmit147(ctx, out, &parts, i, i < 10 ? 1u<<i : 0, i && !parts.plain[0] && parts.plain[i]);
    return 1;
}

static int StringRender147(char dst[1024], const char *message, const char *(*lookup)(const char *), int hint)
{
    StringContext147 ctx = {lookup, 0, hint};
    StringOutput147 out = {0};
    if (!message || strlen(message) >= 1024 || !StringRead147(&ctx, &out, &message, 0))
        return 0;
    memcpy(dst, out.text, out.length+1);
    return 1;
}
#endif
