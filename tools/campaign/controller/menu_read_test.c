#include "menu_read.h"
#include "records.h"
#include <stdio.h>
#include <string.h>

static int Item(void *ctx, const char *menu, const char *button, const char *label,
                const char *action, int index)
{
    (void)ctx;
    (void)index;
    if (!button) return 1;
    char name[128];
    if (strlen(menu) >= sizeof(name)) return 0;
    strcpy(name, menu);
    SpLower(name);
    return printf("%s\t%s\t%s\t%s\n", name, button, label, action) > 0;
}

int main(int argc, char **argv)
{
    SpStock stock = {0};
    int ok = argc >= 3 && SpOpenStock(&stock, argv[1]);
    for (int i = 2; ok && i < argc; ++i) ok = SpReadMenu(&stock, argv[i], Item, NULL);
    SpCloseStock(&stock);
    return ok ? 0 : 2;
}
