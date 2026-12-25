/* Link with cl_scrn_mp.c in wasm32 to exercise the console's indirect calls. */
#include "common_types.h"
#include <assert.h>

void SCR_DrawSmallStringExt(int x, int y, const char *string, const vec_t *color);
void SCR_DrawConsoleString(int x, int y, const short *string, int length, const vec_t *color);

static clientStatic_t client;
static refexport_t renderer;
void *imp_cls = &client;
void *imp_re = &renderer;

static Font font;
static const vec4_t color = {1, 0, 0, 1};
static const char version[] = "1.3";
static const short cells[] = {'A', 'B'};
static int textCalls, consoleCalls;

static int height(FontHandle handle)
{
    assert(handle == &font);
    return 17;
}

static int drawText(const char *text, int length, FontHandle handle, float x, float y,
                    float xScale, float yScale, const vec_t *rgba, int style)
{
    assert(text == version && length == 0x7fffffff && handle == &font);
    assert(x == 13 && y == 46 && xScale == 1 && yScale == 1 && rgba == color && style == 0);
    ++textCalls;
    return 0;
}

static int drawConsole(const short *text, int length, FontHandle handle, float x, float y,
                       float xScale, float yScale, const vec_t *rgba, int style)
{
    assert(text == cells && length == 2 && handle == &font);
    assert(x == 7 && y == 28 && xScale == 1 && yScale == 1 && rgba == color && style == 0);
    ++consoleCalls;
    return 0;
}

int main(void)
{
    client.consoleFont = &font;
    renderer.TextHeight = height;
    renderer.DrawText = drawText;
    renderer.DrawConsoleText = drawConsole;
    SCR_DrawSmallStringExt(13, 29, version, color);
    SCR_DrawConsoleString(7, 11, cells, 2, color);
    assert(textCalls == 1 && consoleCalls == 1);
    return 0;
}
