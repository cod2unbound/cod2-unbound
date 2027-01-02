/* The client publishes the whole record in one go. Check every field
   before changing either the stored options or the next child's settings. */
#include "files.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int Decimal(const char *s, double low, double high)
{
    const char *p = s + (*s == '-');
    if (!*p || *p == '.') return 0;
    p += strspn(p, "0123456789");
    if (*p == '.' && p[1]) {
        ++p;
        p += strspn(p, "0123456789");
    }
    if (*p) return 0;
    double n = strtod(s, NULL);
    return n >= low && n <= high;
}

static int Apply(char *text, const char *dest, const SpBuffer *data)
{
    const char *delim = " \t\r\n\v\f";
    char *fields[25];
    for (unsigned i = 0; i < 25; ++i) {
        fields[i] = strtok(i ? NULL : text, delim);
        if (!fields[i]) return 0;
    }
    const char *reduced = "0";
    if (!strcmp(fields[0], "2")) {
        reduced = strtok(NULL, delim);
        if (!reduced || (strcmp(reduced, "0") && strcmp(reduced, "1"))) return 0;
    } else if (strcmp(fields[0], "1")) return 0;
    if (strtok(NULL, delim) ||
        !Decimal(fields[1], .01, 100) || !Decimal(fields[2], -1, 1) || !Decimal(fields[3], 0, 1) ||
        (strcmp(fields[4], "0") && strcmp(fields[4], "1"))) return 0;
    char keys[100], used[517] = {0};
    size_t off = 0;
    for (unsigned i = 5; i < 25; ++i) {
        char *digits = fields[i] + (fields[i][0] == '-');
        size_t n = strspn(digits, "0123456789");
        if (!n || n > 3 || digits[n]) return 0;
        int k = atoi(fields[i]);
        if (k < -5 || (k >= 0 && k < 4) || k == 41 || k > 511 || used[k+5]) return 0;
        used[k+5] = 1;
        off += snprintf(keys + off, sizeof(keys) - off, "%s%d", i == 5 ? "" : " ", k);
    }
    if (dest && !SpWriteLocal(dest, data->data, data->size)) return 0;
    return SpEnv("COD2_CAMPAIGN_SENSITIVITY", fields[1]) && SpEnv("COD2_CAMPAIGN_M_PITCH", fields[2]) &&
           SpEnv("COD2_CAMPAIGN_SND_VOLUME", fields[3]) && SpEnv("COD2_CAMPAIGN_CG_SUBTITLES", fields[4]) &&
           SpEnv("COD2_CAMPAIGN_KEYS", keys) && SpEnv("COD2_CAMPAIGN_REDUCED", reduced);
}

int SpOptions(const char *home, const char *run)
{
    SpPath path, dest;
    if (!SpJoin(path, run ? run : home, "options") || !SpJoin(dest, home, "options")) return 0;
    SpBuffer data = {0};
    int rc = SpLocalFile(path, &data, 512), ok = !rc;
    if (rc == 1 && !memchr(data.data, 0, data.size)) {
        char copy[513];
        memcpy(copy, data.data, data.size + 1);
        ok = Apply(copy, run ? dest : NULL, &data);
    }
    SpClear(&data);
    return ok;
}
