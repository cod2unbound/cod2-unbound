/* Feed SDL2 input and page callbacks to the browser's production event pump. */
#include <SDL2/SDL.h>
#include <assert.h>

#define SDL_IsTextInputActive() SDL_TRUE
#include "unix/linux_input.c"

static int expectedKey, edges, clears;
static qkey_t bindings[256];
qkey_t *keys = bindings;
static int catchers;
int CL_GetKeyCatchers(void) { return catchers; }
/* No recording plays; recording_player.c has a test of its own. */
int Host_RecordingPlays(void) { return 0; }
int Host_RecordingWantsMouse(void) { return 0; }
int Host_RecordingCapture(int wanted) { return wanted; }

static dvar_t bypass;
const dvar_t *cl_bypassMouseInput;

const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags)
{
    /* One each: m_debug's 0 may not switch m_enable off. */
    static dvar_t raw, enable, debug;
    dvar_t *var = !strcmp(name, "m_enable") ? &enable : !strcmp(name, "m_debug") ? &debug : &raw;
    var->current.enabled = value;
    return var;
}
const dvar_t *Dvar_FindVar(const char *name) { return NULL; }
Bool Dvar_GetBool(const char *name) { return 0; }
#if defined(COD2_CODX) && COD2_CODX
static dvar_t rawMode;
const dvar_t *Dvar_RegisterInt(const char *name, int value, int lo, int hi, unsigned short flags)
{
    return &rawMode;
}
void Dvar_SetInt(const dvar_t *var, int value) { abort(); }
void Com_Printf(const char *format, ...) { abort(); } /* m_debug stays off */
#endif

static void checkCapture(int mask, int expected)
{
    catchers = mask;
    WebInput_UpdateCapture(mask == 0);
    assert(EM_ASM_INT({ return Module['captured'] ? 1 : 0; }) == expected);
}

static void checkQuickMessages(void)
{
    EM_ASM({
        Module['captureChanges'] = 0;
        Module['setGameMouseCapture'] = function(wanted) {
            Module['captured'] = wanted;
            Module['captureChanges']++;
        };
    });
    checkCapture(8, 0); /* before dvar registration */
    cl_bypassMouseInput = &bypass;
    checkCapture(0, 1);
    bypass.current.enabled = 1;
    checkCapture(8, 1); /* quick message and its submenus */
    checkCapture(0, 1);
    assert(EM_ASM_INT({ return Module['captureChanges']; }) == 2);
    checkCapture(8 | 1, 0); /* console over a quick message */
    checkCapture(8, 1);
    checkCapture(8 | 16, 0); /* chat */
    checkCapture(8, 1);
    bypass.current.enabled = 0;
    checkCapture(8, 0); /* ordinary menu */
    checkCapture(0, 1);
    puts("PASS quick messages keep mouse look, ordinary menus, console and chat release it");
}

static dvar_t language;
const dvar_t *loc_language = &language;
static unsigned char chars[32];
static int charCount;

void Sys_QueEvent(int time, sysEventType_t type, int key, int down, int length, void *data)
{
    if (type == SE_CHAR) {
        assert(key >= 32 && key <= 255 && key != 127);
        assert(charCount < sizeof(chars));
        chars[charCount++] = key;
        return;
    }
    assert(type == SE_KEY && key == expectedKey);
    assert(edges < 2 && down == (edges == 0));
    ++edges;
}

void Key_ClearStates(void)
{
    assert(!edges && !clears);
    ++clears;
}
void CCallOfDutyEngine_DoTextInput(const CCallOfDutyEngine *engine, UInt16 c) { abort(); }
static int moves;
void CL_MouseEventAbsolute(int x, int y, int dx, int dy)
{
    assert(dx == 9 && dy == -7);
    ++moves;
}

static void checkMotion(int expected)
{
    SDL_Event event = {0};
    event.motion = (SDL_MouseMotionEvent){
        .type = SDL_MOUSEMOTION, .x = 160, .y = 120, .xrel = 9, .yrel = -7
    };
    moves = 0;
    assert(SDL_PushEvent(&event) == 1);
    assert(SDL_PumpInputEvents() == expected && moves == expected);
}

static void checkWheel(float x, float y, int ticks, int expected)
{
    SDL_Event pending = {0};
    pending.wheel = (SDL_MouseWheelEvent){
        .type = SDL_MOUSEWHEEL, .preciseX = x, .preciseY = y, .x = (int)x, .y = ticks
    };
    assert(SDL_PushEvent(&pending) == 1);
    edges = 0;
    expectedKey = expected;
    int count = SDL_PumpInputEvents();
    assert(count == (expected != 0));
    assert(edges == count * 2);
}

static void checkText(int locale, const char *text, const char *expected)
{
    SDL_Event pending = {0};
    language.current.integer = locale;
    pending.text = (SDL_TextInputEvent){ .type = SDL_TEXTINPUT };
    assert(strlen(text) < sizeof(pending.text.text));
    strcpy(pending.text.text, text);
    assert(SDL_PushEvent(&pending) == 1);
    charCount = 0;
    int count = SDL_PumpInputEvents();
    assert(count == charCount && charCount == strlen(expected));
    assert(!memcmp(chars, expected, charCount));

    charCount = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p;)
        cod2_web_paste_char(MacInput_DecodeUTF8(&p));
    assert(!charCount);
    assert(SDL_PumpInputEvents() == strlen(expected));
    assert(charCount == strlen(expected) && !memcmp(chars, expected, charCount));
}

static void keyEdge(int key, int down)
{
    SDL_Event event = {0};
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.keysym.sym = key;
    if (down) {
        edges = 0;
        expectedKey = key;
    }
    assert(SDL_PushEvent(&event) == 1);
    assert(SDL_PumpInputEvents() == 1 && edges == (down ? 1 : 2));
}

static void checkChat(int key, char *binding)
{
    char letter[] = { key, 0 };
    bindings[key].binding = binding;
    catchers = 0;
    keyEdge(key, 1);
    /* The game opened chat between keydown and the browser's keypress. */
    catchers = 0x10;
    SDL_Event event = {.type = SDL_TEXTINPUT};
    strcpy(event.text.text, letter);
    charCount = 0;
    assert(SDL_PushEvent(&event) == 1);
    assert(SDL_PumpInputEvents() == 0 && !charCount);
    keyEdge(key, 0);

    keyEdge(key, 1);
    checkText(0, letter, letter);
    keyEdge(key, 0);
    catchers = 0;
    keyEdge(key, 1);
    keyEdge(key, 0); /* A shortcut without a text event leaves nothing pending. */
    catchers = 0x10;
    checkText(0, letter, letter);
}

int main(void)
{
    assert(SDL_Init(SDL_INIT_EVENTS) == 0);
    checkQuickMessages();
    expectedKey = 27;
    SDL_Event unrelated = {.type = SDL_USEREVENT};
    unrelated.user.code = 'A';
    assert(SDL_PushEvent(&unrelated) == 1);
    cod2_web_input_blur();
    cod2_web_escape();
    assert(!clears && !edges);
    assert(SDL_PumpInputEvents() == 2);
    assert(clears == 1 && edges == 2 && !charCount);
    puts("PASS focus loss and Escape wait for the game input pump");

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

    /* Expected profile bytes from MacText_EncodeUTF8 in each game language. */
    checkText(0, "ZoéÅØÑŒŠžŸ", "Zo\xe9\xc5\xd8\xd1\x8c\x8a\x9e\x9f");
    checkText(7, "Łódź", "\xa3\xf3" "d\x9f");
    checkText(14, "Łódź", "\xa3\xf3" "d\x9f");
    checkText(6, "Привет", "\xcf\xf0\xe8\xe2\xe5\xf2");
    checkText(12, "ไทย", "\xe4\xb7\xc2");
    checkText(0, "ŠŒſ—€", "\x8a\x8c?\x97\x80");
    checkText(0, "\tX\n\r\x7f", "X");
    puts("PASS typed and pasted characters, language changes and control filtering");
    checkChat('t', "chatmodepublic");
    checkChat('y', "chatmodeteam");
    checkChat('j', "ChatModePublic");
    puts("PASS split public, team and rebound chat keys, followed by literal text");
    unsigned char movement[256];
    bindings['w'].binding = "chatmodepublic";
    bindings['i'].binding = "+Forward";
    bindings['j'].binding = "+moveleft";
    bindings[K_F1 + 12].binding = "+right";
    bindings[K_LEFTARROW].binding = "+left";
    bindings[K_KP_UPARROW].binding = "+back";
    bindings[';'].binding = "+moveright";
    WebInput_MovementKeys(movement);
    assert(!movement['W'] && movement['I'] && movement['J']);
    assert(movement[37] && movement[104] && movement[124] && movement[186]);
    bindings['i'].binding = NULL;
    WebInput_MovementKeys(movement);
    assert(!movement['I']);
    puts("PASS active movement bindings including arrows, punctuation and keypad");
    checkMotion(1);
    cod2_web_touch_motion(9, -7);
    assert(SDL_PumpInputEvents() == 1 && moves == 2);
    catchers = 8;
    cod2_web_touch_chat('x');
    cod2_web_touch_chat(13);
    assert(SDL_PumpInputEvents() == 0);
    catchers = 16;
    expectedKey = 13;
    edges = charCount = 0;
    cod2_web_touch_chat('x');
    cod2_web_touch_chat(10);
    cod2_web_touch_chat(13);
    assert(SDL_PumpInputEvents() == 3 && edges == 2 && charCount == 1 && chars[0] == 'x');
    catchers = 0;
#if defined(COD2_CODX) && COD2_CODX
    dvar_t enabled = {0};
    webMouseEnabled = &enabled;
    checkMotion(0);
    expectedKey = K_MOUSE1;
    edges = 0;
    SDL_Event button = {0};
    button.button.button = SDL_BUTTON_LEFT;
    button.type = SDL_MOUSEBUTTONDOWN;
    assert(SDL_PushEvent(&button) == 1);
    button.type = SDL_MOUSEBUTTONUP;
    assert(SDL_PushEvent(&button) == 1);
    assert(SDL_PumpInputEvents() == 2 && edges == 2);
    enabled.current.enabled = 1;
    checkMotion(1);
    webMouseEnabled = NULL;
    puts("PASS CoD2x m_enable stops movement, keeps both button edges and restores motion");
#endif
    SDL_Quit();
}
