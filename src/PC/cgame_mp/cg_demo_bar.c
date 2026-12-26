/* The control bar over a recording. See cg_demo_bar.h; places and marks are in cg_demo_bar_layout.c.
 *
 * It looks like the game's menus because it is drawn with their pictures. These are looked up by name in the
 * player's own files; when a mod has none of that name, plain fills and lines stand in. */
#include "common_types.h"
#if COD2_RECONCILED && !defined(DEDICATED)
#    include "imports.h"
#    include "headers/PC/cgame_mp/cg_local.h"
#    include "PC/client_mp/cl_box.h"
#    include "PC/client_mp/cl_demo_control.h"
#    include "PC/client_mp/cl_demo_seek.h"
#    include "cg_demo_bar.h"
#    include "cg_demo_bar_layout.h"
#    include "cg_demo_camera.h"

#    include <math.h>
#    include <stdarg.h>
#    include <stdio.h>
#    include <string.h>

extern clientConnection_t clientConnections[1];
extern clientActive_t clients[1];
extern clientStatic_t cls;
extern refexport_t re;
extern qkey_t *keys;
extern const dvar_t *com_sv_running;
extern displayContextDef_t cgDC;

extern int Sys_Milliseconds(void);
extern int SEH_GetCurrentLanguage(void);
extern const char *SEH_StringEd_GetString(const char *reference);
extern void Cbuf_AddText(const char *text);
extern int I_stricmp(const char *a, const char *b);
extern int I_strnicmp(const char *a, const char *b, size_t n);
extern char *Key_KeynumToString(int keynum, qboolean translate);
extern MaterialHandle CL_RegisterMaterialNoMip(const char *name, int imageTrack);
extern void CL_DrawStretchPicPhysical(float x, float y, float w, float h, float s1, float t1, float s2, float t2, const vec_t *color, MaterialHandle material);
extern void CL_DrawQuadPic(int (*verts)[16][4], const vec_t *color, MaterialHandle material);
extern int CL_TextWidth(const char *text, int maxChars, FontHandle font);
extern float CL_NormalizedTextScale(FontHandle font, float scale);
extern void CL_DrawTextPhysical(const char *text, int maxChars, FontHandle font, float x, float y, float xScale, float yScale, const vec_t *color, int style);
extern FontHandle UI_GetFontHandle(int fontEnum, float scale);
extern const char *UI_GetMapDisplayName(const char *map);
extern float GetVirtualHeightFromRealHeight(float height);
extern void CalcScreenPlacement(float *x, float *y, float *w, float *h, int horzAlign, int vertAlign);
extern int BG_FindWeaponIndexForName(const char *name);
extern WeaponDef *BG_GetWeaponDef(int weapon);
#    if !defined(COD2_GFX_DLL)
extern int R_HasPendingScreenshot(void);
#    else
static int R_HasPendingScreenshot(void)
{
    return 0;
}
#    endif

enum {
    BAR_HIDE_MSEC = 3000,
    BAR_FREE_LINES_MSEC = 8000,
    BAR_JUMP_LINE_MSEC = 300, /* a shorter jump says nothing */
    BAR_FONT = 1,
    BAR_SHADOWED = 3,
    BAR_MENU_IMAGES = 3,
    BAR_K_TAB = 0x09,
    BAR_K_SHIFT = 0xa0,
    BAR_K_MOUSE1 = 0xc8,
    BAR_K_MOUSE2 = 0xc9
};

#    define BAR_TEXT 11.0f
#    define BAR_LINE 14.0f /* of text */

static const vec4_t barWhite = { 1.0f, 1.0f, 1.0f, 1.0f };
static const vec4_t barDim = { 1.0f, 1.0f, 1.0f, 0.66f };
static const vec4_t barOff = { 1.0f, 1.0f, 1.0f, 0.32f };
static const vec4_t barHot = { 0.98f, 0.827f, 0.58f, 1.0f };
static const vec4_t barTitle = { 0.96f, 0.66f, 0.04f, 0.9f };
static const vec4_t barBomb = { 0.96f, 0.66f, 0.04f, 1.0f };
static const vec4_t barPlayed = { 0.79f, 0.66f, 0.44f, 1.0f };
static const vec4_t barBlack = { 0.02f, 0.02f, 0.02f, 1.0f };
static const vec4_t barLine = { 0.9f, 0.9f, 0.906f, 0.88f };

static struct {
    int shownUntil, shown; /* shown: the time in shownUntil counts */
    int pointerKnown;
    float x, y; /* real pixels */
    int menu, keysPanel;
    int hudHidden;
    int scores; /* Tab is held */
    int endBox; /* the box of this end has been opened */
    demoCameraMode_t mode;
    int freeLines, freeLinesUntil;
    int speedLine, speedLineUntil;
    int beforeJump; /* the last frame without a jump: the first part of one draws nothing */
} bar;
static int barToldFree; /* once per start of the game */

static barLayout_t barAt;
static struct {
    MaterialHandle white, track, knob, left, right, box, gold, pointer; /* NULL: the running mod has none */
} barPicture;

static const struct {
    unsigned int speed; /* as in cl_demoControl */
    const char *name;
} barSpeeds[] = { { 2, "0.1" }, { 5, "0.25" }, { 10, "0.5" }, { 20, "1" }, { 40, "2" }, { 80, "4" } };

/* ---- When it is there ------------------------------------------------------------------------------- */

static int Bar_Allowed(void)
{
    const clientConnection_t *conn = &clientConnections[0];

    return conn->demoplaying && conn->demofile && !conn->isTimeDemo && com_sv_running && !com_sv_running->current.enabled &&
           (conn->state == CA_ACTIVE || (cl_demoControl.seeking && conn->state == CA_PRIMED));
}

static int Bar_Shown(void)
{
    if (!Bar_Allowed() || clients[0].keyCatchers || R_HasPendingScreenshot())
        return 0;
    /* The list of keys stays while it is read. */
    return cl_demoControl.ended || bar.keysPanel || (bar.shown && bar.shownUntil - Sys_Milliseconds() > 0);
}

static int Bar_Free(void)
{
    return CL_DemoCameraMode() == DEMO_CAMERA_FREE;
}

static void Bar_Show(void)
{
    bar.shown = 1;
    bar.shownUntil = Sys_Milliseconds() + BAR_HIDE_MSEC;
    if (Bar_Free())
        CL_DemoCameraSetPointer(1);
}

static void Bar_Hide(void)
{
    bar.shown = bar.menu = bar.keysPanel = 0;
    if (!cl_demoControl.ended)
        CL_DemoCameraSetPointer(0);
}

int CL_DemoBarWantsFacts(void)
{
    return Bar_Allowed() && (cl_demoControl.active || bar.shown);
}

int CL_DemoBarUsed(void)
{
    return clientConnections[0].demoplaying && !clientConnections[0].isTimeDemo && cl_demoControl.active;
}

int CL_DemoBarPasses(const char *binding)
{
    return binding && (!I_stricmp(binding, "+scores") || !I_strnicmp(binding, "screenshot", 10));
}

void CL_DemoBarReset(void)
{
    if (bar.endBox)
        CL_BoxClose();
    memset(&bar, 0, sizeof(bar));
    memset(&barAt, 0, sizeof(barAt)); /* it points into the facts, which go with the recording */
}

/* ---- The lower HUD ----------------------------------------------------------------------------------- */

/* Compass, ammunition, grenades and stance are not drawn while the bar is there, nor what a mod puts in their
 * place: whatever has its middle below the top of the bar's fade. Above 1080 lines the bar grows more slowly
 * than the HUD, so this also goes by the part of the screen's height at which the grenades begin. A thing goes
 * by its place in real pixels, never by its name, and nothing is changed in it. */
#    define HUD_LOWER 0.76f

int CG_DemoBarHides(float top, float height)
{
    return Bar_Shown() && barAt.height && top + height * 0.5f > fminf(barAt.fadeTop, barAt.height * HUD_LOWER);
}

int CG_DemoBarShown(void)
{
    return Bar_Shown();
}

int CG_DemoBarHidesItem(const struct displayContextDef_s *dc, const void *rect)
{
    const rectDef_t *from = rect;
    float x, y, w, h;

    /* The menus paint with the same functions, but with a context of their own. */
    if (dc != (const struct displayContextDef_s *)&cgDC || !clientConnections[0].demoplaying)
        return 0;
    x = from->x;
    y = from->y;
    w = from->w;
    h = from->h;
    CalcScreenPlacement(&x, &y, &w, &h, from->horzAlign, from->vertAlign);
    return CG_DemoBarHides(y, h);
}

int CG_DemoBarHudHidden(void)
{
    return bar.hudHidden && Bar_Allowed();
}

/* ---- What a control does ----------------------------------------------------------------------------- */

static const demoFacts_t *Bar_Facts(void)
{
    return CL_DemoFacts();
}

static int Bar_Position(void)
{
    demoSeekState_t jump;

    if (cl_demoControl.seeking) {
        CL_DemoSeekState(&jump);
        return jump.from;
    }
    return cl_demoControl.ended ? CL_DemoLength() : CL_DemoPosition();
}

static void Bar_Command(const char *format, ...)
{
    char text[64];
    va_list args;

    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    Cbuf_AddText(text);
}

static void Bar_Go(int64_t time)
{
    const int length = CL_DemoLength();

#if COD2_HOSTED
    if (!Bar_Facts() && !time)
        Bar_Command("demo_seek 0\n"); /* waits for the list, as every jump there */
#endif
    if (!Bar_Facts() || !length)
        return;
    Bar_Command("demo_seek %d\n", time < 0 ? 0 : time > length ? length
                                                               : (int)time);
}

static void Bar_WatchAgain(void)
{
    Bar_Go(0);
    if (cl_demoControl.paused)
        Bar_Command("demo_pause\n");
}

static void Bar_Skip(int msec)
{
    demoSeekState_t jump;

#if COD2_HOSTED
    if (CL_DemoSkipLater(msec))
        return;
#endif
    /* Two presses are ten seconds, also when the first jump is not there yet. */
    CL_DemoSeekState(&jump);
    Bar_Go((int64_t)(jump.running ? jump.to : Bar_Position()) + msec);
}

static unsigned int Bar_SpeedIndex(void)
{
    const unsigned int speed = cl_demoControl.active ? cl_demoControl.speed : 20;
    unsigned int i = 0;

    while (i + 1 < sizeof(barSpeeds) / sizeof(barSpeeds[0]) && barSpeeds[i].speed < speed)
        ++i;
    return i;
}

static void Bar_Speed(int step)
{
    const int index = (int)Bar_SpeedIndex() + step;

    if (index < 0 || index >= (int)(sizeof(barSpeeds) / sizeof(barSpeeds[0])))
        return;
    Bar_Command("demo_speed %s\n", barSpeeds[index].name);
    bar.speedLine = 1;
    bar.speedLineUntil = Sys_Milliseconds() + BAR_HIDE_MSEC;
}

static void Bar_Camera(demoCameraMode_t mode)
{
    static const char *const names[] = { "player", "follow", "free" };
    Bar_Command("demo_camera %s\n", names[mode]);
}

static int Bar_HasRounds(void)
{
    const demoFacts_t *facts = Bar_Facts();
    return !facts || facts->roundCount > 0;
}

static void Bar_Press(barControl_t control, int byKey)
{
    /* Any of them is the first use of a control. */
    CL_DemoControlStart();
    if (control != BAR_CAMERA)
        bar.menu = 0;

    switch (control) {
    case BAR_CAMERA:
        if (byKey)
            Bar_Camera((demoCameraMode_t)((CL_DemoCameraMode() + 1) % 3));
        else {
            bar.menu = !bar.menu;
            bar.keysPanel = 0;
        }
        break;
    case BAR_PLAYER_PREVIOUS:
        Bar_Command("demo_follow previous\n");
        break;
    case BAR_PLAYER_NEXT:
        Bar_Command("demo_follow next\n");
        break;
    case BAR_ROUND_PREVIOUS:
    case BAR_ROUND_NEXT:
        if ((COD2_HOSTED || Bar_Facts()) && Bar_HasRounds())
            Bar_Command("demo_round %s\n", control == BAR_ROUND_NEXT ? "next" : "previous");
        break;
    case BAR_BACK:
        Bar_Skip(-BAR_STEP_MSEC);
        break;
    case BAR_FORWARD:
        Bar_Skip(BAR_STEP_MSEC);
        break;
    case BAR_PLAY:
        if (cl_demoControl.ended)
            Bar_WatchAgain();
        else
            Bar_Command("demo_pause\n");
        break;
    case BAR_STEP:
        Bar_Command("demo_step\n");
        break;
    case BAR_SLOWER:
        Bar_Speed(-1);
        break;
    case BAR_FASTER:
        Bar_Speed(1);
        break;
    case BAR_HUD:
        bar.hudHidden = !bar.hudHidden;
        break;
    case BAR_KEYS:
        bar.keysPanel = !bar.keysPanel;
        break;
    case BAR_LEAVE:
        Bar_Command("demo_leave\n");
        break;
    case BAR_SCORES: /* the last scoreboard the recording holds; the key's own command would ask a server */
        bar.scores = 1;
        cg->showScores = 1;
        break;
    default:
        break;
    }
}

static void Bar_EndAnswer(int button)
{
    /* bar.endBox stays until the end is left, or the box would come back before that. */
    if (button == 0)
        Bar_WatchAgain();
    else
        Bar_Command("demo_leave\n");
}

/* ---- Pointer and keys -------------------------------------------------------------------------------- */

static void Bar_PointerMoved(void)
{
    const float width = (float)cls.vidConfig.width, height = (float)cls.vidConfig.height;

    bar.x = fminf(width - 1.0f, fmaxf(0.0f, bar.x));
    bar.y = fminf(height - 1.0f, fmaxf(0.0f, bar.y));
    if (Bar_Free() && !Bar_Shown())
        return;
    /* At once, not only when it is drawn: where frames are slow, the click comes in the same one. */
    CL_BoxPointer(bar.x * 640.0f / width, bar.y * 480.0f / height);
    Bar_Show();
}

static int Bar_MouseIsOurs(void)
{
    if (!Bar_Allowed() || clients[0].keyCatchers)
        return 0;
    if (!bar.pointerKnown) {
        bar.pointerKnown = 1;
        bar.x = cls.vidConfig.width * 0.5f;
        bar.y = cls.vidConfig.height * 0.5f;
    }
    /* In the free camera the mouse looks around until a right click calls the bar. */
    return !Bar_Free() || Bar_Shown();
}

void CL_DemoBarMouse(int dx, int dy)
{
    const float speed = fmaxf(1.0f, cls.vidConfig.height / 720.0f);

    if ((!dx && !dy) || !Bar_MouseIsOurs())
        return;
    bar.x += dx * speed;
    bar.y += dy * speed;
    Bar_PointerMoved();
}

void CL_DemoBarMouseTo(int x, int y)
{
    const float toX = x * cls.vidConfig.width / 640.0f, toY = y * cls.vidConfig.height / 480.0f;

    if (!Bar_MouseIsOurs() || (toX == bar.x && toY == bar.y))
        return;
    bar.x = toX;
    bar.y = toY;
    Bar_PointerMoved();
}

/* The panels stand 14 units above the bar. */
#    define MENU_ROW 18.0f
#    define MENU_ROWS 3
#    define PANEL_ABOVE 14.0f

static float Bar_MenuTop(void) /* of the first row */
{
    return barAt.top - (PANEL_ABOVE + 6.0f + MENU_ROWS * MENU_ROW) * barAt.unit;
}

static float Bar_MenuWidth(void);

static int Bar_MenuRowAt(float x, float y)
{
    const float row = (y - Bar_MenuTop()) / (MENU_ROW * barAt.unit);

    if (!bar.menu || x >= Bar_MenuWidth() || row < 0.0f || row >= MENU_ROWS)
        return -1;
    return (int)row;
}

/* 0: it was a click on the picture, and nothing has been used yet. */
static int Bar_Click(void)
{
    const barControl_t control = DemoBar_ControlAt(&barAt, bar.x, bar.y);
    const int row = Bar_MenuRowAt(bar.x, bar.y);

    if (row >= 0) {
        CL_DemoControlStart();
        Bar_Camera((demoCameraMode_t)row);
        bar.menu = 0;
    } else if (control != BAR_NONE) {
        Bar_Press(control, 0);
    } else if (DemoBar_OnTrack(&barAt, bar.x, bar.y)) {
        CL_DemoControlStart();
        bar.menu = 0;
        Bar_Go(DemoBar_ClickTime(&barAt, bar.x));
    } else if (bar.y >= barAt.top) {
        bar.menu = 0;
    } else if (cl_demoControl.ended) {
        return 0; /* the box is there */
    } else if (bar.menu) {
        bar.menu = 0;
    } else if (Bar_Free()) {
        Bar_Hide(); /* the mouse goes back to the camera */
        return 1;
    } else {
        return cl_demoControl.active;
    }
    Bar_Show();
    return 1;
}

int CL_DemoBarKeyEvent(int key, int down, int repeated)
{
    barControl_t control;
    int shown;

    if (!down) {
        if (key != BAR_K_TAB || !bar.scores)
            return 0;
        bar.scores = 0;
        if (Bar_Allowed()) {
            cg->showScores = 0;
            cg->scoreFadeTime = 0; /* a paused clock would never fade it out */
        }
        return 1;
    }
    if (!Bar_Allowed() || clients[0].keyCatchers)
        return 0;
    shown = Bar_Shown();
    if (key == BAR_K_MOUSE1)
        return shown && (repeated || Bar_Click());
    if (key == BAR_K_MOUSE2) {
        if (!Bar_Free())
            return 0;
        if (!repeated)
            Bar_Show();
        return 1;
    }
    control = DemoBar_KeyControl(key, keys[BAR_K_SHIFT].down, Bar_Free());
    if (control == BAR_NONE || !DemoBar_TakesKeys(cl_demoControl.active, shown))
        return 0;
    if (!repeated) {
        Bar_Press(control, 1);
        if (shown)
            Bar_Show();
    }
    return 1;
}

/* ---- Drawing ----------------------------------------------------------------------------------------- */

static float U(float units)
{
    return units * barAt.unit;
}

static MaterialHandle Bar_Picture(const char *name)
{
    MaterialHandle picture = CL_RegisterMaterialNoMip(name, BAR_MENU_IMAGES);
    return re.Material_IsDefault(picture) ? NULL : picture;
}

static void Bar_Pictures(void)
{
    /* Asked for by name each time: a change of the display makes the handles anew. */
    barPicture.white = CL_RegisterMaterialNoMip("white", BAR_MENU_IMAGES);
    barPicture.track = Bar_Picture("ui/assets/slider2.tga");
    barPicture.knob = Bar_Picture("ui/assets/sliderbutt_1");
    barPicture.left = Bar_Picture("ui/assets/scrollbar_arrow_left.tga");
    barPicture.right = Bar_Picture("ui/assets/scrollbar_arrow_right.tga");
    barPicture.box = Bar_Picture("popmenu_bg");
    barPicture.gold = Bar_Picture("popmenu_goldline");
    barPicture.pointer = Bar_Picture("ui/assets/3_cursor3");
}

static void Bar_Rect(float x, float y, float w, float h, const vec_t *color)
{
    if (w > 0.0f && h > 0.0f)
        CL_DrawStretchPicPhysical(x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, color, barPicture.white);
}

static void Bar_Part(MaterialHandle picture, float x, float y, float w, float h, float s0, float s1, const vec_t *color)
{
    if (w > 0.0f && h > 0.0f)
        CL_DrawStretchPicPhysical(x, y, w, h, s0, 0.0f, s1, 1.0f, color, picture);
}

static void Bar_Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, const vec_t *color)
{
    vec2_t corners[4] = { { x0, y0 }, { x1, y1 }, { x2, y2 }, { x3, y3 } };
    CL_DrawQuadPic((int (*)[16][4])(void *)corners, color, barPicture.white);
}

/* Points right when w is positive, left when it is negative; x is its flat side. */
static void Bar_Triangle(float x, float y, float w, float h, const vec_t *color)
{
    if (w > 0.0f)
        Bar_Quad(x, y, x + w, y + h * 0.5f, x + w, y + h * 0.5f, x, y + h, color);
    else
        Bar_Quad(x + w, y + h * 0.5f, x, y, x, y + h, x + w, y + h * 0.5f, color);
}

static FontHandle Bar_Font(float size)
{
    return UI_GetFontHandle(BAR_FONT, GetVirtualHeightFromRealHeight(U(size)) / 48.0f);
}

/* In units. */
static float Bar_TextWidth(const char *text, float size)
{
    FontHandle font = Bar_Font(size);
    return (float)CL_TextWidth(text, 0x7fffffff, font) * CL_NormalizedTextScale(font, size / 48.0f);
}

/* x in pixels; top is that of a line of text `line` units high. */
static void Bar_Text(const char *text, float x, float top, float size, float line, const vec_t *color)
{
    FontHandle font = Bar_Font(size);
    const float scale = CL_NormalizedTextScale(font, size / 48.0f);
    const float baseline = top + U((line - size * 1.136f) * 0.5f + size * 0.917f);

    CL_DrawTextPhysical(text, 0x7fffffff, font, __builtin_rintf(x), __builtin_rintf(baseline), U(scale), U(scale), color,
                        BAR_SHADOWED);
}

static void Bar_Centered(const char *text, float center, float top, float size, float line, const vec_t *color)
{
    Bar_Text(text, center - U(Bar_TextWidth(text, size)) * 0.5f, top, size, line, color);
}

/* As much of the text as is `most` units wide. */
static void Bar_Cut(char *out, int size, const char *text, float most)
{
    snprintf(out, (size_t)size, "%s", text);
    for (size_t length = strlen(out); length && Bar_TextWidth(out, BAR_TEXT) > most + 0.01f;) {
        out[--length] = '\0';
        if (length && out[length - 1] == '^')
            out[--length] = '\0';
    }
}

/* The menus' soft black; s0 and s1 say which part of the picture. */
static void Bar_Soft(float x, float y, float w, float h, float s0, float s1)
{
    static const vec4_t plain = { 0.0f, 0.0f, 0.0f, 0.86f };

    if (barPicture.box)
        Bar_Part(barPicture.box, x, y, w, h, s0, s1, barWhite);
    else
        Bar_Rect(x, y, w, h, plain);
}

/* The gold line with its middle at y. */
static void Bar_Gold(float x, float y, float w, float s0, float s1)
{
    const float high = U(24.0f);

    if (!barPicture.gold) {
        Bar_Rect(x, y - U(0.5f), w, fmaxf(1.0f, U(1.0f)), barHot);
    } else if (w >= (s1 - s0) * 512.0f) {
        Bar_Part(barPicture.gold, x, y - high * 0.5f, w, high, s0, s1, barWhite);
    } else {
        /* The picture is 512 wide and its line two high. Squeezed, a smaller copy of it is taken, in which the
         * line is a blur. So only the solid middle is used, at its own scale, and the ends fade in steps. */
        enum { STEPS = 10 };
        const float end = w * 0.3f, step = end / STEPS;
        const float left = s0 == 0.0f ? end : 0.0f, right = s1 == 1.0f ? end : 0.0f, middle = w - left - right;
        for (int i = 0; i < STEPS; ++i) {
            const vec4_t color = { 1.0f, 1.0f, 1.0f, (i + 0.5f) / STEPS };
            const float s = 0.5f + step / 512.0f;
            if (left > 0.0f)
                Bar_Part(barPicture.gold, x + i * step, y - high * 0.5f, step, high, 0.5f, s, color);
            if (right > 0.0f)
                Bar_Part(barPicture.gold, x + w - (i + 1) * step, y - high * 0.5f, step, high, 0.5f, s, color);
        }
        Bar_Part(barPicture.gold, x + left, y - high * 0.5f, middle, high, 0.25f, 0.25f + middle / 512.0f, barWhite);
    }
}

static void Bar_Knob(float x, float alpha)
{
    const float w = U(10.0f), h = U(10.0f), y = barAt.trackY + (barAt.trackHeight - h) * 0.5f;
    const vec4_t color = { 1.0f, 1.0f, 1.0f, alpha };

    if (barPicture.knob) {
        /* The round knob is the middle half of its picture. */
        CL_DrawStretchPicPhysical(x - w * 0.5f, y, w, h, 0.0f, 0.25f, 1.0f, 0.75f, color, barPicture.knob);
    } else {
        const vec4_t plain = { 0.8f, 0.8f, 0.8f, alpha };
        const float cx = w * 0.29f, cy = h * 0.29f;
        Bar_Rect(x - w * 0.5f, y + cy, w, h - 2.0f * cy, plain);
        Bar_Quad(x - w * 0.5f + cx, y, x + w * 0.5f - cx, y, x + w * 0.5f, y + cy, x - w * 0.5f, y + cy, plain);
        Bar_Quad(x - w * 0.5f, y + h - cy, x + w * 0.5f, y + h - cy, x + w * 0.5f - cx, y + h, x - w * 0.5f + cx, y + h, plain);
    }
}

static void Bar_Track(const barSpan_t *span)
{
    static const vec4_t fill = { 0.78f, 0.78f, 0.78f, 0.16f }, edge = { 0.84f, 0.84f, 0.84f, 0.62f };
    const float w = span->x1 - span->x0, y = barAt.trackY, h = barAt.trackHeight;
    const float cap = fminf(U(8.0f), w * 0.5f), dot = fmaxf(1.0f, U(0.7f));

    if (barPicture.track) {
        /* Its ends as they are, only its middle stretched. */
        Bar_Part(barPicture.track, span->x0, y, cap, h, 0.0f, 0.125f, barWhite);
        Bar_Part(barPicture.track, span->x0 + cap, y, w - 2.0f * cap, h, 0.125f, 0.875f, barWhite);
        Bar_Part(barPicture.track, span->x1 - cap, y, cap, h, 0.875f, 1.0f, barWhite);
        return;
    }
    Bar_Rect(span->x0, y, w, h, fill);
    Bar_Rect(span->x0, y, w, dot, edge);
    Bar_Rect(span->x0, y + h - dot, w, dot, edge);
    Bar_Rect(span->x0, y + dot, dot, h - 2.0f * dot, edge);
    Bar_Rect(span->x1 - dot, y + dot, dot, h - 2.0f * dot, edge);
}

/* The played part, from the start of a map to x, inside the round ends. */
static void Bar_Played(const barSpan_t *span, float x)
{
    const float round = barPicture.track ? U(2.6f) : 0.0f, from = span->x0 + U(0.7f), to = fminf(x, span->x1 - U(0.7f));
    const float y = barAt.trackY + U(0.7f), h = U(6.6f), cut = U(1.9f);
    float left, right;

    if (to <= from)
        return;
    left = fminf(from + round, to);
    right = fmaxf(left, fminf(to, span->x1 - U(0.7f) - round));
    if (left > from)
        Bar_Quad(from, y + cut, left, y, left, y + h, from, y + h - cut, barPlayed);
    Bar_Rect(left, y, right - left, h, barPlayed);
    if (to > right)
        Bar_Quad(right, y, to, y + cut, to, y + h - cut, right, y + h, barPlayed);
}

static void Bar_Diamond(float x, float y)
{
    const float w = U(2.4f), h = U(2.4f);
    Bar_Quad(x, y - h, x + w, y, x, y + h, x - w, y, barBomb);
}

static void Bar_MapName(char *out, int size, const char *map)
{
    const char *name = UI_GetMapDisplayName(map);
    const char *shown = name != map ? SEH_StringEd_GetString(name) : NULL;

    if (!shown && name != map)
        shown = name;
    if (!shown)
        shown = I_strnicmp(map, "mp_", 3) ? map : map + 3;
    snprintf(out, (size_t)size, "%s", shown);
    if (out[0] >= 'a' && out[0] <= 'z')
        out[0] -= 'a' - 'A';
}

static void Bar_DrawTimeLine(int pointed)
{
    const demoFacts_t *facts = barAt.facts;
    const int at = Bar_Position();
    const float knob = DemoBar_X(&barAt, at);
    demoSeekState_t jump;
    char text[80];
    float free = 0.0f;
    int part = -1, number = 0;

    CL_DemoSeekState(&jump);
    for (int i = 0; i < barAt.partCount; ++i) {
        const barSpan_t *span = &barAt.parts[i];
        Bar_Track(span);
        if (!facts)
            continue;
        if (at > facts->parts[i].start)
            Bar_Played(span, at >= facts->parts[i].end ? span->x1 : knob);
        if (barAt.partCount > 1) {
            Bar_MapName(text, sizeof(text), facts->parts[i].map);
            /* The next name stands where there is room for it. */
            if (span->x0 >= free) {
                Bar_Text(text, span->x0, barAt.namesTop, BAR_TEXT, BAR_LINE, barBomb);
                free = span->x0 + U(Bar_TextWidth(text, BAR_TEXT) + 6.0f);
            }
        }
    }
    if (!facts)
        return;

    for (int i = 0; i < barAt.gapCount; ++i)
        Bar_Rect((float)barAt.gaps[i], barAt.trackY - U(0.5f), (float)barAt.gapWidth, barAt.trackHeight + U(1.0f), barBlack);

    free = 0.0f;
    const int now = DemoBar_RoundAt(facts, at);
    for (int i = 0; i < facts->roundCount; ++i) {
        const demoRound_t *round = &facts->rounds[i];
        if (round->part >= barAt.partCount)
            break;
        const float x0 = DemoBar_X(&barAt, round->start);
        const float x1 = round->until >= facts->parts[round->part].end ? barAt.parts[round->part].x1 : DemoBar_X(&barAt, round->until);
        number = round->part == part ? number + 1 : 1;
        part = round->part;
        snprintf(text, sizeof(text), "%d", number);
        const float w = U(Bar_TextWidth(text, 9.0f)), x = (x0 + x1 - w) * 0.5f;
        if (x < free)
            continue;
        Bar_Text(text, x, barAt.numbersTop, 9.0f, 12.0f, i == now ? barHot : barDim);
        free = x + w + U(3.0f);
    }

    for (int i = 0; i < barAt.markCount; ++i) {
        const barMark_t *mark = &barAt.marks[i];
        const int played = facts->kills[mark->kill].time <= at;
        vec4_t color = { 1.0f, 1.0f, 1.0f, 0.68f };
        if (played) {
            color[0] = 0.12f;
            color[1] = 0.07f;
            color[2] = 0.01f;
            color[3] = 0.74f;
        }
        if (mark->count > 1)
            color[3] = 1.0f;
        Bar_Rect((float)mark->x, barAt.trackY + U(1.7f), (float)barAt.markWidth, U(4.6f), color);
    }
    for (int i = 0; i < facts->bombCount; ++i)
        Bar_Diamond(DemoBar_X(&barAt, facts->bombs[i].time), barAt.trackY + barAt.trackHeight + U(3.7f));

    if (jump.running) {
        const float goal = DemoBar_X(&barAt, jump.to);
        const float whole = (float)(jump.to >= jump.from ? jump.to - jump.from : jump.to);
        const float done = (float)(jump.to >= jump.from ? jump.now - jump.from : jump.now);
        const float share = whole > 0.0f ? fminf(1.0f, fmaxf(0.0f, done / whole)) : 0.0f;
        const float to = knob + (goal - knob) * share;
        Bar_Rect(fminf(knob, to), barAt.trackY + U(3.2f), fabsf(to - knob), fmaxf(1.0f, U(1.6f)), barHot);
        Bar_Knob(goal, 0.5f);
    }
    if (pointed >= 0) {
        const float w = fmaxf(1.0f, U(1.4f));
        for (int i = 0; i < barAt.markCount; ++i) {
            const barMark_t *mark = &barAt.marks[i];
            if (pointed >= mark->kill && pointed < mark->kill + mark->count)
                Bar_Rect(mark->x + (barAt.markWidth - w) * 0.5f, barAt.trackY - U(2.5f), w, U(13.0f), barWhite);
        }
    }
    Bar_Knob(knob, 1.0f);

    DemoBar_TimeText(text, sizeof(text), at);
    Bar_Text(text, U(16.0f), barAt.trackY - U(3.0f), BAR_TEXT, BAR_LINE, barWhite);
    DemoBar_TimeText(text, sizeof(text), barAt.length);
    Bar_Text(text, barAt.width - U(16.0f + Bar_TextWidth(text, BAR_TEXT)), barAt.trackY - U(3.0f), BAR_TEXT, BAR_LINE, barDim);
}

static const char *Bar_CameraName(void)
{
    const char *name;

    switch (CL_DemoCameraMode()) {
    case DEMO_CAMERA_FREE:
        return "Free camera";
    case DEMO_CAMERA_FOLLOW:
        if (CG_DemoCameraAway())
            return "Recording player";
        name = CG_DemoCameraFollowName();
        return name[0] ? name : "Follow another player";
    default:
        return "Recording player";
    }
}

static void Bar_DrawControls(barControl_t pointed)
{
    const float middle = barAt.controlsTop + U(11.0f), textTop = barAt.controlsTop + U(4.0f), dot = fmaxf(1.0f, U(1.2f));
    const int paused = cl_demoControl.paused || cl_demoControl.ended;
    char text[128];
    float x;

#    define COLOR(control) (pointed == (control) ? barHot : barWhite)
    Bar_Text("Camera", barAt.cameraWord, textTop, BAR_TEXT, BAR_LINE, barDim);
    Bar_Cut(text, sizeof(text), Bar_CameraName(), barAt.cameraNameWidth);
    Bar_Text(text, barAt.cameraName, textTop, BAR_TEXT, BAR_LINE, bar.menu ? barHot : COLOR(BAR_CAMERA));
    for (int i = BAR_PLAYER_PREVIOUS; i <= BAR_PLAYER_NEXT; ++i) {
        const barSpan_t *span = &barAt.controls[i];
        const int right = i == BAR_PLAYER_NEXT;
        const MaterialHandle picture = right ? barPicture.right : barPicture.left;
        if (span->x1 <= span->x0)
            continue;
        if (picture)
            Bar_Part(picture, span->x0, middle - U(4.0f), U(7.0f), U(8.0f), 0.0f, 1.0f, COLOR((barControl_t)i));
        else
            Bar_Triangle(right ? span->x0 : span->x1, middle - U(4.0f), right ? U(7.0f) : -U(7.0f), U(8.0f), COLOR((barControl_t)i));
    }
    x = barAt.cameraArrow;
    Bar_Quad(x + U(3.5f), middle - U(2.0f), x + U(3.5f), middle - U(2.0f), x + U(7.0f), middle + U(2.0f), x, middle + U(2.0f), barDim);

    for (int i = BAR_ROUND_PREVIOUS; i <= BAR_ROUND_NEXT; i += BAR_ROUND_NEXT - BAR_ROUND_PREVIOUS) {
        const int next = i == BAR_ROUND_NEXT;
        const vec_t *color = Bar_HasRounds() ? COLOR((barControl_t)i) : barOff;
        x = (barAt.controls[i].x0 + barAt.controls[i].x1) * 0.5f - U(5.5f);
        Bar_Rect(next ? x + U(9.5f) : x, middle - U(5.0f), fmaxf(1.0f, U(1.5f)), U(10.0f), color);
        Bar_Triangle(next ? x : x + U(11.0f), middle - U(5.0f), next ? U(8.0f) : -U(8.0f), U(10.0f), color);
    }
    for (int i = BAR_BACK; i <= BAR_FORWARD; i += BAR_FORWARD - BAR_BACK) {
        const int right = i == BAR_FORWARD;
        const float word = U(Bar_TextWidth("5 s", BAR_TEXT)), all = word + U(11.0f);
        const MaterialHandle picture = right ? barPicture.right : barPicture.left;
        x = (barAt.controls[i].x0 + barAt.controls[i].x1 - all) * 0.5f;
        Bar_Text("5 s", right ? x : x + U(11.0f), textTop, BAR_TEXT, BAR_LINE, COLOR((barControl_t)i));
        x = right ? x + word + U(3.0f) : x;
        if (picture)
            Bar_Part(picture, x, middle - U(4.5f), U(8.0f), U(9.0f), 0.0f, 1.0f, COLOR((barControl_t)i));
        else
            Bar_Triangle(right ? x : x + U(8.0f), middle - U(4.5f), right ? U(8.0f) : -U(8.0f), U(9.0f), COLOR((barControl_t)i));
    }
    x = (barAt.controls[BAR_PLAY].x0 + barAt.controls[BAR_PLAY].x1) * 0.5f;
    if (paused) {
        Bar_Triangle(x - U(7.5f), middle - U(8.5f), U(15.0f), U(17.0f), COLOR(BAR_PLAY));
    } else {
        Bar_Rect(x - U(6.5f), middle - U(8.5f), U(4.5f), U(17.0f), COLOR(BAR_PLAY));
        Bar_Rect(x + U(2.0f), middle - U(8.5f), U(4.5f), U(17.0f), COLOR(BAR_PLAY));
    }

    x = barAt.controls[BAR_STEP].x0;
    Bar_Rect(x, middle - U(4.5f), fmaxf(1.0f, U(1.5f)), U(9.0f), COLOR(BAR_STEP));
    Bar_Triangle(x + U(4.0f), middle - U(4.5f), U(7.0f), U(9.0f), COLOR(BAR_STEP));
    Bar_Rect(barAt.controls[BAR_SLOWER].x0, middle - dot * 0.5f, U(7.0f), dot, COLOR(BAR_SLOWER));
    x = barAt.controls[BAR_FASTER].x0;
    Bar_Rect(x, middle - dot * 0.5f, U(7.0f), dot, COLOR(BAR_FASTER));
    Bar_Rect(x + (U(7.0f) - dot) * 0.5f, middle - U(3.5f), dot, U(7.0f), COLOR(BAR_FASTER));
    snprintf(text, sizeof(text), "%sx", barSpeeds[Bar_SpeedIndex()].name);
    Bar_Centered(text, barAt.speed + barAt.speedWidth * 0.5f, textTop, BAR_TEXT, BAR_LINE,
                 cl_demoControl.active && cl_demoControl.speed != 20 ? barHot : barWhite);
    Bar_Text(bar.hudHidden ? "Show HUD" : "Hide HUD", barAt.controls[BAR_HUD].x0, textTop, BAR_TEXT, BAR_LINE, COLOR(BAR_HUD));
    Bar_Text("Keys", barAt.controls[BAR_KEYS].x0, textTop, BAR_TEXT, BAR_LINE, bar.keysPanel ? barHot : COLOR(BAR_KEYS));
    Bar_Text("Leave", barAt.controls[BAR_LEAVE].x0, textTop, BAR_TEXT, BAR_LINE, COLOR(BAR_LEAVE));
#    undef COLOR
}

static void Bar_DrawBand(void)
{
    enum { STRIPS = 20 };
    const float top = barAt.fadeTop, solid = barAt.top + U(12.0f), high = barAt.height - barAt.lineY;
    vec4_t black = { 0.0f, 0.0f, 0.0f, 0.0f };

    /* The rising black: each strip on whole pixels, so that none lies over another. */
    for (int i = 0; i < STRIPS; ++i) {
        const float y0 = floorf(top + (solid - top) * i / STRIPS), y1 = floorf(top + (solid - top) * (i + 1) / STRIPS);
        const float at = (i + 0.5f) / STRIPS * 40.0f;
        black[3] = at < 12.0f ? at * 0.30f / 12.0f : at < 26.0f ? 0.30f + (at - 12.0f) * 0.42f / 14.0f
                                                                : 0.72f + (at - 26.0f) * 0.20f / 14.0f;
        Bar_Rect(0.0f, y0, (float)barAt.width, y1 - y0, black);
    }
    black[3] = 0.92f;
    Bar_Rect(0.0f, floorf(solid), (float)barAt.width, barAt.height - floorf(solid), black);
    black[3] = 0.8f;
    Bar_Rect(0.0f, barAt.lineY, (float)barAt.width, high, black);
    Bar_Rect(0.0f, __builtin_rintf(barAt.lineY), (float)barAt.width, fmaxf(1.0f, __builtin_rintf(U(0.7f))), barLine);
}

/* One or two lines over the time line: what a kill or a control is. `center` in pixels, kept on the screen. */
static void Bar_DrawTip(const char *head, const char *sub, float center)
{
    const float text = fmaxf(Bar_TextWidth(head, BAR_TEXT), Bar_TextWidth(sub, BAR_TEXT));
    const float w = U(text + 112.0f), h = U(sub[0] ? 45.5f : 28.5f), y = barAt.top + U(2.0f) - h;
    const float least = U(fmaxf(90.0f, text * 0.5f + 16.0f));

    center = fminf(barAt.width - least, fmaxf(least, center));
    Bar_Soft(center - w * 0.5f, y, w, h, 0.0f, 1.0f);
    Bar_Gold(center - U(text * 0.5f + 20.0f), y + U(22.75f), U(text + 40.0f), 0.0f, 1.0f);
    Bar_Centered(head, center, y + U(5.0f), BAR_TEXT, BAR_LINE, barWhite);
    if (sub[0])
        Bar_Centered(sub, center, y + U(26.5f), BAR_TEXT, BAR_LINE, barDim);
}

/* A notice in the middle, over the bar or, without it, over the lower edge. */
static void Bar_DrawNotice(const char *const *lines, int count, int shown)
{
    float text = 0.0f, h, y, w;
    const float center = barAt.width * 0.5f;

    for (int i = 0; i < count; ++i)
        text = fmaxf(text, Bar_TextWidth(lines[i], BAR_TEXT));
    w = U(text + 148.0f);
    h = U(7.0f + BAR_LINE + 5.5f + (count > 1 ? 4.0f + (count - 1) * BAR_LINE : 0.0f) + 8.0f);
    y = (shown ? barAt.top - U(10.0f) : barAt.height - U(34.0f)) - h;
    Bar_Soft(center - w * 0.5f, y, w, h, 0.0f, 1.0f);
    Bar_Gold(center - U(text * 0.5f + 26.0f), y + U(25.75f), U(text + 52.0f), 0.0f, 1.0f);
    Bar_Centered(lines[0], center, y + U(7.0f), BAR_TEXT, BAR_LINE, barWhite);
    for (int i = 1; i < count; ++i)
        Bar_Centered(lines[i], center, y + U(30.5f + (i - 1) * BAR_LINE), BAR_TEXT, BAR_LINE, i == 2 ? barDim : barWhite);
}

static int Bar_WesternFont(void)
{
    return SEH_GetCurrentLanguage() <= 5;
}

/* Between the parts of a line: a middle dot where the font has one. */
static const char *Bar_Dot(void)
{
    return Bar_WesternFont() ? " \xb7 " : " - ";
}

static const char *Bar_KillWeapon(const demoKill_t *kill, char *buffer, int size)
{
    static const char *const ways[] = { "", "Melee", "Head shot", "Crushed", "Fell", "Suicide", "" };
    int weapon;
    size_t length;

    if (kill->withBomb)
        return "Bomb explosion";
    if (!kill->weaponName[0])
        return ways[(unsigned int)kill->way < sizeof(ways) / sizeof(ways[0]) ? kill->way : 0];
    /* As the game names it; a weapon the loaded map does not have keeps the name of its file. */
    weapon = BG_FindWeaponIndexForName(kill->weaponName);
    if (weapon > 0) {
        const char *name = BG_GetWeaponDef(weapon)->szDisplayName;
        const char *shown = name && name[0] ? SEH_StringEd_GetString(name) : NULL;
        if (shown && shown[0])
            return shown;
    }
    snprintf(buffer, (size_t)size, "%s", kill->weaponName);
    length = strlen(buffer);
    if (length > 3 && !I_stricmp(buffer + length - 3, "_mp"))
        buffer[length - 3] = '\0';
    return buffer;
}

static void Bar_KillTip(int index)
{
    const demoFacts_t *facts = barAt.facts;
    const demoKill_t *kill = &facts->kills[index];
    const char *victim = facts->players[kill->victim].name;
    char head[96], sub[160], weapon[64], time[16], round[32] = "";
    const char *how = Bar_KillWeapon(kill, weapon, sizeof(weapon));

    if (kill->attacker >= 0 && kill->attacker != kill->victim)
        snprintf(head, sizeof(head), "%s^7 killed %s", facts->players[kill->attacker].name, victim);
    else
        snprintf(head, sizeof(head), "%s^7 died", victim);
    DemoBar_TimeText(time, sizeof(time), kill->time);
    if (kill->round >= 0)
        snprintf(round, sizeof(round), "Round %d%s", DemoBar_RoundNumber(facts, kill->round), Bar_Dot());
    snprintf(sub, sizeof(sub), "%s%s%s%s", how, how[0] ? Bar_Dot() : "", round, time);
    Bar_DrawTip(head, sub, DemoBar_X(&barAt, kill->time));
}

static void Bar_ControlTip(barControl_t control)
{
    static const struct {
        const char *what, *key;
    } tips[BAR_CONTROLS] = {
        [BAR_CAMERA] = { "Change camera", "C" },
        [BAR_PLAYER_PREVIOUS] = { "Previous player", "Up Arrow" },
        [BAR_PLAYER_NEXT] = { "Next player", "Down Arrow" },
        [BAR_ROUND_PREVIOUS] = { "Previous round", "Shift + Left Arrow" },
        [BAR_BACK] = { "5 seconds back", "Left Arrow" },
        [BAR_PLAY] = { "Pause", "Space" },
        [BAR_FORWARD] = { "5 seconds forward", "Right Arrow" },
        [BAR_ROUND_NEXT] = { "Next round", "Shift + Right Arrow" },
        [BAR_STEP] = { "One step forward", "Period" },
        [BAR_SLOWER] = { "Slower", "Minus" },
        [BAR_FASTER] = { "Faster", "Plus" },
        [BAR_HUD] = { "Hide the HUD", "H" },
    };
    const barSpan_t *span = &barAt.controls[control];
    const char *what = tips[control].what;

    /* "Keys" and "Leave" say what they do and have no key. */
    if (!what || ((control == BAR_ROUND_PREVIOUS || control == BAR_ROUND_NEXT) && !Bar_HasRounds()))
        return;
    if (control == BAR_PLAY && cl_demoControl.ended)
        what = "Watch Again";
    else if (control == BAR_PLAY && cl_demoControl.paused)
        what = "Play";
    else if (control == BAR_HUD && bar.hudHidden)
        what = "Show the HUD";
    Bar_DrawTip(what, tips[control].key, (span->x0 + span->x1) * 0.5f);
}

static const char *const barCameras[MENU_ROWS] = { "Recording player", "Follow another player", "Free camera" };

static float Bar_MenuWidth(void)
{
    float text = 0.0f;
    for (int i = 0; i < MENU_ROWS; ++i)
        text = fmaxf(text, Bar_TextWidth(barCameras[i], BAR_TEXT));
    return U(54.0f + text + 72.0f);
}

static void Bar_DrawMenu(void)
{
    const float rows = Bar_MenuTop(), w = Bar_MenuWidth(), top = rows - U(13.5f);
    const int pointed = Bar_MenuRowAt(bar.x, bar.y);

    Bar_Soft(0.0f, top, w, rows + U(MENU_ROWS * MENU_ROW + 6.0f) - top, 0.5f, 1.0f);
    Bar_Gold(0.0f, top + U(7.75f), w - U(20.0f), 0.5f, 1.0f);
    for (int i = 0; i < MENU_ROWS; ++i)
        Bar_Text(barCameras[i], U(54.0f), rows + U(i * MENU_ROW), BAR_TEXT, MENU_ROW,
                 i == pointed || i == (int)CL_DemoCameraMode() ? barHot : barWhite);
}

/* "SHIFT" as "Shift", "E" as it is. */
static void Bar_KeyName(char *out, int size, int key)
{
    snprintf(out, (size_t)size, "%s", key < 0 ? "" : Key_KeynumToString(key, 0));
    for (char *c = out + (out[0] != '\0'); *c; ++c)
        if (*c >= 'A' && *c <= 'Z')
            *c += 'a' - 'A';
}

static void Bar_DrawKeys(void)
{
    static const char *const rows[][2] = {
        { "Space", "Pause and play" },
        { "Left, Right Arrow", "5 seconds back, forward" },
        { "Shift + the same", "Previous, next round" },
        { "Period", "One step forward" },
        { "Minus, Plus", "Slower, faster" },
        { "C", "Change camera" },
        { "Up, Down Arrow", "Previous, next player" },
        { "H", "Hide or show the HUD" },
        { "Tab, held", "Scoreboard" },
    };
    enum { ROWS = sizeof(rows) / sizeof(rows[0]),
           ROW_ARROWS = 6 };
    const char *shown[ROWS + 2][2];
    char upDown[48], up[16], down[16], fast[16];
    int count = 0, upKey, downKey, fastKey;
    float text = 0.0f, column = 0.0f, legend, w, h, x, y;

    for (int i = 0; i < ROWS; ++i)
        if (i != ROW_ARROWS || !Bar_Free())
            memcpy(shown[count++], rows[i], sizeof(rows[0]));
    /* The free camera's own keys are the player's; the arrows may be among them, so they are not the bar's there. */
    if (Bar_Free()) {
        CG_DemoCameraKeys(&upKey, &downKey, &fastKey);
        Bar_KeyName(up, sizeof(up), upKey);
        Bar_KeyName(down, sizeof(down), downKey);
        Bar_KeyName(fast, sizeof(fast), fastKey);
        if (up[0] && down[0]) {
            snprintf(upDown, sizeof(upDown), "%s, %s", up, down);
            shown[count][0] = upDown;
            shown[count++][1] = "Up, down";
        }
        if (fast[0]) {
            shown[count][0] = fast;
            shown[count++][1] = "Faster";
        }
    }
    for (int i = 0; i < count; ++i) {
        column = fmaxf(column, Bar_TextWidth(shown[i][0], BAR_TEXT));
        text = fmaxf(text, Bar_TextWidth(shown[i][1], BAR_TEXT));
    }
    column = fmaxf(104.0f, column + 12.0f);
    legend = 7.0f + Bar_TextWidth("Kill", BAR_TEXT) + 20.0f + Bar_TextWidth("Bomb planted, defused or exploded", BAR_TEXT);
    text = fmaxf(column + text, legend);

    w = U(62.0f + text + 16.0f);
    h = U(8.0f + 17.0f + 11.5f + count * 15.5f + 8.0f + BAR_LINE + 10.0f);
    x = barAt.width - w;
    y = barAt.top - U(PANEL_ABOVE) - h;
    Bar_Soft(x, y, w, h, 0.0f, 0.5f);
    Bar_Gold(x + U(22.0f), y + U(28.75f), w - U(22.0f), 0.0f, 0.5f);
    x += U(62.0f);
    Bar_Text("Keys", x, y + U(8.0f), 14.0f, 17.0f, barTitle);
    y += U(36.5f);
    for (int i = 0; i < count; ++i, y += U(15.5f)) {
        Bar_Text(shown[i][0], x, y, BAR_TEXT, 15.5f, barHot);
        Bar_Text(shown[i][1], x + U(column), y, BAR_TEXT, 15.5f, barWhite);
    }
    y += U(8.0f);
    Bar_Rect(x, y + U(3.0f), fmaxf(1.0f, U(1.0f)), U(8.0f), barWhite);
    Bar_Text("Kill", x + U(7.0f), y, BAR_TEXT, BAR_LINE, barDim);
    x += U(7.0f + Bar_TextWidth("Kill", BAR_TEXT) + 13.0f);
    Bar_Diamond(x, y + U(7.0f));
    Bar_Text("Bomb planted, defused or exploded", x + U(7.0f), y, BAR_TEXT, BAR_LINE, barDim);
}

static void Bar_DrawPointer(void)
{
    /* The menus' pointer: its tip is the middle of the picture. */
    const float w = U(32.0f), h = U(32.0f);

    if (barPicture.pointer) {
        Bar_Part(barPicture.pointer, bar.x - w * 0.5f, bar.y - h * 0.5f, w, h, 0.0f, 1.0f, barWhite);
        return;
    }
    Bar_Quad(bar.x, bar.y, bar.x + U(9.0f), bar.y + U(3.6f), bar.x + U(4.4f), bar.y + U(4.4f), bar.x + U(3.6f), bar.y + U(9.0f), barHot);
}

/* The line that has to be said now; 0: none. */
static int Bar_Notice(const char **lines, char *buffer, int size)
{
    const int now = Sys_Milliseconds();
    demoSeekState_t jump;

    CL_DemoSeekState(&jump);
#if COD2_HOSTED
    if (jump.running && now - bar.beforeJump >= BAR_JUMP_LINE_MSEC && (lines[0] = CL_DemoWaitingLine()))
        return 1;
#endif
    if (jump.running && now - bar.beforeJump >= BAR_JUMP_LINE_MSEC) {
        const demoFacts_t *facts = Bar_Facts();
        const int round = facts ? DemoBar_RoundAt(facts, jump.to) : -1;
        char time[16], where[32] = "";
        DemoBar_TimeText(time, sizeof(time), jump.to);
        if (round >= 0)
            snprintf(where, sizeof(where), "Round %d, ", DemoBar_RoundNumber(facts, round));
        snprintf(buffer, (size_t)size, "Going to %s%s %s", where, time, CL_BoxEllipsis());
        lines[0] = buffer;
        return 1;
    }
    if (bar.freeLines && Bar_Free() && bar.freeLinesUntil - now > 0) {
        lines[0] = "Free camera";
        lines[1] = "Look with the mouse, move with your movement keys. Right click shows the controls.";
        lines[2] = "Other players can be missing: a recording holds only what the server sent to its player.";
        return 3;
    }
    /* As CL_DemoControlAudioRate has it: no sound below a half and above two. */
    if (bar.speedLine && bar.speedLineUntil - now > 0 && (cl_demoControl.speed < 10 || cl_demoControl.speed > 40)) {
        snprintf(buffer, (size_t)size, "Speed %s, no sound", barSpeeds[Bar_SpeedIndex()].name);
        lines[0] = buffer;
        return 1;
    }
    if (CG_DemoCameraLine() == DEMO_CAMERA_LINE_OUTSIDE) {
        lines[0] = "The free camera was outside this map. You see the recording player.";
        return 1;
    }
    if (CG_DemoCameraLine() == DEMO_CAMERA_LINE_AWAY && CG_DemoCameraFollowName()[0]) {
        snprintf(buffer, (size_t)size, "%s^7 is not on this map yet. You see the recording player.", CG_DemoCameraFollowName());
        lines[0] = buffer;
        return 1;
    }
    if (CG_DemoCameraFollowMissing() && CG_DemoCameraFollowName()[0]) {
        snprintf(buffer, (size_t)size, "%s^7 is not in this part of the recording", CG_DemoCameraFollowName());
        lines[0] = buffer;
        return 1;
    }
    return 0;
}

static void Bar_Update(void)
{
    const demoCameraMode_t mode = CL_DemoCameraMode();
    const int now = Sys_Milliseconds();

    if (mode != bar.mode) {
        bar.mode = mode;
        bar.menu = 0;
        if (mode == DEMO_CAMERA_FREE) {
            Bar_Hide(); /* the mouse steers now */
            if (!barToldFree) {
                barToldFree = 1;
                bar.freeLines = 1;
                bar.freeLinesUntil = now + BAR_FREE_LINES_MSEC;
            }
        }
    }
    if (!cl_demoControl.seeking)
        bar.beforeJump = now;
    if (bar.scores)
        cg->showScores = 1; /* a new round closes it */

    if (cl_demoControl.ended && !bar.endBox && !cl_demoControl.seeking) {
        clBox_t box;
        memset(&box, 0, sizeof(box));
        box.title = "End of the recording";
        box.buttons[0] = "Watch Again";
        box.buttons[1] = "Leave";
        box.escape = 1;
        box.result = Bar_EndAnswer;
        CL_BoxOpen(&box);
        bar.endBox = 1;
    } else if (!cl_demoControl.ended && bar.endBox) {
        CL_BoxClose();
        bar.endBox = 0;
    }
    if (bar.shown && !cl_demoControl.ended && !bar.keysPanel && bar.shownUntil - now <= 0)
        Bar_Hide();
    if (mode == DEMO_CAMERA_FREE)
        CL_DemoCameraSetPointer(Bar_Shown());
}

void CL_DemoBarDraw(void)
{
    const char *lines[3];
    char text[160];
    int shown, noticed;

    if (!Bar_Allowed())
        return;
    Bar_Update();
    if (clients[0].keyCatchers || R_HasPendingScreenshot())
        return;
    shown = Bar_Shown();
    noticed = Bar_Notice(lines, text, sizeof(text));
    if (!shown && !noticed)
        return;

    if (barAt.width != cls.vidConfig.width || barAt.height != cls.vidConfig.height || !barAt.facts || barAt.facts != Bar_Facts())
        DemoBar_LayOut(&barAt, cls.vidConfig.width, cls.vidConfig.height, Bar_Facts());
    DemoBar_PlaceControls(&barAt, Bar_CameraName(), CL_DemoCameraMode() == DEMO_CAMERA_FOLLOW, bar.hudHidden ? "Show HUD" : "Hide HUD",
                          Bar_TextWidth);
    Bar_Pictures();

    if (shown) {
        const barControl_t control = bar.menu && Bar_MenuRowAt(bar.x, bar.y) >= 0 ? BAR_NONE : DemoBar_ControlAt(&barAt, bar.x, bar.y);
        const int kill = DemoBar_OnTrack(&barAt, bar.x, bar.y) ? DemoBar_KillAt(&barAt, bar.x) : -1;

        if (bar.endBox) {
            CL_BoxPointer(bar.x * 640.0f / barAt.width, bar.y * 480.0f / barAt.height);
            CL_BoxDraw();
        }
        Bar_DrawBand();
        Bar_DrawTimeLine(kill);
        Bar_DrawControls(control);
        if (bar.menu)
            Bar_DrawMenu();
        if (bar.keysPanel)
            Bar_DrawKeys();
        if (!noticed && !bar.menu && !bar.keysPanel) {
            if (kill >= 0)
                Bar_KillTip(kill);
            else if (control != BAR_NONE)
                Bar_ControlTip(control);
        }
    }
    if (noticed && !bar.endBox)
        Bar_DrawNotice(lines, noticed, shown);
    if (shown && bar.pointerKnown)
        Bar_DrawPointer();
}
#endif
