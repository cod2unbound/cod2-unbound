#include "macos_display.h"
#if defined(COD2_X64)
#include "macos_display_modes.h"
#include "PC/qcommon/frame_activity.h"
#endif
#include "macos_system.h"
#include <SDL2/SDL.h>
#if COD2_WINDOWS_NATIVE
#include "imports/opengl.h"
#else
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#endif
#if defined(__APPLE__) && defined(COD2_X64)
#include <OpenGL/OpenGL.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOKit/graphics/IOGraphicsTypes.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
#include "macos_metal_present.h"
#include "Mac/Metal/shim_dispatch.h"
#include "Mac/Metal/metal_backend.h"
#include <dlfcn.h>
#endif
#if defined(COD2_X64)
#include "macos_gamma.h"
#endif

#if defined(__APPLE__) && defined(COD2_X64) && !defined(COD2_ENGINE_ONLY) && !COD2_MAC_D3D9
#include "macos_shader_choice.h"
/* Approximate shaders were chosen for this game: say so in the window's title, where
 * someone looking at the window can see it without touching the picture itself. */
static void MacDisplay_MarkShaders(SDL_Window *window)
{
    char title[256];
    const char *current = SDL_GetWindowTitle(window);
    if (!MacShaderChoice_Approximate() || !current || strstr(current, MAC_SHADER_TITLE_SUFFIX))
        return;
    snprintf(title, sizeof(title), "%s" MAC_SHADER_TITLE_SUFFIX, current);
    SDL_SetWindowTitle(window, title);
}

#endif
/* The first fields retain OpaqueContextRef's native layout. */
typedef struct {
    SDL_GLContext context;
    SDL_Window *drawable;
    int rendererID;
    unsigned char doubleBuffered;
    GLuint framebuffer, color[3], depth;
    int width, height;
    int depthBits, stencil;
#if defined(COD2_X64)
    MacPresentationGamma gamma;
    /* Multisample frame buffer; framebuffer keeps AUX and the resolved scene. */
    GLuint msFramebuffer, msColor, msDepth;
    int samples;
#endif
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    MacMetalPresenter *metal;
    int nativeRenderer;
#endif
#if COD2_MAC_D3D9
    /* The Direct3D 9 on Metal device draws into this window; there is no OpenGL here. */
    int d3d9;
#endif
} MacContext;

#if defined(COD2_X64) && COD2_X64
extern const void *Dvar_FindVar(const char *);
extern int Dvar_GetInt(const char *);
extern void Dvar_SetInt(const void *, int);
extern void Dvar_ClearModified(const void *);
extern void Com_Printf(const char *, ...);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
/* CoD2x window.cpp: a saved position that no display shows (a disconnected
 * monitor, the corner saved from a minimised window) moves to the primary
 * display's usable area. */
static void Cod2x_KeepWindowOnADisplay(int *x, int *y, int width, int height)
{
    SDL_Rect window = { *x, *y, width, height }, bounds;
    int count = SDL_GetNumVideoDisplays();
    for (int i = 0; i < count; ++i)
        if (SDL_GetDisplayBounds(i, &bounds) == 0 && SDL_HasIntersection(&window, &bounds))
            return;
    if (SDL_GetDisplayUsableBounds(0, &bounds) == 0) {
        *x = bounds.x;
        *y = bounds.y;
    } else {
        *x = *y = 0;
    }
    Com_Printf("Window position is outside of all monitors, moving to (%i, %i)\n", *x, *y);
}
#endif
#endif

#if defined(COD2_X64)
typedef MacDisplayMode MacMode;
#else
typedef struct { int width, height, depth, refresh; } MacMode;
#endif
static MacMode *modes;
static int modeCount;
#if defined(COD2_X64)
static int selectedDisplay;
static int requestedMonitor;
static int nativeWidth = 640, nativeHeight = 480;
#endif
static int windowMode = MAC_WINDOWED;
#if (defined(__APPLE__) || COD2_WINDOWS_NATIVE) && defined(COD2_X64)
static int exclusiveSuspended;
static int exclusiveResumeArmed;
#endif
#if defined(__APPLE__) && defined(COD2_X64)
extern int MacWindow_IsVisible(SDL_Window *window);
extern void MacWindow_SetBorderless(int enabled);
extern void MacWindow_HideSplash(void);
#elif COD2_WINDOWS_NATIVE
static int MacWindow_IsVisible(SDL_Window *window)
{
    return !(SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED));
}
#define MacWindow_SetBorderless(enabled) ((void)0)
#endif
static int refreshRate;
static int initialized;
static MacContext *screenContext;
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__)
/* Experimental: GPU completion does not guarantee a nonblocking Cocoa swap. */
static int presentMode;
static GLsync presentFence;
void MacPlatform_SetPresentMode(int mode) { presentMode = mode; }
#if !defined(COD2_ENGINE_ONLY)
static int metalPresentation, metalEDR;
void MacPlatform_ConfigurePresentation(int metal, int edr)
{
    metalPresentation = metal;
    metalEDR = edr;
}
#endif
#endif
#if !defined(COD2_X64)
static unsigned short originalGamma[3][256];
static int gammaSaved;
#endif

int g_dip_is_tri, g_dip_drawflag_zero, g_dip_numelems_zero, g_dip_gl_draw;
int g_fp_enable_count, g_fp_bind_count;
SDL_Window *sdl_gl_window;
int sdl_gl_width = 640;
int sdl_gl_height = 480;
unsigned char sInWindowMode = 1;
size_t sDisplayIndex;
/* Native consumers use SDL modes and GL queries, not i386 CDisplayInfo bytes. */
void *sDisplayList[3];

#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
/* CoD2x src/mss32/hwid.cpp: no machine identity, no game. Its two Windows
   message boxes, shown with SDL before the game window exists. */
int Sys_Cod2xHwidRetry(unsigned int code, const char *error)
{
    char text[1024];
    int choice = 0;
    const SDL_MessageBoxButtonData buttons[2] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Retry"},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
    };
    const SDL_MessageBoxData question = {
        SDL_MESSAGEBOX_INFORMATION, NULL, "Retry or Exit",
        "Do you want to retry or exit?\n\nIf the problem persists, please restart your computer and try again.",
        2, buttons, NULL};
    snprintf(text, sizeof(text), "Error while generating HWID.\n\nUnable to load WMI properties.\nError: 0x%08X %s",
             code, error ? error : "");
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Fatal Error", text, NULL);
    if (SDL_ShowMessageBox(&question, &choice) != 0 || choice != 1)
        return 0;
    SDL_Delay(500);
    return 1;
}
#endif

int MacDisplay_Initialize(void)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) MacMetalBackend_PrepareWindow();
#endif
    if (initialized)
        return 0;
#if COD2_WINDOWS_NATIVE && COD2_X64
    /* The foreground window owns the display idle request. */
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
#endif
#if !defined(COD2_X64)
    SDL_SetHint("SDL_MAC_USE_GCMOUSE", "0");
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_MODE_WARP, "0");
    SDL_SetHint("SDL_MOUSE_RELATIVE_SYSTEM_SCALE", "0");
#endif
#if defined(__APPLE__) && defined(COD2_X64)
    /* Cocoa reads this at video initialization, before mode enumeration.
     * The environment can opt into Spaces for Game Mode experiments. */
    SDL_SetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES,
#if defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
                metalPresentation ? "1" :
#endif
                "0");
    if (SDL_GetHintBoolean(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, SDL_FALSE))
        SDL_SetHint("SDL_VIDEO_SYNC_WINDOW_OPERATIONS", "1");
#endif
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS) < 0)
        return -1;
#if COD2_WINDOWS_NATIVE && COD2_X64
    { extern void Win_InputEnableMessages(void); Win_InputEnableMessages(); }
#endif
#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
    /* SDL's Cocoa app delegate installs its own URL drop handler at video
     * initialization. Restore the validated link handler afterwards. */
    { extern void Cod2xNativeURL_Install(void); Cod2xNativeURL_Install(); }
#endif
#if defined(COD2_X64)
    initialized = 1;
    MacPlatform_SelectMonitor(requestedMonitor);
    return 0;
#else
    int count = SDL_GetNumDisplayModes(0);
    modes = calloc((size_t)(count > 0 ? count : 1), sizeof(*modes));
    if (!modes)
        return -1;
    for (int i = 0; i < count; ++i) {
        SDL_DisplayMode m;
        if (SDL_GetDisplayMode(0, i, &m) != 0)
            continue;
        int duplicate = 0;
        for (int j = 0; j < modeCount; ++j)
            duplicate |= modes[j].width == m.w && modes[j].height == m.h && modes[j].refresh == m.refresh_rate;
        if (!duplicate)
            modes[modeCount++] = (MacMode){ m.w, m.h, 32, m.refresh_rate };
    }
    if (!modeCount)
        modes[modeCount++] = (MacMode){ 640, 480, 32, 60 };
    initialized = 1;
    return 0;
#endif
}

#if defined(COD2_X64)
void MacPlatform_SelectMonitor(int monitor)
{
    requestedMonitor = monitor;
    if (!initialized) {
        MacDisplay_Initialize();
        return;
    }
    /* Windows: 0 follows the window/default monitor; 1 is the first monitor,
     * 2 the second. Out-of-range selections fall back to the primary display. */
    int display = monitor > 0 ? monitor - 1 : sdl_gl_window ? SDL_GetWindowDisplayIndex(sdl_gl_window) : 0;
    selectedDisplay = display >= 0 && display < SDL_GetNumVideoDisplays() ? display : 0;
    sDisplayIndex = (size_t)selectedDisplay;
    free(modes);
    modes = NULL;
    modeCount = 0;
    int count = SDL_GetNumDisplayModes(selectedDisplay);
    modes = calloc((size_t)(count > 0 ? count : 1), sizeof(*modes));
    if (!modes) {
        nativeWidth = 640;
        nativeHeight = 480;
        return;
    }
    for (int i = 0; i < count; ++i) {
        SDL_DisplayMode m;
        if (SDL_GetDisplayMode(selectedDisplay, i, &m) != 0)
            continue;
        int duplicate = 0;
        for (int j = 0; j < modeCount; ++j)
            duplicate |= modes[j].width == m.w && modes[j].height == m.h && modes[j].refresh == m.refresh_rate;
        if (!duplicate)
            modes[modeCount++] = (MacMode){ m.w, m.h, 32, m.refresh_rate };
    }
    if (!modeCount)
        modes[modeCount++] = (MacMode){ 640, 480, 32, 60 };

    SDL_DisplayMode desktop;
    nativeWidth = 640;
    nativeHeight = 480;
    if (SDL_GetDesktopDisplayMode(selectedDisplay, &desktop) == 0) {
        /* Virtual displays need not advertise a native mode. Do not use a
         * scaled Retina backing size as the fallback panel limit. */
        nativeWidth = desktop.w;
        nativeHeight = desktop.h;
    }
#if defined(__APPLE__) && defined(COD2_X64)
    SDL_Rect bounds;
    CGDirectDisplayID displays[32];
    uint32_t displayCount = 0;
    int foundNative = 0;
    if (SDL_GetDisplayBounds(selectedDisplay, &bounds) == 0 &&
        CGGetActiveDisplayList(32, displays, &displayCount) == kCGErrorSuccess) {
        for (uint32_t i = 0; i < displayCount; ++i) {
            CGRect rect = CGDisplayBounds(displays[i]);
            if ((int)rect.origin.x != bounds.x || (int)rect.origin.y != bounds.y ||
                (int)rect.size.width != bounds.w || (int)rect.size.height != bounds.h)
                continue;
            CFArrayRef cgModes = CGDisplayCopyAllDisplayModes(displays[i], NULL);
            for (CFIndex j = 0; cgModes && j < CFArrayGetCount(cgModes); ++j) {
                CGDisplayModeRef mode = (CGDisplayModeRef)CFArrayGetValueAtIndex(cgModes, j);
                if (!(CGDisplayModeGetIOFlags(mode) & kDisplayModeNativeFlag))
                    continue;
                int w = (int)CGDisplayModeGetPixelWidth(mode);
                int h = (int)CGDisplayModeGetPixelHeight(mode);
                int rotation = (int)CGDisplayRotation(displays[i]);
                if (rotation == 90 || rotation == 270) { int temp = w; w = h; h = temp; }
                if (!foundNative || (w >= nativeWidth && h >= nativeHeight)) {
                    nativeWidth = w;
                    nativeHeight = h;
                    foundNative = 1;
                }
            }
            if (cgModes) CFRelease(cgModes);
            break;
        }
    }
    fprintf(stderr, "CoD2 Unbound display %d: render-size limit %dx%d (%s)\n", selectedDisplay,
            nativeWidth, nativeHeight, foundNative ? "native pixels" : "desktop fallback; no native mode");
#endif
}
#endif

#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
static int cod2xInternalMode;
#endif
void MacPlatform_ConfigureWindow(int width, int height, int mode, int refresh)
{
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX && !(COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
    if (!cod2xInternalMode) {
        /* CoD2x: a window as large as the display becomes a borderless window
           covering it; there is no dvar for this. The lines are printed when the
           window is created, as CoD2x's R_CreateWindow does. CoD2x compares the
           game's size with the monitor's, both in the pixels Windows gives the
           game. The game's sizes are pixels here too, but SDL's desktop mode on
           a Retina display is in points, so the display's size in pixels is its
           native mode: the largest size the game offers (MacPlatform_SelectMonitor). */
        int creating = !sdl_gl_window;
        if (mode == MAC_FULLSCREEN) {
            if (creating)
                Com_Printf("Attempting %i x %i fullscreen with 32 bpp at %i hz\n", width, height, refresh);
        } else if (mode == MAC_WINDOWED) {
            SDL_Rect bounds;
            if (MacDisplay_Initialize() == 0 && nativeWidth == width && nativeHeight == height &&
                SDL_GetDisplayBounds(selectedDisplay, &bounds) == 0) {
                if (creating)
                    Com_Printf("Attempting %i x %i borderless window at (%i, %i)\n", width, height, bounds.x, bounds.y);
                mode = MAC_BORDERLESS;
            } else if (creating) {
                Com_Printf("Attempting %i x %i window at (%i, %i)\n", width, height,
                           Dvar_GetInt("vid_xpos"), Dvar_GetInt("vid_ypos"));
            }
        }
    }
#endif
    sdl_gl_width = width;
    sdl_gl_height = height;
    windowMode = mode;
#if (defined(__APPLE__) || COD2_WINDOWS_NATIVE) && defined(COD2_X64)
    exclusiveSuspended = 0;
    exclusiveResumeArmed = 0;
#endif
    refreshRate = refresh;
    sInWindowMode = mode == MAC_WINDOWED;
}

static int SetWindowMode(void)
{
#if defined(__APPLE__) && defined(COD2_X64)
    /* A native fullscreen Space keeps the desktop display mode. Selecting an
     * exclusive display mode sends SDL down the non-Spaces Cocoa path. */
    if (windowMode == MAC_FULLSCREEN &&
        SDL_GetHintBoolean(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, SDL_FALSE))
        windowMode = MAC_BORDERLESS;
    /* Reset also runs at map load. Toggling out and immediately back into a
     * Cocoa fullscreen Space can cancel its asynchronous transition. */
    /* Minimizing an exclusive fullscreen window leaves the display captured in
     * its game mode (a black screen). MacDisplay_FocusChanged steps down to the
     * desktop mode instead and restores exclusive mode on return. */
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    if (SDL_GetWindowDisplayIndex(sdl_gl_window) != selectedDisplay) {
        if (SDL_SetWindowFullscreen(sdl_gl_window, 0) != 0)
            return -1;
        SDL_SetWindowPosition(sdl_gl_window, SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay),
                              SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay));
    }
    if (windowMode == MAC_WINDOWED && SDL_SetWindowFullscreen(sdl_gl_window, 0) != 0)
#else
    if (SDL_SetWindowFullscreen(sdl_gl_window, 0) != 0)
#endif
        return -1;
    if (windowMode == MAC_FULLSCREEN) {
        SDL_DisplayMode desired = { 0 }, closest;
        desired.w = sdl_gl_width;
        desired.h = sdl_gl_height;
        desired.refresh_rate = refreshRate;
        int display = SDL_GetWindowDisplayIndex(sdl_gl_window);
#if defined(__APPLE__) && defined(COD2_X64)
        int found = 0;
        for (int i = 0; i < SDL_GetNumDisplayModes(display); ++i) {
            SDL_DisplayMode candidate;
            if (SDL_GetDisplayMode(display, i, &candidate) == 0 &&
                candidate.w == desired.w && candidate.h == desired.h &&
                (!desired.refresh_rate || candidate.refresh_rate == desired.refresh_rate)) {
                closest = candidate;
                found = 1;
                break;
            }
        }
        if (!found)
            SDL_SetError("no exact %dx%d display mode", desired.w, desired.h);
        if (!found || SDL_SetWindowDisplayMode(sdl_gl_window, &closest) != 0 ||
            SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN) != 0)
#else
        if (!SDL_GetClosestDisplayMode(display, &desired, &closest) ||
            SDL_SetWindowDisplayMode(sdl_gl_window, &closest) != 0 ||
            SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN) != 0)
#endif
        {
#if defined(COD2_X64)
            fprintf(stderr, "CoD2 Unbound exclusive fullscreen unavailable: %s; using desktop fullscreen\n", SDL_GetError());
#else
            fprintf(stderr, "CoD2 Silicon exclusive fullscreen unavailable: %s; using desktop fullscreen\n", SDL_GetError());
#endif
#if defined(__APPLE__) && defined(COD2_X64)
            windowMode = MAC_BORDERLESS;
            SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
#endif
            if (SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN_DESKTOP) != 0)
                return -1;
        }
    } else if (windowMode == MAC_BORDERLESS) {
        if (SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN_DESKTOP) != 0)
            return -1;
    } else {
        int logicalW, logicalH, pixelW, pixelH;
        SDL_GetWindowSize(sdl_gl_window, &logicalW, &logicalH);
#if defined(COD2_X64)
        SDL_GetWindowSizeInPixels(sdl_gl_window, &pixelW, &pixelH);
#else
        SDL_GL_GetDrawableSize(sdl_gl_window, &pixelW, &pixelH);
#endif
        double scaleX = logicalW > 0 ? (double)pixelW / logicalW : 1;
        double scaleY = logicalH > 0 ? (double)pixelH / logicalH : 1;
        SDL_SetWindowSize(sdl_gl_window, (int)(sdl_gl_width / scaleX), (int)(sdl_gl_height / scaleY));
#if defined(COD2_X64) && COD2_X64
        {
            /* vid_xpos/vid_ypos hold the window's outer corner, as on Windows. */
            int top = 0, left = 0, bottom = 0, right = 0;
            int x = Dvar_GetInt("vid_xpos"), y = Dvar_GetInt("vid_ypos");
            SDL_GetWindowBordersSize(sdl_gl_window, &top, &left, &bottom, &right);
#if defined(COD2_CODX) && COD2_CODX
            Cod2x_KeepWindowOnADisplay(&x, &y, (int)(sdl_gl_width / scaleX) + left + right,
                                       (int)(sdl_gl_height / scaleY) + top + bottom);
#endif
            SDL_SetWindowPosition(sdl_gl_window, x + left, y + top);
        }
#else
#if defined(COD2_X64)
        SDL_SetWindowPosition(sdl_gl_window, SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay));
#else
        SDL_SetWindowPosition(sdl_gl_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
#endif
#endif
    }
#if defined(__APPLE__) && defined(COD2_X64)
    MacWindow_SetBorderless(windowMode == MAC_BORDERLESS);
#endif
    return 0;
}

#if defined(__APPLE__) && defined(COD2_X64)
static int SetSurfaceSize(int width, int height)
{
    CGLContextObj context = CGLGetCurrentContext();
    GLint size[2] = { width, height };
    CGLError error = CGLSetParameter(context, kCGLCPSurfaceBackingSize, size);
    if (error == kCGLNoError)
        error = CGLEnable(context, kCGLCESurfaceBackingSize);
    if (error != kCGLNoError)
        fprintf(stderr, "CoD2 Unbound fixed OpenGL backing unavailable: %s\n", CGLErrorString(error));
    return error == kCGLNoError ? 0 : -1;
}
#endif

#if defined(COD2_X64)
static GLenum DepthStencilStorageFormat(int depthBits, int stencil)
{
    if (stencil) return GL_DEPTH24_STENCIL8_EXT;
    if (depthBits == 16) return GL_DEPTH_COMPONENT16;
    if (depthBits == 32) return GL_DEPTH_COMPONENT32;
    return GL_DEPTH_COMPONENT24;
}
#endif

static int CreateRenderBuffer(MacContext *ctx, int depthBits, int stencil)
{
#if defined(COD2_X64)
    FRAME_ACTIVITY_BEGIN(activityStart);
#endif
    glGenFramebuffersEXT(1, &ctx->framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, ctx->framebuffer);
    glGenRenderbuffersEXT(3, ctx->color);
    for (int i = 0; i < 3; ++i) {
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, ctx->color[i]);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_RGBA8, ctx->width, ctx->height);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT + i, GL_RENDERBUFFER_EXT, ctx->color[i]);
    }
    glGenRenderbuffersEXT(1, &ctx->depth);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, ctx->depth);
#if defined(COD2_X64)
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, DepthStencilStorageFormat(depthBits, stencil), ctx->width, ctx->height);
#else
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, stencil ? GL_DEPTH24_STENCIL8_EXT :
                             (depthBits == 16 ? GL_DEPTH_COMPONENT16 : GL_DEPTH_COMPONENT24), ctx->width, ctx->height);
#endif
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, ctx->depth);
    if (stencil)
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, ctx->depth);
    glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
    glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
#if defined(COD2_X64)
    int result = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT ? 0 : -1;
    FRAME_ACTIVITY_END(FRAME_TARGET_CREATE, activityStart);
    return result;
#else
    return glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT ? 0 : -1;
#endif
}
#if defined(COD2_X64)

/* Windows 1.3 multisamples only the frame buffer and its depth-stencil; the
 * AUX render targets use a single-sample depth-stencil (r_rendertarget.c).
 * The frame buffer draws into its own multisample FBO. AUX attachments and
 * the resolved scene stay in the single-sample FBO, which every read uses. */
static void DestroyMultisampleBuffer(MacContext *ctx)
{
    if (ctx->msFramebuffer) glDeleteFramebuffersEXT(1, &ctx->msFramebuffer);
    if (ctx->msColor) glDeleteRenderbuffersEXT(1, &ctx->msColor);
    if (ctx->msDepth) glDeleteRenderbuffersEXT(1, &ctx->msDepth);
    ctx->msFramebuffer = ctx->msColor = ctx->msDepth = 0;
}

/* Leaves the frame buffer as the draw target and the resolved scene as the
 * read target. Without multisampling both are the single-sample FBO. */
static void CreateMultisampleBuffer(MacContext *ctx)
{
    if (ctx->samples > 1) {
        FRAME_ACTIVITY_BEGIN(activityStart);
        glGenFramebuffersEXT(1, &ctx->msFramebuffer);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, ctx->msFramebuffer);
        glGenRenderbuffersEXT(1, &ctx->msColor);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, ctx->msColor);
        glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, ctx->samples, GL_RGBA8, ctx->width, ctx->height);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, ctx->msColor);
        glGenRenderbuffersEXT(1, &ctx->msDepth);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, ctx->msDepth);
        glRenderbufferStorageMultisampleEXT(GL_RENDERBUFFER_EXT, ctx->samples,
            DepthStencilStorageFormat(ctx->depthBits, ctx->stencil), ctx->width, ctx->height);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, ctx->msDepth);
        if (ctx->stencil)
            glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, ctx->msDepth);
        glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
        glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
        if (glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT) {
            fprintf(stderr, "CoD2 Unbound %dx multisampling unavailable; rendering without it\n", ctx->samples);
            DestroyMultisampleBuffer(ctx);
            ctx->samples = 0;
        }
        FRAME_ACTIVITY_END(FRAME_TARGET_CREATE, activityStart);
    }
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, ctx->msFramebuffer ? ctx->msFramebuffer : ctx->framebuffer);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, ctx->framebuffer);
}

/* D3D resolves a multisample back buffer whenever it is read. Copy the frame
 * buffer into the single-sample attachment that presentation, screenshots and
 * screen copies (saved screen, shell shock, post effects) read. */
static void ResolveFrameBuffer(MacContext *ctx)
{
    if (!ctx || !ctx->msFramebuffer)
        return;
    FRAME_ACTIVITY_BEGIN(activityStart);
    GLint drawFramebuffer, readFramebuffer, drawBuffer;
    GLboolean mask[4], scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &drawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &readFramebuffer);
    glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, ctx->framebuffer);
    glGetIntegerv(GL_DRAW_BUFFER, &drawBuffer);
    glDrawBuffer(GL_COLOR_ATTACHMENT0_EXT);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, ctx->msFramebuffer);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebufferEXT(0, 0, ctx->width, ctx->height, 0, 0, ctx->width, ctx->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glColorMask(mask[0], mask[1], mask[2], mask[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glDrawBuffer(drawBuffer);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, drawFramebuffer);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, readFramebuffer);
    FRAME_ACTIVITY_END(FRAME_RESOLVE, activityStart);
}
#endif

#if (defined(__APPLE__) || COD2_WINDOWS_NATIVE) && defined(COD2_X64)
/* Called from the event pump. In exclusive fullscreen, losing focus returns the
 * display to its desktop mode so other apps are usable; regaining focus restores
 * the exclusive mode chosen by SetWindowMode. */
void MacDisplay_FocusChanged(int focused)
{
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    /* The system D3D9 device owns exclusive mode and its reset path. */
    (void)focused;
#else
    if (!sdl_gl_window || windowMode != MAC_FULLSCREEN)
        return;
    if (!focused)
        exclusiveResumeArmed = 1;
    focused = focused && MacWindow_IsVisible(sdl_gl_window);
    if (!focused && !exclusiveSuspended) {
        if (SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN_DESKTOP) == 0)
            exclusiveSuspended = 1;
    } else if (focused && exclusiveSuspended && exclusiveResumeArmed) {
        if (SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN) == 0) {
            exclusiveSuspended = 0;
            exclusiveResumeArmed = 0;
        }
    }
#endif
}

int MacDisplay_WindowVisible(void)
{
    return sdl_gl_window && MacWindow_IsVisible(sdl_gl_window);
}

/* For the match record (match_summary.c): bit 0, the window is on screen (not hidden,
 * minimized or wholly covered); bit 1, it has the keyboard. */
int MacDisplay_WindowState(void)
{
    if (!sdl_gl_window)
        return 0;
    return (MacWindow_IsVisible(sdl_gl_window) ? 1 : 0) |
           (SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_INPUT_FOCUS ? 2 : 0);
}

void MacDisplay_PumpVisibility(void)
{
#if !(COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9)
    /* Mission Control briefly exposes thumbnails while animating. Latch the
     * safe desktop mode until a real focus-loss/gain pair, rather than treating
     * those exposures as a request to capture the display again. */
    if (sdl_gl_window && windowMode == MAC_FULLSCREEN && !exclusiveSuspended &&
        !MacWindow_IsVisible(sdl_gl_window)) {
        if (SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN_DESKTOP) == 0)
            exclusiveSuspended = 1;
    }
#endif
}
#endif

#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
static void MetalNextRenderTarget(MacContext *ctx)
{
    GLuint texture = MacMetal_BeginFrame(ctx->metal);
    GLint readFramebuffer, drawFramebuffer;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &readFramebuffer);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &drawFramebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, ctx->framebuffer);
    if (texture)
        glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_RECTANGLE_ARB, texture, 0);
    else
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, ctx->color[0]);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, readFramebuffer);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, drawFramebuffer);
}

static void CreateMetalPresentation(MacContext *ctx)
{
    if (!metalPresentation)
        return;
    ctx->metal = MacMetal_Create(sdl_gl_window, ctx->width, ctx->height, metalEDR);
    if (!ctx->metal) {
        fprintf(stderr, "CoD2 Unbound Metal unavailable; retaining OpenGL presentation\n");
        return;
    }
    MetalNextRenderTarget(ctx);
    if (glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT) {
        MacMetal_Destroy(ctx->metal);
        ctx->metal = NULL;
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_RENDERBUFFER_EXT, ctx->color[0]);
        fprintf(stderr, "CoD2 Unbound IOSurface FBO unavailable; retaining OpenGL presentation\n");
        return;
    }
    /* No default-buffer rendering or swap in Metal mode. Retain the SDL GL
     * context for the engine's offscreen scene/AUX rendering only. */
    CGLClearDrawable(CGLGetCurrentContext());
}
#endif

#if defined(COD2_X64)
int MacDisplay_MakeContextCurrent(void *context)
{
    MacContext *ctx = context;
    return ctx && ctx->context && ctx->drawable &&
        SDL_GL_MakeCurrent(ctx->drawable, ctx->context) == 0;
}

/* Reset keeps the SDL context (and shader resources) alive. Replace only its
 * implicit depth attachment; failed formats leave the old complete FBO intact. */
int MacDisplay_SetDepthStencilFormat(void *context, int depthBits, int stencil)
{
    MacContext *ctx = context;
    if (!ctx || !ctx->context || !ctx->framebuffer) return -1;
    if (ctx->depthBits == depthBits && ctx->stencil == stencil) return 0;
    if (!MacDisplay_MakeContextCurrent(ctx)) return -1;
    GLint drawFramebuffer, readFramebuffer, renderbuffer;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &drawFramebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &readFramebuffer);
    glGetIntegerv(GL_RENDERBUFFER_BINDING_EXT, &renderbuffer);
    GLuint replacement = 0;
    glGenRenderbuffersEXT(1, &replacement);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, replacement);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, DepthStencilStorageFormat(depthBits, stencil), ctx->width, ctx->height);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, ctx->framebuffer);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, replacement);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, stencil ? replacement : 0);
    int result = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT ? 0 : -1;
    if (result) {
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, ctx->depth);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, ctx->stencil ? ctx->depth : 0);
        glDeleteRenderbuffersEXT(1, &replacement);
    } else {
        GLuint previous = ctx->depth;
        ctx->depth = replacement;
        ctx->depthBits = depthBits;
        ctx->stencil = stencil;
        if ((GLuint)renderbuffer == previous) renderbuffer = replacement;
        glDeleteRenderbuffersEXT(1, &previous);
        if (ctx->msFramebuffer) {
            GLuint previousFrame = ctx->msFramebuffer;
            DestroyMultisampleBuffer(ctx);
            CreateMultisampleBuffer(ctx);
            if ((GLuint)drawFramebuffer == previousFrame)
                drawFramebuffer = ctx->msFramebuffer ? ctx->msFramebuffer : ctx->framebuffer;
        }
    }
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, drawFramebuffer);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, readFramebuffer);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, renderbuffer);
    return result;
}

/* Reset with another D3D multisample type rebuilds only the frame buffer. */
int MacDisplay_SetMultisample(void *context, int samples)
{
    MacContext *ctx = context;
    if (!ctx || !ctx->context || !ctx->framebuffer) return -1;
    samples = samples > 1 ? samples : 0;
    if (ctx->samples == samples && (!samples || ctx->msFramebuffer)) return 0;
    if (!MacDisplay_MakeContextCurrent(ctx)) return -1;
    GLint renderbuffer;
    glGetIntegerv(GL_RENDERBUFFER_BINDING_EXT, &renderbuffer);
    DestroyMultisampleBuffer(ctx);
    ctx->samples = samples;
    CreateMultisampleBuffer(ctx);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, renderbuffer);
    return ctx->samples == samples ? 0 : -1;
}

void MacDisplay_SetPresentationInterval(void *context, uint32_t interval)
{
    MacContext *ctx = context;
    if (ctx && ctx->context && SDL_GL_MakeCurrent(sdl_gl_window, ctx->context) == 0) {
        /* Mac 0x57d5: immediate is zero; every other D3D interval is one. */
        SDL_GL_SetSwapInterval(interval == 0x80000000u ? 0 : 1);
    }
}
#endif

void *MacDisplay_CreateScreenContext(int depth, int stencil, int samples,
                                    int quality, int interval, int *hasAux)
{
#if defined(COD2_X64)
    (void)quality;
#else
    (void)samples;
    (void)quality;
#endif
#if !defined(COD2_X64)
    (void)interval;
#endif
    if (hasAux)
        *hasAux = 0;
    if (MacDisplay_Initialize() != 0)
        return NULL;
#if defined(__APPLE__) && defined(COD2_X64)
    MacWindow_HideSplash();
#endif
    if (screenContext)
        MacDisplay_ReleaseContext((void **)&screenContext);
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) {
        if (sdl_gl_window && (SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_OPENGL)) {
            SDL_DestroyWindow(sdl_gl_window);
            sdl_gl_window = NULL;
        }
        if (!sdl_gl_window)
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#if defined(COD2_X64)
            sdl_gl_window = SDL_CreateWindow("Call of Duty 2x Multiplayer", SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay),
#else
            sdl_gl_window = SDL_CreateWindow("Call of Duty 2x Multiplayer", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
#endif
#else
#if defined(COD2_X64)
            sdl_gl_window = SDL_CreateWindow("CoD2 Unbound", SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay),
#else
            sdl_gl_window = SDL_CreateWindow("CoD2 Silicon", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
#endif
#endif
                sdl_gl_width, sdl_gl_height, SDL_WINDOW_METAL | SDL_WINDOW_SHOWN |
                (windowMode == MAC_WINDOWED ? SDL_WINDOW_ALLOW_HIGHDPI : 0));
        MacContext *native = calloc(1, sizeof(*native));
        if (!sdl_gl_window || !native) { free(native); return NULL; }
#if !COD2_MAC_D3D9
        MacDisplay_MarkShaders(sdl_gl_window);
#endif
        native->drawable = sdl_gl_window;
        native->width = sdl_gl_width; native->height = sdl_gl_height;
        native->nativeRenderer = 1;
        if (SetWindowMode() || !MacMetalBackend_Start(sdl_gl_window, native->width, native->height, metalEDR)) {
            free(native);
            SDL_DestroyWindow(sdl_gl_window); sdl_gl_window = NULL;
            fprintf(stderr, "CoD2 Unbound Metal 4 unavailable; select GL before scene creation\n");
            MacShim_SelectRenderer(0);
            return NULL;
        }
        screenContext = native;
        if (hasAux) *hasAux = 1;
        SDL_RaiseWindow(sdl_gl_window);
        return native;
    }
    if (sdl_gl_window && !(SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_OPENGL)) {
        SDL_DestroyWindow(sdl_gl_window); sdl_gl_window = NULL;
    }
#endif
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, depth ? depth : 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, stencil ? 8 : 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    if (!sdl_gl_window)
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#if defined(COD2_X64)
        sdl_gl_window = SDL_CreateWindow("Call of Duty 2x Multiplayer", SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay),
#else
        sdl_gl_window = SDL_CreateWindow("Call of Duty 2x Multiplayer", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
#endif
#else
#if defined(COD2_X64)
        sdl_gl_window = SDL_CreateWindow("CoD2 Unbound", SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay),
#else
        sdl_gl_window = SDL_CreateWindow("CoD2 Silicon", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
#endif
#endif
                                         sdl_gl_width, sdl_gl_height,
#if defined(__APPLE__) && defined(COD2_X64)
                                         SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN |
                                         (windowMode == MAC_WINDOWED ? SDL_WINDOW_ALLOW_HIGHDPI : 0));
#else
                                         SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_SHOWN);
#endif
    if (!sdl_gl_window)
        return NULL;
#if defined(__APPLE__) && defined(COD2_X64) && !defined(COD2_ENGINE_ONLY) && !COD2_MAC_D3D9
    MacDisplay_MarkShaders(sdl_gl_window);
#endif
    MacContext *ctx = calloc(1, sizeof(*ctx));
    if (!ctx)
        return NULL;
#if defined(COD2_X64)
    /* Finish Cocoa window resizing before attaching the GL drawable. Apple's
     * software renderer can retain a freed backing store across that resize. */
    if (SetWindowMode() != 0) {
        MacDisplay_ReleaseContext((void **)&ctx);
        return NULL;
    }
#endif
    ctx->context = SDL_GL_CreateContext(sdl_gl_window);
    ctx->drawable = sdl_gl_window;
    ctx->doubleBuffered = 1;
    ctx->width = sdl_gl_width;
    ctx->height = sdl_gl_height;
    ctx->depthBits = depth;
    ctx->stencil = stencil;
    if (!ctx->context
#if !defined(COD2_X64)
        || SetWindowMode() != 0
#endif
    ) {
        MacDisplay_ReleaseContext((void **)&ctx);
        return NULL;
    }
#if defined(__APPLE__) && defined(COD2_X64)
    /* CGL fixes the actual back buffer; WindowServer scales to the view.
     * SDL's drawable query describes view bounds, not this override. */
    if (windowMode != MAC_WINDOWED && SetSurfaceSize(ctx->width, ctx->height) != 0) {
        MacDisplay_ReleaseContext((void **)&ctx);
        return NULL;
    }
#endif
#if defined(COD2_X64)
    MacDisplay_SetPresentationInterval(ctx, (uint32_t)interval);
#else
    SDL_GL_SetSwapInterval(0);
#endif
    if (!strstr((const char *)glGetString(GL_EXTENSIONS), "GL_EXT_framebuffer_blit") ||
        CreateRenderBuffer(ctx, depth, stencil) != 0) {
#if defined(COD2_X64)
        fprintf(stderr, "CoD2 Unbound render framebuffer unavailable\n");
#else
        fprintf(stderr, "CoD2 Silicon render framebuffer unavailable\n");
#endif
        MacDisplay_ReleaseContext((void **)&ctx);
        return NULL;
    }
#if defined(COD2_X64)
    /* Mac 1.3 adds AGL_SAMPLE_BUFFERS_ARB/AGL_SAMPLES_ARB for a D3D type above
     * one. It drops them in window mode; Windows 1.3 multisamples either way. */
    ctx->samples = samples > 1 &&
        strstr((const char *)glGetString(GL_EXTENSIONS), "GL_EXT_framebuffer_multisample") ? samples : 0;
    CreateMultisampleBuffer(ctx);
#endif
    screenContext = ctx;
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    CreateMetalPresentation(ctx);
#endif
    if (hasAux)
        *hasAux = 1;
    glViewport(0, 0, ctx->width, ctx->height);
    SDL_RaiseWindow(sdl_gl_window);
    return ctx;
}

#if COD2_MAC_D3D9
/* The window the Direct3D 9 on Metal device presents to (see mac_d3d9.c): this
 * client's window in the mode MacPlatform_ConfigureWindow was last given, without
 * an OpenGL context. A window that already exists is kept and put into that mode. */
void *MacDisplay_CreateD3D9Window(void)
{
    if (MacDisplay_Initialize() != 0)
        return NULL;
    MacWindow_HideSplash();
    if (!sdl_gl_window) {
#if defined(COD2_CODX) && COD2_CODX
        const char *title = "Call of Duty 2x Multiplayer";
#else
        const char *title = "CoD2 Silicon";
#endif
        /* Always high-DPI: a window is then sized so that its pixels are the game's. */
        sdl_gl_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay),
                                         SDL_WINDOWPOS_CENTERED_DISPLAY(selectedDisplay), sdl_gl_width, sdl_gl_height,
                                         SDL_WINDOW_METAL | SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI);
        if (!sdl_gl_window)
            return NULL;
    }
    if (!screenContext) {
        MacContext *ctx = calloc(1, sizeof(*ctx));
        if (!ctx)
            return NULL;
        ctx->d3d9 = 1;
        screenContext = ctx;
    }
    screenContext->drawable = sdl_gl_window;
    screenContext->width = sdl_gl_width;
    screenContext->height = sdl_gl_height;
    if (SetWindowMode() != 0)
        return NULL;
    SDL_RaiseWindow(sdl_gl_window);
    return sdl_gl_window;
}
#endif

/* Preserve the original renderer's back/front, AUX0 and AUX1 selection. */
static GLenum RenderBuffer(unsigned int buffer)
{
    if (!screenContext)
        return buffer;
    if (buffer == GL_BACK || buffer == GL_FRONT || buffer == GL_FRONT_AND_BACK)
        return GL_COLOR_ATTACHMENT0_EXT;
    if (buffer == GL_AUX0 || buffer == GL_AUX1)
        return GL_COLOR_ATTACHMENT1_EXT + buffer - GL_AUX0;
    return buffer;
}
void MacGL_DrawBuffer(unsigned int buffer) {
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return;
#endif
#if defined(COD2_X64)
    /* The frame buffer draws multisampled; AUX targets stay single-sample. */
    if (screenContext && screenContext->msFramebuffer)
        glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, RenderBuffer(buffer) == GL_COLOR_ATTACHMENT0_EXT ?
            screenContext->msFramebuffer : screenContext->framebuffer);
#endif
    glDrawBuffer(RenderBuffer(buffer));
}
void MacGL_ReadBuffer(unsigned int buffer) {
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return;
#endif
#if defined(COD2_X64)
    /* Every frame-buffer read selects BACK first: copy, screenshot, resolve. */
    if (screenContext && RenderBuffer(buffer) == GL_COLOR_ATTACHMENT0_EXT)
        ResolveFrameBuffer(screenContext);
#endif
    glReadBuffer(RenderBuffer(buffer));
}

#if defined(COD2_X64)
/* Target selection does not consume pixels. Actual reads still resolve in
 * MacGL_ReadBuffer; resolving here would copy the previous scene needlessly. */
void MacGL_SelectReadBuffer(unsigned int buffer)
{
#if defined(__APPLE__) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return;
#endif
    glReadBuffer(RenderBuffer(buffer));
}
#endif

static void PresentationRect(int renderW, int renderH, int drawableW, int drawableH,
                             int *x, int *y, int *w, int *h)
{
    double scaleX = (double)drawableW / renderW, scaleY = (double)drawableH / renderH;
    double scale = scaleX < scaleY ? scaleX : scaleY;
    *w = (int)(renderW * scale); *h = (int)(renderH * scale);
    *x = (drawableW - *w) / 2; *y = (drawableH - *h) / 2;
}
void MacPlatform_TransformPoint(int x, int y, int logicalW, int logicalH,
                                int drawableW, int drawableH, int *rx, int *ry)
{
    int renderW, renderH, vx, vy, vw, vh;
    MacPlatform_GetRenderSize(&renderW, &renderH);
    *rx = *ry = 0;
    if (logicalW <= 0 || logicalH <= 0 || drawableW <= 0 || drawableH <= 0)
        return;
    PresentationRect(renderW, renderH, drawableW, drawableH, &vx, &vy, &vw, &vh);
    if (vw <= 0 || vh <= 0)
        return;
    *rx = (int)(((double)x * drawableW / logicalW - vx) * renderW / vw);
    *ry = (int)(((double)y * drawableH / logicalH - vy) * renderH / vh);
    if (*rx < 0) *rx = 0;
    if (*ry < 0) *ry = 0;
    if (*rx >= renderW) *rx = renderW - 1;
    if (*ry >= renderH) *ry = renderH - 1;
}
void MacPlatform_MapWindowPoint(int x, int y, int *rx, int *ry)
{
    int logicalW, logicalH, pixelW, pixelH;
    SDL_GetWindowSize(sdl_gl_window, &logicalW, &logicalH);
#if defined(__APPLE__) && defined(COD2_X64)
    MacPlatform_GetDrawableSize(&pixelW, &pixelH);
#else
    SDL_GL_GetDrawableSize(sdl_gl_window, &pixelW, &pixelH);
#endif
    MacPlatform_TransformPoint(x, y, logicalW, logicalH, pixelW, pixelH, rx, ry);
}

void SDL_GL_SwapWindowDirect(void)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (screenContext && screenContext->nativeRenderer) {
        MacMetalBackend_Present(presentationGammaRamp, presentationGammaRevision, presentationGammaIdentity);
        return;
    }
#endif
    MacContext *ctx = screenContext;
    if (!ctx)
        return;
#if defined(COD2_X64)
    ResolveFrameBuffer(ctx);
#endif
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__)
#if !defined(COD2_ENGINE_ONLY)
    if (ctx->metal) {
        static int observerChecked;
        static void (*observer)(SDL_Window *);
        if (!observerChecked) {
            observerChecked = 1;
            if (getenv("COD2_FRAME_CSV"))
                observer = dlsym(RTLD_DEFAULT, "MacFrameProbe_MetalFrame");
        }
        if (observer)
            observer(sdl_gl_window);
        MacMetal_UpdateGeometry(ctx->metal);
        MacMetal_EndFrame(ctx->metal, presentationGammaRamp, presentationGammaRevision, presentationGammaIdentity);
        MetalNextRenderTarget(ctx);
        return;
    }
#endif
    if (presentFence) {
        GLenum ready = glClientWaitSync(presentFence, 0, 0);
        if (presentMode && ready == GL_TIMEOUT_EXPIRED) {
            /* Keep submitting the current scene, never queue an older image. */
            glFlush();
            return;
        }
        glDeleteSync(presentFence);
        presentFence = NULL;
    }
#endif
    int width, height;
#if defined(__APPLE__) && defined(COD2_X64)
    MacPlatform_GetDrawableSize(&width, &height);
#else
    SDL_GL_GetDrawableSize(sdl_gl_window, &width, &height);
#endif
    if (width <= 0 || height <= 0)
        return;
    int x, y, destW, destH;
    PresentationRect(ctx->width, ctx->height, width, height, &x, &y, &destW, &destH);
    GLint readBuffer, drawBuffer;
    glGetIntegerv(GL_READ_BUFFER, &readBuffer);
    glGetIntegerv(GL_DRAW_BUFFER, &drawBuffer);
#if defined(COD2_X64)
    GLint readFramebuffer, drawFramebuffer;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING_EXT, &readFramebuffer);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_EXT, &drawFramebuffer);
    glPushAttrib(GammaUsesShader(&ctx->gamma) ? GL_ALL_ATTRIB_BITS :
                 GL_COLOR_BUFFER_BIT | GL_SCISSOR_BIT | GL_PIXEL_MODE_BIT);
#else
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_SCISSOR_BIT | GL_PIXEL_MODE_BIT);
#endif
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, 0);
    glDrawBuffer(GL_BACK);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, ctx->framebuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
#if defined(COD2_X64)
    if (!GammaPresent(&ctx->gamma, ctx->width, ctx->height, x, y, destW, destH))
#endif
        glBlitFramebufferEXT(0, 0, ctx->width, ctx->height, x, y, x + destW, y + destH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__)
    /* Swap already flushes this stream. Include the fence in that submission;
     * a second flush after swap is costly in Apple's Metal-backed GL driver. */
    if (presentMode)
        presentFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
#endif
#if defined(COD2_X64)
    FRAME_ACTIVITY_BEGIN(presentStart);
#endif
    SDL_GL_SwapWindow(sdl_gl_window);
#if defined(COD2_X64)
    FRAME_ACTIVITY_END(FRAME_PRESENT, presentStart);
#endif
#if defined(COD2_X64)
    glBindFramebufferEXT(GL_READ_FRAMEBUFFER_EXT, readFramebuffer);
    glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, drawFramebuffer);
#else
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, ctx->framebuffer);
#endif
    glPopAttrib();
    glReadBuffer(readBuffer);
    glDrawBuffer(drawBuffer);
}

uint16_t MacDisplay_ReleaseContext(void **reference)
{
    MacContext *ctx = reference ? *reference : NULL;
    if (!ctx)
        return 0;
#if (defined(__APPLE__) || COD2_WINDOWS_NATIVE) && defined(COD2_X64)
    /* Windows 0x10012eb6 retires the window before releasing its device.
     * Use that visible lifetime boundary in place of AGL's odd-count flip:
     * retire our owned drawable before discarding its retained FBO image.
     * Reset retains this context, while recreation creates a fresh window. */
    SDL_Window *retiredWindow = ctx == screenContext ? ctx->drawable : NULL;
    if (retiredWindow) {
        MacWindow_SetBorderless(0);
        SDL_HideWindow(retiredWindow);
    }
#endif
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (ctx->nativeRenderer) MacMetalBackend_Stop();
#endif
#if defined(__APPLE__) && defined(COD2_X64)
    if (sdl_gl_window)
        SDL_SetWindowFullscreen(sdl_gl_window, 0);
#endif
    if (ctx->context) {
#if defined(COD2_X64)
        /* Mac 0x527e completes this context before destroying its resources. */
        if (SDL_GL_MakeCurrent(sdl_gl_window, ctx->context) == 0)
            glFinish();
#else
        SDL_GL_MakeCurrent(sdl_gl_window, ctx->context);
#endif
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__)
#if !defined(COD2_ENGINE_ONLY)
        MacMetal_Destroy(ctx->metal);
        ctx->metal = NULL;
#endif
        if (presentFence) {
            glDeleteSync(presentFence);
            presentFence = NULL;
        }
#endif
#if defined(COD2_X64)
        GammaRelease(&ctx->gamma);
        DestroyMultisampleBuffer(ctx);
#endif
        glDeleteFramebuffersEXT(1, &ctx->framebuffer);
        glDeleteRenderbuffersEXT(3, ctx->color);
        glDeleteRenderbuffersEXT(1, &ctx->depth);
        SDL_GL_DeleteContext(ctx->context);
    }
#if (defined(__APPLE__) || COD2_WINDOWS_NATIVE) && defined(COD2_X64)
    if (retiredWindow) {
        SDL_DestroyWindow(retiredWindow);
        if (sdl_gl_window == retiredWindow)
            sdl_gl_window = NULL;
    }
#endif
    if (ctx == screenContext)
        screenContext = NULL;
    free(ctx);
    *reference = NULL;
    return 0;
}

void MacDisplay_ReleaseDisplay(void)
{
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9 && COD2_CODX
    { extern void Win_D3D9_WindowGamma(int, float); Win_D3D9_WindowGamma(0, 1.0f); }
#endif
#if COD2_WINDOWS_NATIVE && COD2_X64
    { extern void Win_WindowActivity(int focused, int autoPriority); Win_WindowActivity(0, 0); }
#endif
#if defined(__APPLE__) && defined(COD2_X64)
    MacWindow_SetBorderless(0);
#endif
    MacDisplay_ReleaseContext((void **)&screenContext);
#if defined(COD2_X64)
    presentationGammaIdentity = 1;
#else
    if (gammaSaved && sdl_gl_window)
        SDL_SetWindowGammaRamp(sdl_gl_window, originalGamma[0], originalGamma[1], originalGamma[2]);
    gammaSaved = 0;
#endif
    if (sdl_gl_window)
        SDL_DestroyWindow(sdl_gl_window);
    sdl_gl_window = NULL;
    free(modes);
    modes = NULL;
    modeCount = initialized = 0;
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
}

int MacPlatform_GetRenderSize(int *width, int *height)
{
    *width = screenContext ? screenContext->width : sdl_gl_width;
    *height = screenContext ? screenContext->height : sdl_gl_height;
    return screenContext != NULL;
}
void MacPlatform_GetDrawableSize(int *width, int *height)
{
#if COD2_MAC_D3D9
    if (screenContext && screenContext->d3d9) {
        SDL_GetWindowSizeInPixels(sdl_gl_window, width, height);
        return;
    }
#endif
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (screenContext && (screenContext->metal || screenContext->nativeRenderer)) {
        /* Input maps view pixels through the same aspect-preserving rect.
         * The Metal layer's backing itself stays at the selected render size. */
        SDL_GetWindowSizeInPixels(sdl_gl_window, width, height);
        return;
    }
#endif
#if defined(__APPLE__) && defined(COD2_X64)
    if (screenContext && windowMode != MAC_WINDOWED) {
        GLint size[2];
        if (CGLGetParameter(CGLGetCurrentContext(), kCGLCPSurfaceBackingSize, size) == kCGLNoError) {
            *width = size[0]; *height = size[1];
            return;
        }
    }
#endif
#if defined(__aarch64__) && defined(__APPLE__) && defined(COD2_X64) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) { SDL_GetWindowSizeInPixels(sdl_gl_window, width, height); return; }
#endif
    SDL_GL_GetDrawableSize(sdl_gl_window, width, height);
}
uint16_t MacDisplay_GetCurrentDimensions(int *w, int *h) { MacPlatform_GetRenderSize(w, h); return 0; }
int MacDisplay_GetCurrentDepth(void) { return 32; }
int MacDisplay_GetNumModes(void) { MacDisplay_Initialize(); return modeCount; }
#if defined(COD2_X64)
const char **MacPlatform_ModeNames(void)
{
    static const char *names[MAC_MODE_LIMIT + 1];
    static char storage[MAC_MODE_LIMIT][MAC_MODE_NAME_SIZE];
    MacDisplay_Initialize();
    MacPlatform_BuildModeNames(nativeWidth, nativeHeight, modes, modeCount, storage, names);
    return names;
}
#else
const char **MacPlatform_ModeNames(void)
{
    static const char *names[128];
    static char storage[127][32];
    if (names[0])
        return names;
#if defined(__APPLE__) && defined(COD2_X64)
    const int defaults[][2] = { {640, 480}, {800, 600}, {1024, 768}, {1280, 720},
        {1920, 1080}, {2560, 1440}, {3008, 1692}, {3840, 2160}, {5120, 2880}, {6016, 3384} };
    const int defaultCount = sizeof(defaults) / sizeof(*defaults);
#else
    const int defaults[][2] = { {640, 480}, {800, 600}, {1024, 768}, {1280, 720} };
#endif
    int used = 0;
    MacDisplay_Initialize();
#if defined(__APPLE__) && defined(COD2_X64)
    for (int i = 0; i < defaultCount + modeCount && used < 127; ++i) {
        int w = i < defaultCount ? defaults[i][0] : modes[i - defaultCount].width;
        int h = i < defaultCount ? defaults[i][1] : modes[i - defaultCount].height;
#else
    for (int i = 0; i < 4 + modeCount && used < 127; ++i) {
        int w = i < 4 ? defaults[i][0] : modes[i - 4].width;
        int h = i < 4 ? defaults[i][1] : modes[i - 4].height;
#endif
        char name[32];
        snprintf(name, sizeof(name), "%dx%d", w, h);
        int duplicate = 0;
        for (int j = 0; j < used; ++j)
            duplicate |= strcmp(name, names[j]) == 0;
        if (!duplicate) {
            strcpy(storage[used], name);
            names[used] = storage[used];
            ++used;
        }
    }
    return names;
}
#endif
uint16_t MacDisplay_GetNthMode(int i, int *w, int *h, int *d, int *r)
{
    if (MacDisplay_Initialize() != 0 || i < 0 || i >= modeCount)
        return 1;
    *w = modes[i].width; *h = modes[i].height; *d = modes[i].depth; *r = modes[i].refresh;
    return 0;
}
uint16_t MacDisplay_GetCurrentMode(int *w, int *h, int *d, int *r)
{
    MacPlatform_GetRenderSize(w, h); *d = 32; *r = refreshRate;
    return 0;
}
uint16_t MacDisplay_SetMode(int w, int h, int d, int r)
{
    (void)d;
    if (w <= 0 || h <= 0)
        return 1;
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    cod2xInternalMode = 1;
#endif
    MacPlatform_ConfigureWindow(w, h, windowMode, r);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    cod2xInternalMode = 0;
#endif
    if (sdl_gl_window && SetWindowMode() != 0)
        return 1;
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (screenContext && screenContext->nativeRenderer) {
        if (screenContext->width != w || screenContext->height != h) {
            if (!MacMetalBackend_Resize(sdl_gl_window, w, h, metalEDR)) return 1;
            screenContext->width = w; screenContext->height = h;
        }
        return 0;
    }
#endif
#if defined(__APPLE__) && defined(COD2_X64)
    if (screenContext && windowMode != MAC_WINDOWED && SetSurfaceSize(w, h) != 0)
        return 1;
    if (screenContext && windowMode == MAC_WINDOWED)
        CGLDisable(CGLGetCurrentContext(), kCGLCESurfaceBackingSize);
#endif
    if (screenContext && (screenContext->width != w || screenContext->height != h)) {
        MacContext replacement = { 0 };
        replacement.width = w;
        replacement.height = h;
        if (CreateRenderBuffer(&replacement, screenContext->depthBits, screenContext->stencil) != 0) {
            glDeleteFramebuffersEXT(1, &replacement.framebuffer);
            glDeleteRenderbuffersEXT(3, replacement.color);
            glDeleteRenderbuffersEXT(1, &replacement.depth);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, screenContext->framebuffer);
#if defined(COD2_X64)
            if (screenContext->msFramebuffer)
                glBindFramebufferEXT(GL_DRAW_FRAMEBUFFER_EXT, screenContext->msFramebuffer);
#endif
            return 1;
        }
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
        MacMetal_Destroy(screenContext->metal);
        screenContext->metal = NULL;
#endif
        glDeleteFramebuffersEXT(1, &screenContext->framebuffer);
        glDeleteRenderbuffersEXT(3, screenContext->color);
        glDeleteRenderbuffersEXT(1, &screenContext->depth);
        screenContext->framebuffer = replacement.framebuffer;
        memcpy(screenContext->color, replacement.color, sizeof(screenContext->color));
        screenContext->depth = replacement.depth;
        screenContext->width = w;
        screenContext->height = h;
#if defined(COD2_X64)
        DestroyMultisampleBuffer(screenContext);
        CreateMultisampleBuffer(screenContext);
#endif
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
        CreateMetalPresentation(screenContext);
#endif
        glViewport(0, 0, w, h);
    }
    return 0;
}
int MacDisplay_SetupDisplay(int w, int h) { sdl_gl_width = w; sdl_gl_height = h; return MacDisplay_Initialize(); }
int MacDisplay_IsFullscreen(void)
{
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9
    return sdl_gl_window && windowMode == MAC_FULLSCREEN;
#else
    return screenContext && windowMode != MAC_WINDOWED;
#endif
}
#if defined(COD2_X64) && COD2_X64
void MacDisplay_WindowMoved(int x, int y)
{
    /* Both engines archive the outer window corner, as Windows WM_MOVE does. */
    const void *xpos = Dvar_FindVar("vid_xpos"), *ypos = Dvar_FindVar("vid_ypos");
    int top = 0, left = 0;
    if (!sdl_gl_window || windowMode != MAC_WINDOWED || !xpos || !ypos)
        return;
    SDL_GetWindowBordersSize(sdl_gl_window, &top, &left, NULL, NULL);
    Dvar_SetInt(xpos, x - left);
    Dvar_SetInt(ypos, y - top);
    Dvar_ClearModified(xpos);
    Dvar_ClearModified(ypos);
}
#endif
int MacDisplay_InWindowMode(void) { return windowMode == MAC_WINDOWED; }
int MacDisplay_IsWindowMode(void) { return MacDisplay_InWindowMode(); }
void *MacDisplay_GetMainWindow(void) { return sdl_gl_window; }
void *MacDisplay_GetMainPort(void) { return sdl_gl_window; }
void *MacDisplay_GetDeviceHandle(void) { return NULL; }
uint16_t MacDisplay_SwapContext(void *ctx) { if (ctx == screenContext) SDL_GL_SwapWindowDirect(); return 0; }
void MacDisplay_FadeIn(float duration) { (void)duration; }
void MacDisplay_FadeOut(float duration) { (void)duration; }
uint16_t MacDisplay_StopCapture(void) { return 0; }
const char *MacDisplay_GetGLVendor(void) {
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return "Apple";
#endif
    return (const char *)glGetString(GL_VENDOR);
}
const char *MacDisplay_GetGLRenderer(void) {
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return "Metal 4";
#endif
    return (const char *)glGetString(GL_RENDERER);
}
const char *MacDisplay_GetGLExtensions(void) {
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return "";
#endif
    return (const char *)glGetString(GL_EXTENSIONS);
}
int MacDisplay_IsGLExtensionSupported(const char *name)
{
    const char *extensions = MacDisplay_GetGLExtensions();
    if (!extensions || !name || !*name || strchr(name, ' '))
        return 0;
    size_t n = strlen(name);
    for (const char *p = extensions; (p = strstr(p, name)); p += n)
        if ((p == extensions || p[-1] == ' ') && (!p[n] || p[n] == ' '))
            return 1;
    return 0;
}
int MacDisplay_GetCardType(void) { return 0; }
void MacDisplay_GetVideoMemoryInfo(int *video, int *texture)
{
    /* Reserve 1/8 of unified memory, capped below the renderer's signed limit. */
    uint64_t budget = MacSystem_MemoryBytes() / 8;
    if (budget > 1024ULL * 1024 * 1024)
        budget = 1024ULL * 1024 * 1024;
    *video = (int)(budget >> 20);
    *texture = (int)budget;
}
int MacDisplay_GetMaxTextureUnits(void) {
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return 16;
#endif
    GLint n = 0; glGetIntegerv(GL_MAX_TEXTURE_UNITS, &n); return n;
}
int MacDisplay_GetMaxTextureImageUnits(void) {
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return 16;
#endif
    GLint n = 0; glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &n);
#if COD2_WINDOWS_NATIVE
    /* Windows drivers often report more than the sixteen units COpenGL stores. */
    if (n > 16) n = 16;
#endif
    return n;
}
uint32_t MacDisplay_GetPCPixelShaderVersion(void) { return 0xffff0200u; }
int MacDisplay_GetSupportsSeparateBlendFunc(void) { return MacDisplay_IsGLExtensionSupported("GL_EXT_blend_func_separate"); }
int MacDisplay_GetSupportsAnisotropicFiltering(void) { return MacDisplay_IsGLExtensionSupported("GL_EXT_texture_filter_anisotropic"); }
float MacDisplay_GetMaxSupportedAnisotropy(void) { GLfloat n = 1; if (MacDisplay_GetSupportsAnisotropicFiltering()) glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &n); return n; }
uint16_t MacDisplay_GetAntiAliasingMultiSampleInfo(int *buffers, int *samples, unsigned char *super, unsigned char *multi, unsigned char *alpha)
{
    *buffers = *samples = 0; *super = *multi = *alpha = 0;
#if defined(__APPLE__) && defined(COD2_X64)
    /* Mac 1.3 0x62df-0x6322: kCGLRPMaxSampleBuffers and kCGLRPMaxSamples of
     * its renderer; the first and last flags mean more than one sample. This
     * runs before any context exists, so ask CGL, not the GL context. */
    CGLRendererInfoObj info = NULL;
    GLint count = 0;
    if (CGLQueryRendererInfo(0xffffffffu, &info, &count) == kCGLNoError && info) {
        for (GLint i = 0; i < count; ++i) {
            GLint accelerated = 0, maxBuffers = 0, maxSamples = 0;
            if (CGLDescribeRenderer(info, i, kCGLRPAccelerated, &accelerated) != kCGLNoError || !accelerated ||
                CGLDescribeRenderer(info, i, kCGLRPMaxSampleBuffers, &maxBuffers) != kCGLNoError ||
                CGLDescribeRenderer(info, i, kCGLRPMaxSamples, &maxSamples) != kCGLNoError)
                continue;
            if (maxSamples > *samples) {
                *buffers = maxBuffers;
                *samples = maxSamples;
            }
        }
        CGLDestroyRendererInfo(info);
    }
    *super = *alpha = *samples > 1;
#endif
    return 0;
}
uint16_t MacDisplay_SetGammaRamp(const unsigned short *ramp)
{
#if defined(COD2_X64)
    if (!ramp)
        return 1;
    memcpy(presentationGammaRamp, ramp, sizeof(presentationGammaRamp));
    presentationGammaIdentity = 1;
    for (int channel = 0; channel < 3; ++channel)
        for (int i = 0; i < 256; ++i)
            if (ramp[channel * 256 + i] != i * 257)
                presentationGammaIdentity = 0;
    ++presentationGammaRevision;
    return 0;
#else
    if (!sdl_gl_window || windowMode == MAC_WINDOWED)
        return 0;
    if (!gammaSaved)
        gammaSaved = SDL_GetWindowGammaRamp(sdl_gl_window, originalGamma[0], originalGamma[1], originalGamma[2]) == 0;
    return (uint16_t)(SDL_SetWindowGammaRamp(sdl_gl_window, ramp, ramp + 256, ramp + 512) != 0);
#endif
}

/* AGL entry points used by the reconstructed renderer, backed by SDL contexts. */
void *aglChoosePixelFormat(void *devices, int count, const int *attributes) { (void)devices; (void)count; (void)attributes; return malloc(1); }
void aglDestroyPixelFormat(void *pixelFormat) { free(pixelFormat); }
void *aglCreateContext(void *pixelFormat, void *share)
{
    (void)pixelFormat;
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) return NULL;
#endif
    if (share && SDL_GL_MakeCurrent(sdl_gl_window, share) != 0)
        return NULL;
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, share != NULL);
    void *ctx = SDL_GL_CreateContext(sdl_gl_window);
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
    return ctx;
}
int aglDestroyContext(void *ctx)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) { return 0; }
#endif
    if (ctx) SDL_GL_DeleteContext(ctx); return 1;
}
int aglSetCurrentContext(void *ctx)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) { return 0; }
#endif
    return SDL_GL_MakeCurrent(sdl_gl_window, ctx) == 0;
}
int aglSetDrawable(void *ctx, void *drawable)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) { return 0; }
#endif
    return SDL_GL_MakeCurrent(drawable ? drawable : sdl_gl_window, ctx) == 0;
}
void *aglGetDrawable(void *ctx) { (void)ctx; return sdl_gl_window; }
int aglUpdateContext(void *ctx) { return aglSetCurrentContext(ctx); }
void aglSwapBuffers(void *ctx)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) { SDL_GL_SwapWindowDirect(); return; }
#endif
    if (screenContext && ctx == screenContext->context) SDL_GL_SwapWindowDirect(); else if (sdl_gl_window) SDL_GL_SwapWindow(sdl_gl_window);
}
int aglSetFullScreen(void *ctx, int w, int h, int rate, int device) { (void)ctx; (void)device; MacPlatform_ConfigureWindow(w, h, MAC_FULLSCREEN, rate); return SetWindowMode() == 0; }
int aglSetInteger(void *ctx, unsigned int name, const int *values)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) { return 0; }
#endif
    if (!values || name != 222 || !aglSetCurrentContext(ctx)) return 0; return SDL_GL_SetSwapInterval(*values) == 0;
}
int aglGetInteger(void *ctx, unsigned int name, int *values)
{
#if defined(__APPLE__) && defined(COD2_X64) && defined(__aarch64__) && !defined(COD2_ENGINE_ONLY)
    if (MacShim_Metal()) { return 0; }
#endif
    if (!values || name != 222 || !aglSetCurrentContext(ctx)) return 0; *values = SDL_GL_GetSwapInterval(); return 1;
}
int aglGetError(void) { return *SDL_GetError() ? 1 : 0; }
const char *aglErrorString(int error) { return error ? SDL_GetError() : "no error"; }
void glVertexArrayParameteriAPPLE(GLenum name, GLint value) { (void)name; (void)value; }

#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
/* The game's link handler (cod2x_native_macos.m) takes this one's place; a
 * program built without it has no handler to restore. */
__attribute__((weak)) void Cod2xNativeURL_Install(void)
{
}
#endif
