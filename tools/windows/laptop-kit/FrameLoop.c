/* build-frame-wait.py inserts each revision's own clock, yield and cap loop. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <pthread.h>
#include <stdint.h>
#define COD2_WINDOWS_NATIVE 1
#define COD2_APPLE_SDK 1
#define COD2_HOSTED 0
#define COD2_X64 1
#define COD2_CODX 0

/* HELPERS */

typedef struct { struct { int integer; } current; } setting;
static setting cap, dedicated;
static setting *com_maxfps = &cap, *com_dedicated = &dedicated;
static int com_frameTime, com_lastFrameTime;

/* With no pending events Sys_GetEvent returns the game's clock reading. */
static int Com_EventLoop(void) { return Sys_Milliseconds(); }

void prepare_VARIANT(int value)
{
    cap.current.integer = value;
    com_lastFrameTime = Sys_Milliseconds();
}

void frame_VARIANT(void)
{
    int rawMsec, minMsec;
    /* LOOP */
    (void)matchFrameCap;
    com_lastFrameTime = com_frameTime;
}
