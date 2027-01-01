#include <SDL2/SDL.h>
#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_text147.h"
extern int Cod2x_TextEnabled(void);
#endif
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define __m128 __m128_cod2
#include "common_types.h"
#undef __m128
#if COD2_HOSTED
#include <emscripten.h>
#include "platform/macos_input_policy.h"
#endif
#if (defined(__APPLE__) || COD2_WINDOWS_NATIVE || COD2_LINUX_D3D9) && defined(COD2_X64)
#define NATIVE_SDL_INPUT 1
#include "imports.h"
#else
#define NATIVE_SDL_INPUT 0
#endif

#include "cod2_feature_config.h"

#if COD2_FEATURE_GAMEPAD

extern void CL_Gamepad_Frame(void);
extern void CL_Gamepad_HandleDeviceEvent(int sdlEventType, int which);
#endif

extern void CCallOfDutyEngine_DoMouseMoved(const CCallOfDutyEngine *_this,
                                           Point inDelta, Point inPoint,
                                           UInt32 inModifiers);
extern void CCallOfDutyEngine_DoMouseWheel(const CCallOfDutyEngine *_this,
                                           SInt32 inDelta, Point inPoint,
                                           UInt32 inModifiers);
extern void CCallOfDutyEngine_DoTextInput(const CCallOfDutyEngine *_this,
                                          UInt16 inUniChar);
extern void Sys_QueEvent(int time, sysEventType_t type, int value, int value2,
                         int ptrLength, void *ptr);
extern void CL_MouseEventAbsolute(int x, int y, int dx, int dy);

typedef struct LinuxInputEvent {
    int type;
    int value;
    int value2;
    int x;
    int y;
    int dx;
    int dy;
} LinuxInputEvent;

extern int Linux_PollInputEvent(LinuxInputEvent *event);

#if COD2_HOSTED
#include "linux_input/01.inc"
#endif

#define K_BACKSPACE  0x7f
#define K_COMMAND    0x96
#define K_CAPSLOCK   0x97
#define K_PAUSE      0x99
#define K_UPARROW    0x9a
#define K_DOWNARROW  0x9b
#define K_LEFTARROW  0x9c
#define K_RIGHTARROW 0x9d
#define K_ALT        0x9e
#define K_CTRL       0x9f
#define K_SHIFT      0xa0
#define K_INS        0xa1
#define K_DEL        0xa2
#define K_PGDN       0xa3
#define K_PGUP       0xa4
#define K_HOME       0xa5
#define K_END        0xa6
#define K_F1         0xa7
#define K_KP_HOME    0xb6
#define K_KP_UPARROW 0xb7
#define K_KP_PGUP    0xb8
#define K_KP_LEFTARROW  0xb9
#define K_KP_5       0xba
#define K_KP_RIGHTARROW 0xbb
#define K_KP_END     0xbc
#define K_KP_DOWNARROW  0xbd
#define K_KP_PGDN    0xbe
#define K_KP_ENTER   0xbf
#define K_KP_INS     0xc0
#define K_KP_DEL     0xc1
#define K_KP_SLASH   0xc2
#define K_KP_MINUS   0xc3
#define K_KP_PLUS    0xc4
#define K_KP_NUMLOCK 0xc5
#define K_KP_STAR    0xc6
#define K_KP_EQUALS  0xc7
#define K_MOUSE1     0xc8
#if NATIVE_SDL_INPUT
#define K_MWHEELDOWN 0xcd
#define K_MWHEELUP   0xce
#endif


#if COD2_HOSTED
#include "linux_input/05.inc"
#endif

#if NATIVE_SDL_INPUT
#include "platform/macos_rawmouse.h"
#include "platform/macos_input_policy.h"
#if COD2_LINUX_D3D9
extern void LinuxRawMouse_Motion(int dx, int dy);
extern void LinuxInput_ClearQueuedKeys(void);
extern dvar_t *in_nograb;
extern SDL_Window *sdl_gl_window;
static int linuxFocused;
#else
#include "platform/macos_text.h"
#endif
extern const dvar_t *loc_language;
#include "platform/macos_display.h"
extern dvar_t *in_rawmouse;
extern dvar_t *in_mouse;
extern void CL_MouseEvent(int dx, int dy);
static int mac_relative;
static int mac_use_raw;
static float mac_wheel_remainder;

#if COD2_WINDOWS_NATIVE
#include "win32/win_window.h"
static int win_cursor_mode;
#endif


#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/ui_mp/ui_cod2x_menu.h"
extern SDL_Window *sdl_gl_window;
#endif
#include "platform/cod2x_native_mouse.h"
#include "platform/macos_system.h"
extern const dvar_t *Dvar_RegisterInt(const char *, int, int, int, unsigned short);
extern const dvar_t *Dvar_RegisterBool(const char *, unsigned char, unsigned short);
extern void Dvar_SetInt(const dvar_t *, int);
extern void Com_Printf(const char *, ...);
extern void Com_Error(int, const char *, ...);
static const dvar_t *m_rinput, *m_rinput_hz, *m_rinput_hz_max, *m_enable, *m_debug;
static Cod2xMouseStats mouseStats;
static int mouseStatsActive, mouseStatsMode = -1, menuCursorX = -1, menuCursorY = -1;

#if defined(COD2_CODX_147) && COD2_CODX_147
/* A virtual menu cursor can cross the window border without moving
   the OS pointer, which is held at the center during relative input. */
static int MacInput_ExitMenu(int *outX, int *outY)
{
    int x, y, w, h, left, top;
    if (!UI_Cod2xTakeExit(&x,&y) || !sdl_gl_window || SDL_GetMouseState(NULL,NULL))
        return 0;
    SDL_GetWindowPosition(sdl_gl_window,&left,&top);
    SDL_GetWindowSize(sdl_gl_window,&w,&h);
    if (w < 1 || h < 1) return 0;
    *outX = left + (x < 0 ? -1 : x > 640 ? w : x*(w-1)/640);
    *outY = top + (y < 0 ? -1 : y > 480 ? h : y*(h-1)/480);
    for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
        SDL_Rect r;
        if (!SDL_GetDisplayBounds(i,&r) && *outX >= r.x && *outY >= r.y &&
            *outX-r.x < r.w && *outY-r.y < r.h)
            return 1;
    }
    return 0;
}

#endif
static int MacInput_RawMode(void)
{
#if !COD2_LINUX_D3D9
    /* CoD2x src/mss32/rinput.cpp and window.cpp. Mode 1 reads the mouse on its
       own thread, mode 2 on the main thread; 0 uses the system cursor. */
    static const char *const methods[3] = {"", "dedicated thread method", "main window method"};
#endif
    if (!m_rinput) {
        m_rinput = Dvar_RegisterInt("m_rinput", 0, 0, 2, 0x1021);
        m_rinput_hz = Dvar_RegisterInt("m_rinput_hz", 0, 0, 0x7fffffff, 0x1040);
        m_rinput_hz_max = Dvar_RegisterInt("m_rinput_hz_max", 0, 0, 0x7fffffff, 0x1040);
        m_enable = Dvar_RegisterBool("m_enable", 1, 0x1000);
        m_debug = Dvar_RegisterBool("m_debug", 0, 0x1000);
    }
    int mode = m_rinput->latched.integer;
    if (mode != mouseStatsMode) {
        const char *error;
#if !COD2_LINUX_D3D9
        if (mouseStatsMode > 0)
            Com_Printf("Unregistered raw input device (%s)\n", methods[mouseStatsMode]);
#endif
        Dvar_SetInt(m_rinput_hz, 0);
        Dvar_SetInt(m_rinput_hz_max, 0);
        error = MacRawMouse_SetMode(mode);
        if (error) {
            MacRawMouse_SetMode(0);
            mouseStatsMode = 0;
            Dvar_SetInt(m_rinput, 0);
#if COD2_LINUX_D3D9
            /* An unsupported mode in an imported config must not prevent startup. */
            Com_Printf("%s\n", error);
#else
            Com_Error(1, "%s", error);
#endif
            return 0;
        }
        Dvar_SetInt(m_rinput, mode);
        Cod2x_MouseStatsReset(&mouseStats, MacSystem_Nanoseconds(), MacRawMouse_EventCount());
#if !COD2_LINUX_D3D9
        if (mode > 0)
            Com_Printf("Registered raw input device (%s)\n", methods[mode]);
#endif
        mouseStatsMode = mode;
    }
    return mode;
}

/* m_enable 0 stops the mouse moving the view and the menu cursor; buttons still work. */
static void MacInput_Move(int dx, int dy, int raw)
{
    if (m_debug && m_debug->current.enabled && (dx || dy))
        Com_Printf("Mouse move offset: (%d %d) (source: %s)\n", dx, dy, raw ? "rinput" : "system");
    if (!m_enable || m_enable->current.enabled)
        CL_MouseEvent(dx, dy);
}

static void MacInput_MenuCursor(int x, int y)
{
    if (m_debug && m_debug->current.enabled && (x != menuCursorX || y != menuCursorY) &&
        x >= -20 && x <= 660 && y >= -20 && y <= 500)
        Com_Printf("New menu cursor: (%d %d) (source: system)\n", x, y);
    menuCursorX = x;
    menuCursorY = y;
    if (!m_enable || m_enable->current.enabled)
        CL_MouseEventAbsolute(x, y, 0, 0);
}

static void MacInput_MeasureRaw(int registered)
{
    uint64_t now = MacSystem_Nanoseconds(), count = MacRawMouse_EventCount();
    if (registered != mouseStatsActive) {
        int maximum = mouseStats.maxHz;
        Cod2x_MouseStatsReset(&mouseStats, now, count);
        mouseStats.maxHz = maximum;
        mouseStatsActive = registered;
        Dvar_SetInt(m_rinput_hz, 0);
    }
    if (registered && Cod2x_MouseStatsUpdate(&mouseStats, now, count)) {
        Dvar_SetInt(m_rinput_hz, mouseStats.hz);
        Dvar_SetInt(m_rinput_hz_max, mouseStats.maxHz);
    }
}
#endif

#if COD2_LINUX_D3D9
/* SDL commits UTF-8. Each game language expects its own byte encoding.
 * Replace one unrepresentable scalar with one question mark, including
 * four-byte characters, then continue with the rest of the commit. */
static int LinuxInput_Encode(const char *text, size_t left, char *bytes, size_t room)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (Cod2x_TextEnabled()) {
        int count = 0;
        while (left && *text) {
            int n = Cod2x_CharBytes(text);
            if ((size_t)n > left || (size_t)n > room)
                break;
            if ((unsigned char)*text >= 32 && *text != 127) {
                memcpy(bytes + count, text, n);
                count += n;
                room -= n;
            }
            left -= n;
            text += n;
        }
        return count;
    }
#endif
    const char *encoding = "CP1252";
    switch (loc_language ? loc_language->current.integer : 0) {
    case 6: encoding = "CP1251"; break;
    case 7: case 14: encoding = "CP1250"; break;
    case 8: encoding = "CP949"; break;
    case 9: encoding = "CP950"; break;
    case 10: encoding = "CP932"; break;
    case 11: encoding = "CP936"; break;
    case 12: encoding = "CP874"; break;
    }
    SDL_iconv_t converter = SDL_iconv_open(encoding, "UTF-8");
    if (converter == (SDL_iconv_t)-1)
        converter = NULL;
    char *out = bytes;
    while (left && room) {
        if (converter) {
            size_t result = SDL_iconv(converter, &text, &left, &out, &room);
            if ((result != SDL_ICONV_EILSEQ && result != SDL_ICONV_EINVAL) || !left || !room)
                break;
        }
        *out++ = (unsigned char)*text < 128 ? *text : '?';
        --room;
        do {
            ++text;
            --left;
        } while (left && (*text & 0xc0) == 0x80);
    }
    if (converter)
        SDL_iconv_close(converter);
    /* Field_CharEvent interprets control bytes as editing commands, including
     * 0x16 for paste. Never dispatch those from pasted or committed text. */
    int count = 0;
    for (const char *p = bytes; p < out; ++p) {
        unsigned char ch = *p;
        if (ch >= 0x20 && ch != 0x7f)
            bytes[count++] = *p;
    }
    return count;
}

static int LinuxInput_Text(const char *text, int eventTime)
{
    char bytes[SDL_TEXTINPUTEVENT_TEXT_SIZE * 2];
    int count = LinuxInput_Encode(text, strlen(text), bytes, sizeof(bytes));
    for (int i = 0; i < count; ++i)
        Sys_QueEvent(eventTime, SE_CHAR, (unsigned char)bytes[i], 0, 0, NULL);
    return count;
}

#if defined(COD2_CODX_147) && COD2_CODX_147
void Cod2x_LegacyName(const char *text, char *out, int size)
{
    int n = LinuxInput_Encode(text, strlen(text), out, size - 1);
    out[n] = 0;
}
#endif
char *Sys_GetClipboardData(void)
{
    extern void *Z_MallocInternal(int size);
    char *text = SDL_GetClipboardText();
    if (!text)
        return NULL;
    /* Game fields hold 255 bytes. Let iconv stop at a character boundary. */
    char bytes[255];
    int count = LinuxInput_Encode(text, strcspn(text, "\n\r\b"), bytes, sizeof(bytes));
    SDL_free(text);
    char *result = Z_MallocInternal(count + 1);
    if (result) {
        memcpy(result, bytes, count);
        result[count] = 0;
    }
    return result;
}
#else
#if defined(COD2_CODX_147) && COD2_CODX_147
static char *Cod2x_InputBytes(const char *text, int utf8)
{
    if (utf8) {
        size_t n = strlen(text) + 1;
        char *bytes = malloc(n);
        if (bytes)
            memcpy(bytes, text, n);
        return bytes;
    }
#if COD2_WINDOWS_NATIVE && COD2_X64
    return Win_InputTextToAnsi(text);
#else
    return MacText_EncodeUTF8(text, loc_language ? loc_language->current.integer : 0);
#endif
}

void Cod2x_LegacyName(const char *text, char *out, int size)
{
    char *bytes = Cod2x_InputBytes(text, 0);
    snprintf(out, size, "%s", bytes ? bytes : text);
    free(bytes);
}
#endif
char *Sys_GetClipboardData(void)
{
    extern void *Z_MallocInternal(int size);
    char *utf8 = SDL_GetClipboardText();
    if (!utf8) return NULL;
#if defined(COD2_CODX_147) && COD2_CODX_147
    char *bytes = Cod2x_InputBytes(utf8, Cod2x_TextEnabled());
#else
#if COD2_WINDOWS_NATIVE && COD2_X64
    char *bytes = Win_InputTextToAnsi(utf8);
#else
    char *bytes = MacText_EncodeUTF8(utf8, loc_language ? loc_language->current.integer : 0);
#endif
#endif
    SDL_free(utf8);
    if (!bytes) return NULL;
    /* Windows Sys_GetClipboardData stops at the first line/control boundary.
     * The field owns the result and releases it through Z_FreeInternal. */
    size_t length = strcspn(bytes, "\n\r\b");
    char *result = Z_MallocInternal((int)length + 1);
    if (result) {
        memcpy(result, bytes, length);
        result[length] = 0;
    }
    free(bytes);
    return result;
}
#endif
#endif

static int sdl_to_keynum(SDL_Keycode sym)
{
    switch (sym) {
    case SDLK_TAB:          return 0x09;
    case SDLK_RETURN:
    case SDLK_RETURN2:      return 0x0d;
    case SDLK_ESCAPE:       return 0x1b;
    case SDLK_SPACE:        return 0x20;
    case SDLK_BACKSPACE:    return K_BACKSPACE;
    case SDLK_BACKQUOTE:    return '`';

    case SDLK_UP:           return K_UPARROW;
    case SDLK_DOWN:         return K_DOWNARROW;
    case SDLK_LEFT:         return K_LEFTARROW;
    case SDLK_RIGHT:        return K_RIGHTARROW;

    case SDLK_LALT:
    case SDLK_RALT:         return K_ALT;
    case SDLK_LCTRL:
    case SDLK_RCTRL:        return K_CTRL;
    case SDLK_LSHIFT:
    case SDLK_RSHIFT:       return K_SHIFT;
    case SDLK_LGUI:
    case SDLK_RGUI:         return K_COMMAND;
    case SDLK_CAPSLOCK:     return K_CAPSLOCK;
    case SDLK_PAUSE:        return K_PAUSE;

    case SDLK_INSERT:       return K_INS;
    case SDLK_DELETE:       return K_DEL;
    case SDLK_PAGEDOWN:     return K_PGDN;
    case SDLK_PAGEUP:       return K_PGUP;
    case SDLK_HOME:         return K_HOME;
    case SDLK_END:          return K_END;

    case SDLK_F1:  return K_F1 + 0;   case SDLK_F2:  return K_F1 + 1;
    case SDLK_F3:  return K_F1 + 2;   case SDLK_F4:  return K_F1 + 3;
    case SDLK_F5:  return K_F1 + 4;   case SDLK_F6:  return K_F1 + 5;
    case SDLK_F7:  return K_F1 + 6;   case SDLK_F8:  return K_F1 + 7;
    case SDLK_F9:  return K_F1 + 8;   case SDLK_F10: return K_F1 + 9;
    case SDLK_F11: return K_F1 + 10;  case SDLK_F12: return K_F1 + 11;
    case SDLK_F13: return K_F1 + 12;  case SDLK_F14: return K_F1 + 13;
    case SDLK_F15: return K_F1 + 14;

    case SDLK_KP_7:         return K_KP_HOME;
    case SDLK_KP_8:         return K_KP_UPARROW;
    case SDLK_KP_9:         return K_KP_PGUP;
    case SDLK_KP_4:         return K_KP_LEFTARROW;
    case SDLK_KP_5:         return K_KP_5;
    case SDLK_KP_6:         return K_KP_RIGHTARROW;
    case SDLK_KP_1:         return K_KP_END;
    case SDLK_KP_2:         return K_KP_DOWNARROW;
    case SDLK_KP_3:         return K_KP_PGDN;
    case SDLK_KP_0:         return K_KP_INS;
    case SDLK_KP_PERIOD:    return K_KP_DEL;
    case SDLK_KP_ENTER:     return K_KP_ENTER;
    case SDLK_KP_DIVIDE:    return K_KP_SLASH;
    case SDLK_KP_MINUS:     return K_KP_MINUS;
    case SDLK_KP_PLUS:      return K_KP_PLUS;
    case SDLK_NUMLOCKCLEAR: return K_KP_NUMLOCK;
    case SDLK_KP_MULTIPLY:  return K_KP_STAR;
    case SDLK_KP_EQUALS:    return K_KP_EQUALS;

    default:

        if (sym >= 0x20 && sym < 0x7f)
            return (int)sym;
#if (defined(__APPLE__) || COD2_LINUX_D3D9) && defined(COD2_X64)
        /* Windows 1.3 MapKey's extended-byte table at 0x5d4684. SDL
         * supplies these Latin-1 key labels as the same Unicode values. */
        {
            static const unsigned char labels[] = {
                181, 191, 223, 224, 225, 228, 229, 230, 231, 232,
                233, 236, 241, 242, 243, 246, 248, 249, 250, 252
            };
            for (unsigned int i = 0; i < sizeof(labels); ++i)
                if (sym == labels[i]) return 128 + i;
            if (sym >= 128 && sym <= 255) return (int)sym;
        }
#endif
        return 0;
    }
}

#if defined(COD2_X64)
static int sdl_event_keynum(const SDL_Keysym *key)
{
#if (defined(__APPLE__) || COD2_LINUX_D3D9) && defined(COD2_X64)
    /* The physical key above Tab is the console key on every layout. */
    if (key->scancode == SDL_SCANCODE_GRAVE) return '~';
#endif
    return sdl_to_keynum(key->sym);
}
#endif

static int sdl_button_to_keynum(Uint8 button)
{
    switch (button) {
    case SDL_BUTTON_LEFT:   return K_MOUSE1 + 0;
    case SDL_BUTTON_RIGHT:  return K_MOUSE1 + 1;
    case SDL_BUTTON_MIDDLE: return K_MOUSE1 + 2;
    case SDL_BUTTON_X1:     return K_MOUSE1 + 3;
    case SDL_BUTTON_X2:     return K_MOUSE1 + 4;
    default:                return 0;
    }
}

static const CCallOfDutyEngine *get_engine(void)
{

    static unsigned char linux_engine_storage[0x24];

    return (const CCallOfDutyEngine *)linux_engine_storage;
}

int SDL_PumpInputEvents(void)
{
    SDL_Event ev;
    int eventCount;
    int inputEventCount = 0;
    static int textInputStarted;
#if NATIVE_SDL_INPUT
    /* SDL timestamps and Sys_Milliseconds have different epochs. Keep one
     * offset so queued edges retain their spacing even across a stalled frame
     * or the 32-bit SDL clock wrapping (Windows uses MSG.time here). */
    static Uint32 eventTimeOffset;
    static int eventClockReady;
    if (!eventClockReady) {
        extern int Sys_Milliseconds(void);
        eventTimeOffset = (Uint32)Sys_Milliseconds() - SDL_GetTicks();
        eventClockReady = 1;
    }
#endif

#if NATIVE_SDL_INPUT
    if (!SDL_IsTextInputActive()) {
#else
    if (!textInputStarted && !SDL_IsTextInputActive()) {
#endif
        SDL_StartTextInput();
        textInputStarted = 1;
    }

#if NATIVE_SDL_INPUT
    /* Com_EventLoop also runs during the frame-cap wait. Pump SDL at most
     * once per millisecond; peeping the queue never enters SDL's wait path. */
    static Uint32 lastPump;
    static int pumped;
    Uint32 now = SDL_GetTicks();
    if (!pumped || now != lastPump) {
        SDL_PumpEvents();
        { extern void MacDisplay_PumpVisibility(void); MacDisplay_PumpVisibility(); }
        lastPump = now;
        pumped = 1;
    }
    for (eventCount = 0; eventCount < 256 &&
         SDL_PeepEvents(&ev, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) > 0; ++eventCount) {
#else
    for (eventCount = 0; eventCount < 256 && SDL_PollEvent(&ev); ++eventCount) {
#endif
#if defined(COD2_X64)
        int eventTime = 0;
#if NATIVE_SDL_INPUT
        eventTime = (int)(ev.common.timestamp + eventTimeOffset);
        /* Zero means "now" to Sys_QueEvent, rather than the clock's origin. */
        if (!eventTime) eventTime = 1;
#endif
#endif
#if COD2_HOSTED
        WebInput_TrackChatKey(&ev);
#endif
#if COD2_LINUX_D3D9
        /* Window, keyboard, text and mouse events share the SDL2 windowID
         * prefix. A recreated window can leave events for its predecessor. */
        int keyboard = ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP || ev.type == SDL_TEXTINPUT;
        int mouse = ev.type >= SDL_MOUSEMOTION && ev.type <= SDL_MOUSEWHEEL;
        if (keyboard || mouse || ev.type == SDL_WINDOWEVENT) {
            if (!sdl_gl_window || (ev.window.windowID && ev.window.windowID != SDL_GetWindowID(sdl_gl_window)))
                continue;
            if ((keyboard || mouse) && !linuxFocused)
                continue;
            if (mouse && (!in_mouse || !in_mouse->current.enabled))
                continue;
        }
#endif
        switch (ev.type) {
#if COD2_HOSTED
#include "linux_input/07.inc"
#endif
#if NATIVE_SDL_INPUT
        case SDL_QUIT:
            { extern void Cbuf_AddText(const char *text); Cbuf_AddText("quit\n"); }
            break;
        case SDL_WINDOWEVENT:
            if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                extern void Key_ClearStates(void);
                extern void MacDisplay_FocusChanged(int focused);
#if COD2_LINUX_D3D9
                linuxFocused = 0;
                LinuxInput_ClearQueuedKeys();
                /* Loss can arrive between two motions in one pump. Release
                 * immediately even if the previous frame requested capture. */
                SDL_SetRelativeMouseMode(SDL_FALSE);
                SDL_ShowCursor(SDL_ENABLE);
                mac_relative = mac_use_raw = 0;
#endif
                Key_ClearStates();
                mac_wheel_remainder = 0;
                MacRawMouse_SetActive(0);
                MacDisplay_FocusChanged(0);
#if COD2_WINDOWS_NATIVE
                Win_InputCaptureCursor(0);
#endif
#if defined(__APPLE__) && defined(COD2_CODX) && COD2_CODX
                { extern void Cod2x_FocusPriority(int focused); Cod2x_FocusPriority(0); }
#endif
            } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                extern void MacDisplay_FocusChanged(int focused);
#if COD2_LINUX_D3D9
                linuxFocused = 1;
#endif
#if COD2_WINDOWS_NATIVE
                { extern void Key_ClearStates(void); Key_ClearStates(); }
#endif
                MacDisplay_FocusChanged(1);
#if defined(__APPLE__) && defined(COD2_CODX) && COD2_CODX
                { extern void Cod2x_FocusPriority(int focused); Cod2x_FocusPriority(1); }
#endif
            }
#if defined(COD2_X64) && COD2_X64
            else if (ev.window.event == SDL_WINDOWEVENT_MOVED)
                MacDisplay_WindowMoved(ev.window.data1, ev.window.data2);
#endif
            break;
#endif
        case SDL_MOUSEMOTION: {
#if NATIVE_SDL_INPUT
#if COD2_WINDOWS_NATIVE
            if (win_cursor_mode)
                break;
#if !COD2_CODX
            if (!mac_relative)
                break;
#endif
#endif
            if (mac_relative) {
#if COD2_LINUX_D3D9
                if (mac_use_raw)
                    LinuxRawMouse_Motion(ev.motion.xrel, ev.motion.yrel);
#endif
                if (!mac_use_raw)
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
                    MacInput_Move(ev.motion.xrel, ev.motion.yrel, 0);
#else
                    CL_MouseEvent(ev.motion.xrel, ev.motion.yrel);
#endif
            } else {
                int x, y, width, height;
                MacPlatform_MapWindowPoint(ev.motion.x, ev.motion.y, &x, &y);
                MacPlatform_GetRenderSize(&width, &height);
                MacInput_RenderToUI(x, y, width, height, &x, &y);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#if defined(COD2_CODX_147) && COD2_CODX_147
                /* Discard the synthetic center motion produced on release. */
                if (UI_Cod2xOutside()) {
                    int gx, gy, wx, wy, w, h;
                    SDL_GetGlobalMouseState(&gx,&gy);
                    SDL_GetWindowPosition(sdl_gl_window,&wx,&wy);
                    SDL_GetWindowSize(sdl_gl_window,&w,&h);
                    if (gx < wx || gy < wy || gx-wx >= w || gy-wy >= h) break;
                    UI_Cod2xSetOutside(0);
                }
#endif
                MacInput_MenuCursor(x, y);
#else
                CL_MouseEventAbsolute(x, y, 0, 0);
#endif
            }
#elif COD2_HOSTED
#include "linux_input/02.inc"
#else
            CL_MouseEventAbsolute(ev.motion.x, ev.motion.y,
                                  ev.motion.xrel, ev.motion.yrel);
#endif
            ++inputEventCount;
            break;
        }
        case SDL_MOUSEBUTTONDOWN: {
#if COD2_WINDOWS_NATIVE && COD2_X64
            if (!in_mouse || !in_mouse->current.enabled)
                break;
#endif
            int k = sdl_button_to_keynum(ev.button.button);
            if (k) {
#if defined(COD2_X64)
                Sys_QueEvent(eventTime, SE_KEY, k, 1, 0, 0);
#else
                Sys_QueEvent(0, SE_KEY, k, 1, 0, 0);
#endif
                ++inputEventCount;
            }
            break;
        }
        case SDL_MOUSEBUTTONUP: {
#if COD2_WINDOWS_NATIVE && COD2_X64
            if (!in_mouse || !in_mouse->current.enabled)
                break;
#endif
            int k = sdl_button_to_keynum(ev.button.button);
            if (k) {
#if defined(COD2_X64)
                Sys_QueEvent(eventTime, SE_KEY, k, 0, 0, 0);
#else
                Sys_QueEvent(0, SE_KEY, k, 0, 0, 0);
#endif
                ++inputEventCount;
            }
            break;
        }
#if COD2_WINDOWS_NATIVE && COD2_X64
        case SDL_SYSWMEVENT: {
            int value = 0, down = 0;
            switch (Win_InputMessage(ev.syswm.msg, &value, &down)) {
            case WIN_INPUT_KEY:
                Sys_QueEvent(eventTime, SE_KEY, value, down, 0, NULL);
                break;
            case WIN_INPUT_CONTROL:
                Sys_QueEvent(eventTime, SE_CHAR, value, 0, 0, NULL);
                break;
            case WIN_INPUT_WHEEL: {
                int key = value > 0 ? K_MWHEELUP : K_MWHEELDOWN;
                Sys_QueEvent(eventTime, SE_KEY, key, 1, 0, NULL);
                Sys_QueEvent(eventTime, SE_KEY, key, 0, 0, NULL);
                break;
            }
            case WIN_INPUT_ALT_ENTER: {
                extern clientConnection_t clientConnections[1];
                extern const dvar_t *Dvar_FindVar(const char *);
                extern int Dvar_GetInt(const char *);
                extern void Dvar_SetBool(const dvar_t *, unsigned char);
                extern void Cbuf_AddText(const char *);
                const dvar_t *fullscreen = Dvar_FindVar("r_fullscreen");
                if (fullscreen && Dvar_GetInt("developer") && clientConnections[0].state != CA_LOADING) {
                    Dvar_SetBool(fullscreen, !fullscreen->current.enabled);
                    Cbuf_AddText("vid_restart\n");
                }
                break;
            }
            default:
                break;
            }
            break;
        }
#else
        case SDL_MOUSEWHEEL: {
#if COD2_HOSTED
#include "linux_input/03.inc"
#elif NATIVE_SDL_INPUT
            /* Cocoa already applies the user's scrolling direction, as Carbon
             * did. Undoing FLIPPED discards natural scrolling. */
            float motion = ev.wheel.preciseY != 0.0f ? ev.wheel.preciseY : (float)ev.wheel.y;
            int delta = MacInput_WheelSteps(&mac_wheel_remainder, motion);
            int key = delta > 0 ? K_MWHEELUP : K_MWHEELDOWN;
            int clicks = abs(delta);
            /* Preserve individual wheel clicks in the engine key-event path. */
            for (int i = 0; i < clicks; ++i) {
                Sys_QueEvent(eventTime, SE_KEY, key, 1, 0, NULL);
                Sys_QueEvent(eventTime, SE_KEY, key, 0, 0, NULL);
                ++inputEventCount;
            }
#else
            Point point = { 0, 0 };
            CCallOfDutyEngine_DoMouseWheel(get_engine(), ev.wheel.y, point, 0);
            ++inputEventCount;
#endif
            break;
        }
        case SDL_KEYDOWN: {
#if defined(COD2_X64)
            int k = sdl_event_keynum(&ev.key.keysym);
#else
            int k = sdl_to_keynum(ev.key.keysym.sym);
#endif
            if (k) {
#if defined(COD2_X64)
                Sys_QueEvent(eventTime, SE_KEY, k, 1, 0, 0);
#else
                Sys_QueEvent(0, SE_KEY, k, 1, 0, 0);
#endif
                ++inputEventCount;
            }

#if defined(COD2_X64)
            int control = ev.key.keysym.sym == SDLK_BACKSPACE ? 8 : 0;
#if (defined(__APPLE__) || COD2_LINUX_D3D9) && defined(COD2_X64)
            if ((ev.key.keysym.mod & KMOD_CTRL) && !(ev.key.keysym.mod & KMOD_ALT) &&
                ev.key.keysym.sym >= SDLK_a && ev.key.keysym.sym <= SDLK_z)
                control = ev.key.keysym.sym - SDLK_a + 1;
#if COD2_LINUX_D3D9
            /* Keep editing shortcuts on non-Latin layouts, without treating
             * AltGr composition as Ctrl+letter. */
            else if ((ev.key.keysym.mod & KMOD_CTRL) && !(ev.key.keysym.mod & KMOD_ALT) &&
                     ev.key.keysym.sym >= 128 && ev.key.keysym.scancode >= SDL_SCANCODE_A &&
                     ev.key.keysym.scancode <= SDL_SCANCODE_Z)
                control = ev.key.keysym.scancode - SDL_SCANCODE_A + 1;
            if (ev.key.keysym.mod & KMOD_MODE)
                control = 0;
#endif
#endif
            if (control) {
#if NATIVE_SDL_INPUT
                Sys_QueEvent(eventTime, SE_CHAR, control, 0, 0, NULL);
#else
                CCallOfDutyEngine_DoTextInput(get_engine(), 8);
#endif
#else
            if (ev.key.keysym.sym == SDLK_BACKSPACE) {
                CCallOfDutyEngine_DoTextInput(get_engine(), 8);
#endif
                ++inputEventCount;
            }
            break;
        }
        case SDL_KEYUP: {
#if defined(COD2_X64)
            int k = sdl_event_keynum(&ev.key.keysym);
#else
            int k = sdl_to_keynum(ev.key.keysym.sym);
#endif
            if (k) {
#if defined(COD2_X64)
                Sys_QueEvent(eventTime, SE_KEY, k, 0, 0, 0);
#else
                Sys_QueEvent(0, SE_KEY, k, 0, 0, 0);
#endif
                ++inputEventCount;
            }
            break;
        }
#endif
        case SDL_TEXTINPUT:
#if COD2_LINUX_D3D9
            inputEventCount += LinuxInput_Text(ev.text.text, eventTime);
#elif defined(__APPLE__) && defined(COD2_X64)
            {
#if defined(COD2_CODX_147) && COD2_CODX_147
                char *bytes = Cod2x_InputBytes(ev.text.text, Cod2x_TextEnabled());
#else
                char *bytes = MacText_EncodeUTF8(ev.text.text, loc_language ? loc_language->current.integer : 0);
#endif
                if (bytes) {
                    for (const unsigned char *p = (const unsigned char *)bytes; *p; ++p) {
                        if (*p >= 0x20 && *p != 0x7f) {
                            Sys_QueEvent(eventTime, SE_CHAR, *p, 0, 0, NULL);
                            ++inputEventCount;
                        }
                    }
                    free(bytes);
                }
            }
#elif COD2_WINDOWS_NATIVE && defined(COD2_X64)
            {
#if defined(COD2_CODX_147) && COD2_CODX_147
                char *bytes = Cod2x_InputBytes(ev.text.text, Cod2x_TextEnabled());
#else
                char *bytes = Win_InputTextToAnsi(ev.text.text);
#endif
                if (bytes)
                    for (const unsigned char *p = (const unsigned char *)bytes; *p; ++p)
                        if (*p >= 32 && *p != 127) {
                            Sys_QueEvent(eventTime, SE_CHAR, *p, 0, 0, NULL);
                            ++inputEventCount;
                        }
                free(bytes);
            }
#elif COD2_HOSTED
#include "linux_input/06.inc"
#else
            if (ev.text.text[0]) {
                CCallOfDutyEngine_DoTextInput(get_engine(),
                                              (unsigned char)ev.text.text[0]);
                ++inputEventCount;
            }
#endif
            break;
#if COD2_FEATURE_GAMEPAD
        case SDL_CONTROLLERDEVICEADDED:

            CL_Gamepad_HandleDeviceEvent(ev.type, ev.cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED:

            CL_Gamepad_HandleDeviceEvent(ev.type, ev.cdevice.which);
            break;
#endif
        }
    }

    return inputEventCount;
}

#if defined(__APPLE__) && defined(COD2_X64)
void MacInput_WaitIfMinimized(void)
{
    extern SDL_Window *sdl_gl_window;
    /* WinMain 0x466460 sleeps five milliseconds for WM_ACTIVATE's minimized
     * flag. Losing focus or being hidden by another window is not sufficient. */
    if (sdl_gl_window && (SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_MINIMIZED))
        SDL_Delay(5);
}
#endif

#if COD2_WINDOWS_NATIVE
void WinInput_WaitIfMinimized(void)
{
    extern SDL_Window *sdl_gl_window;
    extern void Win_SleepMs(unsigned int);
    if (sdl_gl_window && (SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_MINIMIZED))
        Win_SleepMs(5);
}
#endif

#if COD2_WINDOWS_NATIVE && COD2_X64
void WinInput_SampleMouse(void)
{
    if (!win_cursor_mode)
        return;
    int dx = 0, dy = 0;
    int moved = Win_InputCursorDelta(&dx, &dy);
#if COD2_CODX
    if (mac_use_raw)
        moved = MacRawMouse_Read(&dx, &dy);
    if (moved)
        MacInput_Move(dx, dy, mac_use_raw);
#else
    if (moved)
        CL_MouseEvent(dx, dy);
#endif
}
#endif

void IN_Frame(void)
{
#if NATIVE_SDL_INPUT
    extern SDL_Window *sdl_gl_window;
    clientActive_t *client = imp_cl ? *(clientActive_t **)imp_cl : NULL;
    extern int MacDisplay_WindowVisible(void);
    int focused = sdl_gl_window && (SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_INPUT_FOCUS) &&
        MacDisplay_WindowVisible();
#if COD2_LINUX_D3D9
    linuxFocused = focused;
#endif
#if COD2_WINDOWS_NATIVE
    { extern int Dvar_GetInt(const char *); Win_WindowActivity(focused, sdl_gl_window && Dvar_GetInt("r_autopriority")); }
#endif
    static int hadFocus;
    if (hadFocus && !focused) {
        extern void Key_ClearStates(void);
        Key_ClearStates();
    }
    hadFocus = focused;
    extern int MacDisplay_IsFullscreen(void);
    /* Original menus consume relative counts in 640x480 virtual coordinates.
     * CoD2x has its own windowed desktop-pointer policy. */
    int fullscreen = MacDisplay_IsFullscreen();
    int mouseCatchers = client ? client->keyCatchers : 0;
#if COD2_LINUX_D3D9
    extern const dvar_t *cl_bypassMouseInput;
    if (cl_bypassMouseInput && cl_bypassMouseInput->current.enabled)
        mouseCatchers &= ~8;
#elif defined(__APPLE__) && COD2_X64
    extern const dvar_t *cl_bypassMouseInput;
    mouseCatchers = MacInput_CatchersForMouse(mouseCatchers,
        cl_bypassMouseInput && cl_bypassMouseInput->current.enabled);
#endif
    int wantRelative = focused && in_mouse && in_mouse->current.enabled &&
        MacInput_CaptureMouse(fullscreen, client && client->active, mouseCatchers,
#if defined(COD2_CODX) && COD2_CODX
            1
#else
            0
#endif
        );
#if defined(COD2_CODX_147) && COD2_CODX_147
    int desktopCursor = UI_Cod2xDesktopCursor(fullscreen);
    int windowMenu = !desktopCursor && !fullscreen && !(mouseCatchers & 1) &&
                     (mouseCatchers & 8 || !client || !client->active);
    int targetX = 0, targetY = 0;
    int crossed = MacInput_ExitMenu(&targetX,&targetY) && focused && windowMenu;
    if (!windowMenu || !focused) UI_Cod2xSetOutside(0);
    if (!desktopCursor && !(mouseCatchers & 1) && (mouseCatchers & 8 || !client || !client->active))
        wantRelative = focused && in_mouse && in_mouse->current.enabled && SDL_GetMouseFocus() == sdl_gl_window;
    if (crossed || UI_Cod2xOutside()) wantRelative = 0;
#endif
#if COD2_LINUX_CLIENT
    int noGrab = in_nograb && in_nograb->current.enabled;
    if (noGrab)
        wantRelative = 0;
#endif
#if COD2_WINDOWS_NATIVE
#if COD2_CODX
    extern clientConnection_t clientConnections[1];
    extern const dvar_t *cl_bypassMouseInput;
    int menu = clientConnections[0].state < CA_PRIMED ||
        (client && (client->keyCatchers & 8) && cl_bypassMouseInput && !cl_bypassMouseInput->current.enabled &&
         (!m_enable || m_enable->current.enabled));
    wantRelative = focused && in_mouse && in_mouse->current.enabled && (fullscreen ||
        (!menu && (win_cursor_mode || SDL_GetMouseFocus() == sdl_gl_window)));
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (menu && !desktopCursor && !fullscreen)
        wantRelative = !crossed && !UI_Cod2xOutside() && focused && in_mouse && in_mouse->current.enabled &&
                       (win_cursor_mode || SDL_GetMouseFocus() == sdl_gl_window);
#endif
    int wantCursor = wantRelative;
#else
    int wantCursor = wantRelative && !(in_rawmouse && in_rawmouse->current.enabled);
#endif
    wantRelative = wantRelative && !wantCursor;
#endif
    mac_relative = SDL_GetRelativeMouseMode() == SDL_TRUE;
    if (wantRelative != mac_relative) {
#if COD2_LINUX_D3D9
        /* SDL grabs the focused window on successful entry into relative
         * mode. A compositor may deny the request. Keep absolute input then. */
        static int reportedFailure;
        if (SDL_SetRelativeMouseMode(wantRelative ? SDL_TRUE : SDL_FALSE) < 0) {
            if (!reportedFailure)
                SDL_LogWarn(SDL_LOG_CATEGORY_INPUT, "Relative mouse mode: %s", SDL_GetError());
            reportedFailure = 1;
        } else {
            reportedFailure = 0;
        }
#else
        SDL_SetWindowGrab(sdl_gl_window, wantRelative ? SDL_TRUE : SDL_FALSE);
        SDL_SetRelativeMouseMode(wantRelative ? SDL_TRUE : SDL_FALSE);
#endif
        mac_relative = SDL_GetRelativeMouseMode() == SDL_TRUE;
    }
#if COD2_WINDOWS_NATIVE
    win_cursor_mode = Win_InputCaptureCursor(wantCursor);
#endif
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (crossed && SDL_WarpMouseGlobal(targetX,targetY) == 0)
        UI_Cod2xSetOutside(1);
#endif
    {
        /* The game draws its own cursor in menus, so the system pointer stays
         * hidden while the window has focus and returns when it loses focus. */
#if COD2_LINUX_D3D9
        int cursorHidden = SDL_ShowCursor(SDL_QUERY) == SDL_DISABLE;
#else
        static int cursorHidden = -1;
#endif
        int hideCursor = focused;
#if COD2_LINUX_CLIENT
        hideCursor = focused && !noGrab && in_mouse && in_mouse->current.enabled;
#endif
#if COD2_WINDOWS_NATIVE
        hideCursor = win_cursor_mode || mac_relative;
#if COD2_CODX
        hideCursor |= focused && menu && SDL_GetMouseFocus() == sdl_gl_window;
#endif
#endif
#if defined(COD2_CODX_147) && COD2_CODX_147
        if (UI_Cod2xOutside()) hideCursor = 0;
#endif
        if (hideCursor != cursorHidden) {
            SDL_ShowCursor(hideCursor ? SDL_DISABLE : SDL_ENABLE);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
            if (m_debug && m_debug->current.enabled)
                Com_Printf(hideCursor ? "Hiding system cursor\n" : "Show system cursor\n");
#endif
            cursorHidden = hideCursor;
        }
    }
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#if COD2_WINDOWS_NATIVE
    int rawMode = sdl_gl_window ? MacInput_RawMode() : 0;
    mac_use_raw = win_cursor_mode && rawMode > 0 && MacRawMouse_Available();
#else
    int rawMode = MacInput_RawMode();
    mac_use_raw = MacInput_UseRaw(client && client->active, mouseCatchers,
        mac_relative, rawMode, in_rawmouse && in_rawmouse->current.enabled, MacRawMouse_Available());
#endif
#else
    mac_use_raw = MacInput_UseRaw(client && client->active, mouseCatchers,
        mac_relative, 1, in_rawmouse && in_rawmouse->current.enabled, MacRawMouse_Available());
#endif
    MacRawMouse_SetActive(mac_use_raw);
    SDL_PumpInputEvents();
#if COD2_WINDOWS_NATIVE && COD2_WIN32_D3D9 && COD2_CODX
    {
        extern int Dvar_GetInt(const char *);
        extern float Dvar_GetFloat(const char *);
        extern void Win_D3D9_WindowGamma(int, float);
        Win_D3D9_WindowGamma(focused && !Dvar_GetInt("r_ignorehwgamma"), Dvar_GetFloat("r_gamma"));
    }
#endif
#if !COD2_WINDOWS_NATIVE
    int dx, dy;
    if (mac_use_raw && MacRawMouse_Read(&dx, &dy))
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
        MacInput_Move(dx, dy, 1);
#else
        CL_MouseEvent(dx, dy);
#endif
#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
#if COD2_WINDOWS_NATIVE
    if (sdl_gl_window)
        MacInput_MeasureRaw(rawMode > 0 && MacRawMouse_Available());
#else
    MacInput_MeasureRaw(mac_use_raw);
#endif
#endif
#if COD2_FEATURE_GAMEPAD
    CL_Gamepad_Frame();
#endif
#else
    LinuxInputEvent event;
    int eventCount;
    static int suppressNativeInputFrames;

    {
        extern void *imp_cl;
        extern SDL_Window *sdl_gl_window;
        byte *cl = imp_cl ? *(byte **)imp_cl : NULL;
        int keyCatchers = cl ? *(int *)(cl + 4) : -1;
#if !COD2_HOSTED
        static int grabbed = -1;
#endif
        int wantGrab = (cl && keyCatchers == 0) ? 1 : 0;
#if COD2_HOSTED
        WebInput_UpdateCapture(wantGrab);
#else
        if (wantGrab != grabbed) {
            if (sdl_gl_window)
                SDL_SetWindowGrab(sdl_gl_window, wantGrab ? SDL_TRUE : SDL_FALSE);
            SDL_SetRelativeMouseMode(wantGrab ? SDL_TRUE : SDL_FALSE);
            grabbed = wantGrab;
        }
#endif
    }

#if COD2_HOSTED
#include "linux_input/04.inc"
#else
    if (SDL_PumpInputEvents() > 0) {
        suppressNativeInputFrames = 12;
    }

#if COD2_FEATURE_GAMEPAD

    CL_Gamepad_Frame();
#endif

    if (suppressNativeInputFrames > 0) {

        for (eventCount = 0;
             eventCount < 256 && Linux_PollInputEvent(&event);
             ++eventCount) {
        }
        --suppressNativeInputFrames;
        return;
    }

    for (eventCount = 0;
         eventCount < 256 && Linux_PollInputEvent(&event);
         ++eventCount) {
        switch (event.type) {
        case 1:
        {
            CL_MouseEventAbsolute(event.x, event.y, event.dx, event.dy);
            break;
        }
        case 2:
            Sys_QueEvent(0, SE_KEY, event.value, 1, 0, 0);
            break;
        case 3:
            Sys_QueEvent(0, SE_KEY, event.value, 0, 0, 0);
            break;
        case 4:
            if (event.value)
                Sys_QueEvent(0, SE_KEY, event.value, 1, 0, 0);
            if (event.value2)
                Sys_QueEvent(0, SE_CHAR, event.value2, 0, 0, 0);
            break;
        case 5:
            Sys_QueEvent(0, SE_KEY, event.value, 0, 0, 0);
            break;
        case 6:
        {
            Point point = { 0, 0 };
            CCallOfDutyEngine_DoMouseWheel(get_engine(), event.value, point, 0);
            break;
        }
        }
    }
#endif
#endif
}
