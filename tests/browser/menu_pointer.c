/* Production menu routing with two overlapping panels and distinct X/Y scales. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sharedUiInfo_t shared;
static void *imp_sharedUiInfo = &shared;
static int g_waitingForKey, g_editingField, inHandleKey, debugMode;
static itemDef_t *itemCapture, *g_bindItem, *g_editItem, *clicked;
static int clicks, listMoves;
static editFieldDef_t edit;
static const char action[] = "test click";

static void Item_RunScript(displayContextDef_t *dc, itemDef_t *item, const char *script)
{
    if (!script) return;
    assert(script == action);
    clicked = item;
    ++clicks;
}

static void CalcScreenX(float *x, int align) { *x = 2 * *x + 19; }
static void CalcScreenY(float *y, int align) { *y = 3 * *y + 7; }
static void CalcScreenPlacement(float *x, float *y, float *w, float *h, int ha, int va)
{
    CalcScreenX(x, ha);
    CalcScreenY(y, va);
    *w *= 2;
    *h *= 3;
}

#define Window_AddDynamicFlags(i, f) (((Window *)(i))->dynamicFlags[0] |= (f))
#define Window_RemoveDynamicFlags(i, f) (((Window *)(i))->dynamicFlags[0] &= ~(f))
#define Window_SetRect(...) assert(0)
#define Menu_UpdatePosition(...) assert(0)
#define UI_PlayLocalSoundAlias(...) assert(0)
#define Item_EnableShowViaDvar(...) 1
#define Item_ListBox_MouseEnter(...) (++listMoves)
#define Item_HandleKey(...) 0
#define Item_Bind_HandleKey(...) assert(0)
#define Menu_CheckOnKey(...) 0
#define Dvar_GetInt(...) 0
#define Cbuf_ExecuteText(...) assert(0)
#define CIN_StopCinematic(...) assert(0)
#define UI_Pause(...) assert(0)
#define Menu_SetNextCursorItem(...) ((itemDef_t *)0)
#define Menu_SetPrevCursorItem(...) ((itemDef_t *)0)
#define Item_GetEditFieldDef(...) (&edit)
#define Key_SetOverstrikeMode(...) ((void)0)
#define Key_GetOverstrikeMode() 1
#define Dvar_GetVariantString(...) "player"
#define Dvar_SetFromStringByName(...) assert(0)
#define I_strncpyz(dst, src, n) snprintf(dst, n, "%s", src)
#define Item_GetCursorPosOffset(...) 0
#define I_isforfilename(...) 1
#define I_isdigit(...) 1
#define Com_GetDecimalDelimiter() '.'
#define ___toupper(c) (c)

void Menus_HandleOOBClick(displayContextDef_t *, menuDef_t *, int, qboolean);
#include "menu_pointer.h"

static void click(displayContextDef_t *dc, menuDef_t *menu, int x, int y)
{
    dc->cursorx = x;
    dc->cursory = y;
    Display_MouseMove(dc, NULL, x, y);
    Menu_HandleKey(dc, menu, 0xc8, 1);
    Menu_HandleKey(dc, menu, 0xc8, 0);
}

int main(void)
{
    static displayContextDef_t dc;
    menuDef_t left = {0}, right = {0};
    itemDef_t field = {0}, button = {0}, sibling = {0};
    dc.menuCount = dc.openMenuCount = 2;
    dc.Menus[0] = dc.menuStack[0] = &left;
    dc.Menus[1] = dc.menuStack[1] = &right;
    left.window.rect[0] = (rectDef_t){30, 25, 180, 90};
    right.window.rect[0] = (rectDef_t){150, 25, 160, 90};
    left.window.dynamicFlags[0] = 6;
    right.window.dynamicFlags[0] = 4;
    left.items = (itemDef_t *[]){&field, &button};
    left.itemCount = 2;
    right.items = (itemDef_t *[]){&sibling};
    right.itemCount = 1;
    field.parent = button.parent = &left;
    sibling.parent = &right;
    field.window.dynamicFlags[0] = button.window.dynamicFlags[0] = sibling.window.dynamicFlags[0] = 4;
    field.type = 4;
    field.dvar = "ui_name";
    field.window.rect[0] = (rectDef_t){40, 35, 90, 15};
    button.type = sibling.type = 1;
    button.action = sibling.action = action;
    button.window.rect[0] = (rectDef_t){100, 65, 110, 20};
    sibling.window.rect[0] = (rectDef_t){150, 65, 150, 20};

    /* The focused menu wins in the overlap, even with a newer sibling. */
    click(&dc, &left, 176, 74);
    assert(clicked == &button && clicks == 1);
    assert(!(sibling.window.dynamicFlags[0] & 2));

    /* Clicking once outside the text field must also activate the button. */
    click(&dc, &left, 79, 41);
    assert(g_editingField && g_editItem == &field);
    click(&dc, &left, 119, 72);
    assert(!g_editingField && !g_editItem && clicks == 2 && clicked == &button);

    /* A modal prevents sibling hover. Once dismissed, the exposed part
       of the newer panel must respond even though focus is still below. */
    left.window.staticFlags |= 0x1000000;
    Display_MouseMove(&dc, NULL, 263, 79);
    assert(!(sibling.window.dynamicFlags[0] & 2));
    left.window.staticFlags &= ~0x1000000;
    Display_MouseMove(&dc, NULL, 263, 79);
    assert(sibling.window.dynamicFlags[0] & 2);
    click(&dc, &left, 263, 79);
    assert(clicked == &sibling && clicks == 3 && (right.window.dynamicFlags[0] & 2));
    click(&dc, &right, 176, 74);
    assert(clicked == &sibling && clicks == 4);
    click(&dc, &right, 120, 74);
    assert(clicked == &button && clicks == 5 && (left.window.dynamicFlags[0] & 2));
    /* The item's rectangle includes padding. Its text rectangle uses a
       baseline, so a point just above the baseline must enter the text. */
    static itemDef_t row;
    row.parent = &left;
    row.type = 6;
    row.window.rect[0] = (rectDef_t){40, 35, 90, 30};
    row.textRect[0] = (rectDef_t){50, 50, 45, 10};
    row.mouseEnterText = row.mouseExitText = action;
    Item_MouseEnter(&dc, &row, 45, 41);
    assert((row.window.dynamicFlags[0] & 0x41) == 1 && clicks == 5 && listMoves == 1);
    Item_MouseEnter(&dc, &row, 70, 42);
    Item_MouseEnter(&dc, &row, 80, 48);
    assert((row.window.dynamicFlags[0] & 0x41) == 0x41 && clicks == 6 && listMoves == 1);
    Item_MouseEnter(&dc, &row, 70, 51);
    assert((row.window.dynamicFlags[0] & 0x41) == 1 && clicks == 7 && listMoves == 2);
    puts("PASS text enter and exit, list row padding and baseline");
    puts("PASS sibling hover, modal capture, overlap and single-click field exit");
    return 0;
}
