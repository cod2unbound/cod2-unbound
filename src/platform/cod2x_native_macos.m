#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
#import <AppKit/AppKit.h>
#include "cod2x_native.h"
#include "PC/qcommon/cod2x_url.h"
#include <string.h>
#include <stdio.h>
#if !defined(COD2_ENGINE_ONLY)
#include "cod2x_native_setup.h"
#include "macos_shader_choice.h"
#include <libproc.h>
#include <stdlib.h>
#include <unistd.h>

static void Cod2xNativeApp_UseGameApplication(void)
{
    /* Only the game links its window bridge. The setup code can also run on
     * its own and create an ordinary NSApplication. */
    [NSClassFromString(@"MacGameApplication") sharedApplication];
}
#endif

extern int Cbuf_TryAddText(const char *text);
extern void Dvar_SetStringByName(const char *name, const char *value);
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
/* Apple events and the engine's frame loop both run on the main thread. */
@interface Cod2xPendingLink : NSObject
@property NSData *commands;
/* The launcher's event, held open until the link has been used; NULL when nothing waits for an answer. */
@property NSAppleEventManagerSuspensionID event;
@end
@implementation Cod2xPendingLink
@end

static NSMutableArray<Cod2xPendingLink *> *pendingLinks;
/* Submitted in the frame that is running; answered once that frame has run its connect. */
static Cod2xPendingLink *submittedLink;

static void Cod2xNativeURL_Refuse(NSAppleEventDescriptor *reply)
{
    [reply setParamDescriptor:[NSAppleEventDescriptor descriptorWithInt32:errAEEventFailed] forKeyword:keyErrorNumber];
}

static void Cod2xNativeURL_Answer(Cod2xPendingLink *link, BOOL used)
{
    if (!link.event) return;
    NSAppleEventManager *manager = NSAppleEventManager.sharedAppleEventManager;
    if (!used) Cod2xNativeURL_Refuse([manager replyAppleEventForSuspensionID:link.event]);
    [manager resumeWithSuspensionID:link.event];
    link.event = NULL;
}

@interface Cod2xURLHandler : NSObject
- (void)openURL:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply;
@end
@implementation Cod2xURLHandler
- (void)openURL:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply
{
    NSString *url = [event paramDescriptorForKeyword:keyDirectObject].stringValue;
    const char *text = url.UTF8String;
    if (!text || strlen(text) != [url lengthOfBytesUsingEncoding:NSUTF8StringEncoding] ||
        !Cod2xNativeURL_Queue(text)) {
        fprintf(stderr, "CoD2 Unbound: rejected launch link; only connect and password are accepted.\n");
        Cod2xNativeURL_Refuse(reply);
        return;
    }
    /* The reply goes out when the link is used, which can be long after an early box is answered. */
    pendingLinks.lastObject.event = [NSAppleEventManager.sharedAppleEventManager suspendCurrentAppleEvent];
}
@end

static Cod2xURLHandler *urlHandler;
#endif

static int Cod2xNativeApp_BundleArguments(char *buffer, int capacity)
{
    id arguments = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CoD2LaunchArguments"];
    if (![arguments isKindOfClass:NSString.class])
        return 0;
#if !defined(COD2_ENGINE_ONLY)
    if ([[NSBundle.mainBundle objectForInfoDictionaryKey:@"CoD2AutomaticShaderSetup"] boolValue]) {
        Cod2xNativeApp_UseGameApplication();
        return Cod2xSetupAppArguments(NSBundle.mainBundle, arguments, buffer, capacity);
    }
#endif
    int length = snprintf(buffer, capacity, "%s", [arguments UTF8String]);
    return length >= 0 && length < capacity ? length : -1;
}
#if !defined(COD2_ENGINE_ONLY) && !COD2_MAC_D3D9
static NSString *Cod2xNativeApp_PackagedLauncher(void)
{
    NSString *game = NSBundle.mainBundle.bundlePath.stringByResolvingSymlinksInPath;
    NSString *helpers = game.stringByDeletingLastPathComponent;
    NSString *contents = helpers.stringByDeletingLastPathComponent;
    if (![game.lastPathComponent isEqualToString:@"CoD2 Game.app"] ||
        ![helpers.lastPathComponent isEqualToString:@"Helpers"] ||
        ![contents.lastPathComponent isEqualToString:@"Contents"] ||
        ![contents.stringByDeletingLastPathComponent.pathExtension isEqualToString:@"app"])
        return nil;
    return [contents stringByAppendingPathComponent:@"MacOS/CoD2Launcher"];
}

/* The launcher names a shader cache for every start except in approximate mode. */
static BOOL Cod2xNativeApp_StartedByLauncher(void)
{
    NSString *launcher = Cod2xNativeApp_PackagedLauncher();
    if (!launcher)
        return NO;
    char parent[PROC_PIDPATHINFO_MAXSIZE];
    pid_t parentID = getppid();
    if (parentID <= 1 || proc_pidpath(parentID, parent, sizeof(parent)) <= 0)
        return NO;
    return [[NSString stringWithUTF8String:parent].stringByResolvingSymlinksInPath
        isEqualToString:launcher.stringByResolvingSymlinksInPath];
}

/* "+set dedicated 1" (or 2) on the command line: a server with no window, which draws nothing. */
static BOOL Cod2xNativeApp_Dedicated(void)
{
    NSArray<NSString *> *arguments = NSProcessInfo.processInfo.arguments;
    NSCharacterSet *quotes = [NSCharacterSet characterSetWithCharactersInString:@"\""];
    for (NSUInteger i = 1; i + 2 < arguments.count; ++i)
        if ([arguments[i] caseInsensitiveCompare:@"+set"] == NSOrderedSame &&
            [arguments[i + 1] caseInsensitiveCompare:@"dedicated"] == NSOrderedSame &&
            [[arguments[i + 2] stringByTrimmingCharactersInSet:quotes] intValue] != 0)
            return YES;
    return NO;
}
#endif

int Cod2xNativeApp_Arguments(char *buffer, int capacity)
{
    /* Install before any Cocoa run loop, even when the bundle has no arguments. */
    Cod2xNativeURL_Install();
    int length = Cod2xNativeApp_BundleArguments(buffer, capacity);
#if !defined(COD2_ENGINE_ONLY) && !COD2_MAC_D3D9
    /* After the app's setup, which names the cache or records the player's choice.
     * The Metal engines compile the game's own HLSL and have no approximate shaders. */
    if (length >= 0 && !Cod2xNativeApp_Dedicated() && !MacShaderChoice_Allowed(Cod2xNativeApp_StartedByLauncher())) {
        fputs(MAC_SHADER_REFUSAL, stderr);
        fflush(stderr);
        NSString *launcher = Cod2xNativeApp_PackagedLauncher();
        if (!Cod2xNoninteractive() && !isatty(STDERR_FILENO) && launcher &&
            [NSFileManager.defaultManager isExecutableFileAtPath:launcher]) {
            Cod2xNativeApp_UseGameApplication();
            Cod2xSetupAlert(@"Open CoD2 Unbound to play",
                @"This is the game program that CoD2 Unbound starts. It cannot start by itself.");
        }
        exit(MAC_SHADER_REFUSED_STATUS);
    }
#endif
    return length;
}

int Cod2xNativeURL_Queue(const char *url)
{
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
    Cod2xURL parsed;
    char commands[512];
#if !defined(COD2_ENGINE_ONLY)
#if defined(COD2_CODX) && COD2_CODX
    int valid = Cod2x_ParseURL(url, &parsed);
#else
    int valid = Cod2x_ParseLauncherURL(url, &parsed);
#endif
#else
    int valid = Cod2x_ParseURL(url, &parsed);
#endif
    if (!valid || !Cod2x_URLCommands(&parsed, commands, sizeof(commands)))
        return 0;
    @autoreleasepool {
        if (!pendingLinks) pendingLinks = [[NSMutableArray alloc] init];
        Cod2xPendingLink *link = [[Cod2xPendingLink alloc] init];
        link.commands = [NSData dataWithBytes:commands length:strlen(commands) + 1];
        [pendingLinks addObject:link];
    }
    return 1;
#else
    (void)url;
    return 0;
#endif
}

void Cod2xNativeURL_Install(void)
{
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
    if (!urlHandler) urlHandler = [[Cod2xURLHandler alloc] init];
    [NSAppleEventManager.sharedAppleEventManager setEventHandler:urlHandler andSelector:@selector(openURL:reply:)
        forEventClass:kInternetEventClass andEventID:kAEGetURL];
#endif
}

void Cod2xNativeURL_SetupPaths(void)
{
    if ([[NSBundle.mainBundle objectForInfoDictionaryKey:@"CoD2AutomaticShaderSetup"] boolValue])
        return; /* Prepared before Com_Init; explicit command-line paths win. */
    id path = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CoD2GameDirectory"];
    if ([path isKindOfClass:NSString.class] && [path length])
        Dvar_SetStringByName("fs_basepath", [path UTF8String]);
}

void Cod2xNativeURL_Shutdown(void)
{
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
    [NSAppleEventManager.sharedAppleEventManager removeEventHandlerForEventClass:kInternetEventClass andEventID:kAEGetURL];
    urlHandler = nil;
    Cod2xNativeURL_Answer(submittedLink, YES);
    submittedLink = nil;
    for (Cod2xPendingLink *link in pendingLinks) Cod2xNativeURL_Answer(link, NO);
    pendingLinks = nil;
#endif
}

void Cod2xNativeURL_Frame(void)
{
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
    if (submittedLink) {
        Cod2xNativeURL_Answer(submittedLink, YES);
        submittedLink = nil;
    }
    Cod2xPendingLink *link = pendingLinks.firstObject;
    if (link && Cbuf_TryAddText(link.commands.bytes)) {
        submittedLink = link;
        [pendingLinks removeObjectAtIndex:0];
    }
#endif
}
#endif
