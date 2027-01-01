#ifndef CAMPAIGN_FILES_H
#define CAMPAIGN_FILES_H
#include "session.h"

enum { SP_PATH = 4096 };
typedef char SpPath[SP_PATH];
typedef struct { intptr_t handle; } SpLock;

int SpJoin(SpPath path, const char *root, const char *name);
int SpRoots(const char *game, const char *output);
/* 1 for a directory, -1 for a conflicting entry, 0 for an I/O failure. */
int SpEnsureDirectory(const char *path);
static inline int SpDirectory(const char *path) { return SpEnsureDirectory(path) == 1; }
int SpExecutable(const char *path);
int SpRegular(const char *path);
int SpStamp(const char *home, int64_t *stamp);
int SpLockProfile(SpLock *, const char *home);
void SpUnlockProfile(SpLock *);
int SpLocalFile(const char *path, SpBuffer *, unsigned limit);
int SpWriteLocal(const char *path, const void *bytes, size_t size);
int SpNewRun(SpPath run, const char *output);
int SpMarkRun(const char *run);
void SpCollectRuns(const char *output);
void SpCollectEntry(const char *output, const char *name);
void SpRetireRun(const char *run);
int SpEnv(const char *name, const char *value);
int SpOptions(const char *home, const char *run);
int SpRun(const char *client, const char *game, const char *home, const SpBuffer *);
#ifdef _WIN32
#include <wchar.h>
int SpWide(wchar_t *out, const char *path);
int SpUtf8(char *out, const wchar_t *path);
#endif
#endif
