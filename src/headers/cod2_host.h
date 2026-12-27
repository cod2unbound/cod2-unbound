#ifndef COD2_HOST_H
#define COD2_HOST_H

/* The host layer of a COD2_HOSTED build (see cod2_platform.h). The browser
 * build defines these in src/web; no other build declares or calls them.
 * Engine files call them only inside COD2_HOSTED seams. */
#if COD2_HOSTED
#include <stddef.h>
#include <stdio.h>

/* MessageBoxA's Yes/No question: 6 for Yes, 7 for No. */
int Host_AskYesNo(const char *text);
/* Physical memory as the host reports it, in MB. */
unsigned int Host_MemorySizeInMB(void);
/* A zeroed block aligned for the engine's SIMD-sized vertex copies. */
void *Host_AlignedZeroAlloc(size_t size);
/* The static world copy remains valid until its next lock or destruction. */
void Host_SetWorldVertices(const void *data, int count, int bytes);
void Host_ForgetVertexBuffer(const void *data);
/* The cache of placed models: this part of it is about to be written. */
void Host_WriteModelVertices(const void *data, unsigned stride, unsigned offset, unsigned bytes);
/* Private usage for full 2D mip chains loaded synchronously from one file.
 * No CPU locks, render targets, cube faces or volume slices. */
#define HOST_STATIC_DXT 0x40000000u
void Host_UploadDxtLevel(void *texture, unsigned int level, const void *data, unsigned int bytes);

/* The Direct3D 9 device's texture uploads and deletions. The browser maps
 * these names onto its WebGL2 layer in src/web/webgl2_compat.h:
 *   Host_UploadTexture(target, level, internalFormat, width, height, depth,
 *                      format, type, pixels, allocate)
 *   Host_ForgetTexture(name)   before a texture name is deleted */

/* The frame loop (src/web/host_main_loop.c): Sys_Error's text for the page,
 * the loop WinMain hands over to, and the two halves of Sys_Quit. */
void Host_StartupError(const char *text);
void Host_RunMainLoop(void);
void Host_StopFrames(void);
void Host_VoiceFrame(void);
void Host_StopVoice(void);
void Host_Quit(int exitCode);

/* Writes main/stats/matches.jsonl in the player's folder anew. The writer gets the old history (NULL when there is
 * none) and the new file, and answers whether the new one is complete. */
void Host_RewriteMatchHistory(const char *home, int (*writeHistory)(FILE *, FILE *, const char *), const char *reason);

/* The record of the last minute (src/PC/qcommon/last_minute.c) is ready to be kept. */
void Host_KeepLastMinute(void);

/* The player for recordings (src/web/recording_player.c). */
int Host_RecordingPlays(void);
int Host_RecordingWantsMouse(void);
void Host_RecordingStarted(int withGame);
int Host_RecordingCapture(int wanted); /* once a frame; whether the game takes the mouse */
int Host_RecordingKey(int key, int down, int repeated, unsigned int time); /* 1: it was the recording's */
#endif

#endif
