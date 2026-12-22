/* Stands in for the game: its real link handler in a process without a window. Lines on stdin say what the
 * game does next: "run" starts its frames, "quit" shuts it down as the engine does, "die" ends it at once. */
#import <AppKit/AppKit.h>
#include "platform/cod2x_native.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int Cbuf_TryAddText(const char *text)
{
    printf("command %s", text);
    fflush(stdout);
    return 1;
}
void Dvar_SetStringByName(const char *name, const char *value) {}

int main(void)
{
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        Cod2xNativeURL_Install();
        [NSApp finishLaunching];
        fcntl(STDIN_FILENO, F_SETFL, fcntl(STDIN_FILENO, F_GETFL) | O_NONBLOCK);
        puts("ready");
        fflush(stdout);
        int running = 0;
        /* Never outlives a test that failed. */
        for (int step = 0; step < 3000; ++step) {
            @autoreleasepool {
                NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
                    inMode:NSDefaultRunLoopMode dequeue:YES];
                if (event) [NSApp sendEvent:event];
                char line[64];
                ssize_t length = read(STDIN_FILENO, line, sizeof(line) - 1);
                if (length > 0) {
                    line[length] = 0;
                    if (strstr(line, "run")) running = 1;
                    if (strstr(line, "die")) _exit(0);
                    if (strstr(line, "quit")) { Cod2xNativeURL_Shutdown(); return 0; }
                }
                if (running) Cod2xNativeURL_Frame();
            }
        }
    }
    return 1;
}
