#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/cod2x_native_setup.h"

int Cod2xNativeApp_Arguments(char *buffer, int capacity)
{
    return Cod2xSetupAppArguments(NSBundle.mainBundle,
        [NSBundle.mainBundle objectForInfoDictionaryKey:@"CoD2LaunchArguments"], buffer, capacity);
}

int main(void)
{
    @autoreleasepool {
        char arguments[4096];
        if (Cod2xNativeApp_Arguments(arguments, sizeof(arguments)) < 0) return 1;
        if (!strstr(arguments, "CoD2 Unbound") || !strstr(arguments, "+set fs_basepath")) return 2;
        /* Setup ends with the original shaders named or approximate ones chosen, never neither (issue 828). */
        const char *cache = getenv("COD2_MAC_SHADER_CACHE"), *approximate = getenv("COD2_MAC_APPROXIMATE_SHADERS");
        if (!(cache && *cache) && !(approximate && !strcmp(approximate, "1"))) return 3;
        puts("CoD2 Unbound first-run paths prepared");
        return 0;
    }
}
