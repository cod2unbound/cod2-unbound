#ifndef COD2_WIN_PATHS_H
#define COD2_WIN_PATHS_H

#include <stddef.h>
#include <wchar.h>

/* Keep physical paths out of the engine's fixed-size archive and download records. */
#define WIN_DATA_ROOT "@data"
#define WIN_USER_ROOT "@user"
#define WIN_PATH_CAPACITY 32768

char *Win_CommandLine(void);
int Win_ConfigurePaths(char *arguments);
#if COD2_WINDOWS_NATIVE
/* Already separated UTF-8 paths, subject to the same location checks. */
int Win_ConfigureFolders(const char *data, const char *home);
#endif
wchar_t *Win_OSPath(const char *path, int writing);
wchar_t *Win_ExtendedPath(const wchar_t *path);
char *Win_UTF8(const wchar_t *path);
wchar_t *Win_UTF16(const char *path);
const char *Win_ExecutablePath(void);
#if COD2_WINDOWS_NATIVE && !defined(DEDICATED)
/* Whether another copy of the game uses the writable folder, and whether the last one ended properly. */
enum { WIN_SESSION_CLEAN, WIN_SESSION_UNCLEAN, WIN_SESSION_BUSY, WIN_SESSION_UNKNOWN };
int Win_BeginSession(void);
void Win_MarkSession(void);
void Win_EndSession(void);
#endif
const char *Win_ExecutableDirectory(void);

int Win_ReadCDKey(char key[21]);
int Win_WriteCDKey(const char key[21]);

#endif
