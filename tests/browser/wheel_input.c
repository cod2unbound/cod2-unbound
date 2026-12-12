/* Feed SDL2 wheel records to the browser's production event pump. */
#include <SDL2/SDL.h>
#include <assert.h>

static SDL_Event pending;
static int pollWheel(SDL_Event *event)
{
    if (!pending.type)
        return 0;
    *event = pending;
    pending.type = 0;
    return 1;
}

#define SDL_PollEvent pollWheel
#define SDL_IsTextInputActive() SDL_TRUE
#include "unix/linux_input.c"

static int expectedKey, edges;

void Sys_QueEvent(int time, sysEventType_t type, int key, int down, int length, void *data)
{
    assert(type == SE_KEY && key == expectedKey);
    assert(edges < 2 && down == (edges == 0));
    ++edges;
}

void Key_ClearStates(void) {}
void CCallOfDutyEngine_DoTextInput(const CCallOfDutyEngine *engine, UInt16 c) { abort(); }
void CL_MouseEventAbsolute(int x, int y, int dx, int dy) { abort(); }

static void checkWheel(float x, float y, int ticks, int expected)
{
    pending.wheel = (SDL_MouseWheelEvent){
        .type = SDL_MOUSEWHEEL, .preciseX = x, .preciseY = y, .x = (int)x, .y = ticks
    };
    edges = 0;
    expectedKey = expected;
    int count = SDL_PumpInputEvents();
    assert(count == (expected != 0));
    assert(edges == count * 2);
}

int main(void)
{
    enum { WHEEL_DOWN = 0xcd, WHEEL_UP = 0xce };
    checkWheel(0, 0, 0, 0);
    checkWheel(3, 0, 0, 0);
    /* SDL accumulates the first three fractions before emitting an integer tick. */
    for (int i = 0; i < 4; ++i)
        checkWheel(0, .25f, i == 3, WHEEL_UP);
    checkWheel(1, -.25f, 0, WHEEL_DOWN);
    checkWheel(0, -2.5f, -2, WHEEL_DOWN);
    checkWheel(0, 6, 6, WHEEL_UP);
    checkWheel(0, 0, 1, WHEEL_UP);
    checkWheel(0, 0, -1, WHEEL_DOWN);
    puts("PASS wheel direction, fractional and multi-tick events, horizontal and zero motion");
}
