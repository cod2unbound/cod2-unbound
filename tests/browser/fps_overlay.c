/* Exercise the HUD's actual colors and frame averaging on wasm32. */
#include "PC/cgame_mp/cg_draw_mp.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static dvar_t fpsMode;
const dvar_t *cg_drawFPS = &fpsMode;
static int lines, headings, warnings;

int Sys_Milliseconds(void)
{
    static int ms;
    return ms += 10;
}

const char *va(const char *format, ...)
{
    static char buffer[128];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return buffer;
}

const char *Dvar_GetString(const char *name) { return "ogl"; }
int stricmp(const char *a, const char *b) { return strcmp(a, b); }

void CL_TrackStatistics(trStatistics_t *stats)
{
    stats->c_imageUsage.minspec = 64 * 1024 * 1024;
}

int CG_DrawBigDevStringColor(float x, float y, const char *s, const vec_t *color, int align)
{
    assert(color[3] == 0.75f);
    assert(color[0] == 1 && color[1] == 1 && color[2] == 1);
    assert(y == 16 && align == 6);
    assert(strstr(s, fpsMode.current.integer == 3 ? "10.00mspf" : "100fps"));
    ++lines;
    return 16;
}

int CG_DrawSmallDevStringColor(float x, float y, const char *s, const vec_t *color, int align)
{
    assert(color[3] == 0.75f && y >= 32);
    if (!strcmp(s, "scene") || !strcmp(s, "level")) {
        assert(color[0] == 0 && color[1] == 1 && color[2] == 0);
        ++headings;
    }
    if (strstr(s, "min pc tex")) {
        assert(color[0] == 0.75f && color[1] == 0.25f && color[2] == 0);
        ++warnings;
    }
    return 8;
}

int main(void)
{
    fpsMode.current.integer = 1;
    for (int i = 0; i < 31; ++i) CG_CalculateFPS();
    assert(CG_DrawFPS(16) == 16 && !lines);
    CG_CalculateFPS();
    assert(CG_DrawFPS(16) == 32 && lines == 1 && !headings);
    for (int i = 2; i <= 3; ++i) {
        fpsMode.current.integer = i;
        assert(CG_DrawFPS(16) > 32);
        assert(lines == i && headings == 2 * (i - 1) && warnings == i - 1);
    }
    puts("PASS FPS overlay colors and statistics");
    return 0;
}
