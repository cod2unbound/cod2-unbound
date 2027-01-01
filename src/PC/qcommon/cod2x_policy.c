#include "cod2x_policy.h"
#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_text147.h"
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char cod2x_iwdNames[8192], cod2x_iwdRequired[256];
static int cod2x_iwdDirty;

static int equaln(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        if (!a[i] || !b[i])
            return a[i] == b[i];
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
            return 0;
    }
    return 1;
}

static int equal(const char *a, const char *b)
{
    return strlen(a) == strlen(b) && equaln(a, b, strlen(a));
}

void Cod2x_IwdSystemInfo(const char *names)
{
    cod2x_iwdDirty = 1;
    snprintf(cod2x_iwdNames, sizeof(cod2x_iwdNames), "%s", names ? names : "");
}

int Cod2x_IwdDirty(int clear)
{
    int dirty = cod2x_iwdDirty;
    if (clear) cod2x_iwdDirty = 0;
    return dirty;
}

const char *Cod2x_IwdNames(void)
{
    return cod2x_iwdNames;
}

/* Original FS_FilenameCompare folds ASCII case and path separators. */
static int filenameEqualn(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'a' && x <= 'z') x -= 'a' - 'A';
        if (y >= 'a' && y <= 'z') y -= 'a' - 'A';
        if (x == '\\' || x == ':') x = '/';
        if (y == '\\' || y == ':') y = '/';
        if (x != y) return 0;
        if (!x) return 1;
    }
    return 1;
}

#if defined(COD2_CODX_147) && COD2_CODX_147
const char *Cod2x_AssetDigest(const char *file)
{
    static const struct { const char *name, *digest; } assets[] = {
        {"iw_CoD2x_01.iwd", "fcb20f972cea3ed57eb2479976626fbe34bc1a58cea2d626135e379b51c2fa16"},
        {"iw_CoD2x_02.iwd", "6744682e5e2a03c9dc2c290c9650f4d03fe23966b6fc0c72acc39ba2ac19210c"},
        {"localized_CoD2x_01.iwd", "df720c0d8c64cd0ecfd291703a8d332e3ef347c61b49c5b4bd5de387241400ff"}
    };
    for (size_t i = 0; i < sizeof(assets) / sizeof(assets[0]); ++i)
        if (equal(file, assets[i].name))
            return assets[i].digest;
    return NULL;
}

int Cod2x_AssetMatches(const char *folder, const char *file, const char *digest)
{
    const char *expected = Cod2x_AssetDigest(file);
    return expected && digest && equal(folder, "main") && !strcmp(expected, digest);
}
#endif
int Cod2x_IwdStock(const char *name, const char *base, int version)
{
    char expected[256];
    int i;
    const char *local;
    for (i = 0; i < 25; ++i) {
        snprintf(expected, sizeof(expected), "%s/iw_%02d", base, i);
        if (strlen(name) == strlen(expected) && filenameEqualn(name, expected, strlen(expected)))
            return 1;
    }
    if (version >= 5) {
        snprintf(expected, sizeof(expected), "%s/iw_CoD2x_01", base);
#if defined(COD2_CODX_147) && COD2_CODX_147
        if (equal(name, expected))
#else
        if (equaln(name, expected, strlen(expected)))
#endif
            return 1;
    }
    snprintf(expected, sizeof(expected), "%s/localized_", base);
    /* The original first finds the literal lowercase localized_ marker. */
    local = strstr(name, "localized_");
    if (!local || (size_t)(local - name) + 10 != strlen(expected) ||
        !filenameEqualn(name, expected, strlen(expected)))
        return 0;
    local += 10;
    for (i = 0; i < 25; ++i) {
        const char *p;
        snprintf(expected, sizeof(expected), "_iw%02d", i);
        for (p = local; *p; ++p)
            if (equaln(p, expected, strlen(expected)))
                return 1;
    }
    return 0;
}

static int latest(const char *file, const char *prefix, const char *const *files, size_t count)
{
    size_t i, n = strlen(prefix);
    unsigned long version;
    if (!equaln(file, prefix, n) || !isdigit((unsigned char)file[n]))
        return 0;
    version = strtoul(file + n, NULL, 10);
    for (i = 0; i < count; ++i)
        if (equaln(files[i], prefix, n) && isdigit((unsigned char)files[i][n]) &&
            strtoul(files[i] + n, NULL, 10) > version)
            return 0;
    return 1;
}

const char *Cod2x_IwdRequiredName(void)
{
    return cod2x_iwdRequired;
}

static int gameFolder(const char *folder, const char *game)
{
    size_t folderLength = strlen(folder), gameLength = game ? strlen(game) : 0;
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (game && equal(game, "main"))
        return 0;
#endif
    if (!gameLength || folderLength < gameLength)
        return 0;
    const char *suffix = folder + folderLength - gameLength;
    if (suffix > folder && suffix[-1] != '/' && suffix[-1] != '\\')
        return 0;
    for (size_t i = 0; i < gameLength; ++i) {
        unsigned char a = (unsigned char)suffix[i], b = (unsigned char)game[i];
        if (a == '\\') a = '/';
        if (b == '\\') b = '/';
        if (tolower(a) != tolower(b))
            return 0;
    }
    return 1;
}

int Cod2x_IwdAllowed(const char *folder, const char *file, const char *const *files,
                    size_t count, const Cod2xIwdSelection *s)
{
    char name[256];
    size_t n = strlen(file);
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (equal(folder, "main") && Cod2x_AssetDigest(file))
        return s->dedicated ? COD2X_IWD_FILTERED : COD2X_IWD_STOCK;
#endif
    if (s->dedicated)
        return COD2X_IWD_ALLOWED;
    if (n >= sizeof(name) - 1)
        return COD2X_IWD_FILTERED;
    snprintf(name, sizeof(name), "/%s", file);
    if (n > 4 && equal(file + n - 4, ".iwd"))
        name[n - 3] = '\0';
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (Cod2x_IwdStock(name, "", 0))
#else
    if (Cod2x_IwdStock(name, "", s->connecting && !s->listen ? s->version : 6))
#endif
        return COD2X_IWD_STOCK;
    if (s->connecting && !s->listen) {
        if (s->demo && equal(folder, "movie"))
            return COD2X_IWD_MOVIE;
        char tokens[8192], *required[512];
        int requiredCount = Cod2x_Tokenize(s->names ? s->names : "", 0, required, tokens, sizeof(tokens));
        for (int i = 0; i < requiredCount; ++i) {
            size_t len = strlen(required[i]);
            /* A required basename must end where the extension or checksum starts. */
            if (len && len < n && equaln(file, required[i], len) && file[len] == '.') {
                snprintf(cod2x_iwdRequired, sizeof(cod2x_iwdRequired), "%s", required[i]);
                return COD2X_IWD_REQUIRED;
            }
        }
    }
    if (s->listen && latest(file, "zpam", files, count))
        return COD2X_IWD_LATEST_ZPAM;
    if (s->listen && latest(file, "zpam_maps_v", files, count))
        return COD2X_IWD_LATEST_ZPAM_MAPS;
    return gameFolder(folder, s->game) ? COD2X_IWD_GAME : COD2X_IWD_FILTERED;
}

const char *Cod2x_ConfigGame(const char *game, const char *qpath)
{
    size_t n = strlen(qpath);
#if (defined(COD2_X64) && COD2_X64 || defined(__EMSCRIPTEN__)) && defined(COD2_CODX) && COD2_CODX
    extern const char *Dvar_GetString(const char *name);
    const char *profile = Dvar_GetString("com_playerProfile");
    char activeConfig[256];
    snprintf(activeConfig, sizeof(activeConfig), "players/%s/config_mp.cfg", profile ? profile : "");
    if (profile && profile[0] && equal(qpath, activeConfig))
#else
    if (equal(qpath, "config_mp.cfg") ||
        (equaln(qpath, "players/", 8) && n >= 14 && equal(qpath + n - 14, "/config_mp.cfg")))
#endif
        return "main";
    /* Files of a recording's movie folder are read from main, except its archives. An
     * empty path names the folder itself, so listing its archives reads movie. */
    if (game && equal(game, "movie") && n && !(n >= 4 && equal(qpath + n - 4, ".iwd")))
        return "main";
    return game;
}

/* Separate from Cbuf: separators are still handled by the engine command buffer.
   URLs retain // after a colon; comments retain their ordinary meaning. */
int Cod2x_Tokenize(const char *p, int limit, char **argv, char *out, size_t capacity)
{
#if ((defined(COD2_X64) && COD2_X64) || defined(__EMSCRIPTEN__)) && defined(COD2_CODX) && COD2_CODX
    const char *input = p;
    int argc = 0;
    size_t used = 0;

    if (!p || !capacity)
        return 0;
#if defined(COD2_CODX_147) && COD2_CODX_147
    /* Preserve complete UTF-8 words in unquoted commands. Legacy single
       high bytes still delimit tokens as they did in the old parser. */
    if (!strncmp(p, "\xef\xbb\xbf", 3))
        p += 3;
    int utf8 = Cod2x_IsUtf8(p);
#endif
    for (;;) {
        if (argc == 512)
            return 0;
        if (limit > 0 && argc == limit - 1) {
            size_t remaining;
            if (!*p)
                return argc;
            remaining = strlen(p) + 1;
            if (remaining > capacity - used)
                return -1;
            argv[argc] = out + used;
            memcpy(out + used, p, remaining);
            return argc + 1;
        }
#if defined(COD2_CODX_147) && COD2_CODX_147
        while (*p && (utf8 ? (unsigned char)*p : (signed char)*p) <= ' ')
#else
        while (*p && (signed char)*p <= ' ')
#endif
            ++p;
        if (!*p || (p[0] == '/' && p[1] == '/' && (p == input || p[-1] != ':')))
            return argc;
        if (p[0] == '/' && p[1] == '*') {
            ++p;
            while (*p && !(p[0] == '*' && p[1] == '/'))
                ++p;
            if (!*p)
                return argc;
            p += 2;
            continue;
        }
        argv[argc++] = out + used;
        if (*p == '"') {
            ++p;
            while (*p && *p != '"') {
                if (*p == '\\' && p[1] == '"')
                    ++p;
                if (used + 1 >= capacity)
                    return -1;
                out[used++] = *p++;
            }
            if (*p)
                ++p;
        } else {
#if defined(COD2_CODX_147) && COD2_CODX_147
            while ((utf8 ? (unsigned char)*p : (signed char)*p) > ' ') {
#else
            while ((signed char)*p > ' ') {
#endif
                if (*p == '"' || (p[0] == '/' && (p[1] == '*' ||
                    (p[1] == '/' && (p == input || p[-1] != ':')))))
                    break;
                if (used + 1 >= capacity)
                    return -1;
                out[used++] = *p++;
            }
        }
        if (used >= capacity)
            return -1;
        out[used++] = '\0';
        if (!*p)
            return argc;
#if defined(COD2_CODX_147) && COD2_CODX_147
        if ((utf8 ? (unsigned char)*p : (signed char)*p) <= ' ')
#else
        if ((signed char)*p <= ' ')
#endif
            ++p;
    }
#else
    int argc = 0;
    size_t used = 0;
    if (!p || !capacity)
        return 0;
    if (limit <= 0 || limit > 512)
        limit = 512;
    while (*p) {
        const char *start;
        int quoted;
        while (*p && (unsigned char)*p <= ' ') ++p;
        if (!*p || (p[0] == '/' && p[1] == '/')) break;
        if (p[0] == '/' && p[1] == '*') {
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) ++p;
            if (*p) p += 2;
            continue;
        }
        argv[argc++] = out + used;
        if (argc == limit) {
            size_t n = strlen(p) + 1;
            if (n > capacity - used) return -1;
            memcpy(out + used, p, n);
            return argc;
        }
        quoted = *p == '"';
        if (quoted) ++p;
        start = p;
        while (*p) {
            char c = *p;
            if (quoted && c == '\\' && p[1] == '"') {
                c = '"';
                ++p;
            } else if (c == '"' || (!quoted && ((unsigned char)c <= ' ' ||
                       (c == '/' && (p[1] == '*' || (p[1] == '/' &&
                        (p == start || p[-1] != ':'))))))) {
                break;
            }
            if (used + 1 >= capacity) return -1;
            out[used++] = c;
            ++p;
        }
        if (used == capacity) return -1;
        out[used++] = '\0';
        if (quoted && *p == '"') ++p;
    }
    return argc;
#endif
}
