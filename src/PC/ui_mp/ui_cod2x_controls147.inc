/* Decorations in the options menu can still be clicked. Remember only the
   controls painted by the focused menu, and expire them when it closes. */
#include <stdio.h>
#include "ui_cod2x_binds147.inc"
extern void UI_FillRect(float, float, float, float, int, int, const vec_t *);
extern void UI_DrawRect(float, float, float, float, int, int, float, const vec_t *);
extern int UI_TextWidth(const char *, int, FontHandle, float);
extern int UI_TextHeight(FontHandle, float);
extern void CalcScreenY(float *, int);
extern void CalcScreenPlacement(float *, float *, float *, float *, int, int);
extern menuDef_t *Menu_GetFocused(displayContextDef_t *);
extern qboolean Menus_OpenByName(displayContextDef_t *, const char *);
extern qboolean Item_EnableShowViaDvar(const itemDef_t *, int);
extern const char *Dvar_DisplayableResetValue(const dvar_t *);

typedef struct {
    itemDef_t *item;
    menuDef_t *menu;
    unsigned stamp;
    int scroll, maximum, page;
    unsigned content;
} MenuControl;

static MenuControl controls[64];
static struct {
    char name[256], original[1024];
    menuDef_t *popup;
    float hue, saturation, brightness, opacity, limit;
    int alpha, dragging;
} picker;

void UI_Cod2xForgetMenu(menuDef_t *menu)
{
    for (unsigned i = 0; i < 64; ++i)
        if (!menu || controls[i].menu == menu)
            memset(&controls[i], 0, sizeof(controls[i]));
    if (!menu || menu == binds.dialog) {
        binds.dialog = NULL;
        binds.capture = 0;
    }
    if (!menu || menu == picker.popup)
        memset(&picker, 0, sizeof(picker));
}

void UI_Cod2xCancelColor(void)
{
    if (picker.popup && picker.name[0])
        Dvar_SetFromStringByName(picker.name, picker.original);
    memset(&picker, 0, sizeof(picker));
}

static MenuControl *RememberControl(displayContextDef_t *dc, itemDef_t *item)
{
    MenuControl *oldest = controls;
    unsigned now = dc->realTime;
    for (int i = 0; i < 64; ++i) {
        MenuControl *c = controls + i;
        if (c->item == item && c->menu == item->parent) {
            c->stamp = now;
            return c;
        }
        if (!c->item || (oldest->item && now - c->stamp > now - oldest->stamp))
            oldest = c;
    }
    *oldest = (MenuControl){item, item->parent, now, 0, 0, 0, 0};
    return oldest;
}

static int ControlCursor(displayContextDef_t *dc, const rectDef_t *rect, float *u, float *v)
{
    float x = rect->x, y = rect->y, w = rect->w, h = rect->h;
    float cx = dc->cursorx, cy = dc->cursory;
    CalcScreenX(&cx, 4);
    CalcScreenY(&cy, 4);
    CalcScreenPlacement(&x, &y, &w, &h, rect->horzAlign, rect->vertAlign);
    if (!(w > 0 && h > 0))
        return 0;
    *u = (cx - x) / w;
    *v = (cy - y) / h;
    return *u >= 0 && *u <= 1 && *v >= 0 && *v <= 1;
}

static int ControlEnabled(itemDef_t *item)
{
    return !(item->dvarFlags & 3) || Item_EnableShowViaDvar(item, 1);
}

static float Unit(float value)
{
    return fminf(1, fmaxf(0, value));
}

static int BoxColor(itemDef_t *item, float color[4])
{
    float values[4] = {0, 0, 0, 1};
    const char *text = item->dvar ? Dvar_GetVariantString(item->dvar) : "";
    int n = text ? sscanf(text, "%f %f %f %f", values, values+1, values+2, values+3) : 0;
    for (int i = 0; i < 4; ++i) {
        float v = n >= 3 ? values[i] : item->window.foreColor[i];
        color[i] = isfinite(v) ? v : 0;
    }
    return n;
}

static void PickerRGB(float hue, float saturation, float brightness, float color[4])
{
    for (int i = 0; i < 3; ++i) {
        float phase = fmodf(hue * 6 + 6 - 2 * i, 6);
        float component = Unit(fabsf(phase - 3) - 1);
        color[i] = brightness * (1 - saturation * (1 - component));
    }
    color[3] = 1;
}

static void OpenColor(displayContextDef_t *dc, itemDef_t *item)
{
    if (!item->dvar || !*item->dvar || strlen(item->dvar) >= sizeof(picker.name))
        return;
    const dvar_t *d = Dvar_FindVar(item->dvar);
    if (!d || !(d->type == NUMBER_STRING || d->type == 3 || d->type == 4 || d->type == 8))
        return;
    float rgb[4];
    int count = BoxColor(item, rgb);
    float hi = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2]));
    float lo = fminf(rgb[0], fminf(rgb[1], rgb[2]));
    memset(&picker, 0, sizeof(picker));
    picker.limit = d->type == 3 || d->type == 4 ? fminf(4, fmaxf(1, d->domain.value.max)) : 1;
    picker.brightness = Unit(hi / picker.limit);
    picker.saturation = hi > 0 ? Unit((hi - lo) / hi) : 0;
    picker.alpha = count >= 4;
    picker.opacity = Unit(rgb[3]);
    if (hi > lo) {
        float h = hi == rgb[0] ? (rgb[1]-rgb[2]) / (hi-lo) :
                  hi == rgb[1] ? 2 + (rgb[2]-rgb[0]) / (hi-lo) : 4 + (rgb[0]-rgb[1]) / (hi-lo);
        picker.hue = (h < 0 ? h + 6 : h) / 6;
    }
    I_strncpyz(picker.name, item->dvar, sizeof(picker.name));
    I_strncpyz(picker.original, Dvar_GetVariantString(item->dvar), sizeof(picker.original));
    if (Menus_OpenByName(dc, "cod2x_color_picker"))
        picker.popup = Menu_GetFocused(dc);
    if (!picker.popup || picker.popup == item->parent)
        memset(&picker, 0, sizeof(picker));
}

static void PickerChange(const rectDef_t *rect, float u, float v)
{
    float rgb[4];
    char text[128];
    float side = fminf(rect->h, rect->w - (picker.alpha ? 40 : 20));
    if (!(side > 0))
        return;
    float x = u * rect->w;
    if (!picker.dragging)
        picker.dragging = x <= side ? 1 : x >= side+6 && x <= side+20 ? 2 :
                          picker.alpha && x >= side+26 && x <= side+40 ? 3 : 0;
    switch (picker.dragging) {
        case 1: picker.saturation = Unit(x / side); picker.brightness = 1 - Unit(v); break;
        case 2: picker.hue = Unit(v); break;
        case 3: picker.opacity = 1 - Unit(v); break;
        default: return;
    }
    PickerRGB(picker.hue, picker.saturation, picker.brightness * picker.limit, rgb);
    Com_sprintf(text, sizeof(text), picker.alpha ? "%.5g %.5g %.5g %.5g" : "%.5g %.5g %.5g",
                rgb[0], rgb[1], rgb[2], picker.opacity);
    if (strcmp(text, Dvar_GetVariantString(picker.name)))
        Dvar_SetFromStringByName(picker.name, text);
}

static void PickerDraw(displayContextDef_t *dc, const rectDef_t *r)
{
    float u = 0, v = 0, rgb[4];
    float side = fminf(r->h, r->w - (picker.alpha ? 40 : 20));
    if (!(side > 0) || !picker.popup)
        return;
    if (picker.dragging && Menu_GetFocused(dc) == picker.popup) {
        ControlCursor(dc, r, &u, &v);
        PickerChange(r, u, v);
    }
    int ha = r->horzAlign, va = r->vertAlign;
    float dx = side / 24, dy = r->h / 24;
    for (int j = 0; j < 24; ++j) {
        float f = j / 23.0f;
        for (int i = 0; i < 24; ++i) {
            PickerRGB(picker.hue, i / 23.0f, (1-f) * picker.limit, rgb);
            UI_FillRect(r->x + i*dx, r->y + j*dy, dx+.2f, dy+.2f, ha, va, rgb);
        }
        PickerRGB(f, 1, 1, rgb);
        UI_FillRect(r->x + side+6, r->y + j*dy, 14, dy+.2f, ha, va, rgb);
        if (picker.alpha) {
            rgb[0] = rgb[1] = rgb[2] = 1-f;
            UI_FillRect(r->x + side+26, r->y + j*dy, 14, dy+.2f, ha, va, rgb);
        }
    }
    float marker[] = {1,1,1,1};
    UI_DrawRect(r->x + picker.saturation*side-3, r->y + (1-picker.brightness)*r->h-3, 6, 6, ha, va, 1, marker);
    UI_DrawRect(r->x + side+5, r->y + picker.hue*r->h-2, 16, 4, ha, va, 1, marker);
    if (picker.alpha)
        UI_DrawRect(r->x + side+25, r->y + (1-picker.opacity)*r->h-2, 16, 4, ha, va, 1, marker);
}

static int ControlReset(const char *name, int commit)
{
    int index;
    if (!name || !*name)
        return 0;
    const dvar_t *d = UI_Cod2xItemDvar(name, &index);
    if (!d)
        return 0;
    if (index >= 0) {
        if (d->current.vector[index] == d->reset.vector[index])
            return 0;
        if (commit) {
            char element[256];
            Com_sprintf(element, sizeof(element), "%s[%d]", d->name, index);
            UI_Cod2xSetItemNumber(element, d->reset.vector[index]);
        }
    } else {
        char original[1024];
        I_strncpyz(original, Dvar_DisplayableResetValue(d), sizeof(original));
        if (!strcmp(original, Dvar_GetVariantString(d->name)))
            return 0;
        if (commit)
            Dvar_SetFromStringByName(d->name, original);
    }
    return 1;
}

qboolean UI_Cod2xControlKey(displayContextDef_t *dc, menuDef_t *menu, int key, qboolean down)
{
    if (menu && menu == Menu_GetFocused(dc) && BindKey(menu, key, down))
        return 1;
    if (!down) {
        if (key == 0xc8)
            picker.dragging = 0;
        return 0;
    }
    if (!menu || menu != Menu_GetFocused(dc))
        return 0;
    if (key == KEY_ESCAPE && menu == picker.popup)
        UI_Cod2xCancelColor();
    for (unsigned i = 0; i < 64; ++i) {
        MenuControl *c = controls + i;
        if (c->menu != menu || (unsigned)dc->realTime - c->stamp > 250)
            continue;
        itemDef_t *item = c->item;
        const rectDef_t *r = item->window.rect;
        float u, v;
        if (!ControlCursor(dc, r, &u, &v) || !ControlEnabled(item))
            continue;
        if (c->maximum && (key == 0xcd || key == 0xce || (key == 0xc8 && u >= 1 - 8/r->w))) {
            int delta = key == 0xcd ? 3 : key == 0xce ? -3 :
                v * (c->maximum + c->page) < c->scroll + c->page * .5f ? -c->page : c->page;
            c->scroll += delta;
            if (c->scroll < 0) c->scroll = 0;
            if (c->scroll > c->maximum) c->scroll = c->maximum;
            return 1;
        }
        if (key != 0xc8)
            continue;
        switch (item->window.ownerDraw) {
        case 503:
            OpenColor(dc, item);
            return 1;
        case 504:
            if (picker.popup != menu)
                return 0;
            PickerChange(r, u, v);
            return 1;
        case 505:
            return ControlReset(item->dvar, 1);
        }
    }
    return 0;
}

/* Wrap at a word boundary or at a whole character in an oversized word.
   Limit the work for narrow or malformed rectangles supplied by mods. */
static void PanelDraw(MenuControl *state, itemDef_t *item, FontHandle font, const float *color, const char *text)
{
    const rectDef_t *r = item->window.rect;
    float scale = item->textscale;
    if (!font || !(scale > 0 && scale <= 10 && r->h < 10000 && r->w < 10000))
        return;
    float height = fmaxf(1, UI_TextHeight(font, scale)), dy = height + 2;
    float pad = fmaxf(0, item->textalignx), width = r->w - 2*pad - 8;
    if (!(width > 0))
        return;
    int page = (int)fmaxf(1, (r->h + 2) / dy);
    unsigned hash = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        hash = hash * 33 + *p;
    if (state && hash != state->content) {
        state->scroll = 0;
        state->content = hash;
    }
    int first = state ? state->scroll : 0, row = 0;
    char line[512];
    while (*text && row < 2048) {
        int n = 0, space = -1;
        while (text[n] && text[n] != '\n') {
            int bytes = Cod2x_CharBytes(text+n);
            if (n + bytes >= (int)sizeof(line))
                break;
            if (text[n] == ' ')
                space = n;
            memcpy(line+n, text+n, bytes);
            line[n+bytes] = 0;
            if (n && UI_TextWidth(line, 0, font, scale) > width) {
                if (space > 0)
                    n = space;
                break;
            }
            n += bytes;
        }
        line[n] = 0;
        if (row >= first && row < first + page && n)
            UI_DrawText(line, INT_MAX, font, r->x + pad, r->y + height + (row-first)*dy,
                        r->horzAlign, r->vertAlign, scale, color, item->textStyle);
        text += n;
        while (*text == ' ' || *text == '\r')
            ++text;
        if (*text == '\n')
            ++text;
        ++row;
    }
    if (state) {
        state->page = page;
        state->maximum = row > page ? row - page : 0;
        if (state->scroll > state->maximum)
            state->scroll = state->maximum;
        if (row > page)
            UI_FillRect(r->x+r->w-5, r->y+r->h*state->scroll/row, 3, r->h*page/row,
                        r->horzAlign, r->vertAlign, color);
    }
}

qboolean UI_Cod2xControlPaint(displayContextDef_t *dc, itemDef_t *item, FontHandle font, const float *color)
{
    int id = item->window.ownerDraw;
    if (id != 411 && id != 412 && (id < 503 || id > 505))
        return 0;
    const rectDef_t *r = item->window.rect;
    if (!(r->w > 0 && r->h > 0) || !item->parent)
        return 1;
    if (id == 505 && !ControlReset(item->dvar, 0))
        return 1;
    if (id == 504 && item->parent != picker.popup)
        return 1;
    int ha = r->horzAlign, va = r->vertAlign;
    float u, v;
    int focused = Menu_GetFocused(dc) == item->parent;
    MenuControl *state = focused ? RememberControl(dc, item) : NULL;
    if (id == 411 || id == 412) {
        char info[2048];
        BindInfo(id == 412, info, sizeof(info));
        PanelDraw(state, item, font, color, info);
        return 1;
    }
    int hover = focused && ControlEnabled(item) && ControlCursor(dc, r, &u, &v);
    const float *border = hover ? item->parent->focusColor : color;
    if (id == 504) {
        PickerDraw(dc, r);
        return 1;
    }
    const char *label = item->text;
    float x = r->x;
    if (id == 503) {
        float rgb[4];
        int n = BoxColor(item, rgb);
        if (n >= 3)
            label = NULL;
        if (n == 4 && rgb[3] < 1) {
            float base[] = {.25f, .25f, .25f, 1};
            UI_FillRect(x, r->y, r->w, r->h, ha, va, base);
            base[0] = base[1] = base[2] = .75f;
            UI_FillRect(x, r->y, r->w * .5f, r->h, ha, va, base);
        }
        UI_FillRect(x, r->y, r->w, r->h, ha, va, rgb);
        x += r->w + 6;
    } else {
        if (!label || !*label)
            label = "R";
        if (font)
            x += (r->w - UI_TextWidth(label, 0, font, item->textscale)) * .5f;
    }
    UI_DrawRect(r->x, r->y, r->w, r->h, ha, va, 1, border);
    if (label && *label && font) {
        float y = r->y + (r->h + UI_TextHeight(font, item->textscale)) * .5f;
        UI_DrawText(label, 0x7fffffff, font, x, y, ha, va, item->textscale, border, item->textStyle);
    }
    return 1;
}
