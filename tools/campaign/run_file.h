#ifndef CAMPAIGN_RUN_FILE_H
#define CAMPAIGN_RUN_FILE_H
#include <fcntl.h>
#include <stdio.h>
#ifdef _WIN32
#include <io.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif

/* A private run produces each record once. Some Windows C runtimes do
   not implement the C11 exclusive mode on fopen. */
static inline FILE *SpRunFile(const char *name)
{
#ifdef _WIN32
    int fd = _open(name, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
    if (fd < 0) return NULL;
    FILE *file = _fdopen(fd, "wb");
    if (!file) _close(fd);
#else
    int fd = open(name, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return NULL;
    FILE *file = fdopen(fd, "wb");
    if (!file) close(fd);
#endif
    return file;
}
#endif
