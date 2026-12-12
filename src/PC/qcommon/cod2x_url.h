#ifndef COD2X_URL_H
#define COD2X_URL_H
#include <stddef.h>

typedef struct {
    char address[256];
    char password[128];
    int hasPassword;
} Cod2xURL;

int Cod2x_ParseURL(const char *url, Cod2xURL *parsed);
#if defined(__APPLE__) && !defined(COD2_ENGINE_ONLY) && !COD2_CODX
int Cod2x_ParseLauncherURL(const char *url, Cod2xURL *parsed);
#endif
int Cod2x_URLCommands(const Cod2xURL *parsed, char *commands, size_t capacity);
#endif
