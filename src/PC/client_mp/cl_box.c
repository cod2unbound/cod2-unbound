#include "common_types.h"
#include "imports.h"
#include "cl_box.h"
#include <string.h>

extern refexport_t re;
extern qkey_t *keys;

extern int Sys_Milliseconds(void);
extern int SEH_GetCurrentLanguage(void);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern MaterialHandle CL_RegisterMaterialNoMip(const char *name, int imageTrack);
extern void CL_DrawStretchPic(float x, float y, float w, float h, int horzAlign, int vertAlign, float s1, float t1, float s2, float t2, const vec_t *color, MaterialHandle material);
extern int CL_TextWidth(const char *text, int maxChars, FontHandle font);
extern float CL_NormalizedTextScale(FontHandle font, float scale);
extern void CalcScreenX(float *x, int horzAlign);
extern void CalcScreenY(float *y, int vertAlign);
extern FontHandle UI_GetFontHandle(int fontEnum, float scale);
extern void UI_DrawText(const char *text, int maxChars, FontHandle font, float x, float y, int horzAlign, int vertAlign, float scale, const vec_t *color, int style);
extern int UI_PlayLocalSoundAliasByName(const char *name);

/* Units of the 640 by 480 layout. The two pictures have the size they have in the
   game's own pop-ups; the rest is measured from the top of the boxNow. */
#define BOX_TOP 140.0f
#define BOX_WIDTH 535.0f
#define BOX_LINE_WIDTH 335.0f /* the gold line, and the widest a text may be */
#define BOX_LINE_HEIGHT 24.0f
#define BOX_PLAIN_WIDTH 400.0f
#define BOX_BUTTON_WIDTH 70.0f
#define BOX_BUTTON_HEIGHT 24.0f
#define BOX_TEXT_STEP 16.0f

/* A press this soon after the box appeared was meant for the game. */
#define BOX_QUIET_MSEC 500

enum { BOX_FONT = 1, BOX_SHADOWED = 3, BOX_MENU_IMAGES = 3 };

enum {
    BOX_K_TAB = 0x09,
    BOX_K_ENTER = 0x0d,
    BOX_K_ESCAPE = 0x1b,
    BOX_K_UPARROW = 0x9a,
    BOX_K_DOWNARROW = 0x9b,
    BOX_K_LEFTARROW = 0x9c,
    BOX_K_RIGHTARROW = 0x9d,
    BOX_K_KP_UPARROW = 0xb7,
    BOX_K_KP_LEFTARROW = 0xb9,
    BOX_K_KP_RIGHTARROW = 0xbb,
    BOX_K_KP_DOWNARROW = 0xbd,
    BOX_K_KP_ENTER = 0xbf,
    BOX_K_MOUSE1 = 0xc8
};

typedef struct {
    float size; /* height of the letters */
    float before; /* from the baseline above to this one */
    vec4_t color;
} boxStyle_t;

static const boxStyle_t boxTitle = { 17.0f, 25.0f, { 0.96f, 0.66f, 0.04f, 0.9f } };
static const boxStyle_t boxStyles[] = {
    { 12.0f, 24.0f, { 1.0f, 1.0f, 1.0f, 1.0f } },     /* CL_BOX_TEXT */
    { 15.0f, 28.0f, { 0.98f, 0.827f, 0.58f, 1.0f } }, /* CL_BOX_NAME */
    { 11.0f, 16.0f, { 1.0f, 1.0f, 1.0f, 0.66f } },    /* CL_BOX_ADDRESS */
};
static const boxStyle_t boxButton = { 16.0f, 26.0f, { 1.0f, 1.0f, 1.0f, 1.0f } };

static struct {
    int active;
    char title[128];
    char text[CL_BOX_LINES][512];
    clBoxKind_t kind[CL_BOX_LINES];
    int lineCount;
    char button[CL_BOX_BUTTONS][64];
    int buttonCount;
    float buttonTop[CL_BOX_BUTTONS];
    int drawn; /* buttonTop holds where the buttons are */
    int chosen;
    int escape;
    int openedAt;
    int pointerKnown;
    float pointerX, pointerY;
    void (*result)(int button);
} boxNow;

static byte boxHeld[256];

/* The game's fonts have both signs for the languages of western Europe. The other
   languages have fonts and an encoding of their own. */
static int Box_WesternFont(void)
{
    return SEH_GetCurrentLanguage() <= 5;
}

const char *CL_BoxEllipsis(void)
{
    return Box_WesternFont() ? "\x85" : "...";
}

const char *CL_BoxApostrophe(void)
{
    return Box_WesternFont() ? "\x92" : "'";
}

void CL_BoxHoldKeys(void)
{
    int i;

    for (i = 0; i < 256; ++i) {
        if (keys && keys[i].down)
            boxHeld[i] = 1;
    }
}

void CL_BoxOpen(const clBox_t *from)
{
    int i;

    memset(&boxNow, 0, sizeof(boxNow));
    I_strncpyz(boxNow.title, from->title, sizeof(boxNow.title));
    for (i = 0; i < CL_BOX_LINES && from->lines[i].text; ++i) {
        I_strncpyz(boxNow.text[i], from->lines[i].text, sizeof(boxNow.text[i]));
        boxNow.kind[i] = from->lines[i].kind;
    }
    boxNow.lineCount = i;
    for (i = 0; i < CL_BOX_BUTTONS && from->buttons[i]; ++i)
        I_strncpyz(boxNow.button[i], from->buttons[i], sizeof(boxNow.button[i]));
    boxNow.buttonCount = i;
    boxNow.chosen = from->chosen;
    boxNow.escape = from->escape;
    boxNow.result = from->result;
    boxNow.openedAt = Sys_Milliseconds();
    boxNow.active = 1;
    CL_BoxHoldKeys();
}

void CL_BoxClose(void)
{
    boxNow.active = 0;
    memset(boxHeld, 0, sizeof(boxHeld));
}

int CL_BoxActive(void)
{
    return boxNow.active;
}

static float Box_TextWidth(const char *text, float size)
{
    FontHandle font = UI_GetFontHandle(BOX_FONT, size / 48.0f);
    return (float)CL_TextWidth(text, 0x7fffffff, font) * CL_NormalizedTextScale(font, size / 48.0f);
}

/* The end of text that fits, with the dots before it. */
static void Box_CutFront(char *out, int size, const char *text, float height)
{
    I_strncpyz(out, text, size);
    while (*text && Box_TextWidth(out, height) > BOX_LINE_WIDTH)
        Com_sprintf(out, size, "%s%s", CL_BoxEllipsis(), ++text);
}

/* The start of text and its last eight letters, with the dots between them. */
static void Box_CutMiddle(char *out, int size, const char *text, float height)
{
    int length = (int)strlen(text);
    int start = length - 8;

    I_strncpyz(out, text, size);
    while (--start > 0 && Box_TextWidth(out, height) > BOX_LINE_WIDTH)
        Com_sprintf(out, size, "%.*s %s %s", start, text, CL_BoxEllipsis(), text + length - 8);
}

static void Box_DrawCentered(const char *text, float baseline, float size, const vec_t *color)
{
    FontHandle font = UI_GetFontHandle(BOX_FONT, size / 48.0f);
    UI_DrawText(text, 0x7fffffff, font, 320.0f - Box_TextWidth(text, size) * 0.5f, BOX_TOP + baseline, 0, 0,
                size / 48.0f, color, BOX_SHADOWED);
}

/* Draws text broken between words, from baseline down; returns the last baseline.
   With draw 0 it only measures. */
static float Box_DrawWrapped(const char *text, float baseline, const boxStyle_t *style, int draw)
{
    char line[512], word[512], longer[1024];
    int length;

    line[0] = '\0';
    for (;;) {
        text += strspn(text, " ");
        length = (int)strcspn(text, " ");
        Com_sprintf(longer, sizeof(longer), "%.*s", length, text);
        Box_CutMiddle(word, sizeof(word), longer, style->size);
        text += length;
        Com_sprintf(longer, sizeof(longer), "%s%s%s", line, line[0] && word[0] ? " " : "", word);
        if (word[0] && Box_TextWidth(longer, style->size) <= BOX_LINE_WIDTH) {
            I_strncpyz(line, longer, sizeof(line));
            continue;
        }
        if (line[0] && draw)
            Box_DrawCentered(line, baseline, style->size, style->color);
        if (!word[0])
            return baseline;
        if (line[0])
            baseline += BOX_TEXT_STEP;
        I_strncpyz(line, word, sizeof(line));
    }
}

/* Walks through the box from its top; returns its height. */
static float Box_Layout(int draw)
{
    char shown[512];
    float baseline = boxTitle.before;
    int i;

    if (draw)
        Box_DrawCentered(boxNow.title, baseline, boxTitle.size, boxTitle.color);
    baseline = 34.0f;
    for (i = 0; i < boxNow.lineCount; ++i) {
        const boxStyle_t *style = &boxStyles[boxNow.kind[i]];
        baseline += style->before;
        if (boxNow.kind[i] == CL_BOX_TEXT) {
            baseline = Box_DrawWrapped(boxNow.text[i], baseline, style, draw);
        } else if (draw) {
            if (boxNow.kind[i] == CL_BOX_NAME)
                Box_CutFront(shown, sizeof(shown), boxNow.text[i], style->size);
            else
                Box_CutMiddle(shown, sizeof(shown), boxNow.text[i], style->size);
            Box_DrawCentered(shown, baseline, style->size, style->color);
        }
    }
    baseline += 6.0f;
    for (i = 0; i < boxNow.buttonCount; ++i) {
        baseline += boxButton.before;
        boxNow.buttonTop[i] = BOX_TOP + baseline - 18.0f;
        if (draw)
            Box_DrawCentered(boxNow.button[i], baseline, boxButton.size,
                             i == boxNow.chosen ? boxStyles[CL_BOX_NAME].color : boxButton.color);
    }
    return baseline + 18.0f;
}

/* A picture of the game's pop-ups, or NULL when the running mod has none. */
static MaterialHandle Box_Picture(const char *name)
{
    MaterialHandle picture = CL_RegisterMaterialNoMip(name, BOX_MENU_IMAGES);
    return re.Material_IsDefault(picture) ? NULL : picture;
}

static void Box_DrawPicture(MaterialHandle picture, float y, float w, float h, const vec_t *color)
{
    CL_DrawStretchPic(320.0f - w * 0.5f, BOX_TOP + y, w, h, 0, 0, 0.0f, 0.0f, 1.0f, 1.0f, color, picture);
}

void CL_BoxDraw(void)
{
    static const vec4_t whole = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const vec4_t dark = { 0.0f, 0.0f, 0.0f, 0.9f };
    static const vec4_t dimmed = { 0.0f, 0.0f, 0.0f, 0.3f };
    MaterialHandle picture, white;
    float height;

    if (!boxNow.active)
        return;
    white = CL_RegisterMaterialNoMip("white", BOX_MENU_IMAGES);
    /* The game's own pop-ups dim what is behind them by as much. */
    CL_DrawStretchPic(0.0f, 0.0f, 640.0f, 480.0f, 4, 4, 0.0f, 0.0f, 1.0f, 1.0f, dimmed, white);
    height = Box_Layout(0);
    picture = Box_Picture("popmenu_bg");
    if (picture)
        Box_DrawPicture(picture, 0.0f, BOX_WIDTH, height, whole);
    else
        Box_DrawPicture(white, 0.0f, BOX_PLAIN_WIDTH, height, dark);
    picture = Box_Picture("popmenu_goldline");
    if (picture)
        Box_DrawPicture(picture, 34.0f - BOX_LINE_HEIGHT * 0.5f, BOX_LINE_WIDTH, BOX_LINE_HEIGHT, whole);
    else
        Box_DrawPicture(white, 33.5f, BOX_LINE_WIDTH, 1.0f, boxStyles[CL_BOX_NAME].color);
    Box_Layout(1);
    boxNow.drawn = 1;
}

/* The button under the pointer, or -1. The pointer's units cover the whole screen,
   the box's its middle 4:3 part, so both are compared in pixels. */
static int Box_ButtonAt(float x, float y)
{
    float left = 320.0f - BOX_BUTTON_WIDTH * 0.5f, right = left + BOX_BUTTON_WIDTH;
    int i;

    if (!boxNow.drawn)
        return -1;
    CalcScreenX(&x, 4);
    CalcScreenY(&y, 4);
    CalcScreenX(&left, 0);
    CalcScreenX(&right, 0);
    if (x < left || x >= right)
        return -1;
    for (i = 0; i < boxNow.buttonCount; ++i) {
        float top = boxNow.buttonTop[i], bottom = top + BOX_BUTTON_HEIGHT;
        CalcScreenY(&top, 0);
        CalcScreenY(&bottom, 0);
        if (y >= top && y < bottom)
            return i;
    }
    return -1;
}

static void Box_Choose(int button)
{
    if (button != boxNow.chosen) {
        boxNow.chosen = button;
        UI_PlayLocalSoundAliasByName("mouse_over");
    }
}

void CL_BoxPointer(float x, float y)
{
    int button;

    if (!boxNow.active)
        return;
    /* Where the pointer happens to be when the box appears chooses nothing. */
    if (boxNow.pointerKnown && (x != boxNow.pointerX || y != boxNow.pointerY)) {
        button = Box_ButtonAt(x, y);
        if (button >= 0)
            Box_Choose(button);
    }
    boxNow.pointerKnown = 1;
    boxNow.pointerX = x;
    boxNow.pointerY = y;
}

static void Box_Press(int button)
{
    void (*result)(int) = boxNow.result;

    CL_BoxClose();
    UI_PlayLocalSoundAliasByName("mouse_click");
    if (result)
        result(button);
}

int CL_BoxKeyEvent(int key, int down, int repeated, unsigned int time)
{
    int button;

    if (!down) {
        /* The engine lets every key go, at time 0, when it drops a connection or the
           window loses the keyboard. The finger may still be on it. */
        if (time)
            boxHeld[key & 0xff] = 0;
        return 0;
    }
    if (!boxNow.active)
        return 0;
    /* The console opens over the boxNow. */
    if (key == '`' || key == '~' || ((*(clientActive_t **)imp_cl)->keyCatchers & 1))
        return 0;
    if (Sys_Milliseconds() - boxNow.openedAt < BOX_QUIET_MSEC)
        boxHeld[key & 0xff] = 1;
    if (repeated || boxHeld[key & 0xff])
        return 1;

    switch (key) {
    case BOX_K_ESCAPE:
        Box_Press(boxNow.escape);
        break;
    case BOX_K_ENTER:
    case BOX_K_KP_ENTER:
        Box_Press(boxNow.chosen);
        break;
    case BOX_K_MOUSE1:
        button = boxNow.pointerKnown ? Box_ButtonAt(boxNow.pointerX, boxNow.pointerY) : -1;
        if (button >= 0)
            Box_Press(button);
        break;
    case BOX_K_UPARROW:
    case BOX_K_LEFTARROW:
    case BOX_K_KP_UPARROW:
    case BOX_K_KP_LEFTARROW:
        if (boxNow.chosen > 0)
            Box_Choose(boxNow.chosen - 1);
        break;
    case BOX_K_DOWNARROW:
    case BOX_K_RIGHTARROW:
    case BOX_K_KP_DOWNARROW:
    case BOX_K_KP_RIGHTARROW:
        if (boxNow.chosen < boxNow.buttonCount - 1)
            Box_Choose(boxNow.chosen + 1);
        break;
    case BOX_K_TAB:
        Box_Choose((boxNow.chosen + 1) % boxNow.buttonCount);
        break;
    }
    return 1;
}
