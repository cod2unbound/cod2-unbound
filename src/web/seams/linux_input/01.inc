/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
#if COD2_HOSTED
#include "cod2_host.h"
#endif
static int sdl_to_keynum(SDL_Keycode sym);

/* Safari needs a synchronous answer inside keydown. Publish only which
 * keys move or turn when returning to play, never binding text or pointers.
 * The SDL2 Emscripten backend uses KeyboardEvent.keyCode for the symbol. */
static void WebInput_MovementKeys(unsigned char movement[256])
{
    extern qkey_t *keys;
    static const SDL_Keycode symbols[256] = {
        [8] = SDLK_BACKSPACE, [9] = SDLK_TAB, [12] = SDLK_KP_5, [13] = SDLK_RETURN,
        [16] = SDLK_LSHIFT, [19] = SDLK_PAUSE, [20] = SDLK_CAPSLOCK,
        [32] = SDLK_SPACE, [33] = SDLK_PAGEUP, [34] = SDLK_PAGEDOWN,
        [35] = SDLK_END, [36] = SDLK_HOME, [37] = SDLK_LEFT,
        [38] = SDLK_UP, [39] = SDLK_RIGHT, [40] = SDLK_DOWN,
        [45] = SDLK_INSERT, [46] = SDLK_DELETE,
        [59] = ';', [60] = '\\', [61] = '=', [63] = '-',
        [96] = SDLK_KP_0, [106] = SDLK_KP_MULTIPLY, [107] = SDLK_KP_PLUS,
        [109] = SDLK_KP_MINUS, [110] = SDLK_KP_PERIOD, [111] = SDLK_KP_DIVIDE,
        [144] = SDLK_NUMLOCKCLEAR, [170] = SDLK_KP_MULTIPLY, [171] = ']',
        [173] = '-', [186] = ';', [187] = '=',
        [188] = ',', [189] = '-', [190] = '.', [191] = '/',
        [219] = '[', [220] = '\\', [221] = ']', [222] = '\'',
        [255] = SDLK_KP_ENTER /* separate from the main Enter key */
    };
    memset(movement, 0, 256);
    if (!keys) return;
    for (int code = 0; code < 256; ++code) {
        SDL_Keycode sym = symbols[code];
        if (code >= 'A' && code <= 'Z') sym = code - 'A' + 'a';
        else if (code >= '0' && code <= '9') sym = code;
        else if (code >= 97 && code <= 105) sym = SDLK_KP_1 + code - 97;
        else if (code >= 112 && code <= 123) sym = SDLK_F1 + code - 112;
        else if (code >= 124 && code <= 126) sym = SDLK_F13 + code - 124;
        if (!sym) continue;
        int key = sdl_to_keynum(sym);
        const char *binding = key > 0 ? keys[key].binding : NULL;
        if (!binding || *binding != '+') continue;
        movement[code] = !SDL_strcasecmp(binding, "+forward") || !SDL_strcasecmp(binding, "+back") ||
                         !SDL_strcasecmp(binding, "+moveleft") || !SDL_strcasecmp(binding, "+moveright") ||
                         !SDL_strcasecmp(binding, "+left") || !SDL_strcasecmp(binding, "+right");
    }
}

#if defined(COD2_CODX) && COD2_CODX
static const dvar_t *webMouseEnabled, *webMouseDebug;
#endif

static void WebInput_UpdateCapture(int wanted)
{
    extern const dvar_t *cl_bypassMouseInput;
    extern int CL_GetKeyCatchers(void);
    /* Quick messages use the UI catcher but route motion to the game.
     * A console or chat catcher still needs the mouse released. */
    if (!wanted && cl_bypassMouseInput && cl_bypassMouseInput->current.enabled &&
        CL_GetKeyCatchers() == 8)
        wanted = 1;
#if COD2_HOSTED
    wanted = Host_RecordingCapture(wanted);
#endif

    extern const dvar_t *Dvar_RegisterBool(const char *, unsigned char, unsigned short);
    extern const dvar_t *Dvar_FindVar(const char *);
    extern Bool Dvar_GetBool(const char *);
    static const dvar_t *rawMouse;
    static int lastWanted = -1, lastRaw = -1;
    if (!rawMouse)
        rawMouse = Dvar_RegisterBool("in_rawmouse", 1, 0x1001);
    /* Accept the Windows config spelling when explicitly supplied. */
    int raw = Dvar_FindVar("m_rawinput") ? Dvar_GetBool("m_rawinput") : rawMouse->current.enabled;
#if defined(COD2_CODX) && COD2_CODX
    extern const dvar_t *Dvar_RegisterInt(const char *, int, int, int, unsigned short);
    extern void Dvar_SetInt(const dvar_t *, int);
    static const dvar_t *mode;
    if (!mode) {
        mode = Dvar_RegisterInt("m_rinput", 0, 0, 2, 0x1021);
        webMouseEnabled = Dvar_RegisterBool("m_enable", 1, 0x1000);
        webMouseDebug = Dvar_RegisterBool("m_debug", 0, 0x1000);
    }
    if (mode->latched.integer != mode->current.integer)
        Dvar_SetInt(mode, mode->latched.integer);
    raw = raw && mode->latched.integer > 0;
#endif
    if (wanted != lastWanted || raw != lastRaw) {
        unsigned char movement[256];
        if (wanted) WebInput_MovementKeys(movement);
        MAIN_THREAD_EM_ASM({
            Module['setGameMouseCapture']?.(!!$0, !!$1, $0 ? HEAPU8.slice($2, $2 + 256) : null);
        }, wanted, raw, movement);
        lastWanted = wanted;
        lastRaw = raw;
    }
}

/* SDL 2.32.8's Emscripten backend ignores DOM buttons 3 and 4. Queue
 * them with other input so the game thread applies its usual bindings. */
EMSCRIPTEN_KEEPALIVE void cod2_web_side_button(int button, int down)
{
    if (button != 3 && button != 4) return;
    SDL_Event event = {0};
    event.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    event.button.button = button == 3 ? SDL_BUTTON_X1 : SDL_BUTTON_X2;
    event.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    SDL_PushEvent(&event);
}

/* The page runs concurrently with the game worker. Only the game thread
 * may change held keys, read the current language or write the engine
 * event ring. Keep page input in order with the other SDL events. */
enum { INPUT_BLUR = -1, INPUT_ESCAPE = -2 };
static char pageInputTag;

/* The browser can deliver keypress after the worker has run the chat
 * command. Associate its text with the shortcut, even across pumps. */
static SDL_Keycode chatShortcut;

static void WebInput_TrackChatKey(const SDL_Event *event)
{
    if (event->type == SDL_KEYDOWN) {
        extern qkey_t *keys;
        extern int CL_GetKeyCatchers(void);
        SDL_Keycode key = event->key.keysym.sym;
        chatShortcut = 0;
        if (key < 32 || key > 126 || !keys || CL_GetKeyCatchers()) return;
        const char *binding = keys[key].binding;
        if (binding && (!SDL_strcasecmp(binding, "chatmodepublic") ||
                        !SDL_strcasecmp(binding, "chatmodeteam")))
            chatShortcut = key;
    } else if (event->type == SDL_KEYUP && event->key.keysym.sym == chatShortcut) {
        chatShortcut = 0;
    }
}

static void WebInput_Queue(int code)
{
    SDL_Event event = {0};
    event.type = SDL_USEREVENT;
    event.user.data1 = &pageInputTag;
    event.user.code = code;
    SDL_PushEvent(&event);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_input_blur(void)
{
    WebInput_Queue(INPUT_BLUR);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_escape(void)
{
    WebInput_Queue(INPUT_ESCAPE);
}

/* Each supported single-byte page maps bytes 128..255 to one UTF-16 unit
 * each. Invert that table once per language change on the calling thread. */
EM_JS(int, WebInput_EncodeByte, (int character, int page), {
    var table = Module['inputCodePage'];
    if (!table || table.page !== page) {
        var decoder = new TextDecoder('windows-' + page);
        var bytes = Uint8Array.from({ length: 128 }, (_, i) => i + 128);
        /* The SDK's Node 22.16 one-shot decoder treats Windows-1252 as Latin-1. */
        var chars = decoder.decode(bytes, { stream: true }) + decoder.decode();
        table = Module['inputCodePage'] = { page: page, chars: chars };
    }
    var index = table.chars.indexOf(String.fromCodePoint(character));
    return index < 0 ? 63 : index + 128;
});

static unsigned int Input_EncodeTextByte(unsigned int character)
{
    extern const dvar_t *loc_language;
    if (character < 128) return character;
    if (character > 0x10ffff) return 0;
    if (character < 160 || character == 0xfffd) return '?';

    /* Follow MacText_EncodeUTF8 for the game's single-byte languages. */
    int language = loc_language ? loc_language->current.integer : 0;
    int page = 1252;
    switch (language) {
    case 6: page = 1251; break;
    case 7: case 14: page = 1250; break;
    case 12: page = 874; break;
    case 8: case 9: case 10: case 11:
        /* Preserve the existing path for double-byte language packs. */
        return character <= 255 ? character : 0;
    }
    return WebInput_EncodeByte(character, page);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_paste_char(int character)
{
    if (character >= 32 && character != 127 && character <= 0x10ffff)
        WebInput_Queue(character);
}

/* A finger has relative motion without a pointer lock. Keep it on the SDL
 * queue so it follows the same sensitivity and mouse-enable settings. */
EMSCRIPTEN_KEEPALIVE void cod2_web_touch_motion(int dx, int dy)
{
    SDL_Event event = {0};
    event.type = SDL_MOUSEMOTION;
    event.motion.xrel = dx;
    event.motion.yrel = dy;
    SDL_PushEvent(&event);
}

/* Never interpret text from the phone keyboard as a console command. */
EMSCRIPTEN_KEEPALIVE void cod2_web_touch_chat(int character)
{
    if (character == 13 || (character >= 32 && character != 127 && character <= 0x10ffff))
        WebInput_Queue(-character);
}

#if defined(COD2_CODX_147) && COD2_CODX_147
void Cod2x_LegacyName(const char *text, char *out, int size)
{
    int used = 0;
    while (*text && used + 1 < size) {
        unsigned int c;
        text += Cod2x_ReadScalar(text, &c);
        out[used++] = (char)Input_EncodeTextByte(c);
    }
    out[used] = 0;
}
#endif
