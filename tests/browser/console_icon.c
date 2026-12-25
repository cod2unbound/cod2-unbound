/* A message line carries the command in the high byte and its value in the
 * low byte. The material index must end the icon without eating the next name. */
#include "PC/gfx_d3d/r_font.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int ColorIndex(int c) { return c - '0'; }
const char *CL_GetHudMsgIconMaterialName(int index)
{
    assert(index == 3);
    return "testicon";
}
MaterialHandle Material_RegisterHandle(const char *name, int lightmapIndex, int imageTrack)
{
    assert(strcmp(name, "testicon") == 0 && lightmapIndex == 0 && imageTrack == 7);
    return NULL;
}

static void checkIcon(int flip)
{
    const short cells[] = {0x741, 0x720, 0x0dff, 0x0e00, 0x0f00,
                           flip ? 0x1340 : 0x1040, 0x1120, 0x1203, 0x720, 0x742};
    int left = sizeof(cells) / sizeof(cells[0]);
    float color[4] = {0}, width, height;
    char text[1024];
    Bool found, flipped;
    MaterialHandle material;
    const short *next = R_GetConsoleString(cells, &left, text, color, &found);
    assert(found && next == cells + 2 && !strcmp(text, "A "));
    next = R_GetConsoleIcon(next, &left, &width, &height, &material, color, &flipped);
    assert(next == cells + 8 && left == 2);
    assert(width == 2 && height == 1 && flipped == flip);
    assert(color[0] == 1 && color[1] == 0 && color[2] == 0);
    next = R_GetConsoleString(next, &left, text, color, &found);
    assert(!next && !found && !strcmp(text, " B") && left == 0);
}

int main(void)
{
    checkIcon(0);
    checkIcon(1);
    puts("PASS console icon and following name");
}
