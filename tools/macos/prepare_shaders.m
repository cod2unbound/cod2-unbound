/* The released app's own shader setup, for test tools (tools/macos/game_window.py).
 *
 *     prepare-shaders --verify CACHE
 *     prepare-shaders --setup GAME|- CACHE [MAC_EXECUTABLE...]
 *
 * --setup runs Cod2xShadersSetup, the code the app runs on first start: it
 * builds the original shaders from the game's HLSL with cod2-shadergen
 * (COD2_SHADERGEN names it), or takes them from a Mac 1.3 executable, and
 * verifies every file against the manifest. Exit 0 when CACHE verifies. */
#import "platform/cod2x_native_shaders.h"
#include <string.h>

int main(int argc, const char **argv)
{
    @autoreleasepool {
        if (argc == 3 && !strcmp(argv[1], "--verify"))
            return Cod2xShadersVerify([NSString stringWithUTF8String:argv[2]]) ? 0 : 1;
        if (argc < 4 || strcmp(argv[1], "--setup")) {
            fputs("usage: prepare-shaders --verify CACHE | --setup GAME|- CACHE [MAC_EXECUTABLE...]\n", stderr);
            return 2;
        }
        NSString *data = strcmp(argv[2], "-") ? [NSString stringWithUTF8String:argv[2]] : nil;
        NSMutableArray<NSString *> *binaries = [NSMutableArray array];
        for (int i = 4; i < argc; ++i) [binaries addObject:[NSString stringWithUTF8String:argv[i]]];
        return Cod2xShadersSetup(data, binaries, [NSString stringWithUTF8String:argv[3]]) ? 0 : 1;
    }
}
