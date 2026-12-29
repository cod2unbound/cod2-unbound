#import <AppKit/AppKit.h>

/* Exercise the game's workspace observer without putting a real display to sleep. */
void PostDisplayWake(void)
{
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceScreensDidWakeNotification
                                                                object:nil];
}
