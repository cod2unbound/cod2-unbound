/* Only inspect the supplied main folder. No mod search or loose assets. */
#include "archive.h"
#include "../checksum.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../win_long.h"
#else
#include <fcntl.h>
#endif

FILE *FS_FileOpen(const char *path, const char *mode)
{
    if (strcmp(mode, "rb")) return NULL;
#ifdef _WIN32
    wchar_t wide[4096];
    if (!SpDiskPath(wide, 4096, path)) return NULL;
    return _wfopen(wide, L"rbN");
#else
    FILE *f = fopen(path, mode);
    if (f && fcntl(fileno(f), F_SETFD, FD_CLOEXEC)) {
        fclose(f);
        return NULL;
    }
    return f;
#endif
}

size_t FS_FileRead(void *p, size_t size, size_t n, FILE *file) { return fread(p, size, n, file); }
int FS_FileSeek(FILE *file, long offset, int origin) { return fseek(file, offset, origin); }
int FS_FileClose(FILE *file) { return fclose(file); }
uint32_t SpMemberCRC(const unsigned char *p, size_t size) { return SpChecksum(p, size); }

static int Compare(const void *a, const void *b)
{
    const SpPackName *x = a, *y = b;
    int order = strcmp(x->key, y->key);
    return order ? order : strcmp(x->file, y->file);
}

static int Number(const char *s)
{
    return strlen(s) == 6 && strspn(s, "0123456789") == 2 && !strcmp(s + 2, ".iwd");
}

int SpListPacks(const char *main, SpPackName *names, unsigned *numbered, int *english)
{
#ifdef _WIN32
    wchar_t wide[4096];
    if (!SpFolderPath(wide, 4096, main)) return -1;
    _WDIR *dir = _wopendir(wide);
    if (!dir) {
        if (GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES) return -1;
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : -1;
    }
#else
    DIR *dir = opendir(main);
    if (!dir) return errno == ENOENT || errno == ENOTDIR ? 0 : -1;
#endif
    char language[SP_PACK_NAME] = "";
    unsigned stock = 0, voices = 0;
    int ok = 0;
    for (;;) {
        errno = 0;
#ifdef _WIN32
        struct _wdirent *entry = _wreaddir(dir);
        if (!entry) { ok = !errno; break; }
        char file[SP_PACK_NAME];
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, entry->d_name, -1,
                                 file, sizeof(file), NULL, NULL)) continue;
#else
        struct dirent *entry = readdir(dir);
        if (!entry) { ok = !errno; break; }
        const char *file = entry->d_name;
#endif
        if (strlen(file) >= SP_PACK_NAME) continue;
        /* Preserve the directory entry for case-sensitive filesystems.
           Match, order and identify the same archives on every host. */
        SpPackName pack;
        strcpy(pack.file, file);
        char *name = strcpy(pack.key, file);
        for (char *p = name; *p; ++p)
            if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
        if (!strncmp(name, "iw_", 3) && Number(name + 3)) {
            if (stock == 100) break;
            names[stock++] = pack;
        } else if (!strncmp(name, "localized_", 10)) {
            const char *p = name + 10;
            size_t n = strspn(p, "abcdefghijklmnopqrstuvwxyz");
            if (!n || strncmp(p + n, "_iw", 3) || !Number(p + n + 3)) continue;
            char locale[SP_PACK_NAME];
            memcpy(locale, p, n);
            locale[n] = 0;
            if (strcmp(locale, language)) {
                if (*language && (!strcmp(language, "english") ||
                    (strcmp(locale, "english") && strcmp(locale, language) > 0))) continue;
                strcpy(language, locale);
                voices = 0;
            }
            if (voices == 100) break;
            names[100 + voices++] = pack;
        }
    }
#ifdef _WIN32
    _wclosedir(dir);
#else
    closedir(dir);
#endif
    if (!ok) return -1;
    if (!stock) return 0;
    *numbered = stock;
    *english = !strcmp(language, "english");
    memmove(names + stock, names + 100, voices * sizeof(*names));
    qsort(names, stock, sizeof(*names), Compare);
    qsort(names + stock, voices, sizeof(*names), Compare);
    return stock + voices;
}
