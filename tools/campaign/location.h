#ifndef CAMPAIGN_LOCATION_H
#define CAMPAIGN_LOCATION_H

#include <stdlib.h>
#ifdef _WIN32
const char *SpPathEnv(const char *name);
#else
#define SpPathEnv(name) getenv(name)
#endif

static inline int SpAbsolute(const char *s)
{
    if (!s || !*s) return 0;
#ifdef _WIN32
    return ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z')) &&
        s[1] == ':' && (s[2] == '/' || s[2] == '\\');
#else
    return s[0] == '/';
#endif
}
#endif
