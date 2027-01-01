/* Script scale is relative to twelve virtual pixels. The font varies
   with the scaled height, so using one face also changes the line width. */
static FontHandle GameFont(float pixels, const char *style)
{
    if (!strcasecmp(style,"smallfixed")) return re.RegisterFont("fonts/consoleFont",3);
    if (pixels <= 12) return re.RegisterFont("fonts/smallFont",3);
    if ((!strcasecmp(style,"bigfixed") || !strcasecmp(style,"bold")) && pixels >= 19.2f)
        return re.RegisterFont("fonts/boldFont",3);
    if (!strcasecmp(style,"bigfixed")) return font;
    if (pixels >= 26.4f) return re.RegisterFont("fonts/extraBigFont",3);
    if (pixels >= 19.2f) return re.RegisterFont("fonts/bigFont",3);
    return font;
}

static const char *KeyName(const char *label)
{
    if (!label || !*label) return Local("KEY_UNBOUND");
    char key[96];
    if (strlen(label) <= 1 || snprintf(key,sizeof(key),"KEY_%s",label) >= (int)sizeof(key)) return label;
    const char *name = SEH_StringEd_GetString(key);
    return name && *name ? name : label;
}

static const char *BoundText(char *line, size_t size, const char *text)
{
    if (strstr(text, "[{")) {
        snprintf(line,size,"%s",text);
        for (char *p = line; (p = strstr(p,"[{")) != NULL; ) {
            char *end = strstr(p+2,"}]");
            if (!end) break;
            *end = 0;
            const char *key = KeyName(SpBinding(p+2));
            size_t n = strlen(key);
            if ((size_t)(p-line)+n+strlen(end+2) >= size) {
                *end = '}';
                break;
            }
            memmove(p+n,end+2,strlen(end+2)+1);
            memcpy(p,key,n);
            p += n;
        }
        text = line;
    }
    return text;
}

static void GameText(const char *line, float x, float y, float height, float maximum,
                     const char *style, const float *color, int align)
{
    FontHandle face = GameFont(height,style);
    if (!face || !*line || !(height > 0) || !(maximum > 0)) return;
    char expanded[2048];
    line = BoundText(expanded,sizeof(expanded),line);
    float scale = height/face->pixelHeight;
    float width = re.TextWidth(line,4096,face)*scale;
    if (width > maximum) {
        scale *= maximum/width;
        width = maximum;
    }
    re.DrawText(line,4096,face,roundf(x-width*align*.5f),roundf(y),scale,scale,color,3);
}

static void ElementText(const SpHud *e, const char *line, const float *rgba)
{
    int center = !strcasecmp(e->horizontal,"center");
    int middle = !strcasecmp(e->vertical,"middle") || !strcasecmp(e->vertical,"center");
    float x = e->x*sy, y = e->y*sy;
    if (center) x += cls.vidConfig.width*.5f;
    else if (!strcasecmp(e->horizontal,"right")) x += cls.vidConfig.width;
    else if (!strcasecmp(e->horizontal,"fullscreen")) x = e->x*sx;
    else if (strcasecmp(e->horizontal,"left")) x += (cls.vidConfig.width-640*sy)*.5f;
    if (middle) y += cls.vidConfig.height*.5f;
    else if (!strcasecmp(e->vertical,"bottom")) y += cls.vidConfig.height;
    int align = !strcasecmp(e->alignX,"center") ? 1 : !strcasecmp(e->alignX,"right") ? 2 : 0;
    float unit = !strcasecmp(e->font,"bigfixed") ? 24 : !strcasecmp(e->font,"smallfixed") ? 16 : 12;
    float h = unit*e->scale*sy;
    if (!strcasecmp(e->alignY,"middle") || !strcasecmp(e->alignY,"center")) y += h*.5f;
    else if (strcasecmp(e->alignY,"bottom")) y += h;
    float width = align == 0 ? cls.vidConfig.width-x : align == 2 ? x : 2*fminf(x,cls.vidConfig.width-x);
    GameText(line,x,y,h,width,e->font,rgba,align);
}
