/* The main menu while a map runs. A match closes it, because the page has its own way in and
 * out. Over a recording it is the menu that Escape opens, and it has to stay. */
#include "PC/client_mp/cl_scrn_mp.c"
#undef NDEBUG
#include <assert.h>

static clientStatic_t client = {.uiStarted = 1};
static clientActive_t active;
static clientConnection_t connection;
static clientActive_t *activePointer = &active;
static clientConnection_t *connectionPointer = &connection;
static refexport_t renderer;
static dvar_t zero;
const dvar_t *net_showprofile = &zero;
void *imp_re = &renderer, *imp_cls = &client, *imp_cl = &activePointer, *imp_clc = &connectionPointer;
static vec4_t black;
void *imp_colorBlack = black;
int g_cginit_loading;
static int menu, views, pictures;

static void nothing(void) {}
static void nothingInt(int side) {}
static void clearScreen(int which, const vec_t *color, float depth, int stencil) {}

void CL_ClearScene(void) {}
void CL_ResetSkeletonCache(int flags) {}
void CL_DemoBarDraw(void) {}
void Com_Printf(const char *format, ...) {}
void Con_DrawConsole(void) {}
void UI_DrawConnectScreen(void) {}
void UI_UpdateTime(int time) {}
Bool Sys_IsMainThread(void) { return 1; }
int Host_PageHidden(void) { return 0; }
int Host_MenuFrameReady(void) { return 1; }
int UI_GetActiveMenu(void) { return menu; }
int UI_IsFullscreen(void) { return menu == 1; }
void UI_Refresh(void) { ++pictures; }
qboolean UI_SetActiveMenu(int wanted)
{
    menu = wanted;
    active.keyCatchers = wanted ? 8 : 0;
    return 1;
}
int CG_DrawActiveFrame(int time, int render, int side, int size, int demo)
{
    views += render;
    return 1;
}

/* One frame with the menu open. 1: it is still there and was drawn. */
static int stays(int state, int recording)
{
    connection.state = state;
    connection.demoplaying = recording;
    UI_SetActiveMenu(1);
    pictures = views = 0;
    SCR_UpdateFrame();
    assert(menu != 1 || pictures == 1);
    return menu == 1;
}

int main(void)
{
    void (**functions)(void) = (void (**)(void))&renderer;

    for (unsigned i = 0; i < sizeof(renderer) / sizeof(*functions); ++i)
        functions[i] = nothing;
    renderer.ClearScreen = clearScreen;
    *(void **)((byte *)&renderer + 0xb8) = nothingInt;

    assert(stays(CA_ACTIVE, 1) && views == 1); /* the recording's picture is behind it */
    assert(!stays(CA_ACTIVE, 0));
    for (int state = CA_CONNECTING; state < CA_ACTIVE; ++state)
        assert(!stays(state, 0) && !stays(state, 1)); /* loading a recording closes it too */
    return 0;
}
