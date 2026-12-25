/* Exercise the same hit regions the menu uses to interpret a mouse click. */
#include "common_types.h"
#include <assert.h>

static listBoxDef_t listBox;
static float lastFeeder;

int UI_FeederCount(float id) { lastFeeder = id; return 25; }
listBoxDef_t *Item_GetListBoxDef(itemDef_t *item) { return &listBox; }
int Item_ListBox_MaxScroll(itemDef_t *item) { return 10; }
void CalcScreenX(float *x, int align) {}
void CalcScreenY(float *y, int align) {}
void CalcScreenPlacement(float *x, float *y, float *w, float *h, int ha, int va) {}

#include "listbox_scroll.h"

int main(void)
{
    itemDef_t item = {0};
    item.window.rect[0].w = 200;
    item.window.rect[0].h = 150;
    listBox.startPos[0] = 5;

    item.special = 2.0f;
    assert(Item_ListBox_OverLB(&item, 192, 8) == 0x100);
    assert(lastFeeder == 2.0f);
    assert(Item_ListBox_OverLB(&item, 192, 142) == 0x200);
    assert(Item_ListBox_OverLB(&item, 192, 75) == 0x400);
    assert(Item_ListBox_OverLB(&item, 192, 40) == 0x800);
    assert(Item_ListBox_OverLB(&item, 192, 110) == 0x1000);

    item.special = 4.0f;
    item.window.staticFlags = 0x200000;
    assert(Item_ListBox_OverLB(&item, 8, 142) == 0x100);
    assert(lastFeeder == 4.0f);
    assert(Item_ListBox_OverLB(&item, 192, 142) == 0x200);
    assert(Item_ListBox_OverLB(&item, 100, 142) == 0x400);
    assert(Item_ListBox_OverLB(&item, 40, 142) == 0x800);
    assert(Item_ListBox_OverLB(&item, 160, 142) == 0x1000);
    assert(Item_ListBox_OverLB(&item, 80, 60) == 0);
    return 0;
}
