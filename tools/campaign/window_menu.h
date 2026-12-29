#ifndef CAMPAIGN_WINDOW_MENU_H
#define CAMPAIGN_WINDOW_MENU_H
/* The controller owns navigation between processes. Resume stays in
   this process and never replays or advances a frame. */
enum { SP_MENU_RESUME = -1, SP_MENU_QUIT = 0, SP_MENU_ERROR = 1,
       SP_MENU_RETURN = 22, SP_MENU_RESTART = 23, SP_MENU_SELECT = 24 };
int SpWindowRead(void);
int SpWindowMenu(int paused, int check);
int SpWindowNext(const char *target, unsigned skill);
void SpMenuDraw(const char *title, const char **labels, const int *enabled, int count, int cursor);
#endif
