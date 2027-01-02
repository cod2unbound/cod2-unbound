/* The menu engine with the game's whole menu code: loader, painter, keys and mouse,
   its script reader and its dvars. Only the renderer, the sound system, the files and
   the memory are stand-ins, and every menu file here is written for this test. */
#include "common_types.h"
#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/ui_mp/ui_cod2x_menu.h"
#define ON 1
#define MENUS 512
#else
#define ON 0
#define MENUS 128
#endif

extern MenuList *UI_LoadMenus(const char *menuFile, int imageTrack);
extern MenuList *UI_LoadMenu(const char *menuFile, int imageTrack);
extern void UI_AddMenuList(displayContextDef_t *dc, MenuList *menuList);
extern void Menu_Setup(displayContextDef_t *dc);
extern void String_Init(void);
extern menuDef_t *Menus_FindByName(displayContextDef_t *dc, const char *p);
extern qboolean Menus_OpenByName(displayContextDef_t *dc, const char *p);
extern void Menus_CloseAll(displayContextDef_t *dc);
extern menuDef_t *Menu_GetFocused(displayContextDef_t *dc);
extern void Menu_HandleKey(displayContextDef_t *dc, menuDef_t *menu, int key, qboolean down);
extern void Menu_PaintAll(displayContextDef_t *dc);
extern qboolean Display_MouseMove(displayContextDef_t *dc, void *p, int x, int y);
extern itemDef_t *Menu_GetMatchingItemByNumber(menuDef_t *menu, int index, const char *name);
extern qboolean g_editingField;
extern editFieldDef_t *Item_GetEditFieldDef(itemDef_t *);
extern void Com_InitThreadData(int);
extern void Dvar_Init(void);
extern const dvar_t *Dvar_FindVar(const char *);
extern const char *Dvar_GetVariantString(const char *);
extern const char *Dvar_GetString(const char *);
extern void Dvar_SetFromStringByName(const char *, const char *);
extern const dvar_t *Dvar_RegisterInt(const char *, int, int, int, unsigned short);
extern const dvar_t *Dvar_RegisterBool(const char *, unsigned char, unsigned short);
extern const dvar_t *Dvar_RegisterFloat(const char *, float, float, float, unsigned short);
extern const dvar_t *Dvar_RegisterVec2(const char *, float, float, float, float, unsigned short);
extern const dvar_t *Dvar_RegisterVec4(const char *, float, float, float, float, float, float, unsigned short);
extern const dvar_t *Dvar_RegisterEnum(const char *, const char **, int, unsigned short);

enum { MOUSE1 = 0xc8, MOUSE2 = 0xc9, K_CHAR = 0x400, UP = 0x9a, DOWN = 0x9b, LEFT = 0x9c, RIGHT = 0x9d, INS = 0xa1,
       DEL = 0xa2, K_HOME = 0xa5, K_END = 0xa6, KP_LEFT = 0xb9, KP_ENTER = 0xbf };

/* ---- Data the engine keeps in its tables ---------------------------------- */

const char str_002157b8[] = "", str_00219524[] = "off", str_00219528[] = "on", str_0021a570[] = "origin",
           str_0021eb5c[] = "type", str_002ace30[] = "text";
int scriptCommandCount = 28;
define_t *globaldefines;
source_t *sourceFiles[64];
int numtokens;
dvar_t *sortedDvars;
int dvarCount, dvar_modifiedFlags;
TraceThreadInfo g_traceThreadInfo[1];
keywordHash_t *itemParseKeywordHash[512];
qboolean g_waitingForKey;
itemDef_t *g_editItem;
static float white[4] = {1, 1, 1, 1};
void *imp_colorWhite = white;
static LegacyHacks hacks;
static LegacyHacks *hacksPointer = &hacks;
void *imp_legacyHacks = &hacksPointer;
static sharedUiInfo_t shared;
void *imp_clc;
void CL_AddReliableCommand(const char *cmd) { (void)cmd; abort(); }
void CL_WritePacket(void) { abort(); }
void *imp_sharedUiInfo = &shared;
static void *values[8];
void *Sys_GetValue(int index) { return values[index]; }
void Sys_SetValue(int index, void *value) { values[index] = value; }

/* The table of character kinds dvar.c looks names up in. */
static struct { char head[0x34]; int kinds[128]; } kinds;
byte *__DefaultRuneLocale = (byte *)&kinds;
int ___maskrune(int character, unsigned long mask) { (void)character; (void)mask; return 0; }
int stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int strnicmp(const char *a, const char *b, size_t size) { return strncasecmp(a, b, size); }

/* ---- Memory and files ------------------------------------------------------ */

static void *blocks[400000];
static int blockCount;
static void *block(size_t size)
{
    assert(blockCount < (int)(sizeof(blocks) / sizeof(blocks[0])));
    return blocks[blockCount++] = calloc(1, size ? size : 1);
}
void *Hunk_AllocAlignInternal(int size, int alignment) { assert(size >= 0); (void)alignment; return block((size_t)size); }
void *Hunk_AllocLowAlignInternal(int size, int alignment) { return Hunk_AllocAlignInternal(size, alignment); }
void *GetMemory(unsigned long size) { return malloc(size); }
void *GetClearedMemory(unsigned long size) { return calloc(1, size); }
void FreeMemory(void *memory) { free(memory); }
void *Z_MallocInternal(int size) { return calloc(1, (size_t)size); }
void Z_FreeInternal(void *memory) { free(memory); }
char *CopyStringInternal(const char *text) { return strdup(text); }

typedef struct { const char *name; const char *text; int position, bytes; } file_t;
static file_t files[8];
static int openHandles;
static void put(int slot, const char *name, const char *text) { files[slot] = (file_t){name, text, 0}; }
static int openFile(const char *name, fileHandle_t *handle)
{
    for (int i = 0; i < 8; i++)
        if (files[i].name && !strcasecmp(files[i].name, name)) {
            files[i].position = 0;
            *handle = (fileHandle_t)(i + 1);
            openHandles++;
            return files[i].bytes ? files[i].bytes : (int)strlen(files[i].text);
        }
    *handle = 0;
    return -1;
}
int FS_FOpenFileRead(const char *name, fileHandle_t *file, qboolean unique) { (void)unique; return openFile(name, file); }
int FS_FOpenFileByMode(const char *name, fileHandle_t *file, fsMode_t mode) { (void)mode; return openFile(name, file); }
int FS_Read(void *buffer, int length, fileHandle_t handle)
{
    file_t *file = &files[handle - 1];
    int left = (file->bytes ? file->bytes : (int)strlen(file->text)) - file->position;
    if (length > left)
        length = left;
    memcpy(buffer, file->text + file->position, (size_t)length);
    file->position += length;
    return length;
}
void FS_FCloseFile(fileHandle_t handle) { (void)handle; openHandles--; }
int FS_ReadFile(const char *name, void **buffer) { (void)name; *buffer = NULL; return -1; }
void FS_FreeFile(void *buffer) { free(buffer); }

/* ---- The game's messages ---------------------------------------------------- */

static char messages[1 << 16];
static char dropped[1024];
static jmp_buf drop;
static int quiet;
static void add(const char *text)
{
    size_t length = strlen(messages);
    snprintf(messages + length, sizeof(messages) - length, "%s", text);
}
void Com_Printf(const char *format, ...)
{
    char text[4096];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (!quiet)
        add(text);
}
void Com_PrintMessage(int channel, const char *text) { (void)channel; if (!quiet) add(text); }
void Com_Error(int code, const char *format, ...)
{
    va_list args;
    (void)code;
    va_start(args, format);
    vsnprintf(dropped, sizeof(dropped), format, args);
    va_end(args);
    longjmp(drop, 1);
}
static int said(const char *text) { return strstr(messages, text) != NULL; }

/* ---- Drawing: 10 units for each character of a text at scale 1 -------------- */

typedef struct { char text[1100]; float x, y; int cursor; char cursorChar; } draw_t;
static draw_t draws[4096];
static int drawCount, ownerDraws, pictures;
static float pictureX[64];
unsigned int SEH_ReadCharFromString(const char **text, qboolean *trailing)
{
    if (trailing)
        *trailing = 0;
    return (unsigned char)*(*text)++;
}
int CL_TextWidth(const char *text, int maxChars, FontHandle font)
{
    int width = 0;
    (void)font;
    if (maxChars <= 0)
        maxChars = 0x7fffffff;
    for (; *text && maxChars > 0; text++) {
        if (text[0] == '^' && text[1] >= '0' && text[1] <= '9') {   /* the renderer's colour code */
            text++;
            continue;
        }
        width += 10;
        maxChars--;
    }
    return width;
}
float CL_NormalizedTextScale(FontHandle font, float scale) { (void)font; return scale; }
int UI_TextWidth(const char *text, int maxChars, FontHandle font, float scale)
{
    return (int)((float)CL_TextWidth(text, maxChars, font) * scale);
}
int UI_TextHeight(FontHandle font, float scale) { (void)font; return (int)(10 * scale); }
FontHandle UI_GetFontHandle(int font, float scale) { static int fonts; (void)font; (void)scale; return (FontHandle)&fonts; }
static void drawn(const char *text, float x, float y, int cursor, int character)
{
    draw_t *entry = &draws[drawCount < 4095 ? drawCount++ : 4095];
    snprintf(entry->text, sizeof(entry->text), "%s", text);
    entry->x = x;
    entry->y = y;
    entry->cursor = cursor;
    entry->cursorChar = (char)character;
}
void UI_DrawText(const char *text, int maxChars, FontHandle font, float x, float y, int h, int v, float scale,
                 const vec_t *color, int style)
{
    (void)maxChars; (void)font; (void)h; (void)v; (void)scale; (void)color; (void)style;
    drawn(text, x, y, -1, 0);
}
void UI_DrawTextWithCursor(const char *text, int maxChars, FontHandle font, float x, float y, int h, int v, float scale,
                           const vec_t *color, int style, int cursor, int character)
{
    (void)maxChars; (void)font; (void)h; (void)v; (void)scale; (void)color; (void)style;
    drawn(text, x, y, cursor, character);
}
void UI_DrawHandlePic(float x, float y, float w, float h, int ha, int va, const vec_t *color, MaterialHandle material)
{
    (void)y; (void)w; (void)h; (void)ha; (void)va; (void)color; (void)material;
    assert(isfinite(x));
    if (pictures < 64)
        pictureX[pictures++] = x;
}
void UI_DrawRect(float x, float y, float w, float h, int ha, int va, float s, const vec_t *c) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)s; (void)c; }
static int ownTeamFill, resetMarks;
void UI_FillRect(float x, float y, float w, float h, int ha, int va, const vec_t *c)
{
    (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va;
    if (x >= 100 && y >= 30 && x+w <= 110 && y+h <= 40 && w > 0 && h > 0)
        ++resetMarks;
    if (c && c[0] == .25f && c[1] == .5f && c[2] == .75f)
        ++ownTeamFill;
}
void UI_DrawSides(float x, float y, float w, float h, int ha, int va, float s, const vec_t *c) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)s; (void)c; }
void UI_DrawTopBottom(float x, float y, float w, float h, int ha, int va, float s, const vec_t *c) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)s; (void)c; }
void UI_DrawLoadBar(float x, float y, float w, float h, int ha, int va, const vec_t *c, MaterialHandle m) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)c; (void)m; }
void CalcScreenPlacement(float *x, float *y, float *w, float *h, int ha, int va) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; }
void CalcScreenX(float *x, int align) { (void)x; (void)align; }
void CalcScreenY(float *y, int align) { (void)y; (void)align; }
void *CL_RegisterMaterialNoMip(const char *name, int track) { static int material; (void)name; (void)track; return &material; }
MaterialHandle CL_Material_Duplicate(MaterialHandle material, const char *name) { (void)name; return material; }
FontHandle CL_RegisterFont(const char *name, int track) { (void)name; (void)track; return UI_GetFontHandle(0, 1); }
void CL_DuplicateFont(FontHandle font, const char *name) { (void)font; (void)name; }
int CG_DemoBarHidesItem(const struct displayContextDef_s *dc, const void *rect) { (void)dc; (void)rect; return 0; }

/* ---- Sound ------------------------------------------------------------------ */

static SoundFile soundFile;
static snd_alias_t aliases[2] = {{.pszAliasName = "loop", .soundFile = &soundFile, .fVolMin = 0.5f, .fVolMax = 0.8f, .flags = 1},
                                 {.pszAliasName = "click", .fVolMin = 1, .fVolMax = 1}};
static snd_alias_list_t aliasLists[2] = {{.aliasName = "loop", .head = &aliases[0], .count = 1},
                                         {.aliasName = "click", .head = &aliases[1], .count = 1}};
static int loops;
static float loopVolume;
static const char *loopName;
snd_alias_list_t *Com_FindSoundAlias(const char *name)
{
    for (int i = 0; i < 2; i++)
        if (!strcasecmp(name, aliasLists[i].aliasName))
            return &aliasLists[i];
    return NULL;
}
snd_alias_t *Com_PickSoundAlias(const char *name)
{
    snd_alias_list_t *list = name ? Com_FindSoundAlias(name) : NULL;
    return list ? list->head : NULL;
}
int UI_PlayLocalSoundAlias(snd_alias_list_t *list)
{
    if (!list || !(list->head->flags & 1))
        return 0;
    loops++;
    loopVolume = list->head->fVolMin;
    loopName = list->head->pszAliasName;
    assert(list->head->soundFile == &soundFile);
    return 0;
}
int UI_PlayLocalSoundAliasByName(const char *name) { return UI_PlayLocalSoundAlias(Com_FindSoundAlias(name)); }
void Com_DuplicateSoundAlias(snd_alias_list_t *alias, const char *name) { (void)alias; (void)name; }

/* ---- The rest of the game ---------------------------------------------------- */

static int overstrike, catcher = 8;
int Key_GetOverstrikeMode(void) { return overstrike; }
void Key_SetOverstrikeMode(qboolean state) { overstrike = state; }
static char bindings[256][1024];
void Key_GetBindingBuf(int key, char *buffer, int size) { assert(key >= 0 && key < 256); snprintf(buffer, size, "%s", bindings[key]); }
void Key_KeynumToStringBuf(int key, char *buffer, int size) { snprintf(buffer, (size_t)size, "KEY%d", key); }
void Key_SetBinding(int key, const char *binding) { assert(key >= 0 && key < 256); snprintf(bindings[key], 1024, "%s", binding); }
int Key_GetCatcher(void) { return catcher; }
void Key_SetCatcher(int value) { catcher = value; }
static char lastCommand[1024];
void Cbuf_ExecuteText(int when, const char *text) { (void)when; snprintf(lastCommand,sizeof(lastCommand),"%s",text); }
int CIN_PlayCinematic(const char *name, int x, int y, int w, int h, int flags) { (void)name; (void)x; (void)y; (void)w; (void)h; (void)flags; return -1; }
e_status CIN_RunCinematic(int handle) { (void)handle; return (e_status)0; }
e_status CIN_StopCinematic(int handle) { (void)handle; return (e_status)0; }
void CIN_DrawCinematic(int handle) { (void)handle; }
void CIN_SetExtents(int handle, int x, int y, int w, int h) { (void)handle; (void)x; (void)y; (void)w; (void)h; }
const char *CL_GetConfigString(int index) { (void)index; return ""; }
int SEH_GetCurrentLanguage(void) { return 0; }
const char *SEH_StringEd_GetString(const char *key)
{
    if (!strcmp(key, "KEY120")) return "Translated key";
    if (!strcmp(key, "KEY121")) return NULL;
    if (!strcmp(key,"TEST_TALLY")) return "&&2 of &&1";
    return key;
}
const char *SEH_LocalizeTextMessage(const char *text, const char *type, msgLocErrType_t err) { return text; }
const char *UI_SafeTranslateString(const char *key) { return key; }
void AngleVectors(const vec_t *a, vec_t *f, vec_t *r, vec_t *u) { (void)a; (void)f; (void)r; (void)u; }
char Com_GetDecimalDelimiter(void) { return ','; }
void Com_LocalizedFloatToString(float value, char *buffer, unsigned int size, unsigned int decimals)
{
    snprintf(buffer, size, "%.*f", (int)decimals, (double)value);
    char *point = strchr(buffer, '.');
    if (point)
        *point = ',';
}
void Cod2x_UpdateConfirmed(void) {}
void Dvar_AddCommands(void) {}
qboolean UI_ClientIsInGame(void) { return 0; }
int UI_FeederCount(float feeder) { (void)feeder; return 3; }
MaterialHandle UI_FeederItemImage(const float feeder, int index) { (void)feeder; (void)index; return NULL; }
const char *UI_FeederItemText(float feeder, int index, int column, MaterialHandle *handle) { (void)feeder; (void)index; (void)column; *handle = NULL; return "row"; }
void UI_FeederSelection(float feeder, int index) { (void)feeder; (void)index; }
void UI_OverrideCursorPos(itemDef_t *item) { (void)item; }
void UI_OwnerDraw(float x, float y, float w, float h, int ha, int va, float tx, float ty, int owner, int flags, int align,
                  float special, FontHandle font, float scale, vec_t *color, MaterialHandle material, int style)
{
    (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)tx; (void)ty; (void)owner; (void)flags; (void)align;
    (void)special; (void)font; (void)scale; (void)color; (void)material; (void)style;
    ownerDraws++;
}
qboolean UI_OwnerDrawHandleKey(int owner, int flags, int *special, int key) { (void)owner; (void)flags; (void)special; (void)key; return 0; }
qboolean UI_OwnerDrawVisible(int flags) { (void)flags; return 1; }
int UI_OwnerDrawWidth(int owner, FontHandle font, float scale) { (void)owner; (void)font; (void)scale; return 0; }
void UI_Pause(qboolean pause) { (void)pause; }
void UI_RunMenuScript(const char **args) { (void)args; }

/* ---- Driving the menus --------------------------------------------------------- */

/* The interface's context and the in-game display's, side by side as in the game. */
static struct { displayContextDef_t dc; int guard; } ui, hud;
static displayContextDef_t *dc = &ui.dc;

static void reset(void)
{
#if ON
    UI_Cod2xForgetMenu(NULL);
#endif
    while (blockCount)
        free(blocks[--blockCount]);
    for (int i = 0; i < 64; i++) {
        extern int PC_FreeSourceHandle(int handle);
        if (sourceFiles[i])
            PC_FreeSourceHandle(i);
    }
    memset(files, 0, sizeof(files));
    memset(&ui, 0, sizeof(ui));
    memset(&hud, 0, sizeof(hud));
    ui.guard = hud.guard = 0x5a5a5a5a;
    messages[0] = dropped[0] = 0;
    openHandles = 0;
    g_editingField = 0;
    g_waitingForKey = 0;
    g_editItem = NULL;
    dc = &ui.dc;
    dc->screenWidth = 640;
    dc->screenHeight = 480;
    String_Init();
    Menu_Setup(&ui.dc);
    Menu_Setup(&hud.dc);
}

/* Loads one menu file. Returns 0 when it ended in the game's error. */
static int load(const char *text)
{
    jmp_buf outer;
    volatile int loaded = 0;
    memcpy(outer, drop, sizeof(drop));
    put(0, "test.menu", text);
    if (!setjmp(drop)) {
        UI_AddMenuList(dc, UI_LoadMenu("test.menu", 3));
        loaded = 1;
    }
    memcpy(drop, outer, sizeof(drop));
    return loaded;
}

static void paint(void)
{
    drawCount = pictures = ownerDraws = loops = 0;
    dc->realTime += 16;
    Menu_PaintAll(dc);
}

static void press(int key)
{
    menuDef_t *menu = Menu_GetFocused(dc);
    if (menu) {
        Menu_HandleKey(dc, menu, key, 1);
        Menu_HandleKey(dc, menu, key, 0);
    }
}
static void typeText(const char *text)
{
    for (; *text; text++)
        press(K_CHAR | (unsigned char)*text);
}
static void point(int x, int y)
{
    dc->cursorx = x;
    dc->cursory = y;
    Display_MouseMove(dc, NULL, x, y);
}
static void clickAt(int x, int y) { point(x, y); press(MOUSE1); }

static const draw_t *findDraw(const char *text)
{
    for (int i = 0; i < drawCount; i++)
        if (!strcmp(draws[i].text, text))
            return &draws[i];
    return NULL;
}
static itemDef_t *named(const char *name)
{
    itemDef_t *found = Menu_GetMatchingItemByNumber(Menu_GetFocused(dc), 0, name);
    assert(found);
    return found;
}
static float number(const char *name) { return (float)atof(Dvar_GetVariantString(name)); }

/* ---- 512 menus ------------------------------------------------------------------- */

static char *manyMenus(int count)
{
    char *text = malloc((size_t)count * 200 + 1), *end = text;
    for (int i = 1; i <= count; i++)
        end += sprintf(end, "menudef { name \"m%d\" rect 0 0 640 480 0 0 onOpen { setdvar opened m%d ; } itemdef { name it type 1 "
                            "rect 10 10 100 20 0 0 visible 1 text \"T%d\" action { setdvar pressed m%d ; } } }\n", i, i, i, i);
    *end = 0;
    return text;
}

static void openAndUse(int number)
{
    char name[16], shown[16];
    snprintf(name, sizeof(name), "m%d", number);
    snprintf(shown, sizeof(shown), "T%d", number);
    Menus_CloseAll(dc);
    assert(Menus_OpenByName(dc, name));
    assert(Menu_GetFocused(dc) == Menus_FindByName(dc, name));
    assert(!strcmp(Dvar_GetString("opened"), name));
    paint();
    assert(findDraw(shown));
    Dvar_SetFromStringByName("pressed", "");
    clickAt(20, 20);
    assert(!strcmp(Dvar_GetString("pressed"), name));
    Dvar_SetFromStringByName("pressed", "");
    press(DOWN);
    press(13);
    assert(!strcmp(Dvar_GetString("pressed"), name));
}

static void testLimit(void)
{
    char *text = manyMenus(MENUS), *extra;
    reset();
    assert(load(text));
    assert(dc->menuCount == MENUS);
    openAndUse(1);
    if (MENUS > 129)
        openAndUse(129);
    openAndUse(MENUS);
    assert(ui.guard == 0x5a5a5a5a);

    /* The in-game display has its own list. */
    dc = &hud.dc;
    assert(dc->menuCount == 0 && load(text) && dc->menuCount == MENUS);
    dc->cursorx = 0;
    openAndUse(MENUS);
    assert(hud.guard == 0x5a5a5a5a && ui.dc.menuCount == MENUS);

    /* One more, from another file. */
    dc = &ui.dc;
    assert(!load("menudef { name extra rect 0 0 640 480 0 0 }"));
    snprintf(messages, sizeof(messages), "\025The main folder has more menus than the game can load (%d). Remove the files you added to it.", MENUS);
    assert(!strcmp(dropped, messages));
    assert(dc->menuCount == MENUS && ui.guard == 0x5a5a5a5a);
    openAndUse(MENUS);
    free(text);

    /* One more, in one file. */
    extra = manyMenus(MENUS + 1);
    for (int again = 0; again < 70; again++) {   /* more often than files can be open at a time */
        reset();
        assert(!load(extra));
        assert(strstr(dropped, ON ? "(512)" : "(128)"));
        if (ON)
            assert(!sourceFiles[1]);
        assert(ui.guard == 0x5a5a5a5a);
    }
    free(extra);

    /* A list of files, the way menus.txt names them. */
    reset();
    text = manyMenus(100);
    put(1, "a.menu", text);
    put(2, "b.menu", "menudef { name last rect 0 0 640 480 0 0 }");
    put(3, "list.txt", "{ loadMenu { \"a.menu\" } loadMenu { \"b.menu\" } }");
    UI_AddMenuList(dc, UI_LoadMenus("list.txt", 3));
    assert(!strcmp(dc->Menus[0]->window.name, "m1") && !openHandles);
    free(text);
}

/* ---- soundLoopDvar ---------------------------------------------------------------- */

static void testSoundLoop(void)
{
    reset();
#if ON
    static const char *const files[] = {
        "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 soundLoopDvar \"loop\", \"music\" }",
        "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 SOUNDLOOPDVAR loop music visible 0 }",
    };
    for (int i = 0; i < 2; i++) {
        reset();
        Dvar_SetFromStringByName("music", "0.5");
        assert(load(files[i]));
        assert(!said("error"));
        loops = 0;
        assert(Menus_OpenByName(dc, "main"));
        assert(loops == 1 && loopVolume == 0.25f && loopName == aliases[0].pszAliasName);
        paint();
        assert(loops == 1 && loopVolume == 0.25f);
        Dvar_SetFromStringByName("music", "1");
        paint();
        assert(loops == 1 && loopVolume == 0.5f);
        Dvar_SetFromStringByName("music", "50");   /* an alias holds 0 to 1 */
        paint();
        assert(loops == 1 && loopVolume == 1.0f);
        static const char *const silent[] = {"0", "-1", "nan", "off"};
        for (int j = 0; j < 4; j++) {
            Dvar_SetFromStringByName("music", silent[j]);
            paint();
            assert(!loops);
        }
        Menus_CloseAll(dc);
        paint();
        assert(!loops);
        assert(aliases[0].fVolMin == 0.5f && aliases[0].fVolMax == 0.8f);
    }

    /* Other kinds of dvar, and none. */
    Dvar_RegisterBool("musicOn", 0, 0);
    Dvar_RegisterInt("musicInt", 1, 0, 9, 0);
    reset();
    assert(load("menudef { name a rect 0 0 9 9 0 0 soundLoopDvar loop musicOn }"
                "menudef { name b rect 0 0 9 9 0 0 soundLoopDvar loop musicInt }"
                "menudef { name c rect 0 0 9 9 0 0 soundLoopDvar loop noSuchDvar }"
                "menudef { name d rect 0 0 9 9 0 0 soundLoopDvar loop \"\" }"
                "menudef { name e rect 0 0 9 9 0 0 soundLoopDvar nosuchalias music }"
                "menudef { name f rect 0 0 9 9 0 0 soundLoopDvar \"\" music }"
                "menudef { name g rect 0 0 9 9 0 0 soundLoopDvar loop musicOn soundLoop loop }"));
    static const struct { const char *menu; int loops; } played[] = {
        {"a", 0}, {"b", 1}, {"c", 1}, {"d", 1}, {"e", 0}, {"f", 0}, {"g", 1}};
    for (int i = 0; i < 7; i++) {
        Menus_CloseAll(dc);
        assert(Menus_OpenByName(dc, played[i].menu));
        paint();
        assert(loops == played[i].loops && (!loops || loopVolume == 0.5f));
    }
    Dvar_SetFromStringByName("musicOn", "1");
    Menus_CloseAll(dc);
    Menus_OpenByName(dc, "a");
    paint();
    assert(loops == 1);

    /* Two menus with the same sound: only the one with the dvar follows it. */
    reset();
    Dvar_SetFromStringByName("music", "0");
    assert(load("menudef { name a rect 0 0 9 9 0 0 soundLoopDvar loop music } menudef { name b rect 0 0 9 9 0 0 soundLoop loop }"));
    Menus_OpenByName(dc, "b");
    paint();
    assert(loops == 1 && loopVolume == 0.5f);

    /* More pairs than copies are kept, with long names. */
    char *text = malloc(100000), *end = text;
    for (int i = 0; i < 100; i++)
        end += sprintf(end, "menudef { name p%d rect 0 0 9 9 0 0 visible 1 soundLoopDvar loop %0200d }", i, i);
    reset();
    assert(load(text));
    paint();
    assert(loops == 100 && loopVolume == 0.5f);
    free(text);
#else
    assert(load("menudef { name main rect 0 0 9 9 0 0 soundLoopDvar loop music visible 1 }"));
    assert(said("unknown menu keyword soundLoopDvar"));
#endif
}

/* ---- Sliders and value fields ------------------------------------------------------- */

/* A slider at 100,100 without a label: its bar starts there and is 84 units long from 106 on. */
static void slider(const char *name, const char *range)
{
    static char text[2048];
    reset();
    snprintf(text, sizeof(text),
             "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 "
             "itemdef { name s type 10 rect 100 100 100 20 0 0 visible 1 dvarFloat \"%s\" %s } "
             "itemdef { name v type 17 rect 100 200 100 20 0 0 visible 1 dvarFloat \"%s\" %s } }", name, range, name, range);
    assert(load(text));
    Menus_OpenByName(dc, "main");
    point(110, 105);
    paint();
}
static float thumb(void) { return pictureX[1] + 5.0f; }
static int isThumb(float part) { return fabsf(thumb() - (106.0f + 84.0f * part)) < 0.01f; }

#if ON
static dvar_t testRoot;
const dvar_t *fs_homepath = &testRoot;
char fs_gamedir[256] = "main";
static int denyWrite, denyRename;
static char backupPath[1024];

Bool Com_HasPlayerProfile(void) { return 1; }
int Com_BuildPlayerProfilePath(char *out, int size, const char *fmt, ...)
{
    return snprintf(out, size, "players/test/%s", fmt);
}
char *Key_KeynumToString(int key, qboolean translate)
{
    static char name[16];
    if (key == 'A' || key == 'a')
        return "A";
    Key_KeynumToStringBuf(key, name, sizeof(name));
    return name;
}
void FS_BuildOSPath(const char *base, const char *game, const char *path, char *out, size_t size)
{
    assert(!strcmp(game, "main") && !strcmp(path, "players/test/config_mp.cfg"));
    snprintf(out, size, "%s/config_mp.cfg", base);
}
FILE *FS_FileOpen(const char *path, const char *mode)
{
    if (denyWrite && strcmp(mode, "rb"))
        return NULL;
    if (!strcmp(mode, "wbx") && strstr(path, "/config_mp_")) {
        assert(!backupPath[0]);
        snprintf(backupPath, sizeof(backupPath), "%s", path);
    }
    return fopen(path, mode);
}
int FS_RenameOSPath(const char *from, const char *to) { return denyRename ? -1 : rename(from, to); }

static void checkProfileFile(const char *path, const char *expected)
{
    char buffer[2048];
    FILE *f = fopen(path, "rb");
    assert(f && fread(buffer, 1, sizeof(buffer), f) == strlen(expected));
    assert(!memcmp(buffer, expected, strlen(expected)) && !fclose(f));
}

#include "PC/qcommon/demo_facts.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
const dvar_t *fs_basepath = &testRoot;
static char playback[1024], revealed[1024];
static int recordingBusy;
int CL_RecordingBusy147(void) { return recordingBusy; }
void Sys_RevealLocalFile(const char *path, int recording)
{
    assert(recording == (strstr(path, ".dm_1") != NULL));
    snprintf(revealed, sizeof(revealed), "%s", path);
}

void CL_PlayRecording147(const char *path, const char *relative)
{
    assert(!strcmp(relative, "a; quit.dm_1"));
    snprintf(playback, sizeof(playback), "%s", path);
}
char **Sys_ListFiles(const char *path, const char *ext, const char *filter, int *n, qboolean sub)
{
    DIR *dir = opendir(path);
    *n = 0;
    if (!dir)
        return NULL;
    char **list = calloc(32, sizeof(char *));
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if ((entry->d_type == DT_DIR) != sub)
            continue;
        assert(*n < 31);
        list[(*n)++] = strdup(entry->d_name);
    }
    closedir(dir);
    return list;
}
void Sys_FreeFileList(char **list)
{
    for (int i = 0; list[i]; ++i)
        free(list[i]);
    free(list);
}
demoFacts_t *DemoFacts_Open(demoRead_t read, void *ctx)
{
    static demoPart_t part = {.map = "mp_test", .recorder = -1};
    demoFacts_t *f = calloc(1, sizeof(*f));
    char c;
    if (read(ctx, &c, 1) == 1 && c == 'a') {
        f->partCount = 1;
        f->parts = &part;
        f->length = 62000;
    }
    return f;
}
int DemoFacts_Read(demoFacts_t *f, int n) { assert(n == 64); return 0; }
void DemoFacts_Finish(demoFacts_t *f) { }
void DemoFacts_Close(demoFacts_t *f) { free(f); }

int Sys_RenameRecording(const char *from, const char *to)
{
    return access(to, F_OK) && !rename(from, to);
}

static int trashAvailable;
static char recycled[1024];
int Sys_TrashRecording(const char *path)
{
    if (!trashAvailable)
        return 0;
    snprintf(recycled, sizeof(recycled), "%s.trash", path);
    return !rename(path, recycled);
}

static void testRecordings(void)
{
    extern void Menus_Close(displayContextDef_t *, menuDef_t *);
    reset();
    UI_Cod2xRecordingsInit();
    char dir[1024], first[1024], other[1024], moved[1024], deleted[1024], alias[1024];
    snprintf(dir, sizeof(dir), "%s/main", testRoot.current.string);
    assert(!mkdir(dir, 0700));
    strcat(dir, "/demos");
    assert(!mkdir(dir, 0700));
    snprintf(first, sizeof(first), "%s/a; quit.dm_1", dir);
    snprintf(other, sizeof(other), "%s/b.dm_1", dir);
    snprintf(alias, sizeof(alias), "%s/alias.dm_1", dir);
    snprintf(moved, sizeof(moved), "%s/new.dm_1", dir);
    snprintf(deleted, sizeof(deleted), "%s.deleted", moved);
    FILE *f = fopen(first, "wb");
    assert(f && fputs("a", f) >= 0 && !fclose(f));
    f = fopen(other, "wb");
    assert(f && fputs("b", f) >= 0 && !fclose(f));
    assert(!symlink(other, alias));
    assert(load(
        "menudef { name cod2x_demos fullscreen 1 rect 0 0 640 480 0 0 "
        "itemdef { name info rect 10 10 400 180 0 0 visible 1 textscale 1 decoration ownerdraw 409 } } "
        "menudef { name cod2x_demos_rename rect 0 0 640 480 0 0 popup } "
        "menudef { name cod2x_demos_message rect 0 0 640 480 0 0 popup } "
        "menudef { name cod2x_demos_confirm rect 0 0 640 480 0 0 popup "
        "itemdef { name question rect 10 10 400 72 0 0 visible 1 textscale 1 decoration ownerdraw 410 } }"));
    assert(Menus_OpenByName(dc, "cod2x_demos"));
    menuDef_t *base = Menu_GetFocused(dc);
    UI_Cod2xRecordingsFrame(dc);
    UI_Cod2xRecordingsFrame(dc);
    UI_Cod2xRecordingCommand(dc, "sort", "0");
    assert(UI_Cod2xRecordingCount() == 2 && !strcmp(UI_Cod2xRecordingCell(0, 0), "a; quit"));
    assert(!strcmp(UI_Cod2xRecordingCell(0, 5), "1:02"));
    UI_Cod2xRecordingSelect(0);
    UI_Cod2xRecordingCommand(dc, "sort", "0");
    assert(!strcmp(UI_Cod2xRecordingCell(1, 0), "a; quit"));
    UI_Cod2xRecordingCommand(dc, "play", "");
    assert(!strcmp(playback, first));
    UI_Cod2xRecordingCommand(dc, "folder", "");
    assert(!strcmp(revealed, first));
    Dvar_SetFromStringByName("ui_demoBrowserFilterText", "MP_TEST");
    UI_Cod2xRecordingsFrame(dc);
    assert(UI_Cod2xRecordingCount() == 1);
    paint();
    assert(findDraw("COD2X_DEMOS_MAP  mp_test"));
    Dvar_SetFromStringByName("ui_demoBrowserFilterText", "");
    UI_Cod2xRecordingsFrame(dc);
    const char *names[] = {"../out", "b", "new"};
    for (int i = 0; i < 3; ++i) {
        UI_Cod2xRecordingCommand(dc, "rename", "");
        Dvar_SetFromStringByName("ui_demoBrowserName", names[i]);
        UI_Cod2xRecordingCommand(dc, "rename_ok", "");
        checkProfileFile(other, "b");
        if (i < 2) {
            assert(Menu_GetFocused(dc) != base);
            Menus_Close(dc, Menu_GetFocused(dc));
            checkProfileFile(first, "a");
        }
    }
    assert(access(first, F_OK) != 0);
    checkProfileFile(moved, "a");
    Dvar_SetFromStringByName("ui_demoBrowserFilterText", "new");
    UI_Cod2xRecordingsFrame(dc);
    UI_Cod2xRecordingCommand(dc, "delete", "");
    Menus_Close(dc, Menu_GetFocused(dc));
    UI_Cod2xRecordingCommand(dc, "yes", "");
    checkProfileFile(moved, "a");
    UI_Cod2xRecordingCommand(dc, "delete", "");
    paint();
    assert(findDraw("new.dm_1"));
    f = fopen(moved, "ab");
    assert(f && fputs("2", f) >= 0 && !fclose(f));
    UI_Cod2xRecordingCommand(dc, "yes", "");
    checkProfileFile(moved, "a2");
    Menus_Close(dc, Menu_GetFocused(dc));
    UI_Cod2xRecordingCommand(dc, "refresh", "");
    recordingBusy = 1;
    UI_Cod2xRecordingCommand(dc, "delete", "");
    UI_Cod2xRecordingCommand(dc, "yes", "");
    checkProfileFile(moved, "a2");
    Menus_Close(dc, Menu_GetFocused(dc));
    recordingBusy = 0;
    UI_Cod2xRecordingCommand(dc, "delete", "");
    UI_Cod2xRecordingCommand(dc, "yes", "");
    checkProfileFile(deleted, "a2");
    assert(access(moved, F_OK) != 0 && !UI_Cod2xRecordingCount());
    for (int attempt = 0; attempt < 2; ++attempt) {
        trashAvailable = attempt;
        f = fopen(moved, "wb");
        assert(f && fputs("again", f) >= 0 && !fclose(f));
        UI_Cod2xRecordingCommand(dc, "refresh", "");
        UI_Cod2xRecordingCommand(dc, "delete", "");
        UI_Cod2xRecordingCommand(dc, "yes", "");
        checkProfileFile(deleted, "a2");
        assert(access(moved, F_OK) != 0 && !UI_Cod2xRecordingCount());
        if (attempt)
            checkProfileFile(recycled, "again");
        else {
            char second[1024];
            snprintf(second, sizeof(second), "%s.1.deleted", moved);
            checkProfileFile(second, "again");
            assert(strstr(Dvar_GetVariantString("ui_demoBrowserStatus"), ".1.deleted"));
        }
    }
    trashAvailable = 0;
    snprintf(dir, sizeof(dir), "%s/mod", testRoot.current.string);
    assert(!mkdir(dir, 0700));
    strcat(dir, "/demos");
    assert(!mkdir(dir, 0700));
    snprintf(moved, sizeof(moved), "%s/a; quit.dm_1", dir);
    assert(!rename(deleted, first) && !link(first, moved));
    Dvar_SetFromStringByName("ui_demoBrowserFilterText", "a; quit");
    UI_Cod2xRecordingCommand(dc, "refresh", "");
    assert(UI_Cod2xRecordingCount() == 2);
    UI_Cod2xRecordingSelect(1);
    UI_Cod2xRecordingCommand(dc, "play", "");
    assert(!strcmp(playback, moved));
    /* A recording in the player's game data stays available to watch, never to change. */
    dvar_t installed = {0};
    char root[1024], source[1024];
    snprintf(root, sizeof(root), "%s/installed", testRoot.current.string);
    assert(!mkdir(root, 0700));
    installed.current.string = root;
    fs_basepath = &installed;
    snprintf(dir, sizeof(dir), "%s/main", root);
    assert(!mkdir(dir, 0700));
    strcat(dir, "/demos");
    assert(!mkdir(dir, 0700));
    snprintf(source, sizeof(source), "%s/base_recording.dm_1", dir);
    f = fopen(source, "wb");
    assert(f && fputs("a", f) >= 0 && !fclose(f));
    Dvar_SetFromStringByName("ui_demoBrowserFilterText", "base_recording");
    UI_Cod2xRecordingCommand(dc, "refresh", "");
    assert(UI_Cod2xRecordingCount() == 1);
    for (int i = 0; i < 2; ++i) {
        UI_Cod2xRecordingSelect(0);
        UI_Cod2xRecordingCommand(dc, i ? "delete" : "rename", "");
        Dvar_SetFromStringByName("ui_demoBrowserName", "changed");
        UI_Cod2xRecordingCommand(dc, i ? "yes" : "rename_ok", "");
        checkProfileFile(source, "a");
        assert(Menu_GetFocused(dc) != base);
        Menus_Close(dc, Menu_GetFocused(dc));
    }
    fs_basepath = &testRoot;
    const char *realHome = testRoot.current.string;
    snprintf(alias, sizeof(alias), "%s/linked_home", realHome);
    assert(!symlink(realHome, alias));
    testRoot.current.string = alias;
    Dvar_SetFromStringByName("ui_demoBrowserFilterText", "a; quit");
    UI_Cod2xRecordingCommand(dc, "refresh", "");
    assert(UI_Cod2xRecordingCount() == 2);
    UI_Cod2xRecordingSelect(1);
    UI_Cod2xRecordingCommand(dc, "play", "");
    assert(!strncmp(playback, alias, strlen(alias)));
    testRoot.current.string = realHome;
    assert(!unlink(alias));
    snprintf(dir, sizeof(dir), "%s/custom", realHome);
    assert(!mkdir(dir, 0700));
    strcat(dir, "/mods");
    assert(!mkdir(dir, 0700));
    strcat(dir, "/cup");
    assert(!mkdir(dir, 0700));
    strcat(dir, "/demos");
    assert(!mkdir(dir, 0700));
    for (int i = 0; i <= 5; ++i) {
        snprintf(moved, sizeof(moved), "%s/nested.dm_1", dir);
        assert(!link(first, moved));
        strcat(dir, "/season");
        assert(!mkdir(dir, 0700));
    }
    snprintf(dir, sizeof(dir), "%s/movie", realHome);
    assert(!mkdir(dir, 0700));
    strcat(dir, "/demos");
    assert(!mkdir(dir, 0700));
    snprintf(moved, sizeof(moved), "%s/nested.dm_1", dir);
    assert(!link(first, moved));
    Dvar_SetFromStringByName("ui_demoBrowserFilterText", "nested");
    UI_Cod2xRecordingCommand(dc, "refresh", "");
    assert(UI_Cod2xRecordingCount() == 5);
    Menus_Close(dc, base);
    puts("PASS recordings, filter, selection, play, links, rename, stale confirmation and delete");
}

static void testConfigEditor(void)
{
    extern void Menus_Close(displayContextDef_t *, menuDef_t *);
    reset();
    UI_Cod2xProfileInit();
    char path[1024];
    testRoot.current.string = getenv("MENU_PROFILE");
    assert(testRoot.current.string && *testRoot.current.string);
    FS_BuildOSPath(testRoot.current.string, "main", "players/test/config_mp.cfg", path, sizeof(path));
    const char *kept = "// custom\r\nbind KEY110 \"vstr first\"\r\nseta second \"vstr first\"\r\n"
                       "seta first \"echo hi; vstr SECOND\"\r\nalias mod text\nseta j4lChallenge_9 \"3\"\n";
    const char *extra = "seta old_unused \"0\"";
    char original[2048];
    snprintf(original, sizeof(original), "%s%s", kept, extra);
    FILE *f = fopen(path, "wb");
    assert(f && fputs(original, f) >= 0 && !fclose(f));
    assert(load(
        "menudef { name options_game_config fullscreen 1 rect 0 0 640 480 0 0 "
        "itemdef { name info rect 10 10 400 72 0 0 visible 1 textscale 1 decoration ownerdraw 413 } } "
        "menudef { name cod2x_config_edit rect 0 0 640 480 0 0 popup } "
        "menudef { name cod2x_config_message rect 0 0 640 480 0 0 popup "
        "itemdef { name feedback rect 10 10 400 72 0 0 visible 1 textscale 1 decoration ownerdraw 414 } } "
        "menudef { name cod2x_config_confirm rect 0 0 640 480 0 0 popup "
        "itemdef { name question rect 10 10 400 72 0 0 visible 1 textscale 1 decoration ownerdraw 414 } }"));
    assert(Menus_OpenByName(dc, "options_game_config"));
    assert(UI_Cod2xProfileCount(dc) == 7);
    UI_Cod2xProfileCommand(dc, "folder", "");
    assert(!strcmp(revealed, path));
    UI_Cod2xProfileSelect(2);
    paint();
    assert(findDraw("COD2X_CONFIG_INFO_SCRIPT"));
    UI_Cod2xProfileCommand(dc, "view", "1");
    assert(UI_Cod2xProfileCount(dc) == 1 && !strcmp(UI_Cod2xProfileCell(0, 2), extra));
    UI_Cod2xProfileCommand(dc, "toggle", "");
    assert(!UI_Cod2xProfileCount(dc));
    f = fopen(path, "ab");
    assert(f && fputs(" ", f) >= 0 && !fclose(f));
    dc->realTime += 501;
    assert(!UI_Cod2xProfileCount(dc));
    f = fopen(path, "wb");
    assert(f && fputs(original, f) >= 0 && !fclose(f));
    dc->realTime += 501;
    assert(!UI_Cod2xProfileCount(dc));
    UI_Cod2xProfileCommand(dc, "view", "0");
    Dvar_SetFromStringByName("ui_configFilterText", "OLD_UNUSED");
    assert(UI_Cod2xProfileCount(dc) == 1);
    UI_Cod2xProfileCommand(dc, "toggle", "");
    Dvar_SetFromStringByName("ui_configFilterText", "");
    for (int i = 0; i < 3; ++i) {
        denyWrite = i == 0;
        denyRename = i == 1;
        UI_Cod2xProfileCommand(dc, "clean", "");
        paint();
        assert(findDraw("1 / 7"));
        UI_Cod2xProfileCommand(dc, "yes", "");
        checkProfileFile(path, i < 2 ? original : kept);
        if (i) {
            checkProfileFile(backupPath, original);
            assert(!remove(backupPath));
            *backupPath = 0;
        }
        Menus_Close(dc, Menu_GetFocused(dc));
    }
    assert(UI_Cod2xProfileCount(dc) == 6);
    /* A config contains escaped quotes. The active binding is the command a key should execute. */
    const char *chat = "bind KEY110 \"say \\\"hello\\\"; echo a\\b\"";
    for (int pass = 0; pass < 2; ++pass) {
        UI_Cod2xProfileSelect(1);
        UI_Cod2xProfileCommand(dc, "edit", "");
        if (pass)
            assert(!strcmp(Dvar_GetVariantString("ui_configLine"), chat));
        else
            Dvar_SetFromStringByName("ui_configLine", chat);
        UI_Cod2xProfileCommand(dc, "ok", "");
        assert(!strcmp(bindings[110], "say \"hello\"; echo a\\b"));
        assert(*backupPath && !remove(backupPath));
        *backupPath = 0;
    }
    UI_Cod2xProfileSelect(1);
    UI_Cod2xProfileCommand(dc, "edit", "");
    Dvar_SetFromStringByName("ui_configLine", "bind KEY110 \"vstr first\"");
    UI_Cod2xProfileCommand(dc, "ok", "");
    assert(*backupPath && !remove(backupPath));
    *backupPath = 0;
    checkProfileFile(path, kept);
    Key_SetBinding(110, "");
    UI_Cod2xProfileSelect(1);
    UI_Cod2xProfileCommand(dc, "edit", "");
    Dvar_SetFromStringByName("ui_configLine", "bind A \"vstr first\"");
    UI_Cod2xProfileCommand(dc, "ok", "");
    assert(!*bindings['A'] && !strcmp(bindings['a'], "vstr first"));
    assert(*backupPath && !remove(backupPath));
    *backupPath = 0;
    UI_Cod2xProfileSelect(1);
    UI_Cod2xProfileCommand(dc, "edit", "");
    Dvar_SetFromStringByName("ui_configLine", "bind KEY110 \"vstr first\"");
    UI_Cod2xProfileCommand(dc, "ok", "");
    assert(!*bindings['a']);
    assert(*backupPath && !remove(backupPath));
    *backupPath = 0;
    checkProfileFile(path, kept);
    f = fopen(path, "ab");
    assert(f && fputs("seta ui_my_action \"vstr player_action\"\n"
                      "seta player_action \"vstr player_next\"\n"
                      "seta player_next \"echo hi\"\n"
                      "seta winvoice_test \"1\"\n", f) >= 0 && !fclose(f));
    dc->realTime += 501;
    UI_Cod2xProfileCommand(dc, "view", "1");
    assert(!UI_Cod2xProfileCount(dc));
    UI_Cod2xProfileCommand(dc, "view", "0");
    f = fopen(path, "wb");
    assert(f && fputs(kept, f) >= 0 && !fclose(f));
    dc->realTime += 501;
    assert(UI_Cod2xProfileCount(dc) == 6);
    Dvar_RegisterInt("cg_profile_test", 5, 0, 10, 0);
    UI_Cod2xProfileSelect(5);
    UI_Cod2xProfileCommand(dc, "edit", "");
    Dvar_SetFromStringByName("ui_configLine", "seta cg_profile_test \"42\"");
    UI_Cod2xProfileCommand(dc, "ok", "");
    paint();
    assert(findDraw("COD2X_CONFIG_ERROR_VALUE"));
    checkProfileFile(path, kept);
    assert(!*backupPath && Dvar_FindVar("cg_profile_test")->current.integer == 5);
    Menus_Close(dc, Menu_GetFocused(dc));
    UI_Cod2xProfileSelect(5);
    UI_Cod2xProfileCommand(dc, "edit", "");
    Dvar_SetFromStringByName("ui_configLine", "seta j4lChallenge_9 \"4\"");
    f = fopen(path, "ab");
    assert(f && fputs("// later\n", f) >= 0 && !fclose(f));
    UI_Cod2xProfileCommand(dc, "ok", "");
    snprintf(original, sizeof(original), "%s// later\n", kept);
    checkProfileFile(path, original);
    assert(!backupPath[0] && !remove(path));
    reset();
    puts("PASS config filters, transitive scripts, mod progress, backup, read-only, rename failure and concurrent save");
}

static int extendedPreview = 1;
int Cod2x_TextEnabled(void) { return extendedPreview; }

#include "PC/qcommon/cod2x_http.h"
#include "PC/qcommon/cod2x_image_address147.h"
static int webRequests, webUploads, webClock;
static Cod2xHttpDone webDone;
static void *webContext;
int Sys_Milliseconds(void) { return webClock; }
int Cod2x_HttpStart(const Cod2xHttpRequest *request, Cod2xHttpDone done, void *context)
{
    assert(request->publicPicture && request->maxBody == 2560*1024 && request->timeoutMs == 15000);
    ++webRequests;
    webDone = done;
    webContext = context;
    return 1;
}
static int uploads[2];
static byte sample[2][4];
MaterialHandle R_Cod2xPreviewImage(int team, byte *pixels, int changed)
{
    static Material result;
    if (team >= 2) {
        assert(team < 34 && pixels[0] == 1 && pixels[1] == 2 && pixels[2] == 3 && pixels[3] == 255);
        webUploads += changed;
        return &result;
    }
    assert(team == 0 || team == 1);
    uploads[team] += !!changed;
    memcpy(sample[team], pixels + (team ? 4*(87*320+125) : 0), 4);
    return &result;
}

static byte *pictureFixture(int slot, int team)
{
    int height = team ? 885 : 240;
    int bytes = height*320*4 + 54;
    byte *data = block(bytes);
    put(slot, team ? "ui_mp/cod2x_teammates_preview.bmp" : "ui_mp/cod2x_hud_preview.bmp", (const char *)data);
    files[slot].bytes = bytes;
    memcpy(data, "BM", 2);
    data[10] = 54;
    data[14] = 40;
    data[18] = 64;
    data[19] = 1;
    int top = -height;
    memcpy(data+22, &top, 4);
    data[26] = 1;
    data[28] = 32;
    return data+54;
}

static void testPictures(void)
{
    webRequests = webUploads = webClock = 0;
    const byte blocked[][4] = {{0}, {10}, {100, 64}, {127}, {169,254}, {172,31}, {192,168}, {198,18}, {224}};
    for (unsigned i = 0; i < sizeof(blocked)/sizeof(*blocked); ++i)
        assert(!Cod2x_PublicPictureAddress(blocked[i], 4, 443));
    byte v6[16] = {0x26, 0x06};
    assert(Cod2x_PublicPictureAddress(v6, 16, 443));
    assert(!Cod2x_PublicPictureAddress(v6, 16, 8080));
    v6[0] = 0xfe;
    assert(!Cod2x_PublicPictureAddress(v6, 16, 443));
    reset();
    extern const dvar_t *Dvar_RegisterString(const char *, const char *, unsigned short);
    Dvar_RegisterString("localPicture", "", 0);
    assert(load("menudef { name main fullscreen 1 rect 0 0 640 480 0 0 "
                "itemdef { rect 0 0 320 240 0 0 visible 1 decoration dvar localPicture ownerdraw 502 } }"));
    assert(Menus_OpenByName(dc, "main"));
    Dvar_SetFromStringByName("localPicture", "file:///bad");
    paint();
    assert(!webRequests);
    Dvar_SetFromStringByName("localPicture", "https://example.invalid/icon.bmp");
    paint();
    paint();
    assert(webRequests == 1);
    byte file[58] = {'B','M', [10]=54, [14]=40, [18]=1, [22]=1, [26]=1, [28]=24, [54]=1, 2, 3};
    Cod2xHttpResponse reply = {.body=(char *)file, .length=57, .status=200};
    webDone(webContext, &reply);
    paint();
    assert(!webUploads && webRequests == 1);
    webClock = 60000;
    paint();
    assert(webRequests == 2);
    reply.length = 58;
    webDone(webContext, &reply);
    paint();
    paint();
    assert(webUploads == 1 && webRequests == 2);
    Dvar_SetFromStringByName("localPicture", "https://example.invalid/late.bmp");
    paint();
    assert(webRequests == 3);
    UI_Cod2xForgetMenu(NULL);
    webDone(webContext, &reply);
    assert(webUploads == 1);
    puts("PASS public addresses, bitmap bounds, retry, caching and late completion");
}

static void testPreviews(void)
{
    static const char *menu =
        "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 "
        "itemdef { rect 0 0 320 240 0 0 visible 1 decoration ownerdraw 404 "
        "dvarTest ui_options_previewShown showDvar { \"1\" } } "
        "itemdef { rect 0 240 320 240 0 0 visible 1 decoration ownerdraw 405 } "
        "itemdef { rect 320 0 320 240 0 0 visible 1 decoration ownerdraw 407 } }";
    reset();
    byte *scene = pictureFixture(1, 0), *team = pictureFixture(2, 1);
    UI_Cod2xBackgroundInit();
    Dvar_SetFromStringByName("ui_options_preview", "1");
    assert(!UI_Cod2xBackgroundFrame(0));
    assert(!number("ui_options_showGame") && !number("ui_background_hide"));
    scene[2] = scene[3] = 255;
    team[4*((240+4*129)*320+130)+2] = 176;
    Dvar_SetFromStringByName("ui_options_section", "options_interface_teammates_settings");
    Dvar_SetFromStringByName("cg_xrayColorAxis", "1 0 0");
    assert(load(menu) && Menus_OpenByName(dc, "main"));
    paint();
    assert(uploads[0] == 1 && uploads[1] == 1 && !openHandles);
    assert(sample[0][2] == 255 && sample[1][2] == 176);
    assert(findDraw("cg_drawLagometer") && findDraw("^2Fox"));
    assert(findDraw("[F]  M1 Garand"));
    assert(!UI_Cod2xBackgroundFrame(1) && number("ui_options_showGame") == 1);
    Dvar_SetFromStringByName("ui_showGame", "1");
    Dvar_SetFromStringByName("ui_background_dim", "0");
    assert(UI_Cod2xBackgroundFrame(1) && number("ui_options_showGame") == 2);
    assert(number("ui_background_hide") && !number("ui_options_previewShown"));
    paint();
    assert(!findDraw("[F]  M1 Garand"));
    Dvar_SetFromStringByName("ui_options_preview", "5");
    assert(UI_Cod2xBackgroundFrame(1) && !number("ui_options_previewShown"));
    assert(!UI_Cod2xBackgroundFrame(0));
    assert(!number("ui_showGame") && !number("ui_background_hide") && number("ui_background_dim"));
    assert(!number("ui_options_showGame") && number("ui_options_previewShown") == 5);
    Dvar_SetFromStringByName("ui_options_preview", "1");
    assert(!UI_Cod2xBackgroundFrame(0) && number("ui_options_previewShown") == 1);
    paint();
    assert(findDraw("[F]  M1 Garand"));
    assert(uploads[0] == 1 && uploads[1] == 1);
    Dvar_SetFromStringByName("r_filmTweakSkySaturation", "0");
    paint();
    assert(uploads[0] == 2 && sample[0][0] == sample[0][2] && sample[0][0] == 76);
    reset();
    pictureFixture(1, 0);
    files[1].bytes--;
    assert(load(menu) && Menus_OpenByName(dc, "main"));
    paint();
    assert(uploads[0] == 2 && uploads[1] == 1 && !openHandles);
    puts("PASS HUD, console and team previews, sky, patch sampling, cache and truncated picture");
}

#include "PC/qcommon/cod2x_news147.h"
static Cod2xNews feed;
static int openedNews;
const Cod2xNews *Cod2x_MenuNews(int panel) { return &feed; }
int Sys_OpenWebPage(const char *url)
{
    assert(!strcmp(url, "https://example.invalid/news"));
    ++openedNews;
    return 1;
}
static void testNews(void)
{
    reset();
    feed.generation = feed.events = feed.posts = 1;
    strcpy(feed.event[0].title, "Cup");
    strcpy(feed.event[0].start, "2099-12-31T23:59:59.000Z");
    strcpy(feed.event[0].url, "https://name@example.invalid/");
    strcpy(feed.post[0].body, "Today");
    strcpy(feed.post[0].url, "https://example.invalid/news");
    assert(load(
        "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 "
        "itemdef { name news rect 10 10 400 240 0 0 visible 1 textscale 1 decoration ownerdraw 401 } }"));
    assert(Menus_OpenByName(dc, "main"));
    paint();
    const draw_t *link = findDraw(feed.post[0].url);
    assert(findDraw("Today") && link && !findDraw(feed.event[0].url) && !openedNews);
    int countdown = 0;
    for (int i = 0; i < drawCount; ++i)
        if (strstr(draws[i].text, " (") && strstr(draws[i].text, ")"))
            ++countdown;
    assert(countdown == 1);
    dc->cursorx = link->x+5;
    dc->cursory = link->y-3;
    strcpy(feed.post[0].url, "https://different.invalid");
    assert(UI_Cod2xControlKey(dc, Menu_GetFocused(dc), MOUSE1, 1));
    assert(openedNews == 1);
    dc->realTime += 300;
    assert(!UI_Cod2xControlKey(dc, Menu_GetFocused(dc), MOUSE1, 1) && openedNews == 1);
    ++feed.generation;
    *lastCommand = 0;
    strcpy(feed.post[0].body, "Go [Read more](https://example.invalid/news) here\n"
        "[Play now](192.0.2.1:28960)\n[No](192.0.2.1:28960;quit)");
    strcpy(feed.post[0].url, "https://example.invalid/news");
    strcpy(feed.post[0].image, "https://example.invalid/news.bmp");
    paint();
    byte file[58] = {'B','M', [10]=54, [14]=40, [18]=1, [22]=1, [26]=1, [28]=24, [54]=1, 2, 3};
    Cod2xHttpResponse reply = {.body=(char *)file, .length=58, .status=200};
    assert(webRequests == 1 && webDone);
    webDone(webContext, &reply);
    paint();
    const draw_t *read = findDraw("Go Read more here"), *join = findDraw("Play now"), *refuse = findDraw("No");
    assert(read && join && refuse);
    dc->cursorx = read->x+50;
    dc->cursory = read->y-3;
    assert(UI_Cod2xControlKey(dc, Menu_GetFocused(dc), MOUSE1, 1) && openedNews == 2);
    dc->cursorx = refuse->x+5;
    dc->cursory = refuse->y-3;
    UI_Cod2xControlKey(dc, Menu_GetFocused(dc), MOUSE1, 1);
    assert(!*lastCommand && openedNews == 2);
    dc->cursorx = join->x+5;
    dc->cursory = join->y-3;
    assert(UI_Cod2xControlKey(dc, Menu_GetFocused(dc), MOUSE1, 1));
    assert(!strcmp(lastCommand, "connect 192.0.2.1:28960\n"));
    dc->cursorx = dc->cursory = 20;
    assert(UI_Cod2xControlKey(dc, Menu_GetFocused(dc), MOUSE1, 1) && openedNews == 3);
    assert(webRequests == 1 && webUploads == 1);
    puts("PASS announcements, countdown, links, game addresses, pictures and stale clicks");
}

static void testPanels(void)
{
    reset();
    Dvar_SetFromStringByName("ui_options_description", "Choose {MENU_CHAT}\\n**Chat**");
    Dvar_SetFromStringByName("ui_options_cvar", "ui_mousePitch");
    Dvar_SetFromStringByName("testPreview", "  @1Fran;çois%");
    Dvar_SetFromStringByName("testDoc", "one two three four five six seven eight");
    assert(load(
        "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 "
        "itemdef { name doc rect 20 20 68 23 0 0 visible 1 textscale 1 decoration ownerdraw 501 dvar testDoc } "
        "itemdef { name help rect 100 20 300 90 0 0 visible 1 textscale 1 decoration ownerdraw 406 } "
        "itemdef { name player rect 100 150 300 30 0 0 visible 1 textscale 1 decoration ownerdraw 408 dvar testPreview } }"));
    assert(Menus_OpenByName(dc, "main"));
    paint();
    assert(findDraw("one") && findDraw("two") && !findDraw("three"));
    assert(findDraw("Choose MENU_CHAT") && findDraw("@+Chat@-") && findDraw("m_pitch"));
    assert(findDraw("@1François％"));
    point(30, 30);
    press(0xcd);
    extendedPreview = 0;
    paint();
    assert(findDraw("four") && !findDraw("one") && findDraw("@1François."));
    Dvar_SetFromStringByName("testDoc", "new");
    paint();
    assert(findDraw("new"));
    extendedPreview = 1;
    puts("PASS name preview, localized help, text wrapping and scrolling");
}

static uiInfo_t bindInfo;
uiInfo_t *uiInfo = &bindInfo;

static void testCustomBinds(void)
{
    extern void Menus_Close(displayContextDef_t *, menuDef_t *);
    reset();
    UI_Cod2xBindInit();
    char echo[256];
    UI_Cod2xEchoText("$(ui_customBindType)\xcd\xbe $(missing147) $(password)", echo, sizeof(echo));
    assert(!strcmp(echo, "0; ? ****"));
    memset(bindings, 0, sizeof(bindings));
    assert(load(
        "menudef { name options_controls_move itemdef { text Move } "
        "itemdef { type 14 dvar \"+testMove\" } } "
        "menudef { name other itemdef { type 14 dvar \"+talk\" } } "
        "menudef { name options_controls_custom fullscreen 1 rect 0 0 640 480 0 0 } "
        "menudef { name cod2x_binds_edit rect 0 0 640 480 0 0 popup "
        "itemdef { name hint rect 10 10 400 72 0 0 visible 1 textscale 1 decoration ownerdraw 411 } } "
        "menudef { name cod2x_binds_confirm rect 0 0 640 480 0 0 popup "
        "itemdef { name question rect 10 10 400 72 0 0 visible 1 textscale 1 decoration ownerdraw 412 } }"));
    bindInfo.uiDC = *dc;
    Key_SetBinding('z', "+talk");
    Key_SetBinding('m', "+TESTMOVE");
    assert(UI_Cod2xBindCount() == 1 && !strcmp(UI_Cod2xBindCell(0, 2), "+talk"));
    Key_SetBinding('z', "");
    Key_SetBinding('m', "");
    assert(!UI_Cod2xBindCount());
    assert(Menus_OpenByName(dc, "options_controls_custom"));
    menuDef_t *base = Menu_GetFocused(dc);
    UI_Cod2xBindCommand(dc, "add", "");
    assert(Menu_GetFocused(dc) != base);
    press('x');
    assert(!number("ui_customBindCapture"));
    assert(!strcmp(Dvar_GetVariantString("ui_customBindKey"), "Translated key"));
    Dvar_SetFromStringByName("ui_customBindText", "hi; there");
    UI_Cod2xBindCommand(dc, "ok", "");
    assert(!strcmp(bindings['x'], "say \"hi\xcd\xbe there\""));
    assert(UI_Cod2xBindCount() == 1 && !strcmp(UI_Cod2xBindCell(0, 2), "hi; there"));
    assert(!strcmp(UI_Cod2xBindCell(0, 0), "Translated key"));
    UI_Cod2xBindCommand(dc, "edit", "");
    UI_Cod2xBindCommand(dc, "capture", "");
    Key_SetBinding('y', "vstr next");
    press('y');
    paint();
    assert(findDraw("vstr next"));
    UI_Cod2xBindCommand(dc, "type", "4");
    Dvar_SetFromStringByName("ui_customBindCvar", "bad;name");
    UI_Cod2xBindCommand(dc, "ok", "");
    assert(*bindings['x'] && !strcmp(bindings['y'], "vstr next"));
    Dvar_SetFromStringByName("ui_customBindCvar", "cg_drawFPS");
    Dvar_SetFromStringByName("ui_customBindValue", "4");
    UI_Cod2xBindCommand(dc, "ok", "");
    assert(!*bindings['x'] && !strcmp(bindings['y'], "set cg_drawFPS 4"));
    assert(!strcmp(UI_Cod2xBindCell(0, 0), "KEY121"));
    UI_Cod2xBindSelect(0);
    UI_Cod2xBindCommand(dc, "delete", "");
    paint();
    assert(findDraw("set cg_drawFPS 4"));
    Menus_Close(dc, Menu_GetFocused(dc));
    UI_Cod2xBindCommand(dc, "yes", "");
    assert(*bindings['y']);
    UI_Cod2xBindCommand(dc, "delete", "");
    UI_Cod2xBindCommand(dc, "yes", "");
    assert(!UI_Cod2xBindCount() && !*bindings['y']);
    UI_Cod2xBindCommand(dc, "add", "");
    press(27);
    assert(!number("ui_customBindCapture") && !UI_Cod2xBindCount());
    puts("PASS custom bind list, capture, punctuation, conflict, validation, cancel and delete");
}

#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_data147.h"
static const char *testChannels[COD2X_DATA_COUNT];
const char *CL_Cod2xDataText(int channel, int *version)
{
    assert((unsigned)channel < COD2X_DATA_COUNT);
    if (version) *version = 1;
    return testChannels[channel] ? testChannels[channel] : "";
}
void GetClientState(uiClientState_t *c) { c->clientNum = 0; }

#endif
const char *CG_Cod2xBoardText(int field, int count)
{
    static const char *names[] = {"Search", "Harbor", "Club", "192.0.2.1:28960", "Defend\\nthe bridge"};
    if (field == 5)
        return count == 1 ? "One player" : "Players";
    assert(field >= 0 && field < 5);
    return names[field];
}

static void testScoreboard(void)
{
    reset();
    assert(!UI_Cod2xDrawBoard(1,0,0,0));
    assert(load("menudef { name player fullscreen 1 rect 0 0 640 480 0 0 "
                "itemdef { name table rect 20 20 400 320 0 0 visible 1 decoration ownerdraw 506 } }"));
    assert(Menus_OpenByName(dc,"player"));
    const char *teamData = "1|t,allies,Blue+team,,5577cc,12,0,p|t,axis,Red,,aa3300,4,0,p|p,0.0,1.1";
    testChannels[COD2X_DATA_TEAMS] = teamData;
    testChannels[COD2X_DATA_BOARD] = "1|w,480,555|o,own|m,player|f,310,200"
        "|c,name,t,0,l,Name,1,210,220,tmi,l|c,ping,t,40,c,Ping,1,210,220,tm,"
        "|c,alt,t,40,c,,1,210,220,tmi,,1|c,tag,i,18,c,,1,210,220,tmi,a|b,tint,g,400,300,tmi";
    testChannels[COD2X_DATA_TABLE] = "0.5,t,,abcdef.250,Jo~2b~2c:24::flag/500/ff0000|1.7,e,,,Mo:-:32:";
    testChannels[COD2X_DATA_PROGRESS] = "3,allies,axis|flag|1a,H,T2";
    testChannels[COD2X_DATA_FOOTER] = "rule,tmi,All+clear";
    testChannels[COD2X_DATA_ACTIONS] = "1|m,player|i,pick,Pick+{name},,t,h|i,bad~3bquit,Unsafe,,a,e";
    testChannels[COD2X_DATA_ACTION_STATES] = "0.e.0";
    testChannels[COD2X_DATA_HISTORY] = "18,Map+one";
    testChannels[COD2X_DATA_FIRST_SNAPSHOT] = "18;1|c,name,t,0,l,Name,1,210,220,m,;;;-1.1,,allies,,Past;1|t,allies,Archived,hudicon_test,992211,3,0,s,g";
    assert(UI_Cod2xDrawBoard(1,0,0,0) && findDraw("Blue team") && findDraw("Jo+,") && findDraw("32"));
    assert(findDraw("Harbor") && findDraw("Search") && findDraw("Club") && findDraw("192.0.2.1:28960"));
    assert(findDraw("Defend") && findDraw("the bridge"));
    assert(findDraw("COD2X_SCOREBOARD_HALF1") && findDraw("COD2X_SCOREBOARD_HALF2"));
    const char *progressData = testChannels[COD2X_DATA_PROGRESS];
    testChannels[COD2X_DATA_PROGRESS] = "3,allies,axis||1,2,H,1,T2,1,O2,2,2,2,0";
    testChannels[COD2X_DATA_TEAMS] = "1|t,none,,,,0,0,p|t,spectator,,,,0,0,p|p,0.0,1.1";
    drawCount = 0;
    assert(UI_Cod2xDrawBoard(1,1,0,0) && !findDraw("Defend") && findDraw("OT 1"));
    assert(findDraw("1 : 1") && findDraw("2 : 0") && findDraw("0 : 3"));
    assert(findDraw("One player") && findDraw("CGAME_SPECTATORS"));
    testChannels[COD2X_DATA_PROGRESS] = progressData;
    testChannels[COD2X_DATA_TEAMS] = teamData;
    const char *table = testChannels[COD2X_DATA_TABLE];
    testChannels[COD2X_DATA_TABLE] = "0.5,t,,abcdef.250,Jo~2b~2c:24::abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz12";
    pictures = 0;
    assert(UI_Cod2xDrawBoard(1,0,0,0) && pictures == 1); /* Only the progress icon fits. */
    testChannels[COD2X_DATA_TABLE] = table;
    drawCount = 0;
    assert(UI_Cod2xDrawBoard(1,1,0,0) && !findDraw("Ping") && !findDraw("24"));
    paint();
    assert(findDraw("Map one") && findDraw("All clear") && pictures == 2);
    hacks.ui_scriptMenuAllowResponse = 1;
    const draw_t *name = findDraw("Jo+,");
    assert(name);
    int y = (int)name->y;
    clickAt(55,y);
    paint();
    assert(findDraw("Pick Jo+,") && !findDraw("Unsafe"));
    lastCommand[0] = 0;
    clickAt(56,y+3);
    assert(strstr(lastCommand,"contextmenu:player:pick:0.5") && !strstr(lastCommand,"quit"));
    hacks.ui_scriptMenuAllowResponse = 0;
    Dvar_SetFromStringByName("cg_teamColorCustom", "1");
    Dvar_SetFromStringByName("cg_teamColorAllies", "0.25 0.5 0.75");
    ownTeamFill = 0;
    clickAt(355,23);
    paint();
    assert(findDraw("Past") && !findDraw("Jo+,") && ownTeamFill);
    Dvar_SetFromStringByName("cg_teamColorCustom", "0");
    clickAt(44,23);
    paint();
    assert(findDraw("Jo+,") && !findDraw("Past"));
    testChannels[COD2X_DATA_FOOTER] = "rule,tmi,~14TEST_TALLY~1512~153";
    drawCount = 0;
    assert(UI_Cod2xDrawBoard(1,0,0,0) && findDraw("3 of 12"));
    testChannels[COD2X_DATA_TEAMS] = "1|t,x,,,,0,0,p|p,-1.0";
    assert(!UI_Cod2xDrawBoard(1,0,0,0));
    testChannels[COD2X_DATA_TEAMS] = teamData;
    testChannels[COD2X_DATA_TABLE] = "64.0,t,,,bad";
    assert(!UI_Cod2xDrawBoard(1,0,0,0));
    testChannels[COD2X_DATA_TABLE] = "2.0,t,,,Gone|0.0,t,,,Short|1.7,e,,,Long:42:::Excess";
    drawCount = 0;
    assert(UI_Cod2xDrawBoard(1,0,0,0));
    assert(findDraw("Short") && findDraw("Long") && !findDraw("Gone") && !findDraw("Excess"));
    memset(testChannels,0,sizeof(testChannels));
    UI_Cod2xForgetMenu(NULL);
}

static void testControls(void)
{
    extern void Menus_Close(displayContextDef_t *, menuDef_t *);
    reset();
    /* An options row can bind its variable before its button style
       supplies the type. The initial text type must not own that row. */
    assert(load("menudef { name ordered "
                "itemdef { name toggle dvar testRow type 1 } "
                "itemdef { name input dvar testRow type 9 } "
                "itemdef { name value dvar testRow } }"));
    assert(Menus_OpenByName(dc, "ordered"));
    assert(named("toggle")->type == 1 && named("toggle")->typeData.data == NULL);
    assert(named("input")->dataType == 9 && Item_GetEditFieldDef(named("input"))->maxPaintChars == 256);
    assert(Item_GetEditFieldDef(named("input"))->minVal == -1);
    assert(Item_GetEditFieldDef(named("value"))->minVal == -1);
    reset();
    const dvar_t *tint = Dvar_RegisterVec4("testTint", 1, 0, 0, 1, 0, 1, 0);
    assert(load(
        "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 "
        "itemdef { name box rect 30 30 50 20 0 0 visible 1 decoration ownerdraw 503 dvar testTint } "
        "itemdef { name defaults rect 100 30 10 10 0 0 visible 1 decoration ownerdraw 505 dvar \"testTint[1]\" } } "
        "menudef { name cod2x_color_picker rect 0 0 640 480 0 0 popup "
        "itemdef { name palette rect 100 100 140 100 0 0 visible 1 decoration ownerdraw 504 } }"));
    assert(Menus_OpenByName(dc, "main"));
    paint();
    menuDef_t *base = Menu_GetFocused(dc);
    assert(named("box")->window.ownerDraw == 503 && !ownerDraws);
    clickAt(40, 35);
    menuDef_t *popup = Menu_GetFocused(dc);
    assert(popup && popup != base);
    paint();
    clickAt(110, 150);
    assert(tint->current.vector[0] == .5f && tint->current.vector[1] > .4f);
    clickAt(230, 175);
    assert(tint->current.vector[3] == .25f);
    UI_Cod2xCancelColor();
    assert(tint->current.vector[0] == 1 && tint->current.vector[1] == 0 && tint->current.vector[3] == 1);
    Menus_Close(dc, popup);
    paint();
    clickAt(40, 35);
    paint();
    clickAt(110, 150);
    Menus_Close(dc, popup);
    UI_Cod2xCancelColor();
    assert(tint->current.vector[0] == .5f && tint->current.vector[1] > .4f);
    resetMarks = 0;
    paint();
    assert(resetMarks && !findDraw("R"));
    clickAt(105, 35);
    assert(tint->current.vector[0] == .5f && tint->current.vector[1] == 0 && tint->current.vector[2] > .4f);
    puts("PASS colour box, popup, alpha, scoped cancellation and single-component reset");
}
#endif

static void testNumbers(void)
{
    static const char *names[] = {"low", "middle", "high", NULL};
    Dvar_RegisterFloat("plain", 0.5f, 0, 1, 0);
    slider("plain", "0 0 1");
    assert(isThumb(0.5f) && findDraw("0,50"));
    clickAt(190, 105);
    assert(number("plain") == 1.0f);
    press(LEFT);
    assert(fabsf(number("plain") - 0.95f) < 0.001f);

#if ON
    Dvar_RegisterVec2("pair", 5, 150, 0, 640, 0);
    Dvar_RegisterVec4("four", 1, 2, 3, 4, 0, 10, 0);
    Dvar_RegisterInt("time", 12000, 0, 30000, 0);
    Dvar_RegisterBool("flag", 0, 0);
    Dvar_RegisterEnum("choice", names, 1, 0);
    Dvar_RegisterFloat("lod", 1, 0, 1, 0);
    Dvar_RegisterInt("few", 3, 0, 5, 0);

    slider("pair[1]", "0 0 300");
    assert(isThumb(0.5f) && findDraw("150,00"));
    clickAt(190, 105);
    assert(!strcmp(Dvar_GetVariantString("pair"), "5 300"));
    press(LEFT);
    assert(!strcmp(Dvar_GetVariantString("pair"), "5 285"));
    paint();
    assert(findDraw("285,00"));

    slider("four[2]", "0 0 10");
    clickAt(106, 105);
    assert(!strcmp(Dvar_GetVariantString("four"), "1 2 0 4"));

    slider("time/1000", "12 0 30");
    assert(isThumb(0.4f) && findDraw("12,00"));
    clickAt(148, 105);
    assert(number("time") == 15000);
    press(RIGHT);
    assert(number("time") == 16500);

    slider("flag", "0 0 1");
    assert(isThumb(0) && findDraw("0,00"));
    clickAt(160, 105);
    assert(number("flag") == 1);
    press(LEFT);
    assert(number("flag") == 0);
    press(RIGHT);
    assert(number("flag") == 1);

    slider("choice", "0 0 2");
    assert(isThumb(0.5f) && findDraw("1,00"));
    clickAt(190, 105);
    assert(!strcmp(Dvar_GetVariantString("choice"), "high"));

    slider("1-lod", "0 0 1");
    assert(isThumb(0) && findDraw("0,00"));
    clickAt(190, 105);
    assert(number("lod") == 0);

    slider("300-pair[0]/100", "0 0 3");
    assert(findDraw("2,95"));
    clickAt(106, 105);
    assert(!strcmp(Dvar_GetVariantString("pair"), "300 285"));

    /* Every step of a short range of whole numbers can be reached. */
    slider("few", "0 0 5");
    for (int i = 2; i >= 0; i--) {
        press(LEFT);
        assert(number("few") == i);
    }
    press(LEFT);
    assert(number("few") == 0);
    for (int i = 1; i <= 5; i++) {
        press(RIGHT);
        assert(number("few") == i);
    }

    /* Dragging the thumb. */
    slider("time/1000", "0 0 30");
    press(LEFT);
    Dvar_SetFromStringByName("time", "0");
    point(106, 105);
    Menu_HandleKey(dc, Menu_GetFocused(dc), MOUSE1, 1);
    point(190, 105);
    paint();
    assert(number("time") == 30000);
    Menu_HandleKey(dc, Menu_GetFocused(dc), MOUSE1, 0);
    point(150, 105);
    paint();
    assert(number("time") == 30000);

    /* Names that are no number: the item shows 0 and changes nothing. */
    char longName[300], before[64];
    memset(longName, 'x', sizeof(longName));
    strcpy(longName + 290, "[1]");
    const char *const wrong[] = {"pair", "pair/2", "pair[2]", "pair[-1]", "pair[99999999999999999999]", "plain[0]", "none[1]",
                                 "none/3", "1-none", "[1]", "/", "1e999-lod", "opened/2", "", longName};
    strcpy(before, Dvar_GetVariantString("pair"));
    int dvars = dvarCount;
    for (int i = (int)(sizeof(wrong) / sizeof(wrong[0])) - 1; i >= 0; i--) {
        int index;
        const dvar_t *dvar = UI_Cod2xItemDvar(wrong[i], &index);
        slider(wrong[i], "0 0 1");
        /* A plain name of several numbers stays with the game, which reads the first and sets them all. */
        if (!strcmp(wrong[i], "pair")) {
            assert(dvar == Dvar_FindVar("pair") && index == -1);
            continue;
        }
        assert(!dvar && isThumb(0));
        clickAt(190, 105);
        press(RIGHT);
        point(110, 205);
        press(13);
        typeText("5");
        press(27);
        assert(!strcmp(before, Dvar_GetVariantString("pair")) && dvarCount == dvars);
    }
    slider("time/0", "0 0 30000");   /* divided by 1 */
    assert(isThumb(1));
    slider("lod/1e-45", "0 0 1");
    slider("lod", "3 3 3");
    assert(isThumb(0));

    int index;
    assert(UI_Cod2xItemDvar("300-pair[1]/100", &index) == Dvar_FindVar("pair") && index == 1);
    assert(UI_Cod2xItemDvar("time/1000", &index) == Dvar_FindVar("time") && index == -1);
    assert(UI_Cod2xItemDvar("plain", &index) == Dvar_FindVar("plain") && index == -1);
#else
    (void)names;
#endif
}

/* ---- Edit fields ----------------------------------------------------------------------- */

#if ON
/* The label is 30 units wide at 100, so the value starts at 138. */
static void field(const char *kind, const char *value, const char *extra)
{
    static char text[2048];
    reset();
    Dvar_SetFromStringByName("edit", value);
    Dvar_SetFromStringByName("other", "abc");
    snprintf(text, sizeof(text),
             "menudef { name main fullscreen 1 rect 0 0 640 480 0 0 onOpen { %s } "
             "itemdef { name e type %s rect 100 100 300 20 0 0 visible 1 textscale 1 text \"^1Nam\" dvar edit %s "
             "accept { setdvar accepted 1 ; } } "
             "itemdef { name n type 4 rect 100 200 300 20 0 0 visible 1 textscale 1 dvar other } "
             "itemdef { name b type 1 rect 100 300 300 20 0 0 visible 1 textscale 1 text button } }",
             strstr(extra, "FOCUS") ? "setfocus e ;" : "", kind, strstr(extra, "FOCUS") ? "" : extra);
    assert(load(text));
    Menus_OpenByName(dc, "main");
    paint();
}
static const char *value(void) { return Dvar_GetString("edit"); }
static int cursor(void) { return named("e")->cursorPos[0]; }

static void testEdit(void)
{
    /* A click puts the cursor at the nearest place; codes show as characters. */
    field("4", "^1Name", "");
    const draw_t *draw = findDraw("^");
    assert(draw && draw->x == 138 && findDraw("1Name")->x == 148 && findDraw("^1Nam"));
    clickAt(138 + 31, 105);
    assert(g_editingField && cursor() == 3 && !overstrike);
    paint();
    draw = findDraw("1Name");
    assert(draw->cursor == 2 && draw->cursorChar == '|' && findDraw("^")->cursor == -1);
    typeText("x");
    assert(!strcmp(value(), "^1Nxame") && cursor() == 4);
    press(LEFT);
    press(LEFT);
    press(LEFT);
    assert(cursor() == 1);
    press(LEFT);
    press(LEFT);
    assert(cursor() == 0);
    paint();
    assert(findDraw("^")->cursor == 0);
    press(RIGHT);
    assert(cursor() == 1);
    press(DEL);
    assert(!strcmp(value(), "^Nxame") && cursor() == 1);
    press(K_CHAR | 8);
    assert(!strcmp(value(), "Nxame") && cursor() == 0);
    press(K_CHAR | 8);
    assert(!strcmp(value(), "Nxame") && cursor() == 0);
    press(INS);
    assert(!overstrike);
    typeText("y");
    assert(!strcmp(value(), "yNxame"));
    press(K_END);
    assert(cursor() == 6);
    press(DEL);
    press(RIGHT);
    assert(cursor() == 6 && !strcmp(value(), "yNxame"));
    paint();
    assert(findDraw("yNxame")->cursor == 6);
    press(K_HOME);
    assert(cursor() == 0);
    press(KP_LEFT);   /* a keypad key that types a digit moves nothing */
    press(0xc1);
    assert(cursor() == 0 && !strcmp(value(), "yNxame"));
    clickAt(138 + 500 - 300, 105);   /* behind the text, while editing */
    assert(g_editingField && cursor() == 6);
    clickAt(100, 105);
    assert(cursor() == 0);
    char full[256];
    memset(full, 'f', 255);
    full[255] = 0;
    Dvar_SetFromStringByName("edit", full);
    typeText("a");
    assert(!strcmp(value(), full));
    Dvar_SetFromStringByName("edit", "yNxame");
    Dvar_SetFromStringByName("accepted", "0");
    press(KP_ENTER);
    assert(!g_editingField && number("accepted") == 1);

    /* ENTER and a script put it behind the text. */
    press(13);
    assert(g_editingField && cursor() == 6);
    press(27);
    assert(!g_editingField);
    field("4", "abc", "FOCUS");
    assert(g_editingField && cursor() == 3);

    /* Codes of CoD2x and doubled ones are characters too. */
    field("4", "$1a^^11b", "");
    assert(findDraw("$")->x == 138 && findDraw("1a^")->x == 148 && findDraw("^")->x == 178 && findDraw("11b")->x == 188);

    /* A text longer than the field: the end shows, and a click counts from what shows. */
    field("4", "0123456789", "maxPaintChars 4");
    assert(findDraw("0123"));
    press(DOWN);
    point(110, 105);
    press(13);
    paint();
    assert(cursor() == 10 && findDraw("6789")->cursor == 4);
    clickAt(138 + 10, 105);
    assert(cursor() == 7);
    paint();
    assert(findDraw("6789")->cursor == 1);
    press(K_HOME);
    paint();
    assert(findDraw("0123")->cursor == 0);
    for (int i = 0; i < 5; i++)
        press(RIGHT);
    paint();
    assert(findDraw("1234")->cursor == 4);

    field("4", "^1", "");
    point(110, 105);
    press(13);
    press(K_HOME);
    typeText("é\xf0\x9f\x90\x92");
    assert(cursor() == 6);
    press(LEFT);
    assert(cursor() == 2);
    press(DEL);
    assert(!strcmp(value(), "é^1"));
    press(K_CHAR | 8);
    assert(!strcmp(value(), "^1") && cursor() == 0);

    /* maxChars, and moving on to the next field when it is full. */
    field("4", "ab", "maxChars 3");
    press(DOWN);
    point(110, 105);
    press(13);
    typeText("cd");
    assert(!strcmp(value(), "abc") && cursor() == 3);
    field("4", "ab", "maxChars 3 maxCharsGotoNext");
    point(110, 105);
    press(13);
    typeText("cXY");
    assert(!strcmp(value(), "abc") && !strcmp(Dvar_GetString("other"), "abcXY"));
    press(9);
    press(UP);
    press(UP);
    typeText("!");
    assert(g_editingField);

    /* What each kind of field takes. */
    field("9", "1", "");
    point(110, 105);
    press(13);
    typeText("2");
    assert(!strcmp(value(), "12") && g_editingField);
    typeText("x");
    assert(!strcmp(value(), "12") && !g_editingField);
    field("18", "a", "");
    point(110, 105);
    press(13);
    typeText("b");
    assert(!strcmp(value(), "aB"));
    field("16", "a", "");
    point(110, 105);
    press(13);
    typeText("/b");
    assert(!strcmp(value(), "ab"));
    field("17", "1", "");
    point(110, 105);
    press(13);
    typeText("2,5");
    assert(!strcmp(value(), "12.5"));

    /* Typed bytes above 127 are characters like any other. */
    field("4", "a", "");
    point(110, 105);
    press(13);
    typeText("\x9b\xbf\xb7");
    assert(!strcmp(value(), "a\x9b\xbf\xb7") && g_editingField);

    /* The text changes under the cursor. */
    field("4", "0123456789", "");
    point(110, 105);
    press(13);
    Dvar_SetFromStringByName("edit", "ab");
    paint();
    press(K_CHAR | 8);
    assert(!strcmp(value(), "a") && cursor() == 1);

    /* A very long value, and typing at its end. */
    char longValue[990];   /* the game sets no longer one */
    memset(longValue, '^', sizeof(longValue));
    longValue[989] = 0;
    field("4", longValue, "");
    point(110, 105);
    press(13);
    typeText("a");   /* typing stops at 255 */
    assert(strlen(value()) == 989 && cursor() == 989);
    press(K_CHAR | 8);
    assert(strlen(value()) == 988 && cursor() == 988);
    clickAt(300, 105);
    paint();
}
#endif

/* ---- Broken files ------------------------------------------------------------------------ */

static void useAll(void)
{
    static const int keys[] = {MOUSE1, 13, 'a' | K_CHAR, '1' | K_CHAR, 8 | K_CHAR, LEFT, RIGHT, UP, DOWN, DEL, K_HOME, K_END, 9,
                               0xcd, 0xce, 0xa3, 0xa4, MOUSE2, 0xca, KP_ENTER, 'x', 27, 9, 13, 9, 13, 9, 13};
    jmp_buf outer;
    memcpy(outer, drop, sizeof(drop));
    if (setjmp(drop)) {
        memcpy(drop, outer, sizeof(drop));
        return;
    }
    for (int i = 0; i < dc->menuCount; i++) {
        menuDef_t *menu = dc->Menus[i];
        if (dc->openMenuCount >= 15)
            Menus_CloseAll(dc);
        if (!menu->window.name || !Menus_OpenByName(dc, menu->window.name))
            continue;
        paint();
        for (int j = 0; j < (int)(sizeof(keys) / sizeof(keys[0])); j++) {
            if (j % 5 == 0 && menu->itemCount) {
                const itemDef_t *at = menu->items[(j / 5) % menu->itemCount];
                point((int)fmaxf(0, fminf(640, at->window.rect[0].x + 2)), (int)fmaxf(0, fminf(480, at->window.rect[0].y + 2)));
            }
            press(keys[j]);
            paint();
        }
    }
    memcpy(drop, outer, sizeof(drop));
}

static void testBroken(void)
{
    static const struct { const char *text; const char *message; } broken[] = {
        {"menudef { name a rect 0 0 9 9 0 0", "end of file inside menu"},
        {"menudef { name a itemdef { name i", "end of file inside menu item"},
        {"menudef { name a itemdef { name i text x", "end of file inside menu item"},
        {"menudef { rect 0 0 9 9 0 0 }", "menu has no name"},
        {"menudef { name a rect 0 0 nine 9 }", "expected float but found nine"},
        {"menudef { name a itemdef { type x } }", "expected integer but found x"},
        {"menudef { name a nosuchword 1 }", "unknown menu keyword nosuchword"},
        {"menudef { name a itemdef { nosuchword 1 } }", "unknown menu item keyword nosuchword"},
        {"menudef { name a onOpen { play x", "couldn't parse menu keyword onOpen"},
        {"menudef { name a itemdef { type 12 dvarStrList { a b c", "couldn't parse menu item keyword dvarStrList"},
#if ON
        {"menudef { name a soundLoopDvar", "couldn't parse menu keyword soundLoopDvar"},
        {"menudef { name a soundLoopDvar loop", "couldn't parse menu keyword soundLoopDvar"},
        {"menudef { name a soundLoopDvar loop ,", "couldn't parse menu keyword soundLoopDvar"},
        {"menudef { name a soundLoopDvar loop }", "couldn't parse menu keyword soundLoopDvar"},
        {"menudef { name a soundLoopDvar loop , }", "couldn't parse menu keyword soundLoopDvar"},
        {"menudef { name a soundLoopDvar { loop music } }", "couldn't parse menu keyword soundLoopDvar"},
#endif
    };
    for (int i = 0; i < (int)(sizeof(broken) / sizeof(broken[0])); i++) {
        reset();
        load(broken[i].text);
        if (!said(broken[i].message)) {
            fprintf(stderr, "%s\n-> %s%s\n", broken[i].text, messages, dropped);
            assert(!"the game's message is missing");
        }
        if (ON)   /* the game's own menus break when nothing can take the focus */
            useAll();
    }

    /* Very long values: a word ends in the reader's own message, a script in the game's. */
    char *text = malloc(70000);
    static const char *const words[] = {
        "menudef { name ", "menudef { name a rect 0 0 9 9 0 0 visible 1 background ", "menudef { name a itemdef { visible 1 text ",
        "menudef { name a itemdef { type 4 visible 1 dvar ",
#if ON
        "menudef { name a visible 1 soundLoopDvar ", "menudef { name a visible 1 soundLoopDvar loop ",
        "menudef { name a itemdef { type 10 visible 1 dvarFloat ",
#endif
        "menudef { name a onOpen { setdvar x "};
    static const int lengths[] = {63, 64, 127, 128, 255, 256, 1000, 1018, 1019, 1020, 1021, 1022, 1023, 1024, 1025, 5000, 60000};
    for (int i = 0; i < (int)(sizeof(words) / sizeof(words[0])); i++)
        for (int j = 0; j < (int)(sizeof(lengths) / sizeof(lengths[0])); j++)
            for (int quoted = 0; quoted < 2; quoted++) {
                char *end = text + sprintf(text, "%s%s", words[i], quoted ? "\"" : "");
                memset(end, 'q', (size_t)lengths[j]);
                sprintf(end + lengths[j], "%s 0 0 1 } } }", quoted ? "\"" : "");
                reset();
                load(text);
                if (ON)
                    useAll();
                assert(ui.guard == 0x5a5a5a5a);
            }
    free(text);
}

/* Files a mod or a server could send to break the game. "hostile <n>" runs one alone, which
   with the switch off shows what the game's own code does with it. */
static int testHostile(int only)
{
    static char big[5001];
    static const struct { const char *what; const char *text; } files[] = {
        {"no item can take the focus", "menudef { name a itemdef { rect 1 1 200 90 0 0 decoration visible 1 type 1 text x } }"},
        {"a text file longer than its room", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 textfile \"big.txt\" } }"},
        {"a list for an edit field", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x type 12 dvarStrList { a 1 b 2 c 3 d 4 e 5 } } }"},
        {"numbers for an edit field", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x type 12 dvarFloatList { a 1 b 2 c 3 d 4 e 5 } } }"},
        {"an edit field that turns into a list", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x maxChars 9 type 12 } }"},
        {"an edit field that turns into a choice", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x maxChars 9 type 13 } }"},
        {"a list that turns into an edit field", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 12 dvar x dvarStrList { a 1 } type 4 } }"},
        {"a list box that turns into a slider", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 6 dvar x feeder 1 type 10 } }"},
        {"a slider that turns into a list box", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 dvarFloat x 0 0 1 type 6 } }"},
        {"a choice without its dvar", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 13 dvar x dvarEnumList nosuchdvar } }"},
        {"a choice without a list", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 13 dvar x } }"},
        {"a list without its values", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 12 } }"},
        {"a list without a dvar", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 12 dvarStrList { a 1 b 2 } } }"},
        {"a list of 40", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 12 dvar x dvarStrList { a a a a a a a a a a a a a a a a a a a a "
                         "a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a } } }"},
        {"fields of no length", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x maxChars -5 maxPaintChars -7 } }"},
        {"a field of the greatest length", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x maxChars 2147483647 maxPaintChars 2147483647 } }"},
        {"a picture named by no dvar", "menudef { name a itemdef { visible 1 style 6 rect 0 0 9 9 0 0 } }"},
        {"a slider without a dvar", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 10 maxChars 1 } }"},
        {"a yes or no without a dvar", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 11 } }"},
        {"a field without a dvar", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 } }"},
        {"a key without a dvar", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 14 } }"},
        {"a list box of nothing", "menudef { name a itemdef { visible 1 type 6 rect 0 0 0 0 0 0 } }"},
        {"a list box of empty rows", "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 0 elementwidth 0 } }"},
        {"a wide list box of empty rows", "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 0 elementwidth 0 horizontalscroll } }"},
        {"a list box of columns", "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 9 columns 99 1 1 -1 } }"},
        {"fewer than no columns", "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 9 columns -9 } }"},
        {"a type that is none", "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type -28 dvar x } itemdef { rect 1 1 200 90 0 0 visible 1 type 999 dvar x } }"},
        {"scripts for an item that is none", "menudef { name a onOpen { openforgametype \"%s\" ; closeforgametype \"%s\" ; setitemcolor x forecolor 1 1 1 1 ; "
                                             "setbackground x ; setcolor forecolor 1 1 1 1 ; setfocusbydvar x ; setfocus x ; } onESC { openforgametype a ; } }"},
        {"a menu that opens itself", "menudef { name a onOpen { open a ; } }"},
        {"menus that open each other", "menudef { name a onOpen { open b ; } } menudef { name b onOpen { open a ; } }"},
    };
    const int count = (int)(sizeof(files) / sizeof(files[0]));
    memset(big, 'b', sizeof(big) - 1);
    for (int i = only < 0 ? 0 : only; i < (only < 0 ? count : only + 1) && i < count; i++) {
        reset();
        fprintf(only < 0 ? stdout : stderr, "%s%s\n", only < 0 ? "ok: " : "", files[i].what);
        put(1, "big.txt", big);
        Dvar_SetFromStringByName("x", "abc");
        load(files[i].text);
        useAll();
    }
    return count;
}

/* Random files made of the words a menu file knows. */
static unsigned int seed;
static int pick(int count) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 8) % (unsigned int)count); }
static const char *anyValue(void)
{
    static const char *const list[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "16", "17", "18", "19",
        "-1", "-7", "31", "32", "255", "256", "-2147483648", "2147483647", "99999999999", "0.5", "-0.5", "1e30", "200", "\"\"", "x", "few",
        "pair[1]", "pair[0]/0", "300-pair[0]/2", "time/1000", "1-lod", "choice", "\"^1a^^11\"", "\"@TEXT\"", "loop", "\"loop\", \"music\"", "a", "b",
        "{ }", "{ a 1 b 2 ; c 3 }", "{ \"\" }", ",", "\"%s%n\"", "{ setfocus a ; open b ; }", "{ close a ; ingameopen b ; }", "{ setdvar x 99999 ; play loop ; }",
        "{ transition a 1 1 1 1 2 2 2 2 0 0 ; }", "{ orbit a 1 1 1 1 0 ; hide a ; show b ; }", "{ setfocusbydvar x ; }", "{ fadein a ; fadeout b ; }",
        "{ openforgametype \"%s\" ; }", "{ scriptMenuResponse x ; }", "{ execnowondvarintvalue x 1 y ; }", "{ setcolor backcolor 1 1 ; }"};
    return list[pick((int)(sizeof(list) / sizeof(list[0])))];
}
static void testRandom(unsigned int from, int count)
{
    static const char *const itemWords[] = {"name", "text", "textfile", "group", "style", "type", "type", "type", "dvar", "dvar", "maxChars", "maxCharsGotoNext",
        "maxPaintChars", "dvarFloat", "dvarStrList", "dvarFloatList", "dvarEnumList", "enableDvar", "dvarTest", "disableDvar", "showDvar", "hideDvar", "focusDvar",
        "feeder", "elementwidth", "elementheight", "elementtype", "columns", "notselectable", "noscrollbars", "horizontalscroll", "wrapped", "autowrapped",
        "textalign", "textalignx", "textaligny", "textscale", "textstyle", "textfont", "ownerdraw", "ownerdrawflag", "border", "bordersize", "decoration",
        "action", "accept", "onFocus", "leaveFocus", "mouseEnter", "mouseExit", "mouseEnterText", "mouseExitText", "doubleclick", "execKey", "execKeyInt",
        "special", "origin", "background", "cinematic", "focusSound", "textsavegame", "align", "backcolor", "forecolor", "bordercolor", "outlinecolor", "visible 1", "visible 1"};
    static const char *const menuWords[] = {"onOpen", "onClose", "onESC", "soundLoop", "soundLoopDvar", "soundLoopDvar", "style", "border", "borderSize", "fullscreen",
        "popup", "outOfBoundsClick", "execKey", "execKeyInt", "fadeClamp", "fadeCycle", "fadeAmount", "fadeInAmount", "blurWorld", "background", "ownerdraw",
        "ownerdrawFlag", "legacySplitScreenScale", "focuscolor", "disablecolor", "cinematic"};
    static char text[60000];
    for (int run = 0; run < count; run++) {
        char *end = text;
        seed = from + (unsigned int)run * 7919u;
        for (int menus = 1 + pick(3); menus > 0; menus--) {
            end += sprintf(end, "menudef { name %c rect 0 0 640 480 0 0 visible 1\n", "ab"[pick(2)]);
            for (int words = pick(4); words > 0; words--)
                end += sprintf(end, "%s %s\n", menuWords[pick((int)(sizeof(menuWords) / sizeof(menuWords[0])))], anyValue());
            for (int items = pick(6); items > 0; items--) {
                end += sprintf(end, "itemdef { name %c rect %d %d %d %d 0 0 visible 1\n", "ab"[pick(2)], pick(600), pick(400), pick(200), pick(90));
                for (int words = pick(12); words > 0; words--) {
                    end += sprintf(end, "%s", itemWords[pick((int)(sizeof(itemWords) / sizeof(itemWords[0])))]);
                    for (int values = pick(12) ? 1 : pick(5); values > 0; values--)
                        end += sprintf(end, " %s", anyValue());
                    *end++ = '\n';
                    *end = 0;
                }
                end += sprintf(end, "}\n");
            }
            end += sprintf(end, "}\n");
        }
        if (!pick(8))
            text[pick((int)(end - text))] = 0;
        reset();
        put(1, "x", "a short text");
        Dvar_SetFromStringByName("x", "1");
        load(text);
        useAll();
        assert(ui.guard == 0x5a5a5a5a);
    }
}

int main(int argc, char **argv)
{
    for (int i = 0; i < 128; i++)
        kinds.kinds[i] = isalnum(i) ? 0x500 : 0;
    Com_InitThreadData(0);
    Dvar_Init();
    if (setjmp(drop)) {
        fprintf(stderr, "unexpected error: %s\n", dropped);
        return 1;
    }
    Dvar_RegisterInt("developer", 0, 0, 2, 0);
    if (argc > 2 && !strcmp(argv[1], "hostile"))
        return testHostile(atoi(argv[2])) > atoi(argv[2]) ? 0 : 9;
    if (argc > 3 && !strcmp(argv[1], "random")) {
        testRandom((unsigned int)atoi(argv[2]), atoi(argv[3]));
        return 0;
    }
    testLimit();
    testSoundLoop();
    testNumbers();
#if ON
    testEdit();
    testScoreboard();
    testControls();
    testCustomBinds();
    testPanels();
    /* The picture tests deliver bytes through the fake Cod2x_HttpStart
       above. The real game suppresses even that call with a test service. */
    if (unsetenv("COD2X_TEST_SERVICE_URL")) return 1;
    testNews();
    testPreviews();
    testPictures();
    testConfigEditor();
    testRecordings();
    {
        int x = 320, y = 240;
        UI_Cod2xCursorInit();
        assert(!UI_Cod2xDesktopCursor(0));
        Dvar_SetFromStringByName("m_menuSensitivity", "0.25");
        for (int i = 0; i < 4; ++i)
            UI_Cod2xCursorStep(&x, &y, 1, -1);
        assert(x == 321 && y == 239);
        UI_Cod2xCursorStep(&x, &y, 10000, -10000);
        assert(x == 640 && y == 0);
        int outX, outY;
        assert(UI_Cod2xTakeExit(&outX,&outY) && outX > 640 && outY < 0);
        assert(!UI_Cod2xTakeExit(&outX,&outY));
        UI_Cod2xSetOutside(1);
        assert(UI_Cod2xOutside());
        UI_Cod2xCursorReset();
        assert(!UI_Cod2xOutside());
        UI_Cod2xCursorStep(&x,&y,-1,1);
        assert(!UI_Cod2xTakeExit(&outX,&outY));
        Dvar_SetFromStringByName("m_useDesktopCursor", "1");
        assert(UI_Cod2xDesktopCursor(0) && !UI_Cod2xDesktopCursor(1));
        Dvar_RegisterFloat("ui_bigFont", 0, 0, 1, 0x1001);
        const dvar_t *limit = UI_Cod2xFontLimit("ui_bigFont", .4f);
        assert(limit->current.value == .4f && (limit->flags & 0x41) == 0x40);
    }
#endif
    testBroken();
#if ON
    testHostile(-1);
    testRandom(147, 3000);
#endif
    reset();
    printf("PASS %d menus%s\n", MENUS, ON ? ", soundLoopDvar, slider names, edit fields, broken menu files" : ", broken menu files");
    return 0;
}
