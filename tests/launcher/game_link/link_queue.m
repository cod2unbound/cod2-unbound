/* Links that arrive before the game can take them wait in order, survive a full command buffer, and are
 * each handed over once. */
#import <Foundation/Foundation.h>
#include "platform/cod2x_native.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int blocked, count;
static char commands[3][512];

int Cbuf_TryAddText(const char *text)
{
    if (blocked) return 0;
    assert(count < 3);
    snprintf(commands[count++], sizeof(commands[0]), "%s", text);
    return 1;
}
void Dvar_SetStringByName(const char *name, const char *value) {}

int main(void)
{
    @autoreleasepool {
        assert(Cod2xNativeURL_Queue("cod2x://connect 127.0.0.1:29851"));
        assert(!Cod2xNativeURL_Queue("cod2x://quit"));
        assert(Cod2xNativeURL_Queue("cod2x://connect 127.0.0.1:29852"));
        assert(count == 0);
        blocked = 1;
        Cod2xNativeURL_Frame();
        assert(count == 0);
        blocked = 0;
        for (int frame = 0; frame < 4; ++frame) Cod2xNativeURL_Frame();
        assert(count == 2);
        assert(!strcmp(commands[0], "connect 127.0.0.1:29851\n"));
        assert(!strcmp(commands[1], "connect 127.0.0.1:29852\n"));
        puts("PASS: links wait in arrival order, retry while the command buffer is full, and are used once each");
    }
    return 0;
}
