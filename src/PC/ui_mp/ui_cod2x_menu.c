#include "ui_cod2x_menu.h"

#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_text147.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern int I_stricmp(const char *s0, const char *s1);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern unsigned char I_isdigit(int c);
extern int I_isforfilename(int c);
extern char Com_GetDecimalDelimiter(void);
extern int ___toupper(int c);
extern const dvar_t *Dvar_FindVar(const char *name);
extern const dvar_t *Dvar_RegisterFloat(const char *, float, float, float, unsigned short);
extern const dvar_t *Dvar_RegisterBool(const char *, unsigned char, unsigned short);
extern void Dvar_SetBool(const dvar_t *, unsigned char);
extern void Dvar_SetFloat(const dvar_t *, float);

static const dvar_t *menuSpeed, *useDesktop, *desktopActive;
static float cursorRemainder[2];
static int exitX, exitY, pendingExit, outsideWindow;

void UI_Cod2xCursorReset(void)
{
    cursorRemainder[0] = cursorRemainder[1] = 0;
    pendingExit = outsideWindow = 0;
}

void UI_Cod2xCursorInit(void)
{
    menuSpeed = Dvar_RegisterFloat("m_menuSensitivity", 1, .1f, 10, 0x1001);
    useDesktop = Dvar_RegisterBool("m_useDesktopCursor", 0, 0x1001);
    desktopActive = Dvar_RegisterBool("ui_desktopCursor", 0, 0);
    UI_Cod2xCursorReset();
}

int UI_Cod2xDesktopCursor(int fullscreen)
{
    int active = !fullscreen && useDesktop && useDesktop->current.enabled;
    if (desktopActive && desktopActive->current.enabled != active) {
        Dvar_SetBool(desktopActive, active);
        UI_Cod2xCursorReset();
    }
    return active;
}

static int CursorAxis(int position, int delta, int limit, float *fraction)
{
    float scale = menuSpeed ? menuSpeed->current.value : 1;
    float movement = delta * scale + *fraction;
    if (movement <= -position || movement >= limit - position) {
        *fraction = 0;
        return movement <= -position ? 0 : limit;
    }
    *fraction = movement - (int)movement;
    return position + (int)movement;
}

void UI_Cod2xCursorStep(int *x, int *y, int dx, int dy)
{
    float scale = menuSpeed ? menuSpeed->current.value : 1;
    float nextX = *x + cursorRemainder[0] + dx*scale;
    float nextY = *y + cursorRemainder[1] + dy*scale;
    pendingExit = nextX < 0 || nextX > 640 || nextY < 0 || nextY > 480;
    *x = CursorAxis(*x, dx, 640, &cursorRemainder[0]);
    *y = CursorAxis(*y, dy, 480, &cursorRemainder[1]);
    exitX = nextX < 0 ? -1 : nextX > 640 ? 641 : *x;
    exitY = nextY < 0 ? -1 : nextY > 480 ? 481 : *y;
}

int UI_Cod2xTakeExit(int *x, int *y)
{
    if (!pendingExit) return 0;
    pendingExit = 0;
    *x = exitX;
    *y = exitY;
    return 1;
}

void UI_Cod2xSetOutside(int outside)
{
    outsideWindow = outside;
}

int UI_Cod2xOutside(void)
{
    return outsideWindow;
}

const dvar_t *UI_Cod2xFontLimit(const char *name, float value)
{
    /* A saved zero from an older profile would select the wrong font for
       every item. Registration preserves the old value and archive bit. */
    const dvar_t *d = Dvar_RegisterFloat(name, value, 0, 1, 0x1040);
    Dvar_SetFloat(d, value);
    ((dvar_t *)d)->flags &= ~1;
    return d;
}

extern const char *Dvar_GetVariantString(const char *dvarName);
extern void Dvar_SetFromStringByName(const char *dvarName, const char *string);
extern qboolean PC_ReadTokenHandle(int handle, void *token);
extern const char *String_Alloc(const char *str);
extern snd_alias_t *Com_PickSoundAlias(const char *aliasname);
extern int UI_PlayLocalSoundAlias(snd_alias_list_t *aliasList);
extern int UI_PlayLocalSoundAliasByName(const char *name);
extern unsigned int SEH_ReadCharFromString(const char **text, qboolean *trailingPunctuation);
extern int CL_TextWidth(const char *text, int maxChars, FontHandle font);
extern float CL_NormalizedTextScale(FontHandle font, float scale);
extern void CalcScreenX(float *x, int horzAlign);
extern FontHandle UI_GetFontHandle(int fontEnum, float scale);
extern void UI_DrawText(const char *text, int maxChars, FontHandle font, float x, float y, int horzAlign, int vertAlign, float scale, const vec_t *color, int style);
extern void UI_DrawTextWithCursor(const char *text, int maxChars, FontHandle font, float x, float y, int horzAlign, int vertAlign, float scale, const vec_t *color, int style, int cursorPos, int cursor);
extern editFieldDef_t *Item_GetEditFieldDef(itemDef_t *item);
extern void Item_SetCursorPos(itemDef_t *item, int cursorPos);
extern void Item_RunScript(displayContextDef_t *dc, itemDef_t *item, const char *s);
extern itemDef_t *Menu_SetNextCursorItem(displayContextDef_t *dc, menuDef_t *menu);
extern itemDef_t *Menu_SetPrevCursorItem(displayContextDef_t *dc, menuDef_t *menu);
extern void Key_SetOverstrikeMode(qboolean state);
extern itemDef_t *g_editItem;

enum { NUMBER_BOOL = 0, NUMBER_FLOAT = 1, NUMBER_VEC2 = 2, NUMBER_VEC4 = 4, NUMBER_INT = 5, NUMBER_ENUM = 6,
       NUMBER_STRING = 7 };   /* dvar types */

/* ---- The dvar of a slider or a value field -------------------------------- */

typedef struct {
    const dvar_t *dvar;   /* NULL: there is no such number, the item shows 0 and sets nothing */
    int index;            /* which number of a dvar with several, -1 for a dvar of one */
    float divisor;
    qboolean reversed;    /* the item shows offset minus the dvar */
    float offset;
} cod2xItemNumber_t;

static int Cod2x_NumberCount(const dvar_t *dvar)
{
    if (dvar->type >= NUMBER_VEC2 && dvar->type <= NUMBER_VEC4)
        return dvar->type;
    return dvar->type == NUMBER_FLOAT || dvar->type == NUMBER_BOOL || dvar->type == NUMBER_INT ||
           dvar->type == NUMBER_ENUM;
}

static qboolean Cod2x_IsWholeNumber(const dvar_t *dvar)
{
    return dvar->type == NUMBER_BOOL || dvar->type == NUMBER_INT || dvar->type == NUMBER_ENUM;
}

/* Returns 0 when the name is a plain one for the game: a float or text dvar, or none. */
static qboolean Cod2x_ReadItemName(const char *name, cod2xItemNumber_t *number)
{
    char plain[128];
    const char *end, *rest;
    size_t length;

    memset(number, 0, sizeof(*number));
    number->index = -1;
    number->divisor = 1.0f;
    if (!name || !name[0])
        return 1;

    /* No dvar name starts with a digit, so "1-name" is a subtraction. */
    if ((name[0] >= '0' && name[0] <= '9') || name[0] == '.') {
        char *after;
        float offset = strtof(name, &after);
        if (after != name && after[0] == '-' && after[1]) {
            if (!isfinite(offset))
                return 1;
            number->reversed = 1;
            number->offset = offset;
            name = after + 1;
        }
    }

    end = strpbrk(name, "[/");
    if (!end && !number->reversed) {
        const dvar_t *dvar = Dvar_FindVar(name);
        if (!dvar || !Cod2x_IsWholeNumber(dvar))
            return 0;
        number->dvar = dvar;
        return 1;
    }

    length = end ? (size_t)(end - name) : strlen(name);
    if (length >= sizeof(plain))
        return 1;
    memcpy(plain, name, length);
    plain[length] = '\0';

    rest = end;
    if (rest && *rest == '[') {
        long index = strtol(rest + 1, NULL, 10);
        if (index < 0 || index > 3)
            return 1;
        number->index = (int)index;
        rest = strchr(rest, '/');
    }
    if (rest && *rest == '/') {
        float divisor = (float)atof(rest + 1);
        if (isfinite(divisor) && divisor != 0.0f)
            number->divisor = divisor;
    }

    if (plain[0]) {
        const dvar_t *dvar = Dvar_FindVar(plain);
        int count = dvar ? Cod2x_NumberCount(dvar) : 0;
        if (number->index < 0 ? count == 1 : count > 1 && number->index < count)
            number->dvar = dvar;
    }
    return 1;
}

qboolean UI_Cod2xGetItemNumber(const char *name, float *value)
{
    cod2xItemNumber_t number;
    const dvar_t *dvar;
    float shown;

    if (!Cod2x_ReadItemName(name, &number))
        return 0;

    dvar = number.dvar;
    *value = 0.0f;
    if (!dvar)
        return 1;
    if (number.index >= 0)
        shown = dvar->current.vector[number.index];
    else if (dvar->type == NUMBER_FLOAT)
        shown = dvar->current.value;
    else if (dvar->type == NUMBER_BOOL)
        shown = dvar->current.enabled ? 1.0f : 0.0f;
    else
        shown = (float)dvar->current.integer;
    if (number.reversed)
        shown = number.offset - shown;
    shown /= number.divisor;
    if (isfinite(shown))
        *value = shown;
    return 1;
}

qboolean UI_Cod2xSetItemNumber(const char *name, float value)
{
    cod2xItemNumber_t number;
    const dvar_t *dvar;
    char text[128];

    if (!Cod2x_ReadItemName(name, &number))
        return 0;

    dvar = number.dvar;
    value *= number.divisor;
    if (number.reversed)
        value = number.offset - value;
    if (!dvar || !isfinite(value))
        return 1;

    if (Cod2x_IsWholeNumber(dvar)) {
        double whole = floor((double)value + 0.5);
        if (whole < (double)INT_MIN)
            whole = (double)INT_MIN;
        else if (whole > (double)INT_MAX)
            whole = (double)INT_MAX;
        Com_sprintf(text, sizeof(text), "%i", (int)whole);
    } else if (number.index < 0) {
        Com_sprintf(text, sizeof(text), "%g", (double)value);
    } else {
        int count = Cod2x_NumberCount(dvar), length = 0, i;
        for (i = 0; i < count; i++) {
            float part = i == number.index ? value : dvar->current.vector[i];
            Com_sprintf(text + length, (int)sizeof(text) - length, i ? " %g" : "%g", (double)part);
            length += (int)strlen(text + length);
        }
    }
    Dvar_SetFromStringByName(dvar->name, text);
    return 1;
}

float UI_Cod2xItemNumberStep(const char *name)
{
    cod2xItemNumber_t number;

    if (!Cod2x_ReadItemName(name, &number) || !number.dvar || !Cod2x_IsWholeNumber(number.dvar))
        return 0.0f;
    return 1.0f / fabsf(number.divisor);
}

const dvar_t *UI_Cod2xItemDvar(const char *name, int *index)
{
    cod2xItemNumber_t number;

    if (!Cod2x_ReadItemName(name, &number)) {
        *index = -1;
        return Dvar_FindVar(name);
    }
    *index = number.index;
    return number.dvar;
}

/* A name that is not a dvar's own: typing into it would make a new dvar called so. */
static qboolean Cod2x_IsNumberForm(const char *name)
{
    cod2xItemNumber_t number;

    return Cod2x_ReadItemName(name, &number) && (!number.dvar || I_stricmp(name, number.dvar->name) != 0);
}

/* ---- soundloopdvar -------------------------------------------------------- */

/* A channel keeps pointing at the alias it plays, so the copies with the changed
   volume stay here. The copy unused for the longest time goes first. */
#define COD2X_LOOP_COPIES 64

typedef struct {
    const snd_alias_t *source;
    unsigned int used;
    snd_alias_t alias;
} cod2xLoopCopy_t;

static cod2xLoopCopy_t cod2xLoopCopies[COD2X_LOOP_COPIES];
static unsigned int cod2xLoopClock;

/* soundloopdvar "<alias>", "<dvar>": soundloop with the volume of a dvar. */
qboolean MenuParse_soundLoopDvar(const char (*item)[4], int handle)
{
    menuDef_t *menu = (menuDef_t *)item;
    pc_token_t alias;
    pc_token_t dvar;

    if (!PC_ReadTokenHandle(handle, &alias) || alias.type == 5)
        return 0;
    if (!PC_ReadTokenHandle(handle, &dvar))
        return 0;
    if (dvar.type == 5 && !strcmp(dvar.string, ",") && !PC_ReadTokenHandle(handle, &dvar))
        return 0;
    if (dvar.type == 5)   /* a brace or a comma where the dvar belongs */
        return 0;

    if (alias.string[0]) {
        menu->soundName = String_Alloc(alias.string);
        menu->soundLoopDvar = String_Alloc(dvar.string);
    }
    return 1;
}

static float Cod2x_LoopVolume(const char *dvarName)
{
    const dvar_t *dvar = dvarName[0] ? Dvar_FindVar(dvarName) : NULL;

    if (!dvar)
        return 1.0f;
    switch (dvar->type) {
    case NUMBER_BOOL:
        return dvar->current.enabled ? 1.0f : 0.0f;
    case NUMBER_FLOAT:
        return dvar->current.value;
    case NUMBER_INT:
        return (float)dvar->current.integer;
    case NUMBER_STRING:
        return dvar->current.string ? (float)atof(dvar->current.string) : 1.0f;
    default:
        return 1.0f;
    }
}

static snd_alias_t *Cod2x_LoopCopy(const snd_alias_t *source)
{
    cod2xLoopCopy_t *copy = &cod2xLoopCopies[0];
    int i;

    for (i = 0; i < COD2X_LOOP_COPIES; i++) {
        if (cod2xLoopCopies[i].source == source) {
            copy = &cod2xLoopCopies[i];
            break;
        }
        if (cod2xLoopCopies[i].used < copy->used)
            copy = &cod2xLoopCopies[i];
    }
    copy->source = source;
    copy->used = ++cod2xLoopClock;
    copy->alias = *source;
    return &copy->alias;
}

/* The game repeats the loop in every frame the menu is drawn; the sound system then
   goes on with the one that plays and takes its volume from the alias again. A loop
   nobody repeats stops, so at volume 0 there is nothing to do. */
void UI_Cod2xPlayMenuLoop(const menuDef_t *menu)
{
    snd_alias_list_t list;
    snd_alias_t *alias;
    float volume;

    if (!menu->soundLoopDvar) {
        UI_PlayLocalSoundAliasByName(menu->soundName);
        return;
    }
    volume = Cod2x_LoopVolume(menu->soundLoopDvar);
    if (!(volume > 0.0f))
        return;
    alias = Com_PickSoundAlias(menu->soundName);
    if (!alias)
        return;
    if (volume != 1.0f) {
        alias = Cod2x_LoopCopy(alias);
        /* The game keeps the volume of an alias within 0 to 1. */
        alias->fVolMin = fminf(alias->fVolMin * volume, 1.0f);
        alias->fVolMax = fminf(alias->fVolMax * volume, 1.0f);
    }
    memset(&list, 0, sizeof(list));
    list.aliasName = alias->pszAliasName;
    list.head = alias;
    list.count = 1;
    UI_PlayLocalSoundAlias(&list);
}

/* ---- Edit fields ---------------------------------------------------------- */

#define COD2X_EDIT_TYPES 0x70210   /* edit, numeric, valid file, decimal and upper case fields */
#define COD2X_EDIT_SIZE 0x400
#define COD2X_EDIT_TYPED 0xff      /* typing stops at this length, as in the game */

enum { KEY_TAB = 9, KEY_ENTER = 0xd, KEY_ESCAPE = 0x1b, KEY_UP = 0x9a, KEY_DOWN = 0x9b, KEY_LEFT = 0x9c,
       KEY_RIGHT = 0x9d, KEY_DEL = 0xa2, KEY_HOME = 0xa5, KEY_END = 0xa6, KEY_KP_HOME = 0xb6, KEY_KP_UP = 0xb7,
       KEY_KP_LEFT = 0xb9, KEY_KP_RIGHT = 0xbb, KEY_KP_END = 0xbc, KEY_KP_DOWN = 0xbd, KEY_KP_ENTER = 0xbf,
       KEY_KP_DEL = 0xc1, KEY_CHAR = 0x400 };

int UI_Cod2xCharAt(const char *text, int pos)
{
    return Cod2x_CharBytes(text + pos);
}

int UI_Cod2xCharBefore(const char *text, int pos)
{
    return Cod2x_PrevChar(text, pos);
}

/* The next piece of text that holds no code: every character a code can start with
   ends one. Returns the bytes read. */
static int Cod2x_LiteralPiece(const char *text, int length, char *piece, int size, int *chars)
{
    int used = 0;

    *chars = 0;
    while (used < length && text[used]) {
        const char *next = text + used;
        int bytes;
        SEH_ReadCharFromString(&next, NULL);
        bytes = (int)(next - (text + used));
        if (bytes > length - used)
            break;
        if (used + bytes >= size)
            break;
        memcpy(piece + used, text + used, (size_t)bytes);
        used += bytes;
        ++*chars;
        if (bytes == 1 && strchr("^$&@", text[used - 1]))
            break;
    }
    piece[used] = '\0';
    return used;
}

float UI_Cod2xLiteralWidth(const char *text, int length, FontHandle font, float scale)
{
    char piece[256];
    int width = 0, chars, bytes;

    while ((bytes = Cod2x_LiteralPiece(text, length, piece, sizeof(piece), &chars)) > 0) {
        width += CL_TextWidth(piece, 0, font);
        text += bytes;
        length -= bytes;
    }
    return (float)width * CL_NormalizedTextScale(font, scale);
}

void UI_Cod2xDrawLiteral(const char *text, int length, FontHandle font, float x, float y, int horzAlign,
                         int vertAlign, float scale, const vec_t *color, int style, int cursorPos, int cursor)
{
    char piece[256];
    qboolean cursorDrawn = cursorPos < 0;

    for (;;) {
        int chars, bytes = Cod2x_LiteralPiece(text, length, piece, sizeof(piece), &chars);
        qboolean last = bytes >= length || !text[bytes];

        if (!cursorDrawn && (cursorPos < bytes || last)) {
            /* The renderer counts characters, not bytes. */
            const char *p = piece;
            int before = 0;
            while (p < piece + cursorPos && *p) {
                SEH_ReadCharFromString(&p, NULL);
                ++before;
            }
            UI_DrawTextWithCursor(piece, 0x7fffffff, font, x, y, horzAlign, vertAlign, scale, color, style, before,
                                  cursor);
            cursorDrawn = 1;
        } else if (bytes) {
            UI_DrawText(piece, 0x7fffffff, font, x, y, horzAlign, vertAlign, scale, color, style);
        }
        if (last || !bytes)
            return;
        x += (float)CL_TextWidth(piece, 0, font) * CL_NormalizedTextScale(font, scale);
        text += bytes;
        length -= bytes;
        cursorPos -= bytes;
    }
}

/* The field's text as the game edits it. Returns its length. */
static int Cod2x_EditText(const itemDef_t *item, const editFieldDef_t *edit, char *text)
{
    int length;

    I_strncpyz(text, Dvar_GetVariantString(item->dvar), COD2X_EDIT_SIZE);
    length = (int)strlen(text);
    if (edit->maxChars > 0 && length > edit->maxChars) {
        length = Cod2x_WholeBytes(text, edit->maxChars);
        text[length] = '\0';
    }
    return length;
}

/* Puts the cursor at a place of the text and moves the drawn part so that it shows. */
static void Cod2x_PlaceCursor(itemDef_t *item, editFieldDef_t *edit, const char *text, int length, int cursor)
{
    int offset = edit->paintOffset;

    if (cursor < 0)
        cursor = 0;
    else if (cursor > length)
        cursor = length;
    if (offset < 0 || offset > length)
        offset = 0;
    cursor = Cod2x_WholeBytes(text, cursor);
    offset = Cod2x_WholeBytes(text, offset);
    if (offset > cursor)
        offset = cursor;
    while (edit->maxPaintChars > 0 && cursor - offset > edit->maxPaintChars)
        offset += UI_Cod2xCharAt(text, offset);
    edit->paintOffset = offset;
    Item_SetCursorPos(item, cursor);
}

static void Cod2x_StartEdit(displayContextDef_t *dc, itemDef_t *item, qboolean clicked)
{
    editFieldDef_t *edit;
    char text[COD2X_EDIT_SIZE];
    int length, end, pos, best;
    float x, cursorX, nearest = FLT_MAX;
    FontHandle font;

    Key_SetOverstrikeMode(0);
    edit = item ? Item_GetEditFieldDef(item) : NULL;
    if (!edit || !item->dvar)
        return;
    length = Cod2x_EditText(item, edit, text);
    if (!clicked) {
        edit->paintOffset = 0;
        Cod2x_PlaceCursor(item, edit, text, length, length);
        return;
    }

    /* The nearest place in the part of the text that is drawn, where it is drawn. */
    if (edit->paintOffset < 0 || edit->paintOffset > length)
        edit->paintOffset = 0;
    pos = best = edit->paintOffset;
    end = edit->maxPaintChars > 0 && edit->maxPaintChars < length - pos ? pos + edit->maxPaintChars : length;
    font = UI_GetFontHandle(item->fontEnum, item->textscale);
    x = item->textRect[0].x + item->textRect[0].w + (item->text && item->text[0] ? 8.0f : 0.0f);
    cursorX = (float)dc->cursorx;
    CalcScreenX(&cursorX, 4);
    while (font) {
        float place = x + UI_Cod2xLiteralWidth(text + edit->paintOffset, pos - edit->paintOffset, font,
                                               item->textscale);
        CalcScreenX(&place, item->window.rect[0].horzAlign);
        if (fabsf(place - cursorX) < nearest) {
            nearest = fabsf(place - cursorX);
            best = pos;
        }
        if (pos >= end)
            break;
        pos += UI_Cod2xCharAt(text, pos);
    }
    Item_SetCursorPos(item, best);
}

void UI_Cod2xBeginEdit(itemDef_t *item)
{
    Cod2x_StartEdit(NULL, item, 0);
}

void UI_Cod2xClickEdit(displayContextDef_t *dc, itemDef_t *item)
{
    Cod2x_StartEdit(dc, item, 1);
}

/* With NumLock on, or Alt held for a character code, a keypad key types a digit and
   its other meaning is not wanted. A Mac keypad always types. */
static qboolean Cod2x_KeypadTypes(void)
{
#if COD2_WINDOWS_NATIVE
    extern int Win_Cod2xNumLock(void);
    extern qkey_t *keys;
    return Win_Cod2xNumLock() || (keys && keys[0x9e].down);
#else
    return 1;
#endif
}

/* Focus moves to another item, and editing goes on there if it is an edit field. */
static void Cod2x_EditOther(itemDef_t *other)
{
    if (other && (unsigned int)other->type <= 0x12 && ((1 << other->type) & COD2X_EDIT_TYPES)) {
        g_editItem = other;
        UI_Cod2xBeginEdit(other);
    }
}

static void Cod2x_StoreEdit(itemDef_t *item, editFieldDef_t *edit, char *text, int cursor)
{
    int length;

    Dvar_SetFromStringByName(item->dvar, text);
    length = Cod2x_EditText(item, edit, text);   /* the dvar may have changed it */
    Cod2x_PlaceCursor(item, edit, text, length, cursor);
}

static qboolean Cod2x_EditType(displayContextDef_t *dc, itemDef_t *item, editFieldDef_t *edit, char *text, int length,
                               int cursor, int ch)
{
    if (ch <= 0x1f || ch > 0xff)
        return 1;
    if (item->type == 0x10 && !I_isforfilename(ch))
        return 1;
    if (item->type == 9 && !I_isdigit(ch))
        return 0;
    if (item->type == 0x11) {
        if (ch == (unsigned char)Com_GetDecimalDelimiter())
            ch = '.';
        else if (!I_isdigit(ch))
            return 0;
    }
    if (item->type == 0x12)
        ch = ___toupper(ch);

    if (length >= COD2X_EDIT_TYPED || (edit->maxChars > 0 && length >= edit->maxChars))
        return 1;
    memmove(text + cursor + 1, text + cursor, (size_t)(length - cursor + 1));
    text[cursor] = (char)ch;
    Cod2x_StoreEdit(item, edit, text, cursor + 1);
    if (edit->maxCharsGotoNext && edit->maxChars > 0 && item->cursorPos[0] >= edit->maxChars)
        Cod2x_EditOther(Menu_SetNextCursorItem(dc, item->parent));
    return 1;
}

qboolean UI_Cod2xEditKey(displayContextDef_t *dc, itemDef_t *item, int key)
{
    editFieldDef_t *edit = item ? Item_GetEditFieldDef(item) : NULL;
    char text[COD2X_EDIT_SIZE];
    int length, cursor, bytes;
    qboolean fixed;

    if (!edit || !item->dvar)
        return 0;
    Key_SetOverstrikeMode(0);
    if (key >= KEY_KP_HOME && key <= KEY_KP_DEL && key != KEY_KP_ENTER && Cod2x_KeypadTypes())
        return 1;

    length = Cod2x_EditText(item, edit, text);
    cursor = item->cursorPos[0];
    if (cursor < 0 || cursor > length)
        cursor = length;
    cursor = Cod2x_WholeBytes(text, cursor);
    fixed = Cod2x_IsNumberForm(item->dvar);

    if (key == (KEY_CHAR | 8)) {
        bytes = UI_Cod2xCharBefore(text, cursor);
        if (bytes && !fixed) {
            memmove(text + cursor - bytes, text + cursor, (size_t)(length - cursor + 1));
            Cod2x_StoreEdit(item, edit, text, cursor - bytes);
        }
        return 1;
    }
    if (key & KEY_CHAR)
        return fixed ? 1 : Cod2x_EditType(dc, item, edit, text, length, cursor, key & ~KEY_CHAR);

    switch (key) {
    case KEY_DEL:
    case KEY_KP_DEL:
        bytes = UI_Cod2xCharAt(text, cursor);
        if (bytes && !fixed) {
            memmove(text + cursor, text + cursor + bytes, (size_t)(length - cursor - bytes + 1));
            Cod2x_StoreEdit(item, edit, text, cursor);
        }
        return 1;
    case KEY_LEFT:
    case KEY_KP_LEFT:
        Cod2x_PlaceCursor(item, edit, text, length, cursor - UI_Cod2xCharBefore(text, cursor));
        return 1;
    case KEY_RIGHT:
    case KEY_KP_RIGHT:
        Cod2x_PlaceCursor(item, edit, text, length, cursor + UI_Cod2xCharAt(text, cursor));
        return 1;
    case KEY_HOME:
    case KEY_KP_HOME:
        Cod2x_PlaceCursor(item, edit, text, length, 0);
        return 1;
    case KEY_END:
    case KEY_KP_END:
        Cod2x_PlaceCursor(item, edit, text, length, length);
        return 1;
    case KEY_TAB:
    case KEY_DOWN:
    case KEY_KP_DOWN:
        Cod2x_EditOther(Menu_SetNextCursorItem(dc, item->parent));
        return 1;
    case KEY_UP:
    case KEY_KP_UP:
        Cod2x_EditOther(Menu_SetPrevCursorItem(dc, item->parent));
        return 1;
    case KEY_ENTER:
    case KEY_KP_ENTER:
        if (item->onAccept)
            Item_RunScript(dc, item, item->onAccept);
        return 0;
    case KEY_ESCAPE:
        return 0;
    }
    return 1;
}

#include "ui_cod2x_controls147.inc"

extern void Dvar_SetInt(const dvar_t *, int);
extern void Dvar_SetString(const dvar_t *, const char *);
static const dvar_t *showGame, *hideBackground, *backgroundButton, *shownPreview;

void UI_Cod2xBackgroundInit(void)
{
    showGame = Dvar_RegisterBool("ui_showGame", 0, 0);
    hideBackground = Dvar_RegisterBool("ui_background_hide", 0, 0);
    backgroundButton = Dvar_RegisterInt("ui_options_showGame", 0, 0, 2, 0);
    shownPreview = Dvar_RegisterString("ui_options_previewShown", "0", 0);
}

int UI_Cod2xBackgroundFrame(int inGame)
{
    if (!showGame)
        return 0;
    if (!inGame && showGame->current.enabled) {
        Dvar_SetBool(showGame, 0);
        Dvar_SetFromStringByName("ui_background_dim", "1");
    }
    int visible = inGame && showGame->current.enabled;
    int button = inGame ? 1 + visible : 0;
    if (hideBackground->current.enabled != visible)
        Dvar_SetBool(hideBackground, visible);
    if (backgroundButton->current.integer != button)
        Dvar_SetInt(backgroundButton, button);

    /* Each options section picks a preview. Keep that choice while the
       live match replaces the preview and the menu background. */
    const char *selected = visible ? "0" : Dvar_GetVariantString("ui_options_preview");
    if (!selected || !*selected)
        selected = "0";
    if (strcmp(shownPreview->current.string, selected))
        Dvar_SetString(shownPreview, selected);
    return visible;
}

#endif
