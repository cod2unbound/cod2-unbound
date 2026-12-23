/* The password of the server a player joins from the launcher. The page hands it
 * over before the game starts. It becomes a setting that is never saved, and it
 * is never console text or part of the command line, which the console can show. */
#ifndef WEB_SERVER_PASSWORD_H
#define WEB_SERVER_PASSWORD_H

#include <string.h>

static char webServerPassword[128];

/* The same characters a cod2x:// link may carry. */
static int Web_KeepServerPassword(const char *password)
{
    size_t length = strlen(password);
    if (!length || length >= sizeof(webServerPassword))
        return 0;
    for (const unsigned char *p = (const unsigned char *)password; *p; ++p)
        if (*p < 0x20 || *p >= 0x7f || *p == '"' || *p == ';' || *p == '\\')
            return 0;
    memcpy(webServerPassword, password, length + 1);
    return 1;
}

/* Call once the setting exists and before the connection request leaves. */
static void Web_ApplyServerPassword(void (*set)(const char *name, const char *value))
{
    if (!webServerPassword[0])
        return;
    set("password", webServerPassword);
    memset(webServerPassword, 0, sizeof(webServerPassword));
}

#endif
