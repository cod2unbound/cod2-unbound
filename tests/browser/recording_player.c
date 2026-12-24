/* The keys, the mouse and the first click of the player for recordings, through the browser's own CL_KeyEvent with
 * the desktop's bar, box, cameras and controls behind it. */
#undef NDEBUG
#include "PC/client_mp/cl_keys_mp.c"
#include "PC/client_mp/cl_demo_control.c"
#include "PC/client_mp/cl_box.c"
#include "PC/cgame_mp/cg_demo_bar_layout.c"
#include "PC/cgame_mp/cg_demo_bar.c"
#include "PC/cgame_mp/cg_demo_camera.c"
#include <emscripten/emscripten.h>
#undef MAIN_THREAD_EM_ASM_INT
#define MAIN_THREAD_EM_ASM_INT(...) (++asked, page_needs_click)
#undef MAIN_THREAD_EM_ASM
#define MAIN_THREAD_EM_ASM(code, camera) (page_camera = (camera), ++page_told)
static int asked, page_needs_click, page_camera, page_told;
#include "src/web/recording_player.c"
#include <assert.h>
#include <stdio.h>
#include <strings.h>

/* ---- The engine around it ------------------------------------------------------------------------------- */

clientConnection_t clientConnections[1];
clientActive_t clients[1];
clientStatic_t cls;
cg_t cgArray[1];
_Alignas(cgs_t) unsigned char cgsArray[sizeof(cgs_t)];
static clientActive_t *client = clients;
static clientConnection_t *connection = clientConnections;
void *imp_cl = &client, *imp_clc = &connection;
static LegacyHacks legacy;
static LegacyHacks *legacyPointer = &legacy;
void *imp_legacyHacks = &legacyPointer;
static dvar_t nothing_running;
static const dvar_t *no_server = &nothing_running;
void *imp_com_sv_running = &no_server, *imp_sv_disableClientConsole = &no_server,
     *imp_nextdemo = &no_server;
const dvar_t *com_sv_running = &nothing_running;
void *imp_cl_bypassMouseInput = &no_server;
static qkey_t key_states[256];
qkey_t *keys = key_states;
static field_t chat_text;
field_t *chatField = &chat_text, g_consoleField, historyEditLines[32];
int historyLine, nextHistoryLine;
static int console_size;
void *imp_g_console_char_height = &console_size, *imp_g_console_field_width = &console_size;
static qboolean chat_to_team, overstrike;
qboolean *chat_team = &chat_to_team, *key_overstrikeMode = &overstrike;
refexport_t re;
static qboolean any_down;
qboolean *anykeydown = &any_down;

static char commands[512];
static int now_ms = 1000, menu, console, cancelled, jump_running, said_next, menu_keys;

int Sys_Milliseconds(void) { return now_ms; }
void Cbuf_AddText(const char *text) { strcat(commands, text); }
int Com_sprintf(char *to, int size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(to, size, format, args);
    va_end(args);
    return length;
}
void Com_Printf(const char *format, ...) { (void)format; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int I_strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }
int R_HasPendingScreenshot(void) { return 0; }
qboolean UI_SetActiveMenu(int which) { menu = which; clients[0].keyCatchers |= 8; return 1; }
void UI_KeyEvent(int key, int down) { (void)key; menu_keys += down; }
qboolean UI_checkKeyExec(int key) { (void)key; return 1; }
void Con_ToggleConsole_f(void) { ++console; }
void Con_ToggleConsoleOutput(void) {}
int CG_KeyInterceptEvent(int key, qboolean down) { (void)key, (void)down; return 0; }
void Dvar_SetStringByName(const char *name, const char *value) { said_next += !strcmp(name, "nextdemo") && !*value; }
void CL_Gamepad_NoteKbmActive(void) {}

/* Jumps have a test of their own. */
const void *CL_DemoFacts(void) { return NULL; }
int CL_DemoLength(void) { return 0; }
int CL_DemoPosition(void) { return 0; }
static int skipped, list_ready;
int CL_DemoSkipLater(int msec) { skipped += msec; return !list_ready; }
const char *CL_DemoWaitingLine(void) { return jump_running ? "Reading the recording ..." : NULL; }
void CL_DemoSeekState(demoSeekState_t *state) { *state = (demoSeekState_t){ .running = jump_running }; }
int CL_DemoSeekCancel(void) { const int was = jump_running; jump_running = 0; cancelled += was; return was; }

/* ---- */

static void begin(int playing)
{
    CL_DemoBarReset();
    CL_BoxClose();
    memset(clients, 0, sizeof(clients));
    memset(clientConnections, 0, sizeof(clientConnections));
    memset(key_states, 0, sizeof(key_states));
    memset(boxHeld, 0, sizeof(boxHeld));
    cl_demoControl = (demoControl_t){ 0 };
    cls.vidConfig.width = 1280, cls.vidConfig.height = 720;
    clientConnections[0].state = CA_ACTIVE;
    clientConnections[0].demoplaying = playing;
    clientConnections[0].demofile = playing ? 3 : 0;
    keys['w'].binding = "+forward";
    keys['f'].binding = "+activate";
    keys['x'].binding = "+scores";
    keys['p'].binding = "screenshotJPEG";
    keys[0xaf].binding = "vstr f9"; /* F9 */
    *commands = 0;
    menu = console = cancelled = jump_running = said_next = menu_keys = asked = page_needs_click = page_told = 0;
    now_ms += 60000;
}

static char released[512];

/* What pressing a key adds to the command buffer; `released` holds what letting it go adds. */
static const char *press(int key)
{
    static char pressed[512];

    *commands = 0;
    CL_KeyEvent(key, 1, now_ms);
    strcpy(pressed, commands);
    *commands = 0;
    CL_KeyEvent(key, 0, now_ms);
    strcpy(released, commands);
    return pressed;
}

static void expect(const char *got, const char *expected)
{
    if (strcmp(got, expected)) {
        printf("got [%s], expected [%s]\n", got, expected);
        abort();
    }
}

static void test_match(void)
{
    /* In a match nothing of this takes a key. */
    begin(0);
    assert(strstr(press('w'), "+forward") && strstr(released, "-forward"));
    assert(strstr(press('f'), "+activate") && !menu);
    press(K_ESCAPE);
    assert(menu == 2 && !Host_RecordingWantsMouse() && !Host_RecordingPlays());
    Host_RecordingStarted(1);
    assert(!asked && !cl_demoControl.active);

    /* Nor in a timedemo, which has no player. */
    begin(1);
    clientConnections[0].isTimeDemo = 1;
    Host_RecordingStarted(1);
    assert(!asked && !cl_demoControl.active && !Host_RecordingPlays());
    expect(press(' '), "");
}

static void test_untouched(void)
{
    /* The bar's keys are the match's until a control is used; a stray key leaves for the menu, as on the desktop. */
    begin(1);
    expect(press('f'), "");
    assert(menu == 1 && said_next == 1);
    begin(1);
    expect(press(0xaf), "vstr f9\n"); /* a function key does what it is bound to */
    assert(!menu);
    begin(1);
    press('`');
    assert(console == 1 && !menu);
}

static void test_controlled(void)
{
    begin(1);
    CL_DemoControlStart();
    expect(press(' '), "demo_pause\n");
    expect(press('.'), "demo_step\n");
    expect(press('='), "demo_speed 2\n");
    expect(press('c'), "demo_camera follow\n");
    expect(press('f'), ""); /* a stray key neither ends it nor acts */
    expect(press('w'), "");
    assert(!menu);
    assert(strstr(press('x'), "+scores")); /* the scoreboard and a screenshot are let through */
    expect(press('p'), "screenshotJPEG\n");

    /* Held, a key counts once. */
    *commands = 0;
    CL_KeyEvent(' ', 1, now_ms);
    CL_KeyEvent(' ', 1, now_ms);
    CL_KeyEvent(' ', 0, now_ms);
    expect(commands, "demo_pause\n");

    /* Escape stops a jump first; held, it does no more than that. */
    jump_running = 1;
    CL_KeyEvent(K_ESCAPE, 1, now_ms);
    CL_KeyEvent(K_ESCAPE, 1, now_ms);
    CL_KeyEvent(K_ESCAPE, 0, now_ms);
    assert(cancelled == 1 && !menu);
    press(K_ESCAPE);
    assert(menu == 1);
    /* The menu has the keys now. */
    expect(press(' '), "");
    assert(menu_keys);
}

static void test_before_the_list(void)
{
    const char *lines[3];
    char text[160];

    /* The first controls used, while nothing is known of the recording: none is lost. */
    begin(1);
    bar.shown = 1, bar.shownUntil = now_ms + 5000;
    skipped = 0;
    keys[K_SHIFT].down = 1;
    expect(press(0x9d), "demo_round next\n");
    expect(press(0x9c), "demo_round previous\n");
    keys[K_SHIFT].down = 0;
    expect(press(0x9d), "");
    assert(skipped == BAR_STEP_MSEC);
    press(0x9c);
    press(0x9c);
    assert(skipped == -BAR_STEP_MSEC);
    /* Watch Again at the end of a recording whose list was never wanted. */
    cl_demoControl.ended = 1;
    expect(press(' '), "demo_seek 0\n");
    cl_demoControl.ended = 0;

    /* The line says so after a moment. */
    jump_running = 1;
    bar.beforeJump = now_ms - BAR_JUMP_LINE_MSEC + 1;
    assert(!Bar_Notice(lines, text, sizeof(text)));
    bar.beforeJump = now_ms - BAR_JUMP_LINE_MSEC;
    assert(Bar_Notice(lines, text, sizeof(text)) == 1 && !strcmp(lines[0], "Reading the recording ..."));
}

static void test_free_camera(void)
{
    begin(1);
    CL_DemoControlStart();
    assert(!Host_RecordingWantsMouse());
    cl_demoControl.cameraMode = DEMO_CAMERA_FREE;
    assert(CL_DemoCameraMode() == DEMO_CAMERA_FREE && Host_RecordingWantsMouse());
    expect(press('w'), ""); /* it flies */
    assert(!menu);

    /* Escape frees the mouse and shows the bar; the next one is the menu's. */
    press(K_ESCAPE);
    assert(!menu && CG_DemoBarShown() && !Host_RecordingWantsMouse());
    press(K_ESCAPE);
    assert(menu == 1 && !Host_RecordingWantsMouse());
    clients[0].keyCatchers = 0;

    /* The bar goes by itself, and the camera has the mouse again. */
    now_ms += 60000;
    assert(!CG_DemoBarShown() && Host_RecordingWantsMouse());
    press(BAR_K_MOUSE2);
    assert(CG_DemoBarShown() && !Host_RecordingWantsMouse());
}

static void test_capture(void)
{
    /* A match: what the game wants, and nothing told. */
    begin(0);
    assert(Host_RecordingCapture(1) == 1 && Host_RecordingCapture(0) == 0 && !page_told);
    /* A recording: only the free camera, told once and before the mouse is asked for. */
    begin(1);
    assert(!Host_RecordingCapture(1) && !page_told);
    cl_demoControl.cameraMode = DEMO_CAMERA_FREE;
    assert(Host_RecordingCapture(1) == 1 && page_camera && Host_RecordingCapture(1) == 1 && page_told == 1);
    assert(!Host_RecordingCapture(0) && !page_camera && page_told == 2); /* the window lost the keyboard */
    assert(Host_RecordingCapture(1) == 1 && page_told == 3);
    begin(0); /* the recording ended */
    assert(Host_RecordingCapture(1) == 1 && !page_camera);
}

static void test_pointer(void)
{
    begin(1);
    CL_DemoBarMouseTo(320, 240); /* where it is already */
    assert(!CG_DemoBarShown());
    CL_DemoBarMouseTo(100, 200);
    assert(CG_DemoBarShown() && bar.x == 200.0f && bar.y == 300.0f);
}

static void test_first_click(void)
{
    /* From the page, without a click yet: held at the first picture, and counted as controlled. */
    begin(1);
    page_needs_click = 1;
    Host_RecordingStarted(1);
    assert(asked == 1 && cl_demoControl.active && cl_demoControl.paused);
    Host_RecordingCapture(0);
    assert(cl_demoControl.paused);
    cod2_web_watch();
    Host_RecordingCapture(0);
    assert(!cl_demoControl.paused);
    /* Only once: a pause later is the player's. */
    cl_demoControl.paused = 1;
    cod2_web_watch();
    Host_RecordingCapture(0);
    assert(cl_demoControl.paused);

    /* The page had its click: it plays, and a stray key does not leave. */
    begin(1);
    Host_RecordingStarted(1);
    assert(asked == 1 && cl_demoControl.active && !cl_demoControl.paused);
    expect(press('f'), "");
    assert(!menu);

    /* An old click does not start the next recording. */
    cod2_web_watch();
    begin(1);
    page_needs_click = 1;
    Host_RecordingStarted(1);
    Host_RecordingCapture(0);
    assert(cl_demoControl.paused);

    /* From the game's own menu: as it was. */
    begin(1);
    page_needs_click = 1;
    Host_RecordingStarted(0);
    assert(!asked && !cl_demoControl.active && !cl_demoControl.paused);
}

static void test_leave(void)
{
    begin(1);
    CL_DemoStarted(1);
    CL_DemoLeave_f(); /* back to the page the recording was started from */
    expect(commands, "quit\n");
}

int main(void)
{
    test_match();
    test_untouched();
    test_controlled();
    test_before_the_list();
    test_free_camera();
    test_capture();
    test_pointer();
    test_first_click();
    test_leave();
    return 0;
}
