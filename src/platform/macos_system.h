#ifndef COD2_MACOS_SYSTEM_H
#define COD2_MACOS_SYSTEM_H

#include <stdint.h>

uint64_t MacSystem_Nanoseconds(void);
#if (defined(__APPLE__) || defined(__linux__) || defined(_WIN32)) && defined(COD2_X64)
#if !defined(_WIN32) && !defined(DEDICATED)
void Sys_WaitForFrame(uint64_t deadline);
#endif
void MacSystem_ObserveFrame(int engineTime);
#endif
char *MacSystem_HomePath(void);
int MacSystem_BeginSession(void);
int MacSystem_MarkSession(void);
void MacSystem_EndSession(void);
uint64_t MacSystem_MemoryBytes(void);
float MacSystem_CPUFrequencyGHz(void);
uintptr_t MacSystem_ImageOffset(const void *address);
int MacSystem_CaptureStack(void **frames, int count, int skip);

#endif
