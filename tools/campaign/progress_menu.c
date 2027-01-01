/* Reuse the repository's headless UI services and real menu loader. The
   only filesystem is a bounded set of archive members supplied in memory.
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

#include "controller/menu_source.h"

int SpParseMenu(const SpMenuSource *source, SpMenuItem visit, void *ctx)
{
    static int initialized;
    if (!source->count || source->count > 8) return 0;
    if (setjmp(drop)) return 0;
    if (!initialized) {
        for (int i = 0; i < 128; ++i)
            kinds.kinds[i] = isalnum(i) ? 0x500 : 0;
        Com_InitThreadData(0);
        Dvar_Init();
        Dvar_RegisterInt("developer", 0, 0, 2, 0);
        initialized = 1;
    }
    reset();
    for (unsigned i = 0; i < source->count; ++i)
        put(i, source->names[i], source->text[i]);
    UI_AddMenuList(dc, UI_LoadMenu(source->names[0], 3));
    if (ui.guard != 0x5a5a5a5a || !dc->menuCount || openHandles) {
        fprintf(stderr, "Menu could not be loaded. %.300s\n", messages);
        return 0;
    }
    for (int i = 0; i < dc->menuCount; ++i) {
        const menuDef_t *menu = dc->Menus[i];
        if (!menu->window.name || !Clean(menu->window.name))
            continue;
        if (!visit(ctx, menu->window.name, NULL, NULL, NULL, menu->itemCount)) return 0;
        for (int j = 0; j < menu->itemCount; ++j) {
            const itemDef_t *item = menu->items[j];
            if (!item->action || !Clean(item->window.name) || !Clean(item->text) || !Clean(item->action))
                continue;
            if (!visit(ctx, menu->window.name, item->window.name ? item->window.name : "",
                       item->text ? item->text : "", item->action, j)) return 0;
        }
    }
    reset();
    return 1;
}

#ifndef SP_MENU_EMBEDDED
static int Print(void *ctx, const char *menu, const char *button, const char *label,
                 const char *action, int index)
{
    (void)ctx;
    if (!button) return printf("menu\t%s\t%d\n", menu, index) > 0;
    return printf("item\t%s\t%s\t%s\n", button, label, action) > 0;
}

int main(void)
{
    SpMenuSource source = {0};
    char line[256];
    while (fgets(line, sizeof(line), stdin) && strcmp(line, "end\n")) {
        unsigned length, i = source.count;
        if (i >= 8 || sscanf(line, "%127[a-zA-Z0-9_./-] %u", source.names[i], &length) != 2 ||
            length > (1u << 20))
            return 2;
        char *data = source.text[i] = calloc(1, length + 1);
        if (!data || fread(data, 1, length, stdin) != length || memchr(data, 0, length))
            return 2;
        ++source.count;
    }
    int ok = SpParseMenu(&source, Print, NULL);
    for (unsigned i = 0; i < source.count; ++i) free(source.text[i]);
    return ok ? 0 : 2;
}
#endif

#ifndef __APPLE__
/* The headless UI fixture supplies the rest of the rune table. */
int ___tolower(int c) { return tolower((unsigned char)c); }
int ___toupper(int c) { return toupper((unsigned char)c); }
#endif

#ifdef __EMSCRIPTEN__
/* The offline parser has no demo camera or console restrictions. */
int CL_AllowDemoCameraSetting(const dvar_t *dvar) { (void)dvar; return 1; }
#endif
