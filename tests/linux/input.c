/* Exercise the Linux event pump, engine queue and relative mouse together.
 * The private test display handles capture. No system clipboard is accessed. */
#include <SDL2/SDL.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define __m128 __m128_cod2
#include "common_types.h"
#undef __m128
#include "platform/macos_rawmouse.h"

extern void IN_Frame(void);
extern char *Sys_GetClipboardData(void);
extern sysEvent_t Sys_GetEvent(void);
extern void Sys_QueEvent(int, sysEventType_t, int, int, int, void *);

SDL_Window *sdl_gl_window;
static dvar_t mouse, raw, language, bypass, noGrab, developer;
const dvar_t *com_developer = &developer;
static int denied, cached, reports;

int Input_SetRelativeMouseMode(SDL_bool enabled)
{
    if (denied && enabled)
        return SDL_SetError("test capture refusal");
    return SDL_SetRelativeMouseMode(enabled);
}
dvar_t *in_nograb = &noGrab;
dvar_t *in_mouse = &mouse, *in_rawmouse = &raw;
const dvar_t *loc_language = &language, *cl_bypassMouseInput = &bypass;
static clientActive_t *client;
void *imp_cl = &client;
static int focused = 1, cleared, dx, dy, menuX, menuY;
static const char *clipboard;
static SDL_Event pending[64];
static int head, tail;

/* Inject commits at the peep boundary. SDL2-compat translates pointer-backed
 * SDL3 text, so a fabricated SDL2 text event cannot go through SDL_PushEvent. */
int Input_PeepEvents(SDL_Event *event, int count, SDL_eventaction action, Uint32 low, Uint32 high)
{
    assert(count == 1 && action == SDL_GETEVENT && low == SDL_FIRSTEVENT && high == SDL_LASTEVENT);
    if (head == tail)
        return 0;
    *event = pending[tail++];
    return 1;
}

Uint32 Input_GetWindowFlags(SDL_Window *window) { return focused ? SDL_WINDOW_INPUT_FOCUS : 0; }
char *Input_GetClipboardText(void) { return clipboard ? SDL_strdup(clipboard) : NULL; }
static SDL_Event *push(Uint32 type)
{
    assert(head < (int)(sizeof(pending) / sizeof(*pending)));
    pending[head].type = type;
    return &pending[head++];
}

/* Only the engine services used by Sys_GetEvent and IN_Frame. */
byte sys_packetReceived[MAX_MSGLEN];
char *Sys_ConsoleInput(void) { return NULL; }
void MSG_Init(msg_t *msg, byte *bytes, int size) {}
qboolean NET_GetPacket(netadr_t *address, msg_t *msg) { return 0; }
void I_strncpyz(char *dest, const char *src, int size) { abort(); }
void *Z_MallocInternal(int size) { return malloc(size); }
void Z_FreeInternal(void *data) { free(data); }
int Sys_Milliseconds(void) { return (int)SDL_GetTicks(); }
void Com_Printf(const char *fmt, ...)
{
    char line[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    ++reports;
    assert(developer.current.integer && reports == 1);
    assert(strstr(line, "Linux mouse: driver=") == line && strstr(line, SDL_GetCurrentVideoDriver()));
    assert(strstr(line, denied ? "requested=on relative=off window=off raw=off" :
                        cached ? "requested=on relative=on window=off raw=on" :
                                 "requested=on relative=on window=on raw=on"));
    fputs(line, stdout);
}
void Cbuf_AddText(const char *text) { abort(); }
void Key_ClearStates(void) { ++cleared; }
void CL_MouseEvent(int x, int y) { dx += x; dy += y; }
void CL_MouseEventAbsolute(int x, int y, int rx, int ry) { menuX = x; menuY = y; }
int MacDisplay_IsFullscreen(void) { return 0; }
int MacDisplay_WindowVisible(void) { return 1; }
int MacDisplay_WindowState(void) { return focused ? 3 : 1; }
void MacDisplay_PumpVisibility(void) {}
void MacDisplay_WindowMoved(int x, int y) {}
void MacDisplay_FocusChanged(int state) { focused = state; }
void MacPlatform_MapWindowPoint(int x, int y, int *rx, int *ry) { *rx = x; *ry = y; }
int MacPlatform_GetRenderSize(int *w, int *h) { *w = 1280; *h = 960; return 0; }

#if COD2_CODX
uint64_t MacSystem_Nanoseconds(void) { return SDL_GetPerformanceCounter(); }
const dvar_t *Dvar_RegisterInt(const char *name, int value, int lo, int hi, unsigned short flags)
{
    static dvar_t mode, stats;
    mode.latched.integer = 2;
    return strcmp(name, "m_rinput") == 0 ? &mode : &stats;
}
const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags)
{
    static dvar_t enabled, debug;
    enabled.current.enabled = 1;
    return value ? &enabled : &debug;
}
void Dvar_SetInt(const dvar_t *var, int value) { ((dvar_t *)var)->current.integer = value; }
#endif

static void expect(sysEventType_t type, int value, int down)
{
    sysEvent_t event = Sys_GetEvent();
    assert(event.evType == type && event.evValue == value && event.evValue2 == down);
}

extern int CG_KeyInterceptEvent(int key, qboolean down);
static int shown, scroll;
qboolean CG_ScoreboardDisplayed(void) { return shown; }
void CG_ScrollScoreboardUp(void) { ++scroll; }
void CG_ScrollScoreboardDown(void) { --scroll; }

static void check_scoreboard(void)
{
    /* The Windows client also scrolls on keypad Page Up and Page Down.
     * Linux uses the Mac rules, keeping those keys available for bindings. */
    static const struct { SDL_Keycode sym; int key, direction; } cases[] = {
        { SDLK_PAGEUP, 0xa4, 1 }, { SDLK_PAGEDOWN, 0xa3, -1 },
        { SDLK_KP_9, 0xb8, 0 }, { SDLK_KP_3, 0xbe, 0 }
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        push(SDL_KEYDOWN)->key.keysym.sym = cases[i].sym;
        push(SDL_KEYUP)->key.keysym.sym = cases[i].sym;
        expect(SE_KEY, cases[i].key, 1);
        expect(SE_KEY, cases[i].key, 0);
        shown = scroll = 0;
        assert(!CG_KeyInterceptEvent(cases[i].key, 1));
        shown = 1;
        assert(CG_KeyInterceptEvent(cases[i].key, 1) == (cases[i].direction != 0));
        assert(!CG_KeyInterceptEvent(cases[i].key, 0));
        assert(scroll == cases[i].direction);
    }
    scroll = 0;
    assert(CG_KeyInterceptEvent(0xce, 1) && scroll == 1);
    assert(CG_KeyInterceptEvent(0xcd, 1) && scroll == 0);
    puts("PASS: scoreboard scrolling and keypad bindings");
}

static void check_text(void)
{
    SDL_Keysym *key = &push(SDL_KEYDOWN)->key.keysym;
    key->sym = SDLK_v;
    key->mod = KMOD_CTRL;
    expect(SE_KEY, 'v', 1);
    expect(SE_CHAR, 0x16, 0);
    clipboard = "caf\xc3\xa9\x16\xe2\x82\xac\r\nnext";
    char *text = Sys_GetClipboardData();
    assert(text && !strcmp(text, "caf\xe9\x80"));
    Z_FreeInternal(text);
    clipboard = NULL;
    assert(!Sys_GetClipboardData());

    key = &push(SDL_KEYDOWN)->key.keysym;
    key->sym = SDLK_v;
    key->mod = KMOD_CTRL | KMOD_ALT;
    expect(SE_KEY, 'v', 1);
    expect(SE_NONE, 0, 0);
    language.current.integer = 6;
    key = &push(SDL_KEYDOWN)->key.keysym;
    key->sym = 0x043c; /* Russian keyboard, physical V */
    key->scancode = SDL_SCANCODE_V;
    key->mod = KMOD_CTRL;
    expect(SE_CHAR, 0x16, 0);
    push(SDL_TEXTEDITING);
    strcpy(push(SDL_TEXTINPUT)->text.text, "\xd0\xaf\xf0\x9f\x99\x82!\x16");
    expect(SE_CHAR, 0xdf, 0);
    expect(SE_CHAR, '?', 0);
    expect(SE_CHAR, '!', 0);
    expect(SE_NONE, 0, 0);

    language.current.integer = 10;
    strcpy(push(SDL_TEXTINPUT)->text.text, "\xe3\x81\x82");
    expect(SE_CHAR, 0x82, 0);
    expect(SE_CHAR, 0xa0, 0);
    char line[262];
    memset(line, 'a', 254);
    strcpy(line + 254, "\xe3\x81\x82");
    clipboard = line;
    text = Sys_GetClipboardData();
    assert(text && strlen(text) == 254);
    Z_FreeInternal(text);
    clipboard = NULL;
}

static void motion(int x, int y)
{
    SDL_MouseMotionEvent *event = &push(SDL_MOUSEMOTION)->motion;
    event->x = event->xrel = x;
    event->y = event->yrel = y;
}

static void check_mouse(void)
{
    push(SDL_MOUSEWHEEL)->wheel.x = 1;
    push(SDL_MOUSEWHEEL)->wheel.preciseY = -0.5f;
    expect(SE_KEY, 0xcd, 1);
    expect(SE_KEY, 0xcd, 0);
    expect(SE_NONE, 0, 0);
    motion(4, -2);
    motion(3, -1);
    IN_Frame();
    assert(SDL_GetRelativeMouseMode() && dx == 7 && dy == -3 && MacRawMouse_EventCount() == 2);
    IN_Frame();
    assert(dx == 7 && dy == -3);

    noGrab.current.enabled = 1;
    IN_Frame();
    assert(!SDL_GetRelativeMouseMode() && SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE);
    noGrab.current.enabled = 0;
    IN_Frame();
    assert(SDL_GetRelativeMouseMode());

    /* A pending console event must survive the loss of pending keyboard input. */
    Sys_QueEvent(1, SE_CONSOLE, 7, 0, 0, NULL);
    push(SDL_KEYDOWN)->key.keysym.sym = SDLK_w;
    strcpy(push(SDL_TEXTINPUT)->text.text, "w");
    motion(100, 100);
    push(SDL_WINDOWEVENT)->window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    motion(100, 100);
    push(SDL_MOUSEBUTTONDOWN)->button.button = SDL_BUTTON_LEFT;
    IN_Frame();
    assert(cleared && !SDL_GetRelativeMouseMode() && SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE);
    expect(SE_CONSOLE, 7, 0);
    expect(SE_NONE, 0, 0);
    assert(dx == 7 && dy == -3);
    focused = 1;
    push(SDL_WINDOWEVENT)->window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
    motion(1, 2);
    IN_Frame();
    assert(SDL_GetRelativeMouseMode() && dx == 8 && dy == -1);

    client->keyCatchers = 1;
    motion(300, 240);
    IN_Frame();
    assert(!SDL_GetRelativeMouseMode() && menuX == 150 && menuY == 120);
    mouse.current.enabled = 0;
    motion(12, 12);
    push(SDL_MOUSEBUTTONDOWN)->button.button = SDL_BUTTON_LEFT;
    expect(SE_NONE, 0, 0);
    assert(menuX == 150 && menuY == 120);
}

int main(int argc, char **argv)
{
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) == 0);
    /* With no windows SDL2-compat remembers success but has no SDL3
     * window to update. The two getters must be reported independently. */
    cached = argc == 2 && !strcmp(argv[1], "--cached");
    if (cached)
        assert(SDL_SetRelativeMouseMode(SDL_TRUE) == 0);
    sdl_gl_window = SDL_CreateWindow("Input test", 0, 0, 640, 480, SDL_WINDOW_SHOWN);
    assert(sdl_gl_window);
    SDL_RaiseWindow(sdl_gl_window);
    SDL_Delay(100);
    SDL_PumpEvents();
    client = calloc(1, sizeof(*client));
    assert(client);
    client->active = mouse.current.enabled = raw.current.enabled = 1;
    MacRawMouse_Init();
    denied = argc == 2 && !strcmp(argv[1], "--denied");
    if (denied || cached) {
        developer.current.integer = 1;
        IN_Frame();
        IN_Frame();
        assert(SDL_GetRelativeMouseMode() == cached);
    } else {
        check_scoreboard();
        check_text();
        assert(!reports);
        developer.current.integer = 1;
        noGrab.current.enabled = 1;
        IN_Frame();
        assert(!reports);
        noGrab.current.enabled = 0;
        check_mouse();
    }
    assert(reports == 1);
    MacRawMouse_Shutdown();
    free(client);
    SDL_DestroyWindow(sdl_gl_window);
    SDL_Quit();
    puts(denied ? "PASS: relative mode refused" : cached ? "PASS: cached request without capture" :
         "PASS: committed text, synthetic paste, wheel, focus, relative and absolute input");
    return 0;
}
