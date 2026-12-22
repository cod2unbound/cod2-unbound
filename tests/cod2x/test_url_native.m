#import <AppKit/AppKit.h>
#include "platform/cod2x_native.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char queued[512];
static int queueCount, commandsFull;
static char gamePath[1024];
void Dvar_SetStringByName(const char *name, const char *value)
{
    assert(!strcmp(name, "fs_basepath") && strlen(value) < sizeof(gamePath));
    strcpy(gamePath, value);
}
int Cbuf_TryAddText(const char *text)
{
    if (commandsFull)
        return 0;
    assert(strlen(text) < sizeof(queued));
    strcpy(queued, text);
    ++queueCount;
    return 1;
}
@interface NSObject (Cod2xURLProbe)
- (void)openURL:(NSAppleEventDescriptor *)event reply:(NSAppleEventDescriptor *)reply;
@end

int main(void)
{
    @autoreleasepool {
        Cod2xNativeURL_SetupPaths();
        const char *expectedGame = getenv("WS10_EXPECT_GAME");
        if (expectedGame) {
            char arguments[4096];
            assert(Cod2xNativeApp_Arguments(arguments, sizeof(arguments)) > 0);
            assert(strstr(arguments, expectedGame));
            assert(strstr(arguments, "CoD2 Unbound"));
            assert(strstr(arguments, "+set in_rawmouse 1"));
            assert(!strstr(arguments, "com_maxfps")); /* The player's cap is never overridden at launch. */
            assert(!gamePath[0]); /* Explicit prepared launch paths win. */
        }
        Cod2xNativeURL_Install();
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
#if defined(COD2_CODX) && COD2_CODX
        assert(Cod2xNativeURL_Queue("cod2x://%2Bconnect%20localhost/"));
#else
        assert(!Cod2xNativeURL_Queue("cod2x://%2Bconnect%20localhost/"));
        assert(Cod2xNativeURL_Queue("cod2x://connect/localhost"));
#endif
        commandsFull = 1; /* A link waits until the engine takes its commands. */
        Cod2xNativeURL_Frame();
        assert(queueCount == 0);
        commandsFull = 0;
        Cod2xNativeURL_Frame();
        assert(queueCount == 1 && !strcmp(queued, "connect localhost\n"));
        Cod2xNativeURL_Frame();
        assert(queueCount == 1);
        NSObject *handler = [[NSClassFromString(@"Cod2xURLHandler") alloc] init];
        NSAppleEventDescriptor *event = [NSAppleEventDescriptor appleEventWithEventClass:kInternetEventClass
            eventID:kAEGetURL targetDescriptor:nil returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID];
        [event setParamDescriptor:[NSAppleEventDescriptor descriptorWithString:@"cod2x://connect%20localhost%3A28960%20password%20%22two%20words%22"]
            forKeyword:keyDirectObject];
        [handler openURL:event reply:nil];
        assert(queueCount == 1);
        Cod2xNativeURL_Frame();
        assert(queueCount == 2 && !strcmp(queued, "password \"two words\"\nconnect localhost:28960\n"));
#else
        assert(!Cod2xNativeURL_Queue("cod2x://%2Bconnect%20localhost/"));
        Cod2xNativeURL_Frame();
        assert(queueCount == 0);
        assert(NSClassFromString(@"Cod2xURLHandler") == nil);
#endif
        Cod2xNativeURL_Shutdown();
        puts("cod2x native AppleEvent decoding and command queue passed");
    }
    return 0;
}
