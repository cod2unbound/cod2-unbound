#ifndef COD2X_JOIN147_H
#define COD2X_JOIN147_H

#include "PC/qcommon/cod2x_text147.h"

const char *CL_BrowserName(const serverInfo_t *server);
int CL_BrowserCounts(const serverInfo_t *server, int *bots);
int CL_BrowserFrame(int active);

/* Compare visible letters without changing the display string. Handle
   Latin-1, Greek and Cyrillic as well as ASCII. */
static inline unsigned JoinFold(unsigned c)
{
    if ((c >= 'A' && c <= 'Z') || (c >= 192 && c <= 222 && c != 215) ||
        (c >= 0x391 && c <= 0x3ab && c != 0x3a2) || (c >= 0x410 && c <= 0x42f))
        return c + 32;
    if (c >= 0x400 && c <= 0x40f)
        return c + 80;
    if (c == 0x3c2)
        return 0x3c3;
    return c == 0x152 ? 0x153 : c;
}

static inline int JoinLetters(const char *s, unsigned *letters, int room)
{
    int n = 0;
    while (*s && n < room) {
        if (Cod2x_CodePair(s[0], s[1])) {
            s += 2;
            continue;
        }
        unsigned c;
        s += Cod2x_ReadScalar(s, &c);
        letters[n++] = JoinFold(c);
    }
    return n;
}

static inline int JoinMatches(const char *value, const char *query)
{
    unsigned name[512], needle[256];
    int n = JoinLetters(value, name, 512), m = JoinLetters(query, needle, 256);
    for (int i = 0; i+m <= n; ++i)
        if (!memcmp(name+i, needle, m*sizeof(*needle)))
            return 1;
    return 0;
}
#endif
