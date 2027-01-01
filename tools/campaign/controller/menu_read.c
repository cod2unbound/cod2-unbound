/* Resolve the menu's quoted includes from the stock archive index only. */
#include "menu_read.h"
#include "records.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int Include(SpMenuSource *files, const SpStock *stock, const char *path)
{
    for (unsigned i = 0; i < files->count; ++i)
        if (!strcmp(files->names[i], path)) return 1;
    const SpMember *m = SpFindMember(stock, path);
    if (!m || strncmp(path, "ui/", 3)) return 1;
    const char *dot = strrchr(path, '.');
    if (!dot || (strcmp(dot, ".h") && strcmp(dot, ".menu"))) return 1;
    if (files->count >= 8 || !SpTokenValid(path, 127, "/.-")) return 0;
    unsigned slot = files->count++;
    strcpy(files->names[slot], path);
    char *text = files->text[slot] = (char *)SpReadMember(m, SP_MIB);
    if (!text || memchr(text, 0, m->size)) return 0;
    for (char *p = text; p && *p; p = strchr(p, '\n')) {
        while (isspace((unsigned char)*p)) ++p;
        if (strncasecmp(p, "#include", 8) || !isspace((unsigned char)p[8])) continue;
        p += 8;
        while (isspace((unsigned char)*p)) ++p;
        if (*p != '"') continue;
        char *end = strchr(++p, '"');
        if (!end || end-p > 127) return 0;
        char name[128] = {0};
        memcpy(name, p, end-p);
        SpLower(name);
        if (!Include(files, stock, name)) return 0;
    }
    return 1;
}

int SpReadMenu(const SpStock *stock, const char *path, SpMenuItem item, void *context)
{
    SpMenuSource files = {0};
    int ok = Include(&files, stock, path) && files.count && SpParseMenu(&files, item, context);
    for (unsigned i = 0; i < files.count; ++i) free(files.text[i]);
    return ok;
}
