#include "macos_input_policy.h"
#include <assert.h>
#include <stdio.h>

static void test_quick_message_menu(void)
{
    int quickMessage = MacInput_CatchersForMouse(8, 1);
    int ordinaryMenu = MacInput_CatchersForMouse(8, 0);
    int quickMessageWithConsole = MacInput_CatchersForMouse(8 | 1, 1);

    for (int codx = 0; codx < 2; ++codx) {
        assert(MacInput_CaptureMouse(0, 1, quickMessage, codx));
        assert(MacInput_CaptureMouse(1, 1, quickMessage, codx));
        assert(MacInput_CaptureMouse(0, 1, ordinaryMenu, codx) == !codx);
        assert(!MacInput_CaptureMouse(0, 1, quickMessageWithConsole, codx));
    }
    assert(!MacInput_CaptureMouse(0, 0, quickMessage, 1));
    assert(MacInput_UseRaw(1, quickMessage, 1, 1, 1, 1));
    assert(!MacInput_UseRaw(1, quickMessage, 0, 1, 1, 1));
    assert(!MacInput_UseRaw(1, ordinaryMenu, 1, 1, 1, 1));
    assert(!MacInput_UseRaw(1, quickMessageWithConsole, 1, 1, 1, 1));
}

int main(void)
{
    test_quick_message_menu();
    assert(!MacInput_UseRaw(0, 2, 1, 1, 1, 1));
    assert(MacInput_UseRaw(1, 0, 1, 1, 1, 1));
    assert(MacInput_UseRaw(1, 16, 1, 1, 1, 1));
    assert(!MacInput_UseRaw(1, 17, 1, 1, 1, 1));
    for (int codx = 0; codx < 2; ++codx) {
        assert(MacInput_CaptureMouse(0, 1, 16, codx));
        assert(!MacInput_CaptureMouse(0, 1, 1, codx));
        assert(MacInput_CaptureMouse(1, 1, 1, codx));
        assert(MacInput_CaptureMouse(0, 1, 8, codx) == !codx);
        assert(MacInput_CaptureMouse(0, 0, 8, codx) == !codx);
    }
    assert(!MacInput_UseRaw(1, 1, 1, 1, 1, 1));
    assert(!MacInput_UseRaw(1, 2, 1, 1, 1, 1));
    assert(!MacInput_UseRaw(1, 0, 0, 1, 1, 1));
    assert(!MacInput_UseRaw(1, 0, 1, 0, 1, 1));
    assert(!MacInput_UseRaw(1, 0, 1, 1, 0, 1));
    assert(!MacInput_UseRaw(1, 0, 1, 1, 1, 0));
    float remainder = 0;
    assert(MacInput_WheelSteps(&remainder, .25f) == 1);
    assert(MacInput_WheelSteps(&remainder, .25f) == 1);
    assert(MacInput_WheelSteps(&remainder, .25f) == 1);
    assert(MacInput_WheelSteps(&remainder, .25f) == 1);
    assert(MacInput_WheelSteps(&remainder, -2.5f) == -1);
    assert(MacInput_WheelSteps(&remainder, -.5f) == -1);
    int x, y;
    MacInput_RenderToUI(932, 18, 1280, 720, &x, &y);
    assert(x == 466 && y == 12);
    MacInput_RenderToUI(960, 540, 1920, 1080, &x, &y);
    assert(x == 320 && y == 240);
    MacInput_RenderToUI(400, 300, 800, 600, &x, &y);
    assert(x == 320 && y == 240);
    MacInput_RenderToUI(10, 20, 0, 0, &x, &y);
    assert(x == 0 && y == 0);
    puts("PASS quick message capture and raw input, menus/console, raw gameplay, sign-only wheel, absolute UI coordinates");
}
