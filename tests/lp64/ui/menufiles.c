/* Menu files with mistakes, through the game's whole menu code: its loader, painter, keys
   and mouse, its script reader and its dvars. Only the renderer, the sound system, the files
   and the memory are stand-ins, and every menu file here is written for this test. */
#include "common_types.h"
#include <assert.h>
#include <ctype.h>
#include <math.h>
#if COD2_HOSTED
/* The engine's headers already supply jmp_buf on this target. */
extern int setjmp(jmp_buf place) __attribute__((returns_twice));
extern void longjmp(jmp_buf place, int value) __attribute__((noreturn));
#else
#include <setjmp.h>
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern MenuList *UI_LoadMenus(const char *menuFile, int imageTrack);
extern MenuList *UI_LoadMenu(const char *menuFile, int imageTrack);
extern void UI_AddMenuList(displayContextDef_t *dc, MenuList *menuList);
extern void Menu_Setup(displayContextDef_t *dc);
extern void String_Init(void);
extern menuDef_t *Menus_FindByName(displayContextDef_t *dc, const char *p);
extern qboolean Menus_OpenByName(displayContextDef_t *dc, const char *p);
extern void Menus_CloseAll(displayContextDef_t *dc);
extern void Menus_CloseByName(displayContextDef_t *dc, const char *p);
extern menuDef_t *Menu_GetFocused(displayContextDef_t *dc);
extern void Menu_HandleKey(displayContextDef_t *dc, menuDef_t *menu, int key, qboolean down);
extern void Menu_PaintAll(displayContextDef_t *dc);
extern qboolean Display_MouseMove(displayContextDef_t *dc, void *p, int x, int y);
extern itemDef_t *Menu_GetMatchingItemByNumber(menuDef_t *menu, int index, const char *name);
extern void Menu_SetFeederSelection(displayContextDef_t *dc, menuDef_t *menu, int feeder, int index, const char *name);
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

const char str_002157b8[] = "", str_00219524[] = "off", str_00219528[] = "on", str_0021a570[] = "origin";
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

typedef struct { const char *name; const char *text; int position; } file_t;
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
            return (int)strlen(files[i].text);
        }
    *handle = 0;
    return -1;
}
int FS_FOpenFileRead(const char *name, fileHandle_t *file, qboolean unique) { (void)unique; return openFile(name, file); }
int FS_FOpenFileByMode(const char *name, fileHandle_t *file, fsMode_t mode) { (void)mode; return openFile(name, file); }
int FS_Read(void *buffer, int length, fileHandle_t handle)
{
    file_t *file = &files[handle - 1];
    int left = (int)strlen(file->text) - file->position;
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
/* Nothing but the lines that name the file being loaded. */
static int silent(void)
{
    const char *text = messages;
    while (!strncmp(text, "\tLoading", 8))
        text = strchr(text, '\n') + 1;
    if (*text)
        fprintf(stderr, "the game said: %.300s\n", text);
    return !*text;
}

/* ---- Drawing: 10 units for each character of a text at scale 1 -------------- */

typedef struct { char text[1100]; float x, y, red; int cursor; char cursorChar; } draw_t;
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
    return (int)fmaxf(-1e9f, fminf(1e9f, (float)CL_TextWidth(text, maxChars, font) * scale));
}
int UI_TextHeight(FontHandle font, float scale) { (void)font; return (int)fmaxf(-1e9f, fminf(1e9f, 10 * scale)); }
FontHandle UI_GetFontHandle(int font, float scale) { static int fonts; (void)font; (void)scale; return (FontHandle)&fonts; }
static void drawn(const char *text, float x, float y, int cursor, int character, const vec_t *color)
{
    draw_t *entry = &draws[drawCount < 4095 ? drawCount++ : 4095];
    snprintf(entry->text, sizeof(entry->text), "%s", text);
    entry->x = x;
    entry->y = y;
    entry->red = color ? color[0] : 0;
    entry->cursor = cursor;
    entry->cursorChar = (char)character;
}
void UI_DrawText(const char *text, int maxChars, FontHandle font, float x, float y, int h, int v, float scale,
                 const vec_t *color, int style)
{
    (void)maxChars; (void)font; (void)h; (void)v; (void)scale; (void)style;
    drawn(text, x, y, -1, 0, color);
}
void UI_DrawTextWithCursor(const char *text, int maxChars, FontHandle font, float x, float y, int h, int v, float scale,
                           const vec_t *color, int style, int cursor, int character)
{
    (void)maxChars; (void)font; (void)h; (void)v; (void)scale; (void)style;
    drawn(text, x, y, cursor, character, color);
}
void UI_DrawHandlePic(float x, float y, float w, float h, int ha, int va, const vec_t *color, MaterialHandle material)
{
    (void)y; (void)w; (void)h; (void)ha; (void)va; (void)color; (void)material;
    if (pictures < 64)
        pictureX[pictures++] = x;
}
void UI_DrawRect(float x, float y, float w, float h, int ha, int va, float s, const vec_t *c) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)s; (void)c; }
void UI_FillRect(float x, float y, float w, float h, int ha, int va, const vec_t *c) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)c; }
void UI_DrawSides(float x, float y, float w, float h, int ha, int va, float s, const vec_t *c) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)s; (void)c; }
void UI_DrawTopBottom(float x, float y, float w, float h, int ha, int va, float s, const vec_t *c) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)s; (void)c; }
void UI_DrawLoadBar(float x, float y, float w, float h, int ha, int va, const vec_t *c, MaterialHandle m) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; (void)c; (void)m; }
void CalcScreenPlacement(float *x, float *y, float *w, float *h, int ha, int va) { (void)x; (void)y; (void)w; (void)h; (void)ha; (void)va; }
void CalcScreenX(float *x, int align) { (void)x; (void)align; }
void CalcScreenY(float *y, int align) { (void)y; (void)align; }
static int imageTrack;
void *CL_RegisterMaterialNoMip(const char *name, int track) { static int material; (void)name; imageTrack = track; return &material; }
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
void Key_GetBindingBuf(int key, char *buffer, int size) { (void)key; if (size) *buffer = 0; }
void Key_KeynumToStringBuf(int key, char *buffer, int size) { snprintf(buffer, (size_t)size, "KEY%d", key); }
void Key_SetBinding(int key, const char *binding) { (void)key; (void)binding; }
int Key_GetCatcher(void) { return catcher; }
void Key_SetCatcher(int value) { catcher = value; }
const dvar_t *com_sv_running;
qboolean CL_GameCommand(void) { return 0; }
qboolean SV_GameCommand(void) { return 0; }
extern const char *Cmd_Argv(int index);
extern void Cbuf_Execute(void);
static int checkingQueue, drained;
int Dvar_Command(void)
{
    if (checkingQueue) {
        const char *expected[] = {"one", "before", "after", "cmd"};
        assert(drained < 4 && !strcmp(Cmd_Argv(0), expected[drained]));
        ++drained;
    }
    return 1;
}
extern void Cbuf_Init(void);
extern void Cbuf_AddText(const char *text);
extern void CL_AddReliableCommand(const char *cmd);
extern void MSG_Init(msg_t *, byte *, int);
extern int MSG_ReadBitsCompress(byte *, byte *, int);
extern int MSG_ReadBits(msg_t *, int);
extern int MSG_ReadLong(msg_t *);
extern char *MSG_ReadString(msg_t *);
cmd_t cmd_texts[1], *cmd_text = cmd_texts;
int cmd_wait;
clientConnection_t clientConnections[1];
clientConnection_t *clc = clientConnections;
static clientActive_t active;
static clientActive_t *activePtr = &active;
clientStatic_t cls;
void *imp_clc = &clc, *imp_cl = &activePtr;
static dvar_t off;
const dvar_t *cl_packetdup = &off, *cl_showSend = &off, *cl_nodelta = &off;
static int packets;
void CL_Netchan_Transmit(netchan_t *chan, byte *bytes, int size)
{
    static byte decoded[MAX_MSGLEN];
    msg_t body;
    assert(chan == &clc->netchan && size > 9);
    MSG_Init(&body, decoded, sizeof(decoded));
    body.cursize = MSG_ReadBitsCompress(bytes + 9, decoded, size - 9);
    assert(MSG_ReadBits(&body, 3) == 2 && MSG_ReadLong(&body) == 1);
    assert(!strcmp(MSG_ReadString(&body), "prior"));
    assert(MSG_ReadBits(&body, 3) == 2 && MSG_ReadLong(&body) == 2);
    assert(!strcmp(MSG_ReadString(&body), "mr 8 3 ready"));
    assert(MSG_ReadBits(&body, 3) == 3);
    ++packets;
}
void CL_Netchan_TransmitNextFragment(netchan_t *chan) { (void)chan; assert(0); }
int CIN_PlayCinematic(const char *name, int x, int y, int w, int h, int flags) { (void)name; (void)x; (void)y; (void)w; (void)h; (void)flags; return -1; }
e_status CIN_RunCinematic(int handle) { (void)handle; return (e_status)0; }
e_status CIN_StopCinematic(int handle) { (void)handle; return (e_status)0; }
void CIN_DrawCinematic(int handle) { (void)handle; }
void CIN_SetExtents(int handle, int x, int y, int w, int h) { (void)handle; (void)x; (void)y; (void)w; (void)h; }
const char *CL_GetConfigString(int index) { return index == 0x4de + 3 ? "a" : ""; }
int SEH_GetCurrentLanguage(void) { return 0; }
const char *SEH_StringEd_GetString(const char *key) { return key; }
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
static int rows = 3, chosen, lowestRow;
int UI_FeederCount(float feeder) { (void)feeder; return rows; }
MaterialHandle UI_FeederItemImage(const float feeder, int index) { (void)feeder; (void)index; return NULL; }
const char *UI_FeederItemText(float feeder, int index, int column, MaterialHandle *handle) { (void)feeder; (void)column; *handle = NULL; if (index < lowestRow) lowestRow = index; return "row"; }
void UI_FeederSelection(float feeder, int index) { (void)feeder; chosen = index; }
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
    rows = 3;
    chosen = lowestRow = 0;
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

/* ---- Using every menu of a file ----------------------------------------------- */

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

/* ---- Files the loader refuses, with the game's message -------------------------- */

static void testRefused(void)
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
    };
    for (int i = 0; i < (int)(sizeof(broken) / sizeof(broken[0])); i++) {
        reset();
        load(broken[i].text);
        if (!said(broken[i].message)) {
            fprintf(stderr, "%s\n-> %s%s\n", broken[i].text, messages, dropped);
            assert(!"the game's message is missing");
        }
        useAll();
    }

    /* Very long values: a word ends in the reader's own message, a script in the game's. */
    char *text = malloc(70000);
    static const char *const words[] = {
        "menudef { name ", "menudef { name a rect 0 0 9 9 0 0 visible 1 background ", "menudef { name a itemdef { visible 1 text ",
        "menudef { name a itemdef { type 4 visible 1 dvar ",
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
                useAll();
                assert(ui.guard == 0x5a5a5a5a);
            }
    free(text);
}


/* ---- Mistakes a menu file can hold and must survive ------------------------------ */

/* Each check has a file of its own; "case <n>" runs one alone. */
#define MENU(body) "menudef { name a fullscreen 1 rect 0 0 640 480 0 0 " body " }"
#define BUTTON "itemdef { name ok type 1 visible 1 rect 100 300 100 20 0 0 textscale 1 text fine action { setdvar pressed 1 ; } }"

/* The rest of the menu works as if the mistake were not there. */
static void buttonWorks(void)
{
    Dvar_SetFromStringByName("pressed", "0");
    paint();
    assert(findDraw("fine"));
    clickAt(110, 305);
    assert(number("pressed") == 1);
}
static void open(const char *text)
{
    assert(load(text));
    assert(Menus_OpenByName(dc, "a"));
    paint();
}

/* Shows the menu. Returns 0 when it ended in the game's own error. */
static int shows(const char *text)
{
    jmp_buf outer;
    volatile int shown = 0;
    memcpy(outer, drop, sizeof(drop));
    if (!setjmp(drop)) {
        open(text);
        shown = 1;
    }
    memcpy(drop, outer, sizeof(drop));
    return shown;
}

static void noFocus(void)
{
    static const int keys[] = {9, DOWN, UP, 0xbd, 0xb7, 13};
    static const char *const menus[] = {
        MENU("visible 1"),
        MENU("itemdef { name i rect 1 1 9 9 0 0 decoration visible 1 type 1 text x }"),
        MENU("itemdef { name i rect 1 1 9 9 0 0 visible 0 type 1 text x } itemdef { name j rect 1 1 9 9 0 0 decoration visible 1 type 1 text y }"),
    };
    for (int i = 0; i < 3; i++) {
        reset();
        open(menus[i]);
        for (int j = 0; j < 6; j++) {
            press(keys[j]);
            paint();
            assert(Menu_GetFocused(dc)->cursorItem[0] < dc->Menus[0]->itemCount);
        }
        assert(silent());
    }
    /* One that can take it does, and keeps it. */
    reset();
    open(MENU("itemdef { name i rect 1 1 9 9 0 0 decoration visible 1 type 1 text x }" BUTTON));
    for (int i = 0; i < 3; i++) {
        press(9);
        assert(Menu_GetFocused(dc)->cursorItem[0] == 1);
    }
    Dvar_SetFromStringByName("pressed", "0");
    point(110, 305);
    press(13);
    assert(number("pressed") == 1);
}

static void longTextFile(void)
{
    static char big[9001];
    static const int sizes[] = {10, 4095, 4096, 5000, 9000};
    for (int i = 0; i < 5; i++) {
        reset();
        memset(big, 'b', (size_t)sizes[i]);
        big[sizes[i]] = 0;
        put(1, "big.txt", big);
        open(MENU("itemdef { name t type 1 visible 1 rect 1 1 200 90 0 0 textscale 1 textfile \"big.txt\" }" BUTTON));
        assert((int)strlen(named("t")->text) == (sizes[i] < 4095 ? sizes[i] : 4095));
        assert(said("big.txt") == (sizes[i] > 4095) && !openHandles);
        buttonWorks();
    }
    reset();
    open(MENU("itemdef { name t type 1 visible 1 rect 1 1 200 90 0 0 textfile \"none.txt\" }" BUTTON));
    buttonWorks();
}

/* The type comes after a keyword that already made the item's data. */
static void lateList(void)
{
    static const char *const lists[] = {
        MENU("itemdef { name l visible 1 rect 100 100 200 20 0 0 textscale 1 type 4 dvar x type 12 dvarStrList { one 1 two 2 three 3 four 4 five 5 six 6 } }" BUTTON),
        MENU("itemdef { name l visible 1 rect 100 100 200 20 0 0 textscale 1 dvar x type 12 dvarFloatList { one 1 two 2 three 3 four 4 five 5 six 6 } }" BUTTON),
        MENU("itemdef { name l visible 1 rect 100 100 200 20 0 0 textscale 1 type 12 dvar x dvarFloatList { one 1 two 2 three 3 four 4 five 5 six 6 } }" BUTTON),
    };
    for (int i = 0; i < 3; i++) {
        reset();
        Dvar_SetFromStringByName("x", "2");
        open(lists[i]);
        assert(said("Attempting to change type") == (i < 2));
        assert(findDraw("two"));
        clickAt(110, 105);
        paint();
        assert(number("x") == 3 && findDraw("three"));
        press(MOUSE2);
        press(MOUSE2);
        assert(number("x") == 1);
        buttonWorks();
    }
}

static void changedType(void)
{
    static const char *const items[] = {
        "type 4 dvar x maxChars 9 type 12", "type 4 dvar x maxChars 9 type 13", "type 12 dvar x dvarStrList { a 1 b 2 } type 4",
        "type 12 dvar x dvarStrList { a 1 b 2 } type 13", "type 6 dvar x feeder 1 type 10", "type 6 dvar x feeder 1 type 12",
        "type 6 dvar x feeder 1 type 13", "type 6 dvar x feeder 1 type 4", "dvarFloat x 0 0 1 type 6", "type 13 dvar x dvarEnumList choice type 12",
        "type 13 dvar x dvarEnumList choice type 6", "type 13 dvar x dvarEnumList choice type 4", "type 13 dvar x dvarEnumList choice type 10",
        "type 1 dvar x type 12", "type 1 dvar x type 6", "type 1 dvar x type 4", "type 1 dvar x type 10", "type 8 dvar x type 14",
        "type 11 dvar x type 6", "type 14 dvar x type 12", "type 99 dvar x type 12", "type 12 type 6 feeder 1",
    };
    char text[1024];
    for (int i = 0; i < (int)(sizeof(items) / sizeof(items[0])); i++) {
        reset();
        Dvar_SetFromStringByName("x", "1");
        snprintf(text, sizeof(text), MENU("itemdef { name i visible 1 rect 100 100 200 90 0 0 textscale 1 %s }" BUTTON), items[i]);
        open(text);
        buttonWorks();
        useAll();
    }
}

static void nothingToChoose(void)
{
    static const char *const items[] = {
        "type 13 dvar x dvarEnumList nosuchdvar", "type 13 dvar x", "type 13", "type 13 dvarEnumList choice", "type 13 dvarEnumList nosuchdvar",
        "type 13 dvar x dvarEnumList x", "type 12", "type 12 dvar x", "type 12 dvarStrList { a 1 b 2 }", "type 12 dvar x dvarStrList { }",
        "type 14", "type 14 dvar \"\"", "type 10 maxChars 1", "type 11", "type 4", "type 9", "type 16", "type 17", "type 18", "type 6",
    };
    char text[1024];
    for (int i = 0; i < (int)(sizeof(items) / sizeof(items[0])); i++) {
        reset();
        Dvar_SetFromStringByName("x", "1");
        snprintf(text, sizeof(text), MENU("itemdef { name i visible 1 rect 100 100 200 90 0 0 textscale 1 %s }" BUTTON), items[i]);
        if (!shows(text)) {   /* a value to show and no name to look it up by */
            assert(!strncmp(items[i], "type 1", 6) && !strstr(items[i], "dvar x") && strstr(dropped, "null name"));
            continue;
        }
        clickAt(110, 105);
        press(0x7f);
        clickAt(110, 105);
        press(MOUSE1);
        g_waitingForKey = 0;
        g_editingField = 0;
        buttonWorks();
        useAll();
        g_waitingForKey = 0;
    }
    /* A real choice goes round. */
    reset();
    Dvar_SetFromStringByName("few", "1");
    open(MENU("itemdef { name i visible 1 rect 100 100 200 90 0 0 textscale 1 type 13 dvar few dvarEnumList choice }" BUTTON));
    assert(findDraw("middle"));
    clickAt(110, 105);
    paint();
    assert(number("few") == 2 && findDraw("high"));
    clickAt(110, 105);
    assert(number("few") == 0);
}

/* Scripts running inside each other: as deep as menus can be open works, without an end stops. */
static void nesting(void)
{
    static const char *const endless[] = {
        "menudef { name a onOpen { open a ; } }",
        "menudef { name a onOpen { open b ; } } menudef { name b onOpen { open a ; } }",
        "menudef { name a onOpen { close a ; } onClose { open a ; } }",
        "menudef { name a onOpen { setfocus i ; } itemdef { name i rect 1 1 9 9 0 0 visible 1 type 1 text i leaveFocus { setfocus j ; } onFocus { setfocus j ; } } "
        "itemdef { name j rect 1 1 9 9 0 0 visible 1 type 1 text j onFocus { setfocus i ; } leaveFocus { setfocus i ; } } }",
    };
    static char text[8192];
    char *end = text;
    for (int i = 0; i < 4; i++) {
        volatile int ended = 0;
        jmp_buf outer;
        reset();
        assert(load(endless[i]));
        memcpy(outer, drop, sizeof(drop));
        if (!setjmp(drop))
            Menus_OpenByName(dc, "a");
        else
            ended = 1;
        memcpy(drop, outer, sizeof(drop));
        assert(ended && !strcmp(dropped, "\x15Too many menus opened"));
        /* The menu that shows the error runs its own scripts. */
        reset();
        assert(load(MENU("onOpen { setdvar opened 1 ; }" BUTTON)));
        Dvar_SetFromStringByName("opened", "0");
        assert(Menus_OpenByName(dc, "a") && number("opened") == 1);
        buttonWorks();
    }
    /* Any other error in a script leaves it in the middle too. */
    for (int i = 0; i < 40; i++) {
        reset();
        assert(!shows(MENU("onOpen { openforgametype \"%s\" ; }")) && strstr(dropped, "null name"));
        paint();
    }
    for (int i = 1; i <= 16; i++)
        end += sprintf(end, "menudef { name m%d rect 0 0 640 480 0 0 onOpen { open m%d ; } onClose { close m%d ; } "
                            "itemdef { name ok type 1 visible 1 rect 100 300 100 20 0 0 textscale 1 text T%d } }\n", i, i + 1, i + 1, i);
    for (int again = 0; again < 5; again++) {
        reset();
        assert(load(text));
        for (int i = 0; i < 5; i++) {
            assert(Menus_OpenByName(dc, "m1"));
            assert(dc->openMenuCount == 16);
            Menus_CloseAll(dc);
        }
        paint();
    }
}

static void fieldLengths(void)
{
    static const char *const sizes[] = {"0", "3", "2147483647", "-5", "-2147483648"};
    char text[1024];
    for (int kind = 0; kind < 5; kind++)
        for (int i = 0; i < 5; i++) {
            static const int kinds[] = {4, 9, 16, 17, 18};
            reset();
            Dvar_SetFromStringByName("x", "12");
            snprintf(text, sizeof(text), MENU("itemdef { name f visible 1 rect 100 100 200 20 0 0 textscale 1 type %d dvar x maxChars %s maxPaintChars %s }" BUTTON),
                     kinds[kind], sizes[i], sizes[i]);
            open(text);
            clickAt(110, 105);
            typeText("34567");
            paint();
            press(K_CHAR | 8);
            press(LEFT);
            press(DEL);
            press(K_END);
            press(INS);
            typeText("8");
            paint();
            press(27);
            static const char *const typed[] = {"3458", "38", "3458", "2", "2"};
            assert(!strcmp(Dvar_GetString("x"), typed[i]));
            buttonWorks();
        }
}

/* The value becomes shorter, or the field gets the focus again, behind the cursor's back. */
static void shorterValue(void)
{
    static const int keys[] = {K_CHAR | 8, DEL, LEFT, RIGHT, K_END, K_HOME, K_CHAR | 'z', INS};
    for (int insert = 0; insert < 2; insert++)
        for (int i = 0; i < 8; i++)
            for (int j = 0; j < 8; j++) {
                reset();
                Dvar_SetFromStringByName("x", "0123456789");
                open(MENU("itemdef { name f visible 1 rect 100 100 200 20 0 0 textscale 1 type 4 dvar x }"
                          "itemdef { name g visible 1 rect 100 140 200 20 0 0 textscale 1 type 4 dvar y maxChars 2 maxCharsGotoNext }" BUTTON));
                clickAt(110, 105);
                overstrike = !insert;
                press(K_END);
                Dvar_SetFromStringByName("x", i & 1 ? "" : "ab");
                press(keys[i]);
                press(keys[j]);
                paint();
                assert(strlen(Dvar_GetString("x")) <= 4);
                g_editingField = 0;
                buttonWorks();
            }
    reset();
    Dvar_SetFromStringByName("x", "0123456789");
    open(MENU("itemdef { name f visible 1 rect 100 100 200 20 0 0 textscale 1 type 4 dvar x }"));
    clickAt(110, 105);
    press(K_END);
    Dvar_SetFromStringByName("x", "ab");
    press(K_CHAR | 8);
    assert(!strcmp(Dvar_GetString("x"), "a"));

    /* A long value keeps its text. The game sets none over 1,000 characters. */
    static const int lengths[] = {254, 255, 256, 989};
    char full[1000];
    for (int i = 0; i < 4; i++)
        for (int insert = 0; insert < 2; insert++) {
            reset();
            memset(full, 'f', sizeof(full));
            full[lengths[i]] = 0;
            Dvar_SetFromStringByName("x", full);
            open(MENU("itemdef { name f visible 1 rect 100 100 200 20 0 0 textscale 1 type 4 dvar x }" BUTTON));
            clickAt(110, 105);
            overstrike = !insert;
            press(K_END);
            typeText("abc");
            assert(!strncmp(Dvar_GetString("x"), full, (size_t)lengths[i]));
            press(K_HOME);
            typeText("abc");
            paint();
        }

    /* A list's selection reaches every item with its feeder, and "none" is before the first. */
    reset();
    Dvar_SetFromStringByName("x", "ab");
    open(MENU("itemdef { name f visible 1 rect 100 100 200 20 0 0 textscale 1 type 4 dvar x feeder 24 }"));
    clickAt(110, 105);
    Menu_SetFeederSelection(dc, dc->Menus[0], 24, -1, NULL);
    typeText("c");
    assert(!strcmp(Dvar_GetString("x"), "cb"));

    /* The only field sends its cursor on to itself. */
    reset();
    Dvar_SetFromStringByName("x", "");
    open(MENU("itemdef { name f visible 1 rect 100 100 200 20 0 0 textscale 1 type 4 dvar x maxChars 2 maxCharsGotoNext }"));
    clickAt(110, 105);
    typeText("abcdef");
    paint();
}

static void emptyRows(void)
{
    static const char *const sizes[] = {"0", "-0", "-1", "1e-30", "0.0001", "10", "1e30"};
    char text[1024];
    for (int i = 0; i < 7; i++)
        for (int wide = 0; wide < 2; wide++)
            for (int count = 0; count < 4; count += 3) {
                static const int keys[] = {UP, DOWN, LEFT, RIGHT, K_HOME, K_END, 0xa3, 0xa4, 0xcd, 0xce, MOUSE1};
                reset();
                rows = count;
                snprintf(text, sizeof(text), MENU("itemdef { name l visible 1 rect 100 100 90 90 0 0 textscale 1 type 6 feeder 1 elementwidth %s elementheight %s %s }" BUTTON),
                         sizes[i], sizes[i], wide ? "horizontalscroll" : "");
                open(text);
                for (int j = 0; j < 11; j++) {
                    point(105 + 7 * j, 105 + 7 * j);
                    press(keys[j]);
                    paint();
                }
                /* Nothing to scroll to: 9 rows fit with a size, and all of them without one. */
                if (i != 2 && i != 6)
                    assert(((listBoxDef_t *)named("l")->typeData.listBox)->startPos[0] == 0);
                buttonWorks();
            }
}

static void unknownType(void)
{
    static const char *const types[] = {"-28", "-1", "-2147483648", "5", "7", "15", "19", "36", "64", "999", "2147483647"};
    char text[1024];
    for (int i = 0; i < 11; i++) {
        reset();
        Dvar_SetFromStringByName("x", "1");
        Dvar_SetFromStringByName("before", "0");
        snprintf(text, sizeof(text), MENU("onOpen { setfocus u ; } itemdef { name u visible 1 rect 100 100 200 20 0 0 textscale 1 type %s dvar x text odd action { setdvar before 1 ; } }" BUTTON), types[i]);
        open(text);
        assert(!g_editingField);
        assert(!said("couldn't parse") && dc->Menus[0]->itemCount == 2);
        clickAt(110, 105);
        typeText("5");
        press(LEFT);
        paint();
        assert(!strcmp(Dvar_GetString("x"), "1") && !g_editingField);
        buttonWorks();
        useAll();
    }
}

/* A stationary pointer sends no further events. Moving within the
 * button must produce the same pulse at the same clock times. */
static void hoverTiming(void)
{
    const int rates[] = {30, 50, 60, 120, 144, 240};
    for (size_t r = 0; r < sizeof(rates) / sizeof(*rates); ++r) {
        for (int moving = 0; moving <= 1; ++moving) {
            reset();
            open(MENU("focuscolor 1 1 1 1 " BUTTON));
            itemDef_t *item = Menu_GetFocused(dc)->items[0];
            for (int frame = 0; frame < 10 * rates[r]; ++frame) {
                drawCount = 0;
                dc->realTime = frame * 1000 / rates[r];
                if (!frame || moving)
                    point(110 + frame % 20, 305);
                Menu_PaintAll(dc);
                const draw_t *label = findDraw("fine");
                assert((item->window.dynamicFlags[0] & 6) == 6);
                float expected = 0.9f - 0.1f * sinf((float)(dc->realTime / 75));
                assert(label && fabsf(label->red - expected) < 0.00001f);
            }
        }
    }
    puts("PASS stationary and moving hover at simulated 30, 50, 60, 120, 144 and 240 Hz");
}

static void menuResponse(void)
{
    reset();
    Dvar_RegisterInt("sv_serverId", 8, 0, 100, 0);
    hacks.ui_scriptMenuAllowResponse = 1;
    hacks.ui_scriptMenuIndex = 3;
    clc->state = CA_ACTIVE;
    Cbuf_Init();
    Cbuf_AddText("one\n");
    cmd_wait = 2;
    CL_AddReliableCommand("prior");
    assert(load(MENU("onOpen { exec before ; scriptMenuResponse ready ; exec after ; } "
                     "onClose { scriptMenuResponse closed ; }")));
    Menus_OpenByName(dc, "a");
    assert(packets == 1 && cmd_wait == 2);
    assert(cmd_text->cmdsize == strlen("one\nbefore\nafter\n"));
    assert(!memcmp(cmd_text->data, "one\nbefore\nafter\n", cmd_text->cmdsize));
    paint();
    Menus_CloseAll(dc);
    assert(packets == 1 && cmd_text->cmdsize == strlen("one\nbefore\nafter\ncmd mr 8 3 closed\n"));
    assert(!memcmp(cmd_text->data, "one\nbefore\nafter\ncmd mr 8 3 closed\n", cmd_text->cmdsize));
    checkingQueue = 1;
    Cbuf_Execute();
    Cbuf_Execute();
    assert(drained == 0);
    Cbuf_Execute();
    assert(drained == 4 && cmd_text->cmdsize == 0);
    checkingQueue = 0;
    clc->demoplaying = 1;
    Menus_OpenByName(dc, "a");
    assert(packets == 1 && clc->reliableSequence == 2);
    clc->demoplaying = 0;
    Menus_CloseAll(dc);
    hacks.ui_scriptMenuIndex = 4;
    Menus_OpenByName(dc, "a");
    assert(packets == 1 && clc->reliableSequence == 2);
    hacks.ui_scriptMenuAllowResponse = 0;
    clc->state = CA_DISCONNECTED;
    cmd_wait = 0;
    Cbuf_Init();
    puts("PASS server menu reply transmitted before paint, reliable and queued order intact");
}

/* Scripts of the menu itself: they stand for no item. */
static void menuScripts(void)
{
#define SCRIPT "setitemcolor ok forecolor 1 1 1 1 ; setbackground x ; setcolor forecolor 1 1 1 1 ; setcolor backcolor 1 1 1 1 ; " \
               "setfocus ok ; fadein ok ; show ok ; scriptMenuResponse x ; setdvar ran 1 ; "
#define RAN(what) do { Dvar_SetFromStringByName("ran", "0"); what; assert(number("ran") == 1); } while (0)
    reset();
    assert(load(MENU("onOpen { " SCRIPT "} onClose { " SCRIPT "} onESC { " SCRIPT "} execKey \"k\" { " SCRIPT "} execKeyInt 166 { " SCRIPT "} "
                     "itemdef { name i decoration visible 1 rect 1 1 9 9 0 0 type 1 text i execKey \"l\" { " SCRIPT "} } " BUTTON)
                "menudef { name p rect 200 200 50 50 0 0 visible 1 outOfBoundsClick onClose { " SCRIPT "} }"));
    imageTrack = -1;
    RAN(Menus_OpenByName(dc, "a"));
    assert(imageTrack == 3);   /* pictures it names count as the menu's own */
    paint();
    RAN(press('k'));
    RAN(press('l'));
    RAN(press(166));
    RAN(press(27));
    Menus_OpenByName(dc, "p");
    paint();
    RAN(clickAt(10, 10));
    Menus_CloseAll(dc);
    Menus_OpenByName(dc, "a");
    buttonWorks();
    RAN(Menus_CloseByName(dc, "a"));

    /* This one needs the name of an item's dvar. */
    reset();
    assert(!shows(MENU("onOpen { openforgametype \"%s\" ; }")) && strstr(dropped, "null name"));
}

/* A slider on dvars that hold no float. */
static void wholeNumbers(void)
{
    static const char *const names[] = {"few", "flag", "choice", "x", "none", "pair"};
    char text[1024];
    for (int i = 0; i < 6; i++) {
        reset();
        Dvar_SetFromStringByName("few", "2");
        snprintf(text, sizeof(text), MENU("itemdef { name s visible 1 rect 100 100 100 20 0 0 type 10 dvarFloat %s 0 0 2 }"
                                          "itemdef { name v visible 1 rect 100 140 100 20 0 0 textscale 1 type 17 dvarFloat %s 0 0 2 }" BUTTON), names[i], names[i]);
        open(text);
        if (!i)
            assert(fabsf(pictureX[1] + 5.0f - (106.0f + 84.0f)) < 0.01f);
        clickAt(106, 105);
        if (i < 2)
            assert(number(names[i]) == 0);
        press(RIGHT);
        press(LEFT);
        clickAt(110, 145);
        typeText("1");
        press(27);
        paint();
        buttonWorks();
    }
}

/* Definitions that never come to an end, and very many. */
static void definitions(void)
{
    static const char *const endless[] = {
        "#define F(x) x(x)\n" MENU("visible F(F)"),
        "#define F(x) 1 x(x)\n" MENU("onOpen { F(F) }"),
        "#define AB A ## B\n" MENU("visible AB"),
        "#define AB A ## B\n#if AB\n#endif\n" MENU("visible 1"),
        "#define F(x) x(x) x(x)\n" MENU("visible 1 onOpen { F(F) }"),
        "#define A0 x x x x x x x x x x\n#define A1 A0 A0 A0 A0 A0 A0 A0 A0 A0 A0\n#define A2 A1 A1 A1 A1 A1 A1 A1 A1 A1 A1\n"
        "#define A3 A2 A2 A2 A2 A2 A2 A2 A2 A2 A2\n#define A4 A3 A3 A3 A3 A3 A3 A3 A3 A3 A3\n#define A5 A4 A4 A4 A4 A4 A4 A4 A4 A4 A4\n"
        "#define A6 A5 A5 A5 A5 A5 A5 A5 A5 A5 A5\n#define A7 A6 A6 A6 A6 A6 A6 A6 A6 A6 A6\n" MENU("onOpen { A7 }"),
    };
    for (int i = 0; i < 6; i++) {
        reset();
        load(endless[i]);
        assert(said("too much text from defines"));
        /* The next file starts afresh. */
        reset();
        assert(load("#define ONE 1\n#define SIZE 640 480\n#define OK(t) t\n"
                    "menudef { name a fullscreen ONE rect 0 0 SIZE 0 0 visible OK(ONE) " BUTTON " }"));
        assert(silent() && Menus_OpenByName(dc, "a"));
        buttonWorks();
    }

    /* As many as a large menu uses, ten times over. */
    char *text = malloc(1 << 20), *end = text + sprintf(text, "#define T setdvar pressed 0 ;\n");
    for (int i = 0; i < 100; i++) {
        end += sprintf(end, "menudef { name m%d rect 0 0 9 9 0 0 onOpen { ", i);
        for (int j = 0; j < 40; j++)
            end += sprintf(end, "T ");
        end += sprintf(end, "} }\n");
    }
    reset();
    assert(load(text) && silent() && dc->menuCount == 100);
    free(text);
}

/* Strings that follow each other are one, written out or by definitions, and however many.
   There is room for 1,020 characters in the file and 1,021 through definitions. */
static void stringsInARow(void)
{
    static const int counts[] = {1, 2, 5, 1000, 1020, 1021, 1022, 1023, 5000, 100000};
    char *text = malloc(1 << 20), *end;
    for (int i = 0; i < 10; i++)
        for (int kind = 0; kind < 4; kind++) {
            const char *part = kind == 0 ? "\"a\" " : kind == 1 ? "\"\" " : "S ";
            const int empty = kind & 1, most = kind ? 1021 : 1020;
            end = text + sprintf(text, "#define S \"%s\"\nmenudef { name a fullscreen 1 rect 0 0 640 480 0 0 " BUTTON
                                 " itemdef { name t visible 1 type 1 rect 1 1 9 9 0 0 textscale 1 text ", empty ? "" : "a");
            for (int j = 0; j < counts[i]; j++)
                end += sprintf(end, "%s", part);
            strcpy(end, "} }");
            reset();
            load(text);
            if (empty || counts[i] <= most) {
                assert(silent() && Menus_OpenByName(dc, "a"));
                assert((int)strlen(named("t")->text) == (empty ? 0 : counts[i]));
                buttonWorks();
            } else {
                assert(said("string longer than MAX_TOKEN"));
            }
        }
    free(text);
    reset();
    assert(load("#define S \"a\"\n#define N(x) \"n\" x\nmenudef { name \"x\" \"y\" S N(S) \"z\" rect 0 0 9 9 0 0 }"));
    assert(!strcmp(dc->Menus[0]->window.name, "xyanaz"));
}

/* An error leaves the file open: only 64 can be. */
static void tooManyMenus(void)
{
    char *text = malloc(200 * 60), *end = text;
    for (int i = 0; i < 129; i++)
        end += sprintf(end, "menudef { name m%d rect 0 0 9 9 0 0 }\n", i);
    reset();
    for (int again = 0; again < 70; again++) {
        assert(!load(text));
        assert(strstr(dropped, "\x15The main folder has more menus than the game can load (128)."));
    }
    /* The menus of several files count together, and a mod is named. */
    reset();
    Dvar_SetFromStringByName("fs_game", "many");
    *strstr(text, "menudef { name m100 ") = 0;
    assert(load(text) && dc->menuCount == 100);
    assert(!load(text));
    assert(strstr(dropped, "\x15The mod many has more menus than the game can load (128)."));
    Dvar_SetFromStringByName("fs_game", "");
    free(text);
    assert(!sourceFiles[1]);
    reset();
    open(MENU(BUTTON));
    buttonWorks();
}

static const struct { const char *what; void (*check)(void); const char *text; } cases[] = {
    {"nothing can take the focus", noFocus},
    {"a text file longer than its room", longTextFile},
    {"a list whose type comes late", lateList},
    {"an item that changes its type", changedType},
    {"nothing to choose from", nothingToChoose},
    {"scripts inside scripts", nesting},
    {"lengths of a field", fieldLengths},
    {"a value that becomes shorter", shorterValue},
    {"rows without a size", emptyRows},
    {"a type that is none", unknownType},
    {"scripts of the menu itself", menuScripts},
    {"a slider for whole numbers", wholeNumbers},
    {"definitions without an end", definitions},
    {"strings in a row", stringsInARow},
    {"too many menus, again and again", tooManyMenus},
    {"a list for an edit field", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x type 12 dvarStrList { a 1 b 2 c 3 d 4 e 5 } } }"},
    {"numbers for an edit field", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x type 12 dvarFloatList { a 1 b 2 c 3 d 4 e 5 } } }"},
    {"a list of 40", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 12 dvar x dvarStrList { a a a a a a a a a a a a a a a a a a a a "
                     "a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a a } } }"},
    {"fields of no length", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x maxChars -5 maxPaintChars -7 } }"},
    {"a field of the greatest length", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 dvar x maxChars 2147483647 maxPaintChars 2147483647 } }"},
    {"a picture named by no dvar", NULL, "menudef { name a itemdef { visible 1 style 6 rect 0 0 9 9 0 0 } }"},
    {"a slider without a dvar", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 10 maxChars 1 } }"},
    {"a yes or no without a dvar", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 11 } }"},
    {"a field without a dvar", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 4 } }"},
    {"a key without a dvar", NULL, "menudef { name a itemdef { rect 1 1 200 90 0 0 visible 1 type 14 } }"},
    {"a list box of nothing", NULL, "menudef { name a itemdef { visible 1 type 6 rect 0 0 0 0 0 0 } }"},
    {"a list box of empty rows", NULL, "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 0 elementwidth 0 } }"},
    {"a wide list box of empty rows", NULL, "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 0 elementwidth 0 horizontalscroll } }"},
    {"a list box of columns", NULL, "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 9 columns 99 1 1 -1 } }"},
    {"fewer than no columns", NULL, "menudef { name a itemdef { visible 1 type 6 feeder 1 rect 0 0 90 90 0 0 elementheight 9 columns -9 } }"},
};

/* Random files made of the words a menu file knows. */
static unsigned int seed;
static int pick(int count) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 8) % (unsigned int)count); }
static const char *anyValue(void)
{
    static const char *const list[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "16", "17", "18", "19",
        "-1", "-7", "31", "32", "255", "256", "-2147483648", "2147483647", "99999999999", "0.5", "-0.5", "1e30", "200", "\"\"", "x", "few",
        "time/1000", "choice", "\"^1a^^11\"", "\"@TEXT\"", "loop", "\"loop\", \"music\"", "a", "b",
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
    static const char *const menuWords[] = {"onOpen", "onClose", "onESC", "soundLoop", "style", "border", "borderSize", "fullscreen",
        "popup", "outOfBoundsClick", "execKey", "execKeyInt", "fadeClamp", "fadeCycle", "fadeAmount", "fadeInAmount", "blurWorld", "background", "ownerdraw",
        "ownerdrawFlag", "legacySplitScreenScale", "focuscolor", "disablecolor", "cinematic"};
    static const char *const directives[] = {"#define D 1", "#define D(x) x x", "#define D(x) x(x)", "#define E D ## x", "#define E E1 ## x", "#define E1x E",
        "#define S \"s\"", "#define S S S", "#undef D", "#undef E", "#if D", "#ifdef D", "#ifndef E", "#if defined(E) && 1 / 0", "#if (1 ? 2 : 3) << 40", "#elif 1", "#else",
        "#endif", "#endif", "#endif", "#include \"x\"", "#include \"test.menu\"", "#include <none>", "#include", "$evalint(1 + D)", "$evalfloat(3 / 0.0)", "#line 9",
        "#error e", "#pragma p", "#define", "#", "$", "# #", "\"open", "'c'", "/* open", "\\", "0x", "1e99999", "#eval 1 % 0", "#evalfloat -1.5 * 2"};
    static const char *const names[] = {" D", " D(1)", " D(D)", " D(D(D))", " E", " S", " S S \"t\" S", " D(", " E1x"};
    static char text[60000];
    for (int run = 0; run < count; run++) {
        char *end = text;
        seed = from + (unsigned int)run * 7919u;
        const int prepared = !pick(3);
#define DIRECTIVE() if (prepared && !pick(3)) end += sprintf(end, "\n%s\n", directives[pick((int)(sizeof(directives) / sizeof(directives[0])))])
        for (int menus = 1 + pick(3); menus > 0; menus--) {
            for (int lines = pick(6); lines > 0; lines--)
                DIRECTIVE();
            end += sprintf(end, "menudef { name %c rect 0 0 640 480 0 0 visible 1\n", "ab"[pick(2)]);
            for (int words = pick(4); words > 0; words--)
                end += sprintf(end, "%s %s\n", menuWords[pick((int)(sizeof(menuWords) / sizeof(menuWords[0])))], anyValue());
            for (int items = pick(6); items > 0; items--) {
                end += sprintf(end, "itemdef { name %c rect %d %d %d %d 0 0 visible 1\n", "ab"[pick(2)], pick(600), pick(400), pick(200), pick(90));
                for (int words = pick(12); words > 0; words--) {
                    end += sprintf(end, "%s", itemWords[pick((int)(sizeof(itemWords) / sizeof(itemWords[0])))]);
                    for (int values = pick(12) ? 1 : pick(5); values > 0; values--)
                        end += sprintf(end, " %s", prepared && !pick(5) ? names[pick(9)] : anyValue());
                    DIRECTIVE();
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
    static const char *names[] = {"low", "middle", "high", NULL};
    const int count = (int)(sizeof(cases) / sizeof(cases[0]));
    for (int i = 0; i < 128; i++)
        kinds.kinds[i] = isalnum(i) ? 0x500 : 0;
    Com_InitThreadData(0);
    Dvar_Init();
    Cbuf_Init();
    if (setjmp(drop)) {
        fprintf(stderr, "unexpected error: %s\n", dropped);
        return 1;
    }
    Dvar_RegisterInt("developer", 0, 0, 2, 0);
    Dvar_RegisterInt("few", 3, 0, 5, 0);
    Dvar_RegisterInt("time", 12000, 0, 30000, 0);
    Dvar_RegisterBool("flag", 0, 0);
    Dvar_RegisterEnum("choice", names, 1, 0);
    Dvar_RegisterVec2("pair", 5, 150, 0, 640, 0);
    if (argc == 2 && !strcmp(argv[1], "response")) {
        hoverTiming();
        menuResponse();
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "random")) {
        testRandom((unsigned int)atoi(argv[2]), atoi(argv[3]));
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "count")) {
        printf("%d\n", count);
        return 0;
    }
    int only = argc > 2 && !strcmp(argv[1], "case") ? atoi(argv[2]) : -1;
    for (int i = 0; i < count; i++) {
        if (only >= 0 && i != only)
            continue;
        if (only >= 0)
            fprintf(stderr, "case %d: %s\n", i, cases[i].what);
        if (cases[i].check) {
            cases[i].check();
            continue;
        }
        reset();
        Dvar_SetFromStringByName("x", "abc");
        load(cases[i].text);
        useAll();
        assert(ui.guard == 0x5a5a5a5a);
    }
    if (only >= 0)
        return 0;
    hoverTiming();
    menuResponse();
    testRefused();
    testRandom(1160, 3000);
    reset();
    printf("PASS menu files with mistakes: %d cases, refused files, 3000 random files\n", count);
    return 0;
}
