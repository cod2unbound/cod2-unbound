#ifndef UI_COD2X_MENU_H
#define UI_COD2X_MENU_H

#include "common_types.h"

#if defined(COD2_CODX_147) && COD2_CODX_147

/* The menu engine of CoD2x 1.4.7. ui_shared_obj.c and ui_shared_mp.c call these
   where the game's own behaviour ends; nothing here runs with the switch off. */

enum { BOARD_MODE, BOARD_MAP, BOARD_HOST, BOARD_ADDRESS, BOARD_OBJECTIVE, BOARD_PLAYERS };
const char *CG_Cod2xBoardText(int field, int count);
int UI_Cod2xDrawBoard(float fade, int end, int local, int offset);
void UI_Cod2xEchoText(const char *input, char *out, int size);
void UI_Cod2xRecordingsInit(void);
void UI_Cod2xRecordingsFrame(displayContextDef_t *dc);
int UI_Cod2xRecordingCount(void);
const char *UI_Cod2xRecordingCell(int row, int column);
void UI_Cod2xRecordingSelect(int row);
void UI_Cod2xRecordingCommand(displayContextDef_t *dc, const char *action, const char *arg);
void UI_Cod2xProfileInit(void);
int UI_Cod2xProfileCount(displayContextDef_t *dc);
void UI_Cod2xProfileSelect(int row);
const char *UI_Cod2xProfileCell(int row, int column);
void UI_Cod2xProfileCommand(displayContextDef_t *, const char *, const char *);
void UI_Cod2xBindInit(void);
int UI_Cod2xBindCount(void);
void UI_Cod2xBindSelect(int row);
const char *UI_Cod2xBindCell(int row, int column);
void UI_Cod2xBindCommand(displayContextDef_t *, const char *, const char *);
void UI_Cod2xForgetMenu(menuDef_t *menu);
void UI_Cod2xCancelColor(void);
qboolean UI_Cod2xControlKey(displayContextDef_t *dc, menuDef_t *menu, int key, qboolean down);
qboolean UI_Cod2xControlPaint(displayContextDef_t *dc, itemDef_t *item, FontHandle font, const float *color);
void UI_Cod2xBackgroundInit(void);
int UI_Cod2xBackgroundFrame(int inGame);
void UI_Cod2xCursorInit(void);
int UI_Cod2xDesktopCursor(int fullscreen);
void UI_Cod2xCursorStep(int *x, int *y, int dx, int dy);
void UI_Cod2xCursorReset(void);
int UI_Cod2xTakeExit(int *x, int *y);
void UI_Cod2xSetOutside(int outside);
int UI_Cod2xOutside(void);
const dvar_t *UI_Cod2xFontLimit(const char *name, float value);

/* ---- The dvar of a slider or a value field --------------------------------
   Its name may be "name[index]", "name/divisor", "offset-name" or a mix of them,
   or name a whole-number dvar. */

/* The number the item shows. Returns 0, leaving *value alone, for a plain name the
   game reads itself. */
qboolean UI_Cod2xGetItemNumber(const char *name, float *value);
/* Puts the number the item was set to into the dvar. Returns 0 for a plain name. */
qboolean UI_Cod2xSetItemNumber(const char *name, float value);
/* The smallest change of the item that changes its dvar; 0 when any change does. */
float UI_Cod2xItemNumberStep(const char *name);
/* The dvar behind a name and which of its numbers it means, -1 for the whole dvar.
   NULL when the dvar does not exist or has no such number. */
const dvar_t *UI_Cod2xItemDvar(const char *name, int *index);

/* ---- soundloopdvar ------------------------------------------------------- */

qboolean MenuParse_soundLoopDvar(const char (*item)[4], int handle);
/* The sound a menu repeats while it is shown. */
void UI_Cod2xPlayMenuLoop(const menuDef_t *menu);

/* ---- Edit fields --------------------------------------------------------- */

/* The bytes of the character at pos (0 at the end) and before pos (0 at the start).
   One byte each: whole characters of more bytes change these two only. */
int UI_Cod2xCharAt(const char *text, int pos);
int UI_Cod2xCharBefore(const char *text, int pos);

/* Text with its colour codes shown as the characters they are. cursorPos is a place
   in the text, or -1 for no cursor. */
float UI_Cod2xLiteralWidth(const char *text, int length, FontHandle font, float scale);
void UI_Cod2xDrawLiteral(const char *text, int length, FontHandle font, float x, float y, int horzAlign,
                         int vertAlign, float scale, const vec_t *color, int style, int cursorPos, int cursor);

/* Editing starts from the keyboard or a script: the cursor goes behind the text. */
void UI_Cod2xBeginEdit(itemDef_t *item);
/* Editing starts with a click: the cursor goes to the clicked place. */
void UI_Cod2xClickEdit(displayContextDef_t *dc, itemDef_t *item);
/* A key or a typed character for the field. Returns 0 when editing ends. */
qboolean UI_Cod2xEditKey(displayContextDef_t *dc, itemDef_t *item, int key);

#endif

#endif
