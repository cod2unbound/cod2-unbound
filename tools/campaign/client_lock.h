/* Keep the inherited profile lock until this client exits. A browser,
   crash reporter or other helper may outlive the client. */
#ifndef CAMPAIGN_CLIENT_LOCK_H
#define CAMPAIGN_CLIENT_LOCK_H
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <limits.h>
#endif

static inline int SpKeepClientLock(void)
{
    const char *text = getenv("COD2_CAMPAIGN_LOCK");
    if (!text) return 1; /* Direct developer launch. */
    char *end;
    errno = 0;
    unsigned long long value = strtoull(text, &end, 10);
    if (errno || *end || *text < '0' || *text > '9' || value <= 2 || value > UINTPTR_MAX) return 0;
#ifdef _WIN32
    return SetHandleInformation((HANDLE)(uintptr_t)value, HANDLE_FLAG_INHERIT, 0) &&
           !_putenv_s("COD2_CAMPAIGN_LOCK", "");
#else
    return value <= INT_MAX && fcntl((int)value, F_SETFD, FD_CLOEXEC) == 0 &&
           !unsetenv("COD2_CAMPAIGN_LOCK");
#endif
}
#endif
