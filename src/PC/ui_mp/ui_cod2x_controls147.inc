/* Decorations in the options menu can still be clicked. Remember only the
   controls painted by the focused menu, and expire them when it closes. */
#include <stdio.h>
#include "ui_cod2x_binds147.inc"
#include "ui_cod2x_config147.inc"
#include "ui_cod2x_demos147.inc"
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
    float width, scale;
    FontHandle font;
    int rows;
} MenuControl;

static MenuControl controls[64];
static struct {
    char name[256], original[1024];
    menuDef_t *popup;
    float hue, saturation, brightness, opacity, limit;
    int alpha, dragging;
} picker;

static void ViewClose(menuDef_t *menu);
static void PreviewClear(void);
static void PicturesClear(void);
static int NewsClick(displayContextDef_t *dc, MenuControl *state);
static void NewsRemember(MenuControl *, const rectDef_t *, float, float, float, float, const char *);
static const char *NewsLabels(const char *text);
static void NewsSpans(MenuControl *, const rectDef_t *, const char *, char *, FontHandle, float, float, float, float);

void UI_Cod2xForgetMenu(menuDef_t *menu)
{
    ViewClose(menu);
    if (!menu) {
        PreviewClear();
        PicturesClear();
    }
    for (unsigned i = 0; i < 64; ++i)
        if (!menu || controls[i].menu == menu)
            memset(&controls[i], 0, sizeof(controls[i]));
    if (!menu || InMenu(menu, "options_game_config"))
        ProfileClose();
    else if (menu == profile.dialog)
        profile.dialog = NULL;
    if (!menu || InMenu(menu, "cod2x_demos"))
        RecordingClose();
    else if (menu == library147.dialog) {
        library147.dialog = NULL;
        library147.pending = -1;
    }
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
    *oldest = (MenuControl){.item = item, .menu = item->parent, .stamp = now};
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

#include "ui_cod2x_preview147.inc"
#include "ui_cod2x_picture147.inc"
#include "ui_cod2x_board147.inc"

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
    if (!g_editingField && InMenu(menu, "cod2x_demos") && (key == KEY_ENTER || key == KEY_DEL)) {
        UI_Cod2xRecordingCommand(dc, key == KEY_ENTER ? "play" : "delete", "");
        return 1;
    }
    if (key == KEY_ESCAPE && menu == selection.menu && selection.slot >= 0) {
        if (selection.parent[0])
            selection.parent[0] = 0;
        else
            selection.slot = -1;
        return 1;
    }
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
        case 401:
        case 402:
        case 403:
            return NewsClick(dc, c);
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
        case 506:
            return ViewClick(dc,c,u,v);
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
    if (state && (hash != state->content || state->width != width || state->scale != scale || state->font != font)) {
        state->scroll = state->rows = 0;
        state->content = hash;
        state->width = width;
        state->scale = scale;
        state->font = font;
    }
    int first = state ? state->scroll : 0, row = 0;
    char line[512];
    int news = item->window.ownerDraw >= 401 && item->window.ownerDraw <= 403;
    if (news)
        text = NewsLabels(text);
    int start = 1;
    while (*text && row < 8192) {
        /* Once measured, the rest of a long changelog need not be
           typeset again on every frame. */
        if (row >= first+page && (!state || state->rows)) {
            if (state)
                row = state->rows;
            break;
        }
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
        if (row >= first && row < first + page && n) {
            UI_DrawText(line, INT_MAX, font, r->x + pad, r->y + height + (row-first)*dy,
                        r->horzAlign, r->vertAlign, scale, color, item->textStyle);
            if (news)
                NewsSpans(state, r, text, line, font, scale, r->x + pad, r->y+(row-first)*dy, dy);
            if (news && start && (!text[n] || text[n] == '\n'))
                NewsRemember(state, r, r->x + pad, r->y+(row-first)*dy, UI_TextWidth(line, 0, font, scale), dy, line);
        }
        start = text[n] == '\n';
        text += n;
        while (*text == ' ' || *text == '\r')
            ++text;
        if (*text == '\n')
            ++text;
        ++row;
    }
    if (state) {
        state->rows = row;
        state->page = page;
        state->maximum = row > page ? row - page : 0;
        if (state->scroll > state->maximum)
            state->scroll = state->maximum;
        if (row > page)
            UI_FillRect(r->x+r->w-5, r->y+r->h*state->scroll/row, 3, r->h*page/row,
                        r->horzAlign, r->vertAlign, color);
    }
}

/* Translate a setting description and its inline references separately.
   A translation may contain braces itself. Never expand them recursively. */
static void PanelFormat(char *dst, int size, const char *input)
{
    char source[4096], ref[128];
    I_strncpyz(source, *input == '@' && input[1] ? UI_SafeTranslateString(input+1) : input, sizeof(source));
    int pos = 0, emphasis = 0;
    for (const char *p = source; *p && pos < size-1;) {
        const char *part = p;
        int n = Cod2x_CharBytes(p);
        if (p[0] == '\\' && p[1] == 'n') {
            p += 2;
            part = "\n";
        } else if (*p == '{' && strchr(p+1, '}') && strchr(p+1, '}') - p < 128) {
            const char *end = strchr(p+1, '}');
            int length = (int)(end-p-1);
            memcpy(ref, p+1, length);
            ref[length] = 0;
            part = *ref ? UI_SafeTranslateString(ref) : "{}";
            n = Cod2x_WholeBytes(part, size-1-pos);
            p = end+1;
        } else if (*p == '*' && p[1] == '*') {
            part = emphasis & 1 ? "@-" : "@+";
            emphasis ^= 1;
            p += 2;
            n = 2;
        } else if (*p == '*' && (emphasis & 2 || strchr(p+1, '*'))) {
            part = emphasis & 2 ? "@-" : "@+";
            emphasis ^= 2;
            ++p;
            n = 2;
        } else if (*p == 96 && (emphasis & 4 || strchr(p+1, 96))) {
            part = emphasis & 4 ? "@-" : "@=";
            emphasis ^= 4;
            ++p;
            n = 2;
        } else
            p += n;
        if (pos+n >= size)
            break;
        memcpy(dst+pos, part, n);
        pos += n;
    }
    dst[pos] = 0;
}

#include "ui_cod2x_news147.inc"

static void OptionHelp(char *out, int size)
{
    char description[4096], reason[1024], variable[256], apply[512] = "", timing[512] = "";
    PanelFormat(description, sizeof(description), Dvar_GetVariantString("ui_options_description"));
    PanelFormat(reason, sizeof(reason), Dvar_GetVariantString("ui_options_reason"));
    I_strncpyz(variable, Dvar_GetVariantString("ui_options_cvar"), sizeof(variable));
    const char *shown = variable, *hint = NULL;
    if (!strcmp(variable, "ui_mousePitch"))
        shown = "m_pitch";
    else if (!strcmp(variable, "ui_language") || !strcmp(variable, "ui_fontStyle") || !strcmp(variable, "ui_textLanguage")) {
        shown = !strcmp(variable, "ui_language") ? "loc_language" :
                !strcmp(variable, "ui_textLanguage") ? "loc_textLanguage" : "cl_fontStyle";
        hint = "COD2X_OPTIONS_APPLY_LANGUAGE";
    } else if (!strcmp(variable, "ui_zfeather") || !strcmp(variable, "ui_name")) {
        shown = !strcmp(variable, "ui_name") ? "name" : "r_zFeather, r_depthPrepassModels";
        hint = "COD2X_OPTIONS_APPLY_PAGE_CLOSE";
    } else if (!strncmp(variable, "ui_", 3) && Dvar_FindVar(variable+3)) {
        shown = variable+3;
        hint = !strncmp(shown, "snd_", 4) || !strncmp(shown, "mss_", 4) ?
                "COD2X_OPTIONS_APPLY_SOUND" : "COD2X_OPTIONS_APPLY_RENDERER";
    } else if (*variable) {
        int component;
        const dvar_t *d = UI_Cod2xItemDvar(variable, &component);
        if (d && component >= 0)
            Com_sprintf(variable, sizeof(variable), "%s[%d]", d->name, component);
        else if (d)
            shown = d->name;
    }
    if (hint)
        Com_sprintf(apply, sizeof(apply), "\n%s", UI_SafeTranslateString(hint));
#if COD2_WINDOWS_NATIVE && !defined(DEDICATED)
    if (!strncmp(shown, "com_timerResolution", 19)) {
        extern int Win_Cod2xTimerRead(float *, float *);
        float requested, actual;
        if (Win_Cod2xTimerRead(&requested, &actual)) {
            Com_sprintf(timing, sizeof(timing), "\n%s %.4g ms", UI_SafeTranslateString("COD2X_TIMER_USED"), actual);
            if (requested && fabsf(requested-actual) > .0001f) {
                int n = (int)strlen(timing);
                Com_sprintf(timing+n, sizeof(timing)-n, "\n^3%s %.4g ms^7", UI_SafeTranslateString("COD2X_TIMER_REQUESTED"), requested);
            }
        }
    }
#endif
    Com_sprintf(out, size, "%s%s%s%s%s%s%s%s", description, *reason ? "\n^3" : "", reason,
                *reason ? "^7" : "", timing, apply, *shown ? "\n" : "", shown);
}

static void NamePreview(itemDef_t *item, FontHandle font, const float *color)
{
    extern int Cod2x_TextEnabled(void);
    char filtered[256], cleaned[32];
    int used = 0, extended = Cod2x_TextEnabled();
    const rectDef_t *r = item->window.rect;
    if (!font || !item->dvar)
        return;
    const char *s = Dvar_GetVariantString(item->dvar);
    for (; *s && used < 255; ++s)
        if (!strchr("\\;\"", *s))
            filtered[used++] = *s == '%' && !extended ? '.' : *s;
    filtered[used] = 0;
    if (extended)
        Cod2x_CleanName(filtered, cleaned);
    else {
        const char *start = filtered + strspn(filtered, " ");
        I_strncpyz(cleaned, *start ? start : "UnnamedPlayer", sizeof(cleaned));
    }
    UI_DrawText(cleaned, INT_MAX, font, r->x + item->textalignx, r->y + item->textaligny,
                r->horzAlign, r->vertAlign, item->textscale, color, item->textStyle);
}

qboolean UI_Cod2xControlPaint(displayContextDef_t *dc, itemDef_t *item, FontHandle font, const float *color)
{
    int id = item->window.ownerDraw;
    if ((id < 401 || id > 414) && (id < 501 || id > 506))
        return 0;
    const rectDef_t *r = item->window.rect;
    if (!(r->w > 0 && r->h > 0) || !item->parent)
        return 1;
    if (id == 502) {
        if (item->dvar && r->w <= 4096 && r->h <= 4096)
            PictureDraw(Dvar_GetVariantString(item->dvar), r);
        return 1;
    }
    if (id == 404 || id == 405 || id == 407) {
        if (r->w > 4096 || r->h > 4096)
            return 1;
        PreviewCanvas canvas = {r, font, r->w/640, r->h/480};
        if (id == 404)
            PreviewHud(&canvas, dc->realTime);
        else if (id == 405)
            PreviewConsole(&canvas);
        else
            PreviewTeam(&canvas);
        return 1;
    }
    if (id == 505 && !ControlReset(item->dvar, 0))
        return 1;
    if (id == 504 && item->parent != picker.popup)
        return 1;
    int ha = r->horzAlign, va = r->vertAlign;
    float u, v;
    int focused = Menu_GetFocused(dc) == item->parent;
    MenuControl *state = focused ? RememberControl(dc, item) : NULL;
    if (id == 506) {
        ViewMenu(state,item,color[3]);
        return 1;
    }
    if (id >= 401 && id <= 403) {
        NewsDraw(dc, state, item, font, color);
        return 1;
    }
    if (id == 408) {
        NamePreview(item, font, color);
        return 1;
    }
    if (id == 406 || id == 501) {
        char info[8192];
        if (id == 406)
            OptionHelp(info, sizeof(info));
        else
            PanelFormat(info, sizeof(info), item->dvar ? Dvar_GetVariantString(item->dvar) : item->text ? item->text : "");
        PanelDraw(state, item, font, color, info);
        return 1;
    }
    if (id == 409 || id == 410) {
        PanelDraw(state, item, font, color, RecordingDetails(id == 410));
        return 1;
    }
    if (id == 413 || id == 414) {
        PanelDraw(state, item, font, color, ProfileInfo(id == 414));
        return 1;
    }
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
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (label && label[0] == '@')
        label = UI_SafeTranslateString(label + 1);
#endif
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
#if defined(COD2_CODX_147) && COD2_CODX_147
        if (!label || !*label) {
            /* The small reset control has no text scale. Fit a return
               arrow inside its hit area, independent of the menu font. */
            static const unsigned char strokes[][4] = {
                {3,0,1,1}, {2,1,2,1}, {1,2,6,2}, {2,4,2,1}, {3,5,1,1},
                {7,3,1,1}, {7,4,2,3}, {6,7,2,1}, {2,8,5,1}
            };
            float unit = (r->w < r->h ? r->w : r->h) * .1f;
            float left = r->x + r->w * .5f - 5 * unit;
            float top = r->y + r->h * .5f - 4.5f * unit;
            for (size_t i = 0; i < sizeof(strokes) / sizeof(strokes[0]); ++i) {
                const unsigned char *s = strokes[i];
                UI_FillRect(left + s[0]*unit, top + s[1]*unit, s[2]*unit, s[3]*unit, ha, va, border);
            }
            return 1;
        }
#else
        if (!label || !*label)
            label = "R";
#endif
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
