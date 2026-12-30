/* Reuse the repository's headless UI services and real menu loader. The
   only filesystem is a bounded set of archive members supplied on stdin.
   Never dispatch an archive action as a console command. */
#undef NDEBUG
#define main CampaignMenuFixtures
#include "tests/lp64/ui/menufiles.c"
/* The menu fixtures take these from the packet tables, which this program leaves out. */
const char str_0021eb5c[] = "type", str_002ace30[] = "text";
#undef main

static int Clean(const char *text)
{
    return !text || (!strpbrk(text, "\r\n\t") && strlen(text) < 2048);
}

int main(void)
{
    for (int i = 0; i < 128; ++i)
        kinds.kinds[i] = isalnum(i) ? 0x500 : 0;
    Com_InitThreadData(0);
    Dvar_Init();
    if (setjmp(drop))
        return 2;
    Dvar_RegisterInt("developer", 0, 0, 2, 0);
    reset();
    char names[8][128];
    char line[256];
    unsigned count = 0;
    while (fgets(line, sizeof(line), stdin) && strcmp(line, "end\n")) {
        unsigned length;
        if (count >= 8 || sscanf(line, "%127[a-zA-Z0-9_./-] %u", names[count], &length) != 2 ||
            length > (1u << 20))
            return 2;
        char *data = block(length + 1);
        if (!data || fread(data, 1, length, stdin) != length || memchr(data, 0, length))
            return 2;
        put(count, names[count], data);
        ++count;
    }
    if (!count)
        return 2;
    UI_AddMenuList(dc, UI_LoadMenu(names[0], 3));
    if (ui.guard != 0x5a5a5a5a || !dc->menuCount || openHandles) {
        fprintf(stderr, "Menu could not be loaded. %.300s\n", messages);
        return 2;
    }
    for (int i = 0; i < dc->menuCount; ++i) {
        const menuDef_t *menu = dc->Menus[i];
        if (!menu->window.name || !Clean(menu->window.name))
            continue;
        printf("menu\t%s\t%d\n", menu->window.name, menu->itemCount);
        for (int j = 0; j < menu->itemCount; ++j) {
            const itemDef_t *item = menu->items[j];
            if (!item->action || !Clean(item->window.name) || !Clean(item->text) || !Clean(item->action))
                continue;
            printf("item\t%s\t%s\t%s\n", item->window.name ? item->window.name : "",
                   item->text ? item->text : "", item->action);
        }
    }
    reset();
    return 0;
}

#ifndef __APPLE__
/* The headless UI fixture supplies the rest of the rune table. */
int ___tolower(int c) { return tolower((unsigned char)c); }
int ___toupper(int c) { return toupper((unsigned char)c); }
#endif

#ifdef __EMSCRIPTEN__
/* The offline parser has no demo camera or console restrictions. */
int CL_AllowDemoCameraSetting(const dvar_t *dvar) { (void)dvar; return 1; }
#endif
