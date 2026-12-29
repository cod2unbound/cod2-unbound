/* Exercise the client's controller path using SDL virtual devices.
 * Only window focus and the engine services outside the controller are simulated. */
#include <SDL2/SDL.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define __m128 __m128_cod2
#include "common_types.h"
#undef __m128

extern void CL_Gamepad_Init(void);
extern void CL_Gamepad_Shutdown(void);
extern void CL_Gamepad_HandleDeviceEvent(int type, int which);
extern void CL_Gamepad_Frame(void);
extern void CL_Gamepad_Move(usercmd_t *cmd);
extern int CL_Gamepad_IsConnected(void);
extern int CL_Gamepad_IsActiveDevice(void);
extern int CL_GamepadAdsActive(void);
extern const char *CL_Gamepad_DefaultBinding(int key);

SDL_Window *sdl_gl_window;
static clientActive_t *client;
void *imp_cl = &client;
static dvar_t enabled, invert, padSensitivity, deadzone;
static int focus = 1, added, removed, motion;
static int held[256], presses[256], releases[256];
enum { enter = 13, aux1 = 0xcf, aim = 0xdd, attack = 0xde };

Uint32 Pad_WindowFlags(SDL_Window *window)
{
    assert(window == sdl_gl_window);
    return focus ? SDL_WINDOW_INPUT_FOCUS : 0;
}

const dvar_t *Dvar_RegisterBool_mac(const char *name, int value, int flags)
{
    dvar_t *var = !strcmp(name, "cl_gamepadEnable") ? &enabled : &invert;
    var->current.enabled = value;
    return var;
}

const dvar_t *Dvar_RegisterFloat(const char *name, float value, float lo, float hi, int flags)
{
    dvar_t *var = !strcmp(name, "cl_gamepadDeadzone") ? &deadzone : &padSensitivity;
    var->current.value = value;
    return var;
}

void Com_Printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}
void Cbuf_AddText(const char *text) { abort(); } /* Connecting must not rewrite binds. */
void CL_MouseEvent(int x, int y) { motion += x; }
void Sys_QueEvent(int time, sysEventType_t type, int key, int down, int length, void *data)
{
    assert(type == SE_KEY && key > 0 && key < 256);
    assert(down != held[key]);
    held[key] = down;
    if (down) ++presses[key];
    else ++releases[key];
}

static void frame(void)
{
    SDL_Event event;
    SDL_PumpEvents();
    while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) > 0) {
        if (event.type == SDL_CONTROLLERDEVICEADDED || event.type == SDL_CONTROLLERDEVICEREMOVED) {
            if (event.type == SDL_CONTROLLERDEVICEADDED) ++added;
            else ++removed;
            CL_Gamepad_HandleDeviceEvent(event.type, event.cdevice.which);
        }
    }
    CL_Gamepad_Frame();
}

static SDL_Joystick *connect_pad(void)
{
    int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                         SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
    assert(index == 0 && SDL_JoystickIsVirtual(index) && SDL_IsGameController(index));
    SDL_Joystick *pad = SDL_JoystickOpen(index);
    assert(pad);
    assert(!SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_JOYSTICK_AXIS_MIN));
    assert(!SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, SDL_JOYSTICK_AXIS_MIN));
    frame();
    assert(CL_Gamepad_IsConnected() && !CL_Gamepad_IsActiveDevice());
    return pad;
}

static void disconnect_pad(SDL_Joystick *pad)
{
    SDL_JoystickClose(pad);
    assert(!SDL_JoystickDetachVirtual(0));
    frame();
    assert(!CL_Gamepad_IsConnected() && !CL_Gamepad_IsActiveDevice() && !CL_GamepadAdsActive());
    for (int i = 0; i < 256; ++i)
        assert(!held[i] && presses[i] == releases[i]);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    assert(!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK));
    assert(SDL_NumJoysticks() == 0);
    sdl_gl_window = SDL_CreateWindow("test", 0, 0, 32, 32, SDL_WINDOW_HIDDEN);
    client = calloc(1, sizeof(*client));
    assert(sdl_gl_window && client);
    CL_Gamepad_Init();
    assert(!CL_Gamepad_IsConnected() && enabled.current.enabled);
    assert(!strcmp(CL_Gamepad_DefaultBinding(aux1), "+gostand"));
    assert(!strcmp(CL_Gamepad_DefaultBinding(attack), "+attack"));

    SDL_Joystick *pad = connect_pad();
    SDL_JoystickID first = SDL_JoystickInstanceID(pad);
    assert(!SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 1));
    assert(!SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767));
    assert(!SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767));
    assert(!SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTX, 32767));
    assert(!SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX, 32767));
    frame();
    frame();
    assert(held[aux1] && held[aim] && held[attack] && CL_GamepadAdsActive());
    assert(CL_Gamepad_IsActiveDevice() && motion > 0);
    usercmd_t cmd = {0};
    CL_Gamepad_Move(&cmd);
    assert(cmd.rightmove == 127);
    client->keyCatchers = 8;
    disconnect_pad(pad);
    assert(releases[aux1] == 1 && !releases[enter]);

    pad = connect_pad();
    assert(SDL_JoystickInstanceID(pad) != first);
    assert(!SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 1));
    frame();
    assert(held[enter] && !held[aux1]);
    client->keyCatchers = 0;
    assert(!SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 0));
    frame();
    assert(!held[enter] && releases[enter] == 1);
    assert(!SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 1));
    frame();
    assert(held[aux1]);
    focus = 0;
    frame();
    assert(!held[aux1] && !CL_Gamepad_IsActiveDevice());
    focus = 1;
    frame();
    assert(held[aux1]);
    enabled.current.enabled = 0;
    frame();
    assert(!held[aux1] && !CL_Gamepad_IsActiveDevice());
    disconnect_pad(pad);
    assert(added == 2 && removed == 2);
    CL_Gamepad_Shutdown();
    SDL_DestroyWindow(sdl_gl_window);
    SDL_Quit();
    free(client);
    puts("PASS SDL virtual controller attach, axes, triggers, held-key removal, reconnect, menu, focus, disable");
    return 0;
}
