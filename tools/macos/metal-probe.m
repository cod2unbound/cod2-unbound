/* Read the game's back buffer and its actual Metal layer, not the desktop
 * mode or the resolution requested on the command line. */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#include <SDL.h>
#include <SDL_syswm.h>

@protocol MetalGameView
@property(nonatomic, readonly) CAMetalLayer *metalLayer;
@property(nonatomic, readonly) int renderWidth;
@property(nonatomic, readonly) int renderHeight;
@end

void MacProbe_MetalGeometry(void)
{
    static int width, height, drawableWidth, drawableHeight, logicalWidth, logicalHeight;
    static Uint32 flags;
    static CGDirectDisplayID display;
    static int found;
    if (![NSThread isMainThread])
        return;
    SDL_Window *window = SDL_GetKeyboardFocus();
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (window && SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_COCOA) {
        for (NSView *child in info.info.cocoa.window.contentView.subviews) {
            if (![child isKindOfClass:NSClassFromString(@"Cod2D3D9View")])
                continue;
            id<MetalGameView> view = (id<MetalGameView>)child;
            CGSize drawable = view.metalLayer.drawableSize;
            int w = view.renderWidth, h = view.renderHeight;
            int dw = (int)drawable.width, dh = (int)drawable.height, lw, lh;
            Uint32 current = SDL_GetWindowFlags(window);
            NSScreen *screen = info.info.cocoa.window.screen;
            CGDirectDisplayID monitor = [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
            SDL_GetWindowSize(window, &lw, &lh);
            if (!found || width != w || height != h || dw != drawableWidth || dh != drawableHeight ||
                lw != logicalWidth || lh != logicalHeight || current != flags || monitor != display) {
                fprintf(stderr, "[frame-probe%s] viewport=%dx%d window=%dx%d drawable=%dx%d windowFlags=0x%x renderer=Metal\n",
                        width ? "-change" : "", w, h, lw, lh, dw, dh, current);
                CGDisplayModeRef mode = CGDisplayCopyDisplayMode(monitor);
                if (mode) {
                    fprintf(stderr, "[frame-probe-display] display=%zux%zu pixels=%zux%zu refresh=%.2f\n",
                            CGDisplayModeGetWidth(mode), CGDisplayModeGetHeight(mode),
                            CGDisplayModeGetPixelWidth(mode), CGDisplayModeGetPixelHeight(mode),
                            CGDisplayModeGetRefreshRate(mode));
                    CGDisplayModeRelease(mode);
                }
                display = monitor;
                width = w;
                height = h;
                logicalWidth = lw;
                logicalHeight = lh;
                drawableWidth = dw;
                drawableHeight = dh;
                flags = current;
                found = 1;
            }
            return;
        }
    }
    if (found) {
        fprintf(stderr, "[frame-probe-change] Metal window lost focus or changed\n");
        found = 0;
    }
}
