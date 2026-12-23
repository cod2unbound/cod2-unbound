/* The player for recordings in the browser. The bar, the jumps and the cameras are the desktop's
 * (cl_demo_*.c, cg_demo_*.c). This file gives them the browser's keys, mouse and first click. */
#include "common_types.h"
#include "imports.h"
#include "cod2_host.h"
#include "PC/client_mp/cl_box.h"
#include "PC/client_mp/cl_demo_control.h"
#include "PC/client_mp/cl_demo_seek.h"
#include "PC/cgame_mp/cg_demo_bar.h"
#include "PC/cgame_mp/cg_demo_camera.h"
#include <emscripten/emscripten.h>
#include <stdatomic.h>

extern clientConnection_t clientConnections[1];
extern clientActive_t clients[1];
extern qkey_t *keys;
extern qboolean UI_SetActiveMenu(int menu);
extern void Dvar_SetStringByName(const char *name, const char *value);

enum { PLAYER_K_ESCAPE = 0x1b, PLAYER_K_F1 = 0xa7, PLAYER_K_F15 = 0xb5, PLAYER_K_MOUSE1 = 0xc8, PLAYER_K_MOUSE2 = 0xc9 };

/* Set by the page's thread, read by the game's. */
static atomic_int clicked;
static int held;

int Host_RecordingPlays(void)
{
    return clientConnections[0].demoplaying && !clientConnections[0].isTimeDemo;
}

/* Only the free camera needs the mouse to itself, and only while neither the bar nor a menu is there. The bar has
 * a pointer of its own, which follows the free mouse. */
int Host_RecordingWantsMouse(void)
{
    return Host_RecordingPlays() && !clients[0].keyCatchers && CL_DemoCameraMode() == DEMO_CAMERA_FREE &&
           !CG_DemoBarShown();
}

/* A recording that the page started counts as controlled from its first picture. So a stray key cannot leave it
 * for the main menu, and its end offers to watch again or to leave for the page it was started from. A page gets
 * sound and the mouse only after a click: until then the recording waits at that picture. */
void Host_RecordingStarted(int withGame)
{
    held = 0;
    atomic_store(&clicked, 0);
    if (!withGame || !Host_RecordingPlays())
        return;
    CL_DemoControlStart();
    held = MAIN_THREAD_EM_ASM_INT({ return Module['recordingStarted']?.() ? 1 : 0; });
    cl_demoControl.paused = held;
}

EMSCRIPTEN_KEEPALIVE void cod2_web_watch(void)
{
    atomic_store(&clicked, 1);
}

int Host_RecordingCapture(int wanted)
{
    static int told;
    const int camera = wanted && Host_RecordingWantsMouse();

    if (held && atomic_load(&clicked)) {
        held = 0;
        cl_demoControl.paused = 0;
    }
    /* The page asks for the mouse without a click then, and says how to free it. */
    if (camera != told) {
        told = camera;
        MAIN_THREAD_EM_ASM({ Module['recordingCamera']?.(!!$0); }, camera);
    }
    return Host_RecordingPlays() ? camera : wanted;
}

/* The order of the desktop's CL_KeyEvent, for the keys that mean something else in a recording. */
int Host_RecordingKey(int key, int down, int repeated, unsigned int time)
{
    const char *binding = keys[key].binding;

    if (!Host_RecordingPlays())
        return 0;
    if (CL_DemoBarKeyEvent(key, down, repeated) || CL_BoxKeyEvent(key, down, repeated, time))
        return 1;
    if (key == '`' || key == '~')
        return 0;
    if (repeated)
        return key == PLAYER_K_ESCAPE; /* held, it was meant for what its press did */
    if (key == PLAYER_K_ESCAPE) {
        if (!down)
            return 0;
        if (CL_DemoSeekCancel())
            return 1;
        /* The browser frees the mouse with this key. As a right click it shows the bar; the next one is the menu's. */
        return Host_RecordingWantsMouse() && CL_DemoBarKeyEvent(PLAYER_K_MOUSE2, 1, 0);
    }
    if ((key < PLAYER_K_F1 || key > PLAYER_K_F15) && CL_DemoCameraKey(key, down, binding))
        return 1;
    if (!down || (key > 0x7f && key != PLAYER_K_MOUSE1) || clients[0].keyCatchers ||
        clientConnections[0].state != CA_ACTIVE)
        return 0;
    /* A recording that is being controlled does not end with a stray key. */
    if (CL_DemoBarUsed())
        return !CL_DemoBarPasses(binding);
    Dvar_SetStringByName("nextdemo", "");
    UI_SetActiveMenu(1);
    return 1;
}
