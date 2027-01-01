/* Live option previews. Only the two fixed, local menu pictures can be
   loaded here. No server string or menu value is interpreted as a path. */
extern int FS_FOpenFileRead(const char *, fileHandle_t *, qboolean);
extern int FS_Read(void *, int, fileHandle_t);
extern void FS_FCloseFile(fileHandle_t);
extern MaterialHandle R_Cod2xPreviewImage(int, byte *, int);
extern void UI_DrawHandlePic(float, float, float, float, int, int, const vec_t *, MaterialHandle);

typedef struct {
    float contrast, bias, gamma, saturation, sky, gain[4], light[4], dark[4], team[4];
    int patch;
} PreviewStyle;

typedef struct {
    byte *source, *pixels;
    int loaded;
    PreviewStyle style;
} PreviewPicture;

static PreviewPicture previews[2];
static const float previewWhite[] = {1,1,1,1};

static void PreviewClear(void)
{
    for (int i = 0; i < 2; ++i) {
        free(previews[i].source);
        free(previews[i].pixels);
        memset(&previews[i], 0, sizeof(previews[i]));
    }
}

static unsigned PreviewWord(const byte *s)
{
    return s[0] | s[1]<<8 | s[2]<<16 | (unsigned)s[3]<<24;
}

static int PreviewLoad(PreviewPicture *p, int team)
{
    fileHandle_t f = 0;
    int height = team ? 240+5*129 : 240;
    int size = 320*height*4;
    int len = FS_FOpenFileRead(team ? "ui_mp/cod2x_teammates_preview.bmp" : "ui_mp/cod2x_hud_preview.bmp", &f, 1);
    byte header[54];
    p->loaded = -1;
    if (len < 0 || !f)
        return 0;
    if (len != size+54 || FS_Read(header, 54, f) != 54 || memcmp(header, "BM", 2) ||
        PreviewWord(header+10) != 54 || PreviewWord(header+14) != 40 || PreviewWord(header+18) != 320 ||
        (PreviewWord(header+22) != (unsigned)height && PreviewWord(header+22) != (unsigned)-height) ||
        PreviewWord(header+26) != 0x200001 || PreviewWord(header+30)) {
        FS_FCloseFile(f);
        return 0;
    }
    p->source = malloc(size);
    p->pixels = malloc(320*240*4);
    int ok = p->source && p->pixels && FS_Read(p->source, size, f) == size;
    FS_FCloseFile(f);
    if (!ok)
        return 0;
    if (PreviewWord(header+22) == (unsigned)height) {
        byte row[320*4];
        for (int y = 0; y < height/2; ++y) {
            byte *a = p->source+y*sizeof(row), *b = p->source+(height-1-y)*sizeof(row);
            memcpy(row, a, sizeof(row));
            memcpy(a, b, sizeof(row));
            memcpy(b, row, sizeof(row));
        }
    }
    p->loaded = 1;
    return 1;
}

static float PreviewNumber(const char *name, float fallback)
{
    const dvar_t *d = Dvar_FindVar(name);
    if (!d)
        return fallback;
    if (d->type == 0 /* bool */)
        return d->current.enabled;
    if (d->type == 6 || d->type == 5 /* enum or integer */)
        return d->current.integer;
    char *end;
    const char *s = Dvar_GetVariantString(name);
    float n = strtof(s, &end);
    return end != s && isfinite(n) && fabsf(n) <= 10000 ? n : fallback;
}

static void PreviewVector(const char *name, float *v, const float *fallback)
{
    float value[4] = {0,0,0,1};
    const char *s = Dvar_GetVariantString(name);
    if (sscanf(s, "%f %f %f %f", value, value+1, value+2, value+3) < 3)
        memcpy(value, fallback, sizeof(value));
    for (int i = 0; i < 4; ++i)
        v[i] = isfinite(value[i]) ? fminf(2, fmaxf(0, value[i])) : fallback[i];
}

static void PreviewFilm(byte *out, const byte *src, const PreviewStyle *s)
{
    float v[3];
    for (int c = 0; c < 3; ++c)
        v[c] = src[2-c] * (s->contrast / 255) + s->bias;
    float grey = .299f*v[0] + .587f*v[1] + .114f*v[2];
    for (int c = 0; c < 3; ++c) {
        float gain = s->gain[c] * (s->dark[c] + (s->light[c]-s->dark[c])*Unit(grey));
        float world = powf(Unit((grey + (v[c]-grey)*s->saturation)*gain), s->gamma);
        float sky = src[3] ? powf(Unit((grey + (v[c]-grey)*s->sky)*gain), s->gamma) : world;
        out[2-c] = (byte)(world*(255-src[3]) + sky*src[3] + .5f);
    }
    out[3] = 255;
}

static void PreviewPixels(PreviewPicture *p, int team, const PreviewStyle *s)
{
    for (int y = 0; y < 240; ++y)
        for (int x = 0; x < 320; ++x) {
            int offset = (y*320+x)*4;
            byte *out = p->pixels+offset;
            const byte *in = p->source+offset;
            if (!team && s->gamma > 0) {
                PreviewFilm(out, in, s);
                continue;
            }
            memcpy(out, in, 3);
            out[3] = 255;
            if (!s->patch || x < 125 || x >= 190 || y < 87 || y >= 216)
                continue;
            /* The team picture has four treatment columns and five
               intensity rows below the 320 by 240 background. */
            for (int c = 0; c < 3; ++c) {
                float strength = 4*Unit(s->team[2-c]);
                int row = strength >= 4 ? 3 : (int)strength;
                const byte *lo = p->source + 4*((240 + y-87 + 129*row)*320 + x-125 + (s->patch-1)*65);
                out[c] = (byte)(lo[c] + (strength-row)*(lo[129*320*4+c]-lo[c]) + .5f);
            }
        }
}

static float PreviewHead(const char *name, const char *suffix, int fallback)
{
    char full[96];
    snprintf(full, sizeof(full), "cg_%s%s", name, suffix);
    return PreviewNumber(full, fallback);
}

static void PreviewBackground(const rectDef_t *r, const char *suffix, int general)
{
    int team = suffix != NULL;
    PreviewPicture *p = previews+team;
    int fresh = !p->loaded;
    if ((fresh && !PreviewLoad(p, team)) || p->loaded < 0)
        return;
    PreviewStyle style = {0};
    if (team) {
        int mode = general ? 2 : (int)PreviewHead("xray", suffix, 0);
        if (mode == 1 || mode == 2)
            style.patch = 2*mode-1 + (!general && PreviewHead("xrayVisible", suffix, 0) != 0);
        float rgb[] = {1,.2f,.2f,1}, base[4];
        PreviewVector("g_TeamColor_Axis", base, rgb);
        PreviewVector("cg_xrayColorAxis", style.team, base);
    } else if (PreviewNumber("r_filmTweakEnable", 1)) {
        style.contrast = PreviewNumber("r_filmTweakContrast", 1);
        style.bias = PreviewNumber("r_filmTweakBrightness", 0) + .5f*(1-style.contrast);
        style.gamma = 1/fmaxf(.5f, PreviewNumber("r_filmTweakGamma", 1));
        style.saturation = PreviewNumber("r_filmTweakSaturation", 1);
        style.sky = PreviewNumber("r_filmTweakSkySaturation", 1);
        PreviewVector("r_filmTweakColor", style.gain, previewWhite);
        PreviewVector("r_filmTweakDarkTint", style.dark, previewWhite);
        PreviewVector("r_filmTweakLightTint", style.light, previewWhite);
    }
    int changed = fresh || memcmp(&style, &p->style, sizeof(style));
    if (changed) {
        PreviewPixels(p, team, &style);
        p->style = style;
    }
    MaterialHandle material = R_Cod2xPreviewImage(team, p->pixels, changed);
    if (material)
        UI_DrawHandlePic(r->x, r->y, r->w, r->h, r->horzAlign, r->vertAlign, previewWhite, material);
}

typedef struct {
    const rectDef_t *r;
    FontHandle font;
    float sx, sy;
} PreviewCanvas;

static void PreviewBox(const PreviewCanvas *p, float x, float y, float w, float h, const float *color)
{
    const rectDef_t *r = p->r;
    float left = fmaxf(0,x), right = fminf(640,x+w);
    float top = fmaxf(0,y), bottom = fminf(480,y+h);
    if (left < right && top < bottom)
        UI_FillRect(r->x+left*p->sx, r->y+top*p->sy, (right-left)*p->sx, (bottom-top)*p->sy,
                    r->horzAlign, r->vertAlign, color);
}

static void PreviewText(const PreviewCanvas *p, float x, float y, float scale, const char *text, int align)
{
    const rectDef_t *r = p->r;
    scale *= fminf(p->sx, p->sy);
    if (!p->font || scale <= 0 || scale > 5)
        return;
    float width = UI_TextWidth(text, INT_MAX, p->font, scale);
    x = x*p->sx - align*width*.5f;
    if (x < 0 || x + width > r->w || y < 0 || y > 480)
        return;
    UI_DrawText(text, INT_MAX, p->font, r->x+x, r->y+y*p->sy, r->horzAlign, r->vertAlign, scale, previewWhite, 3);
}

static void PreviewConsole(const PreviewCanvas *p)
{
    static const float base[] = {.12f,.15f,.18f,.95f};
    float color[4];
    PreviewVector("con_outputWindowColor", color, base);
    PreviewBox(p, 0, 0, 640, 284, color);
    PreviewVector("con_outputBarColor", color, base);
    PreviewBox(p, 621, 4, 14, 276, color);
    PreviewVector("con_outputSliderColor", color, previewWhite);
    PreviewBox(p, 621, 174, 14, 106, color);
    PreviewVector("con_inputBoxColor", color, base);
    PreviewBox(p, 0, 287, 640, 44, color);
    PreviewVector("con_inputHintBoxColor", color, base);
    PreviewBox(p, 6, 335, 628, 145, color);
    PreviewText(p, 12, 208, .58f, "^2CoD2x", 0);
    PreviewText(p, 12, 240, .58f, "mp_toujane", 0);
    PreviewText(p, 12, 272, .58f, "^3cg_drawFPS ^7= 0", 0);
    PreviewText(p, 12, 317, .65f, "] cg_draw_", 0);
    PreviewText(p, 18, 371, .58f, "cg_drawCrosshair", 0);
    PreviewText(p, 18, 405, .58f, "cg_drawFPS", 0);
    PreviewText(p, 18, 439, .58f, "cg_drawLagometer", 0);
}

static void PreviewHud(const PreviewCanvas *p, int time)
{
    PreviewBackground(p->r, NULL, 0);
    float rgb[4];
    if (PreviewNumber("cg_drawCrosshair", 1)) {
        PreviewVector("cg_crosshairColor", rgb, previewWhite);
        rgb[3] = Unit(PreviewNumber("cg_crosshairAlpha", 1));
        for (int i = 0; i < 2; ++i) {
            PreviewBox(p, 303+22*i, 239, 12, 2, rgb);
            PreviewBox(p, 319, 223+22*i, 2, 12, rgb);
        }
    }
    if (PreviewNumber("cg_cursorHints", 4)) {
        float pulse = PreviewNumber("cg_cursorHints", 4) > 1 ? .05f*sinf(time*.006f) : 0;
        PreviewText(p, 320, 287, .48f+pulse, "[F]  M1 Garand", 1);
    }
    if (PreviewNumber("cg_drawCompass", 1)) {
        float x = 56+PreviewNumber("cg_hudCompassOffsetX", 0);
        float y = 425+PreviewNumber("cg_hudCompassOffsetY", 0);
        float size = fminf(4, PreviewNumber("cg_hudCompassSize", 1));
        for (int i = 0; size > 0 && i < 36; ++i) {
            float angle = .174532925f*i;
            PreviewBox(p, x+38*size*cosf(angle), y+38*size*sinf(angle), 2*size, 2*size, previewWhite);
        }
        PreviewText(p, x, y-15*size, .45f*size, "N", 1);
        PreviewText(p, x, y+7*size, .6f*size, "^2^", 1);
    }
    float dx = PreviewNumber("cg_gameMessageOffsetX", 0);
    float dy = PreviewNumber("cg_gameMessageOffsetY", 0);
    float scale = PreviewNumber("cg_gameMessageScale", 1);
    PreviewText(p, 5+dx, 20+dy, .47f*scale, "^2Fox ^7  M1   ^1Wolf", 0);
    PreviewText(p, 5+dx, 20+dy+19*scale, .47f*scale, "^1Rook ^7  MP40   ^2Fox", 0);
    if (PreviewNumber("cg_chatHeight", 8)) {
        float x, y;
        if (sscanf(Dvar_GetVariantString("cg_hudChatPosition"), "%f%f", &x, &y) != 2 || !isfinite(x) || !isfinite(y)) {
            x = 5;
            y = 150;
        }
        PreviewText(p, x, y, .47f, "^2Fox^7: gg", 0);
    }
    int mode = (int)PreviewNumber("cg_drawFPS", 0);
    static const char *labels[] = {"", "125 FPS", "8 ms  125 FPS", "8 ms", "125", "125 (110)"};
    if (mode > 0 && mode < 6)
        PreviewText(p, PreviewNumber("cg_drawFPSPositionX", 640), 18+PreviewNumber("cg_drawFPSPositionY", 0),
                    .48f*PreviewNumber("cg_drawFPSScale", 1), labels[mode], 2);
    if (PreviewNumber("cg_drawLagometer", 0)) {
        float dark[] = {0,0,0,.7f}, green[] = {0,1,.1f,1}, orange[] = {1,.55f,0,1};
        PreviewBox(p, 581, 402, 54, 48, dark);
        for (int i = 0; i < 26; ++i) {
            int height = 6 + (i*3)%7 + (i == 14 ? 18 : 0);
            PreviewBox(p, 582+i*2, 449-height, 2, height, height > 16 ? orange : green);
        }
        if (PreviewNumber("cg_drawLagometerInfo", 1))
            PreviewText(p, 635, 467, .4f, "^3rate", 2);
    }
}

static void PreviewTeam(const PreviewCanvas *p)
{
    const char *section = Dvar_GetVariantString("ui_options_section");
    int general = !strcmp(section, "options_interface_teammates_settings");
    int demo = !strcmp(section, "options_interface_teammates_demo");
    int spec = !strcmp(section, "options_interface_teammates_spectator");
    int match = !strcmp(section, "options_interface_teammates_match");
    int dead = PreviewNumber("ui_options_previewShown", 4) == 5;
    const char *suffix = general || spec ? "Spectator" : demo ? "Demo" :
        match ? (dead ? "DeadMatch" : "AliveMatch") : dead ? "Dead" : "Alive";
    PreviewBackground(p->r, suffix, general);
    float y = 188 - 2*PreviewNumber("cg_headOffset", 0);
    float name = PreviewNumber("cg_headNameScale", 1);
    float icon = PreviewNumber("cg_headIconScale", 1);
    if (PreviewHead("headName", suffix, spec || demo) || general) {
        PreviewText(p, 318, y, .53f*name, "^2Fox", 1);
        y -= 22*name;
    }
    if (PreviewHead("headNationIcon", suffix, !spec && !demo)) {
        PreviewText(p, 318, y, .5f*icon, "^4GB", 1);
        y -= 20*icon;
    }
    if (PreviewHead("headWeaponName", suffix, 0))
        PreviewText(p, 318, y, .42f, "Lee-Enfield", 1);
    if (PreviewHead("headWeaponIcon", suffix, spec || demo)) {
        float k = PreviewNumber("cg_headWeaponIconScale", 1);
        PreviewBox(p, 343, 174, 42*k, 3*k, previewWhite);
        PreviewBox(p, 343, 177, 14*k, 4*k, previewWhite);
        PreviewBox(p, 362, 177, 5*k, 6*k, previewWhite);
    }
}
