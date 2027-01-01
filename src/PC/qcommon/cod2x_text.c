#include "cod2_platform.h"
#include "cod2_feature_config.h"
#include "cod2x_features.h"
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include <string.h>

#if defined(COD2_CODX_147) && COD2_CODX_147
#define COD2X_LIGHT_PREFIX '&'
#else
#define COD2X_LIGHT_PREFIX '#'
#endif

/* ---- Text codes (CoD2x src/mss32/text.cpp, src/shared/shared.cpp) ----------
   Besides the vanilla ^0-^9, CoD2x reads $N, #N and @N as dark, light and deep
   shades of ten colour families, $* $- as rainbow on/off, @+ @= @- as bold,
   console and default font, and #_ #- as a background bar on/off. A doubled
   prefix ("$$11", "@@++") is the same code. Each code is kept as one character:
   '0'-'9' vanilla, 'a'-'t' and 'A'-'J' the shades, and * ! + = - _ . the styles. */
static char Cod2x_StyleCode(char prefix, char symbol)
{
    static const char styles[][3] = {
        {'$', '*', '*'}, {'$', '-', '!'}, {'@', '+', '+'}, {'@', '=', '='},
        {'@', '-', '-'}, {COD2X_LIGHT_PREFIX, '_', '_'}, {COD2X_LIGHT_PREFIX, '-', '.'},
    };
    size_t i;
    for (i = 0; i < sizeof(styles) / sizeof(styles[0]); ++i)
        if (styles[i][0] == prefix && styles[i][1] == symbol)
            return styles[i][2];
    return 0;
}

/* Dark ($), light (#) and deep (@) shades of brown, red, green, yellow, blue, cyan,
   pink, grey, orange and violet. */
static const float cod2xShades[30][3] = {
    {0.25f, 0.13f, 0.07f}, {0.45f, 0.05f, 0.10f}, {0.05f, 0.35f, 0.15f}, {0.50f, 0.47f, 0.10f},
    {0.05f, 0.10f, 0.40f}, {0.00f, 0.45f, 0.45f}, {0.45f, 0.10f, 0.40f}, {0.30f, 0.30f, 0.30f},
    {0.60f, 0.25f, 0.05f}, {0.25f, 0.10f, 0.50f},
    {0.80f, 0.62f, 0.42f}, {1.00f, 0.50f, 0.45f}, {0.65f, 0.95f, 0.20f}, {1.00f, 0.95f, 0.65f},
    {0.45f, 0.70f, 1.00f}, {0.70f, 0.95f, 1.00f}, {1.00f, 0.65f, 0.85f}, {0.80f, 0.80f, 0.80f},
    {1.00f, 0.75f, 0.55f}, {0.75f, 0.65f, 1.00f},
    {0.55f, 0.30f, 0.12f}, {0.80f, 0.05f, 0.20f}, {0.00f, 0.72f, 0.40f}, {0.95f, 0.75f, 0.10f},
    {0.15f, 0.35f, 0.95f}, {0.10f, 0.80f, 0.85f}, {0.95f, 0.15f, 0.60f}, {0.50f, 0.50f, 0.50f},
    {1.00f, 0.50f, 0.00f}, {0.55f, 0.15f, 0.95f},
};

/* The colour of a shade code ('a'-'t', 'A'-'J'); 0 for any other code. */
int Cod2x_ShadeColor(char code, float *rgb)
{
    int index = code >= 'a' && code <= 't' ? code - 'a' : code >= 'A' && code <= 'J' ? 20 + code - 'A' : -1;
    if (index < 0)
        return 0;
    rgb[0] = cod2xShades[index][0];
    rgb[1] = cod2xShades[index][1];
    rgb[2] = cod2xShades[index][2];
    return 1;
}

int Cod2x_IsStyleCode(char code)
{
    return code && strchr("*!+=-_.", code) != NULL;
}

int Cod2x_TextCode(const char *p, char *code)
{
    int shade;
    if (!p[0] || !p[1])
        return 0;
    if (p[0] == '^') {
        if (p[1] < '0' || p[1] > '9')
            return 0;
        *code = p[1];
        return 2;
    }
    if (!Cod2x_TextEnabled())
        return 0;
    shade = p[0] == '$' ? 0 : p[0] == COD2X_LIGHT_PREFIX ? 1 : p[0] == '@' ? 2 : -1;
    if (shade < 0)
        return 0;
#if !defined(COD2_CODX_147) || !COD2_CODX_147
    if (p[1] == p[0] && p[2] >= '0' && p[2] <= '9' && p[3] >= '0' && p[3] <= '9') {
        int index = shade * 10 + p[3] - '0';
        *code = (char)(index < 20 ? 'a' + index : 'A' + index - 20);
        return 4;
    }
#endif
    if (p[1] >= '0' && p[1] <= '9') {
        int index = shade * 10 + p[1] - '0';
        *code = (char)(index < 20 ? 'a' + index : 'A' + index - 20);
        return 2;
    }
#if !defined(COD2_CODX_147) || !COD2_CODX_147
    if (p[1] == p[0] && p[2] && p[3] == p[2] && Cod2x_StyleCode(p[0], p[2])) {
        *code = Cod2x_StyleCode(p[0], p[2]);
        return 4;
    }
#endif
    if (Cod2x_StyleCode(p[0], p[1])) {
        *code = Cod2x_StyleCode(p[0], p[1]);
        return 2;
    }
    return 0;
}

/* A chat line is team colour + name + "^7: " + message. The name loses its codes,
   so it shows in the team colour; the team colour and the message keep theirs. */
void Cod2x_StripChatName(char *line)
{
    char *end = strstr(line, "^7: "), *out = line, code;
    const char *p = line;
    if (!Cod2x_TextEnabled() || !end)
        return;
    if (p[0] == '^' && Cod2x_TextCode(p, &code) == 2) {
        out += 2;
        p += 2;
    }
    while (p < end) {
        int length = Cod2x_TextCode(p, &code);
        if (length && p + length <= end) {
            p += length;
            continue;
        }
        *out++ = *p++;
    }
    memmove(out, end, strlen(end) + 1);
}

/* The console keeps a code as the colour byte of the characters after it (see
   r_font.c): 0-9 vanilla, or 0x40 + colour + 40 * rainbow, colours 10-39 being the
   shades. Font and bar codes have no effect there; "#_" goes back to the default.
   Returns the code's length, 0 when the text has no code here. */
int Cod2x_ConsoleCode(const char *text, int *color)
{
    char code;
    int length = Cod2x_TextCode(text, &code), value, index = 7, rainbow = 0;
    if (!length)
        return 0;
    value = *color & 0xff;
    if (value <= 9) {
        index = value;
    } else if (value >= 0x40 && value < 0x40 + 80) {
        index = (value - 0x40) % 40;
        rainbow = (value - 0x40) / 40;
    }
    if (code == '7') {
        index = 7;
        rainbow = 0;
    } else if (code >= '0' && code <= '9') {
        index = code - '0';
    } else if (code >= 'a' && code <= 't') {
        index = 10 + code - 'a';
    } else if (code >= 'A' && code <= 'J') {
        index = 30 + code - 'A';
    } else if (code == '*') {
        rainbow = 1;
    } else if (code == '!') {
        rainbow = 0;
    } else if (code == '_') {
        index = 7;
    }
    *color = !rainbow && index <= 9 ? index : 0x40 + index + 40 * rainbow;
    return length;
}

#endif

#if COD2X_HUD_CONTROLS
#include <string.h>

/* "&&1" in a chat message's arguments is written "^7&^7&^7", so a name like
   "&&1foo" is not read as the placeholder for the name. Returns whether it changed. */
int Cod2x_EscapeChatPlaceholder(const char *text, char *out, size_t size)
{
    int changed = 0, arguments = strchr(text, 0x14) == NULL;
    size_t length = 0, i;
    for (i = 0; text[i] && length < size - 1; ++i) {
        if (text[i] == 0x14)
            arguments = 1;
        if (arguments && text[i] == '&' && text[i + 1] == '&' && text[i + 2] == '1' &&
            (text[i + 3] < '0' || text[i + 3] > '9')) {
            const char *escaped = "^7&^7&^7";
            while (*escaped && length < size - 1)
                out[length++] = *escaped++;
            ++i;
            changed = 1;
            continue;
        }
        out[length++] = text[i];
    }
    out[length] = '\0';
    return changed;
}

#endif

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
/* Vanilla double colours ("^^11Name") drawn as the colour they stand for ("^1Name"). */
const char *Cod2x_ResolveDoubleColors(const char *text, char *buffer, size_t size)
{
    const char *p;
    size_t length = 0;
    int changed = 0;
    if (!Cod2x_TextEnabled() || !text || !strstr(text, "^^"))
        return text;
    for (p = text; *p;) {
        if (length + 2 >= size)
            return text;
        if (p[0] == '^' && p[1] == '^' && p[2] >= '0' && p[2] <= '9' && p[3] >= '0' && p[3] <= '9') {
            buffer[length++] = '^';
            buffer[length++] = p[3];
            p += 4;
            changed = 1;
            continue;
        }
        buffer[length++] = *p++;
    }
    buffer[length] = '\0';
    return changed ? buffer : text;
}
#endif
