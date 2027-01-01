#ifndef COD2_MACOS_DISPLAY_H
#define COD2_MACOS_DISPLAY_H

#include <stdint.h>
const char **MacPlatform_ModeNames(void);
#if defined(COD2_X64)
#if defined(COD2_CODX_147) && COD2_CODX_147
int MacPlatform_WindowMonitor(void);
#endif
void MacPlatform_SelectMonitor(int monitor);
#endif

enum { MAC_WINDOWED, MAC_FULLSCREEN, MAC_BORDERLESS };
void MacPlatform_ConfigureWindow(int width, int height, int mode, int refresh);
void *MacDisplay_CreateScreenContext(int depth, int stencil, int samples,
                                    int quality, int interval, int *hasAux);
uint16_t MacDisplay_ReleaseContext(void **context);
#if defined(COD2_X64)
int MacDisplay_MakeContextCurrent(void *context);
int MacDisplay_SetDepthStencilFormat(void *context, int depthBits, int stencil);
int MacDisplay_SetMultisample(void *context, int samples);
void MacDisplay_SetPresentationInterval(void *context, uint32_t interval);
#endif
void MacDisplay_ReleaseDisplay(void);
#if COD2_LINUX_D3D9
struct SDL_Window;
int MacDisplay_Initialize(void);
struct SDL_Window *MacDisplay_CreateD3D9Window(void);
#endif
#if COD2_WINDOWS_NATIVE
int MacDisplay_IsFullscreen(void);
#endif
void SDL_GL_SwapWindowDirect(void);
int MacPlatform_GetRenderSize(int *width, int *height);
void MacPlatform_GetDrawableSize(int *width, int *height);
uint16_t MacDisplay_SetMode(int width, int height, int depth, int refresh);
#if defined(COD2_X64) && COD2_X64
void MacDisplay_WindowMoved(int x, int y);
#endif
void MacPlatform_TransformPoint(int x, int y, int logicalWidth, int logicalHeight,
                                int drawableWidth, int drawableHeight, int *renderX, int *renderY);
void MacPlatform_MapWindowPoint(int x, int y, int *renderX, int *renderY);
void MacGL_DrawBuffer(unsigned int buffer);
void MacGL_ReadBuffer(unsigned int buffer);
#if defined(COD2_X64)
void MacGL_SelectReadBuffer(unsigned int buffer);
#endif

#endif
