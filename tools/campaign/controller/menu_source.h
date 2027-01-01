/* No menu command is ever dispatched. The callback sees only parsed items. */
#ifndef CAMPAIGN_MENU_SOURCE_H
#define CAMPAIGN_MENU_SOURCE_H

typedef struct {
    char names[8][128];
    char *text[8];
    unsigned count;
} SpMenuSource;
typedef int (*SpMenuItem)(void *context, const char *menu, const char *button,
                          const char *label, const char *action, int index);
int SpParseMenu(const SpMenuSource *, SpMenuItem, void *);
#endif
