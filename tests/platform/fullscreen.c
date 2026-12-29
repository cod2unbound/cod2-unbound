#include "macos_display.h"
#include <SDL2/SDL.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <OpenGL/glext.h>
#include <CoreGraphics/CoreGraphics.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

extern SDL_Window *sdl_gl_window;
extern void PostDisplayWake(void);
extern void MacDisplay_PumpVisibility(void);

static void CheckDisplay(CGDisplayModeRef actual, CGDisplayModeRef expected)
{
    printf("display=%zux%zu pixels=%zux%zu; expected=%zux%zu pixels=%zux%zu\n",
           CGDisplayModeGetWidth(actual), CGDisplayModeGetHeight(actual),
           CGDisplayModeGetPixelWidth(actual), CGDisplayModeGetPixelHeight(actual),
           CGDisplayModeGetWidth(expected), CGDisplayModeGetHeight(expected),
           CGDisplayModeGetPixelWidth(expected), CGDisplayModeGetPixelHeight(expected));
    assert(CGDisplayModeGetWidth(actual) == CGDisplayModeGetWidth(expected));
    assert(CGDisplayModeGetHeight(actual) == CGDisplayModeGetHeight(expected));
    assert(CGDisplayModeGetPixelWidth(actual) == CGDisplayModeGetPixelWidth(expected));
    assert(CGDisplayModeGetPixelHeight(actual) == CGDisplayModeGetPixelHeight(expected));
    assert(fabs(CGDisplayModeGetRefreshRate(actual) - CGDisplayModeGetRefreshRate(expected)) < 0.1);
}

static void CheckBacking(int width, int height)
{
    int w, h;
    MacPlatform_GetDrawableSize(&w, &h);
    printf("drawable=%dx%d expected=%dx%d\n", w, h, width, height);
    assert(w == width && h == height);
    GLint size[2];
    assert(CGLGetParameter(CGLGetCurrentContext(), kCGLCPSurfaceBackingSize, size) == kCGLNoError);
    assert(size[0] == width && size[1] == height);
    GLint enabled;
    assert(CGLIsEnabled(CGLGetCurrentContext(), kCGLCESurfaceBackingSize, &enabled) == kCGLNoError);
    assert(enabled);
    /* Prove the default buffer really spans the selected size, not just a
     * cached size query: read the last pixel after a full-surface clear. */
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    glDrawBuffer(GL_BACK); glReadBuffer(GL_BACK);
    glClearColor(0.25f, 0.5f, 0.75f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char pixel[4] = {0};
    glReadPixels(width - 1, height - 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    assert(pixel[0] >= 63 && pixel[0] <= 65 && pixel[1] >= 127 && pixel[1] <= 129);
    assert(glGetError() == GL_NO_ERROR);
}

int main(int argc, char **argv)
{
    const char **names = MacPlatform_ModeNames();
    int previousW = 0, previousH = 0;
    assert(names[0]);
    for (int i = 0; names[i]; ++i) {
        int w, h;
        assert(sscanf(names[i], "%dx%d", &w, &h) == 2);
        assert(w > previousW || (w == previousW && h > previousH));
        previousW = w;
        previousH = h;
    }
    if (argc > 1 && !strcmp(argv[1], "--modes"))
        return 0;
    CGDisplayModeRef original = CGDisplayCopyDisplayMode(CGMainDisplayID());
    int mode = argc > 1 && !strcmp(argv[1], "--exclusive") ? MAC_FULLSCREEN : MAC_BORDERLESS;
    MacPlatform_ConfigureWindow(1920, 1080, mode, 60);
    void *context = MacDisplay_CreateScreenContext(24, 1, 0, 0, 0, NULL);
    assert(context);
    SDL_Delay(1000); SDL_PumpEvents();
    CheckBacking(1920, 1080);
    printf("fullscreen flags=0x%x\n", SDL_GetWindowFlags(sdl_gl_window));
    assert(SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_FULLSCREEN);
    if (mode == MAC_FULLSCREEN) {
        /* A sleeping display can lose exclusive mode without a focus pair. */
        if ((SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN) {
            CGDisplayModeRef exclusive = CGDisplayCopyDisplayMode(CGMainDisplayID());
            assert(SDL_SetWindowFullscreen(sdl_gl_window, SDL_WINDOW_FULLSCREEN_DESKTOP) == 0);
            SDL_Delay(300); SDL_PumpEvents();
            assert((SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP);
            PostDisplayWake();
            for (int i = 0; i < 50; ++i) {
                SDL_Delay(20); SDL_PumpEvents();
                MacDisplay_PumpVisibility();
                if ((SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN)
                    break;
            }
            assert((SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN);
            CGDisplayModeRef awake = CGDisplayCopyDisplayMode(CGMainDisplayID());
            CheckDisplay(awake, exclusive);
            CGDisplayModeRelease(awake);
            CGDisplayModeRelease(exclusive);
            puts("exclusive display mode restored after simulated wake");
        } else {
            puts("SKIP wake: no exclusive display mode");
        }
        SDL_MinimizeWindow(sdl_gl_window);
        SDL_Delay(1000); SDL_PumpEvents();
        CGDisplayModeRef minimized = CGDisplayCopyDisplayMode(CGMainDisplayID());
        printf("minimized display=%zux%zu pixels=%zux%zu\n", CGDisplayModeGetWidth(minimized),
               CGDisplayModeGetHeight(minimized), CGDisplayModeGetPixelWidth(minimized), CGDisplayModeGetPixelHeight(minimized));
        CheckDisplay(minimized, original);
        CGDisplayModeRelease(minimized);
        SDL_RestoreWindow(sdl_gl_window); SDL_RaiseWindow(sdl_gl_window);
        SDL_Delay(1000); SDL_PumpEvents();
        CheckBacking(1920, 1080);
    }
    assert(MacDisplay_SetMode(2560, 1440, 32, 60) == 0);
    SDL_Delay(1000); SDL_PumpEvents();
    CheckBacking(2560, 1440);
    assert(SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_FULLSCREEN);
    MacPlatform_ConfigureWindow(800, 600, MAC_WINDOWED, 60);
    assert(MacDisplay_SetMode(800, 600, 32, 60) == 0);
    GLint enabled = 1;
    CGLIsEnabled(CGLGetCurrentContext(), kCGLCESurfaceBackingSize, &enabled);
    assert(!enabled);
    MacDisplay_ReleaseContext(&context);
    assert(!(SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_FULLSCREEN));
    MacDisplay_ReleaseDisplay();
    CGDisplayModeRef restored = CGDisplayCopyDisplayMode(CGMainDisplayID());
    CheckDisplay(restored, original);
    CGDisplayModeRelease(restored); CGDisplayModeRelease(original);
    puts("fixed fullscreen backing and display release: passed");
    return 0;
}
