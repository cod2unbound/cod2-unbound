#include "common_types.h"
#include <assert.h>
#include <string.h>

extern void Item_Text_AutoWrapped_Paint(itemDef_t *, const char *, vec_t *);

static int fontHeight;
static int lines;
static const float expectedX[3][2] = {{50, 50}, {40, 38}, {30, 26}};
static int alignment;

FontHandle UI_GetFontHandle(int fontEnum, float scale)
{
    return NULL;
}

int UI_TextHeight(FontHandle font, float scale)
{
    return fontHeight;
}

int UI_TextWidth(const char *text, int limit, FontHandle font, float scale)
{
    return 4 * (int)strlen(text);
}

void Item_SetTextRect(itemDef_t *item, const rectDef_t *rect)
{
    item->textRect[0] = *rect;
}

void UI_DrawText(const char *text, int limit, FontHandle font, float x, float y,
                 int horizontal, int vertical, float scale, const float *color, int style)
{
    assert(lines < 2);
    assert(strcmp(text, lines ? "E" : "AB C D") == 0);
    assert(x == expectedX[alignment][lines]);
    assert(y == (lines ? (fontHeight == 15 ? 23 : 27) : 7));
    ++lines;
}

int main(void)
{
    itemDef_t item = {0};
    float color[4] = {1, 1, 1, 1};
    item.window.rect[0].w = 20;
    item.textalignx = 50;
    item.textaligny = 7;

    for (fontHeight = 15; fontHeight <= 16; ++fontHeight) {
        for (alignment = 0; alignment < 3; ++alignment) {
            item.textalignment = alignment;
            item.textRect[0].w = 19;
            lines = 0;
            Item_Text_AutoWrapped_Paint(&item, "AB C D E", color);
            assert(lines == 2);
        }
    }
    return 0;
}
