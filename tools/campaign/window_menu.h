#ifndef CAMPAIGN_WINDOW_MENU_H
#define CAMPAIGN_WINDOW_MENU_H
#include "save.h"
/* The controller owns navigation between processes. Resume stays in
   this process and never replays or advances a frame. */
enum { SP_MENU_RESUME = -1, SP_MENU_QUIT = 0, SP_MENU_ERROR = 1,
       SP_MENU_RETRY = 20, SP_MENU_RETURN = 22, SP_MENU_RESTART = 23, SP_MENU_SELECT = 24, SP_MENU_CHECKED = 25,
       SP_MENU_LOAD_ERROR = 26 };
int SpFrameLimit(void);
int SpWindowHidden(void);
/* Return true after waiting so the caller rechecks both clocks. */
int SpWaitForDisplay(double remainingMs);
int SpWindowRead(void);
int SpWindowMenu(const SpSave *checkpoint, int check);
int SpMissionMenu(unsigned skill, const SpSave *checkpoint, int failed, const char *reason, int check);
int SpWindowNext(const char *target, unsigned skill);
static inline int SpMenuTop(int count) { return 55 + (480-66-30*count)/2; }
int SpMenuRight(const char *preview);
void SpMenuDraw(const char *title, const char *const *labels, const char *const *values, const int *enabled, int count, int cursor,
                const char *top, const char *bottom, const char *preview);
#endif
