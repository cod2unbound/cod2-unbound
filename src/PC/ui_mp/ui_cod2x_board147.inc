#include "ui_cod2x_table147.inc"

typedef struct {
    rectDef_t r;
    float alpha, line;
    int offset;
} BoardCanvas;

static struct {
    menuDef_t *menu;
    int snapshot, slot, tag, count, pages, total, first, selected;
    struct { float y, height; int slot, tag; } row[64];
    int ids[11];
    char labels[11][128], parent[64], action[64];
    float x,y,top,width,height;
    struct { char path[128], state; int submenu; } item[96];
} selection = {.slot = -1};

static void ViewClose(menuDef_t *menu)
{
    if (!menu || selection.menu == menu) {
        memset(&selection,0,sizeof(selection));
        selection.slot = -1;
    }
}

static void ViewFill(const BoardCanvas *c, float x, float y, float w, float h, const float *color)
{
    if (w <= 0 || h <= 0)
        return;
    float tint[4] = {color[0],color[1],color[2],color[3]*c->alpha};
    UI_FillRect(x,y,w,h,c->r.horzAlign,c->r.vertAlign,tint);
}

static void ViewText(const BoardCanvas *c, float x, float y, float w, float h, const char *s, float size, int align)
{
    if (!s || !*s || w < 1 || h < 1)
        return;
    FontHandle font = UI_GetFontHandle(0,size);
    if (!font)
        return;
    s = ViewLabel(s);
    float width = UI_TextWidth(s,0,font,size), height = UI_TextHeight(font,size);
    if (width > w || height > h) {
        size *= fminf(w/fmaxf(1,width),h/fmaxf(1,height));
        width = UI_TextWidth(s,0,font,size);
        height = UI_TextHeight(font,size);
    }
    float tint[4] = {1,1,1,c->alpha};
    if (align == 'c') x += (w-width)*.5f;
    if (align == 'r') x += w-width;
    UI_DrawText(s,INT_MAX,font,x,y+(h+height)*.5f,c->r.horzAlign,c->r.vertAlign,size,tint,3);
}

static int ViewRGB(const char *s, float *color)
{
    if (!s || strlen(s) != 6)
        return 0;
    for (int i = 0; i < 6; ++i)
        if (FieldDigit(s[i]) < 0)
            return 0;
    for (int i = 0; i < 3; ++i)
        color[i] = (16*FieldDigit(s[2*i])+FieldDigit(s[2*i+1]))/255.f;
    return 1;
}

static int ViewTeamColor(const ViewTeam *team, float *color)
{
    int saved = ViewRGB(team->rgb,color);
    if (saved && !team->gameColor)
        return 1;
    int allies = !strcmp(team->name,"allies");
    if (!allies && strcmp(team->name,"axis"))
        return saved;
    const char *custom = allies ? "cg_teamColorAllies" : "cg_teamColorAxis";
    const char *source = NULL;
    if (atoi(Dvar_GetVariantString("cg_teamColorCustom")) && *Dvar_GetVariantString(custom))
        source = custom;
    else if (!saved)
        source = allies ? "g_TeamColor_Allies" : "g_TeamColor_Axis";
    if (source && *Dvar_GetVariantString(source)) {
        float tint[4];
        PreviewVector(source,tint,color);
        memcpy(color,tint,3*sizeof(float));
        return 1;
    }
    return saved;
}

static void ViewIcon(const BoardCanvas *c, const char *s, float x, float y, float w, float h, int encoded)
{
    if (!s || !*s || w <= 0 || h <= 0 || strlen(s) >= 512)
        return;
    float color[] = {1,1,1,c->alpha};
    char text[512], *tail = text;
    strcpy(text,s);
    char *name = encoded ? ViewPart(&tail,'/') : text;
    if (encoded) ViewDecode(name);
    float size = fminf(w,h);
    if (name[0] == '^' && name[1] >= '0' && name[1] <= '9') {
        static const char *const codes[] = {"000000","ff4040","40ff40","ffff40","4040ff","40ffff","ff40ff","ffffff","808080","999999"};
        ViewRGB(codes[name[1]-'0'],color);
        name += 2;
    }
    if (encoded && tail) {
        size *= ViewNumber(ViewPart(&tail,'/'),100,1000,1000)*.001f;
        ViewRGB(tail,color);
    }
    if (*name == '/' || name[strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_/-")] ||
        !CL_Cod2xAllowIcon(name))
        return;
    MaterialHandle material = CL_RegisterMaterialNoMip(name,7);
    if (material)
        UI_DrawHandlePic(x+(w-size)*.5f,y+(h-size)*.5f,size,size,c->r.horzAlign,c->r.vertAlign,color,material);
}

static int ViewLayout(const BoardCanvas *c)
{
    int flexible = 0, lines = 0;
    float fixed = 0;
    for (int i = 0; i < view.columns; ++i) {
        ViewColumn *col = view.col+i;
        if (!col->shown || col->hide || col->cell >= 0)
            continue;
        fixed += col->width;
        flexible += !col->width;
        if (*col->heading && col->headingRow > lines)
            lines = col->headingRow;
    }
    float spare = fmaxf(0,c->r.w-fixed), x = c->r.x;
    float scale = fixed > c->r.w ? c->r.w/fixed : 1;
    for (int i = 0; i < view.columns; ++i) {
        ViewColumn *col = view.col+i;
        if (!col->shown || col->hide || col->cell >= 0)
            continue;
        col->x = x;
        col->width = col->width ? col->width*scale : spare/flexible;
        x += col->width;
    }
    return lines;
}

static void ViewPlayer(const BoardCanvas *c, ViewRow *r, float y, int odd)
{
    float h = c->line;
    ViewFill(c,c->r.x,y,c->r.w,h,(float[]){.7f,.78f,.85f,r->slot >= 0 && r->slot == view.local ? .28f : odd ? .055f : 0});
    for (int k = 0; k < view.layers; ++k) {
        ViewLayer *layer = view.layer+k;
        char *alpha = r->layer[k];
        if (!layer->shown || !alpha || !*alpha)
            continue;
        float color[4];
        if (!ViewRGB(ViewPart(&alpha,'.'),color))
            continue;
        float a = alpha ? ViewNumber(alpha,0,1000,300)*.001f : layer->alpha;
        int strips = layer->gradient ? 24 : 1;
        float w = c->r.w*(layer->gradient ? layer->length : 1)/strips;
        for (int i = 0; i < strips; ++i) {
            color[3] = a*(1-(float)i/strips);
            ViewFill(c,c->r.x+i*w,y,w,h,color);
        }
    }
    for (int i = 0; i < view.columns; ++i) {
        ViewColumn *col = view.col+i;
        if (!col->shown || col->hide || col->cell >= 0)
            continue;
        const char *s = r->value[i];
        for (int j = i+1; j < view.columns && (!*s || !strcmp(s,"-")); ++j)
            if (view.col[j].shown && view.col[j].cell == i && *r->value[j])
                s = r->value[j];
        if (col->icon)
            ViewIcon(c,s,col->x,y+1,col->width,h-2,1);
        else
            ViewText(c,col->x+col->margin,y,col->width-2*col->margin,h,s,col->scale,col->align);
    }
}

typedef struct {
    int first, end, slots, score[2], extra;
} RoundSection;

static void ViewRounds(const BoardCanvas *c, float y)
{
    /* A timeout occupies a tile but does not award a round. Section
       markers contribute neither a tile nor a point. */
    RoundSection section[201] = {{0}};
    int last = 0, overtime = 0;
    section[0].slots = view.halfRounds;
    for (int i = 0; i < view.eventsUsed; ++i) {
        const char *event = view.events[i];
        if (!strcmp(event, "H") || event[0] == 'O') {
            section[last].end = i;
            RoundSection *next = section + ++last;
            next->first = i+1;
            next->extra = *event == 'O' ? ++overtime : 0;
            next->slots = next->extra ? 2*ViewNumber(event+1, 0, 50, 0) : view.halfRounds;
        } else if (*event == 'T')
            ++section[last].slots;
        else {
            if (*event == '1' || *event == '2')
                ++section[last].score[*event-'1'];
        }
    }
    section[last].end = view.eventsUsed;
    if (!last && view.halfRounds) {
        section[1].first = section[1].end = view.eventsUsed;
        section[++last].slots = view.halfRounds;
    }
    int slots = 0, visible = 0, skip = 0;
    /* Keep both regulation halves and the most recent overtimes legible. */
    for (int i = last; i >= 0; --i) {
        RoundSection *part = section+i;
        int n = part->end-part->first;
        if (part->slots < n)
            part->slots = n;
        if (i > 1 && (skip || (visible+3)*36 + 3*(slots+part->slots) > c->r.w)) {
            skip = i > skip ? i : skip;
            continue;
        }
        slots += part->slots;
        ++visible;
    }
    float label = fminf(43, c->r.w*.5f/visible);
    float w = fminf(c->line,(c->r.w-visible*label)/fmaxf(1,slots));
    float x = c->r.x + (c->r.w-visible*label-slots*w)*.5f;
    for (int i = 0; i <= last; ++i) {
        if (i > 1 && i <= skip)
            continue;
        RoundSection *part = section+i;
        for (int j = 0; j < part->slots; ++j, x += w) {
            const char *event = part->first+j < part->end ? view.events[part->first+j] : "";
            int timeout = *event == 'T';
            if (timeout) ++event;
            float color[] = {.48f,.5f,.54f,*event ? .8f : .23f};
            if (*event == '1' || *event == '2') {
                int team = ViewFindTeam(view.side[*event-'1']);
                if (team < 0 || !ViewTeamColor(&view.team[team],color))
                    color[*event == '1' ? 2 : 0] = .94f;
            }
            float tile = w > 2 ? w-1 : w;
            ViewFill(c,x,y+1,tile,c->line-2,color);
            if (*event && event[1] >= 'a' && event[1] <= 'z')
                ViewIcon(c,view.icons[event[1]-'a'],x,y,tile,c->line,0);
            else if (timeout)
                ViewText(c,x,y,tile,c->line,"T",.18f,'c');
        }
        char text[48];
        snprintf(text,sizeof(text),"%d : %d",part->score[0],part->score[1]);
        ViewText(c,x,y,label,c->line*.6f,text,.2f,'c');
        if (part->extra)
            snprintf(text,sizeof(text),"OT %d",part->extra);
        const char *name = part->extra ? text : UI_SafeTranslateString(i ? "COD2X_SCOREBOARD_HALF2" : "COD2X_SCOREBOARD_HALF1");
        ViewText(c,x,y+c->line*.6f,label,c->line*.4f,name,.13f,'c');
        x += label;
    }
}

static float ViewHeader(const BoardCanvas *c, int intermission, float *bottom)
{
    float x = c->r.x+5, y = c->r.y, w = c->r.w-10, h = c->line;
    ViewText(c,x,y,w*.52f,h*1.6f,CG_Cod2xBoardText(BOARD_MODE,0),.4f,'l');
    ViewText(c,x+w*.55f,y,w*.45f,h*1.6f,CG_Cod2xBoardText(BOARD_MAP,0),.4f,'r');
    y += h*1.6f;
    *bottom -= h;
    float rule[] = {1,1,1,.4f};
    ViewFill(c,x,y,w,1,rule);
    ViewFill(c,x,*bottom,w,1,rule);
    ViewText(c,x,*bottom,w*.63f,h,CG_Cod2xBoardText(BOARD_HOST,0),.2f,'l');
    ViewText(c,x+w*.65f,*bottom,w*.35f,h,CG_Cod2xBoardText(BOARD_ADDRESS,0),.2f,'r');
    if (intermission)
        return y+3;
    const char *text = CG_Cod2xBoardText(BOARD_OBJECTIVE,0);
    FontHandle font = UI_GetFontHandle(0,.23f);
    for (int row = 0; row < 8 && font && text && *text; ++row) {
        char line[1024] = "";
        int n = 0, space = 0;
        while (text[n] && text[n] != '\n' && !(text[n] == '\\' && text[n+1] == 'n')) {
            int bytes = Cod2x_CharBytes(text+n);
            if (n+bytes >= (int)sizeof(line))
                break;
            if (text[n] == ' ')
                space = n;
            memcpy(line+n,text+n,bytes);
            line[n+bytes] = 0;
            if (n && UI_TextWidth(line,0,font,.23f) > w) {
                if (space)
                    n = space;
                break;
            }
            n += bytes;
        }
        line[n] = 0;
        ViewText(c,x,y,w,h,line,.23f,'l');
        text += n;
        while (*text == ' ' || *text == '\r') ++text;
        if (*text == '\n') ++text;
        else if (*text == '\\' && text[1] == 'n') text += 2;
        y += h;
    }
    return y+3;
}

static void ViewTabs(const BoardCanvas *c)
{
    char *s = view.copy[5];
    strcpy(s,CL_Cod2xDataText(COD2X_DATA_HISTORY,NULL));
    selection.pages = 1;
    selection.ids[0] = 0;
    I_strncpyz(selection.labels[0],UI_SafeTranslateString("CGAME_SCOREBOARD"),128);
    while (s && selection.pages < 11) {
        char *p = ViewPart(&s,'|');
        int id = ViewNumber(ViewPart(&p,','),1,INT_MAX,0);
        if (!id || !p)
            continue;
        int index = selection.pages++;
        selection.ids[index] = id;
        I_strncpyz(selection.labels[index],ViewLabel(ViewDecode(p)),128);
    }
    if (selection.pages == 1)
        return;
    float w = c->r.w/selection.pages;
    for (int i = 0; i < selection.pages; ++i) {
        float x = c->r.x+i*w;
        ViewFill(c,x,c->r.y,w-1,c->line,(float[]){.45f,.55f,.65f,selection.ids[i] == selection.snapshot ? .7f : .25f});
        ViewText(c,x+2,c->r.y,w-4,c->line,selection.labels[i],.22f,'c');
    }
}

static void ViewPaint(BoardCanvas *c, MenuControl *control, int end)
{
    int menu = control != NULL;
    float y = c->r.y, bottom = y+c->r.h;
    ViewFill(c,c->r.x,y,c->r.w,c->r.h,(float[]){.035f,.04f,.05f,.82f});
    if (menu) {
        ViewTabs(c);
        selection.count = 0;
        selection.height = c->line;
        if (selection.pages > 1)
            y += c->line;
    }
    else
        y = ViewHeader(c,end,&bottom);
    if (view.eventsUsed > 0 && y+c->line <= bottom) {
        ViewRounds(c,y);
        y += c->line;
    }
    int lines = ViewLayout(c);
    for (int i = 0; i < view.columns; ++i) {
        ViewColumn *col = view.col+i;
        if (!col->shown || col->hide || col->cell >= 0 || !*col->heading)
            continue;
        float yy = y+(col->headingRow-1)*c->line;
        if (yy+c->line > bottom) continue;
        ViewText(c,col->x+col->margin,yy,col->width-2*col->margin,c->line,col->heading,col->headingScale,col->align);
        if (col->line)
            ViewFill(c,col->x+1,yy+c->line-1,col->width-2,1,(float[]){1,1,1,.5f});
    }
    y += lines*c->line;
    for (int i = view.footers-1; i >= 0 && bottom-c->line >= y; --i) {
        char text[2048];
        PanelFormat(text,sizeof(text),ViewLabel(view.footer[i]));
        bottom -= c->line;
        ViewText(c,c->r.x+4,bottom,c->r.w-8,c->line,text,view.foot,'c');
    }
    int total = view.rows;
    for (int i = 0; i < view.teams; ++i) {
        ViewTeam *team = view.team+i;
        if (team->count || team->show == 's' || (team->show == 'p' && i < 2 && view.teams >= 2 && view.team[1-i].count))
            ++total;
        else
            team->show = 0;
    }
    int page = (int)fmaxf(1,(bottom-y)/c->line), maximum = total > page ? total-page : 0;
    if (c->offset > maximum) c->offset = maximum;
    if (menu) {
        control->page = page;
        control->maximum = maximum;
        control->scroll = c->offset;
    }
    int index = 0;
    for (int n = 0; n < view.teams && y+c->line <= bottom; ++n) {
        int i = view.position[n];
        ViewTeam *team = view.team+i;
        if (!team->count && !team->show)
            continue;
        if (index++ >= c->offset) {
            float color[] = {.36f,.42f,.48f,.63f};
            ViewTeamColor(team,color);
            ViewFill(c,c->r.x,y,c->r.w,c->line,color);
            const char *label = *team->heading ? team->heading : team->name;
            if (!*team->heading && !strcmp(team->name, "none"))
                label = CG_Cod2xBoardText(BOARD_PLAYERS,team->count);
            else if (!*team->heading && !strcmp(team->name, "spectator"))
                label = UI_SafeTranslateString("CGAME_SPECTATORS");
            else if (!*team->heading && i < 2) {
                const char *key = Dvar_GetVariantString(i ? "g_TeamName_Axis" : "g_TeamName_Allies");
                if (*key) label = UI_SafeTranslateString(key);
            }
            ViewIcon(c,team->icon,c->r.x+1,y,c->line,c->line,0);
            float pad = *team->icon ? c->line+2 : 4;
            ViewText(c,c->r.x+pad,y,c->r.w-pad-52,c->line,label,view.head,'l');
            ViewText(c,c->r.x+c->r.w-48,y,44,c->line,team->score,view.head,'r');
            y += c->line;
        }
        for (int j = 0; j < view.rows && y+c->line <= bottom; ++j) {
            ViewRow *r = view.row+j;
            if (r->team != i || index++ < c->offset)
                continue;
            ViewPlayer(c,r,y,index&1);
            if (menu && r->slot >= 0 && selection.count < 64) {
                int k = selection.count++;
                selection.row[k].y = y;
                selection.row[k].height = c->line;
                selection.row[k].slot = r->slot;
                selection.row[k].tag = r->tag;
            }
            y += c->line;
        }
    }
}

int UI_Cod2xDrawBoard(float fade, int end, int local, int offset)
{
    if (!*CL_Cod2xDataText(COD2X_DATA_BOARD,NULL) || !ViewLoad(end ? 'i' : 't',0,local))
        return 0;
    BoardCanvas canvas = {{320-view.width*.5f,24,view.width,432,0,0},fade,15,offset};
    ViewPaint(&canvas,NULL,end);
    return 1;
}

/* Only identifiers may enter a menu response. Server-provided captions and
   the values substituted into them are always drawn as plain text. */
static int ViewName(const char *s)
{
    if (!s) return 0;
    size_t n = strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789");
    return n && n < 64 && !s[n];
}

static void ViewSubstitute(const ViewRow *row, const char *label, char out[512])
{
    char saved[1024];
    I_strncpyz(saved,label,sizeof(saved));
    label = saved;
    int used = 0;
    while (*label && used < 511) {
        const char *end = *label == '{' ? strchr(label+1,'}') : NULL;
        if (end && end-label <= 64) {
            size_t len = (size_t)(end-label-1);
            for (int i = 0; i < view.columns; ++i)
                if (strlen(view.col[i].name) == len && !memcmp(view.col[i].name,label+1,len)) {
                    const char *value = ViewLabel(row->value[i]);
                    int n = Cod2x_WholeBytes(value,511-used);
                    memcpy(out+used,value,n);
                    used += n;
                    break;
                }
            label = end+1;
        } else
            out[used++] = *label++;
    }
    out[used] = 0;
}

static void ViewActions(const BoardCanvas *c)
{
    selection.total = 0;
    if (selection.slot < 0 || !ViewName(view.menu) || selection.snapshot)
        return;
    strcpy(selection.action,view.menu);
    ViewRow *row = NULL;
    for (int i = 0; i < view.rows; ++i)
        if (view.row[i].slot == selection.slot && view.row[i].tag == selection.tag)
            row = view.row+i;
    if (!row) {
        selection.slot = -1;
        return;
    }
    char common[96] = {0}, specific[96] = {0};
    char *s = view.copy[5];
    strcpy(s,CL_Cod2xDataText(COD2X_DATA_ACTION_STATES,NULL));
    while (s && *s) {
        char *f[3];
        int n = ViewSplit(ViewPart(&s,','),f,3,'.');
        if (n < 2) continue;
        int idx = ViewNumber(f[0],0,95,-1);
        if (idx < 0) continue;
        if (n == 2) common[idx] = *f[1];
        else if (ViewNumber(f[2],0,63,-1) == row->slot) specific[idx] = *f[1];
    }
    s = view.copy[6];
    strcpy(s,CL_Cod2xDataText(COD2X_DATA_ACTIONS,NULL));
    if (strcmp(ViewPart(&s,'|'),"1"))
        return;
    char *labels[96], *icons[96];
    int active = 0, number = 0;
    while (s && number < 96) {
        char *f[6];
        int n = ViewSplit(ViewPart(&s,'|'),f,6,',');
        if (n == 2 && !strcmp(f[0],"m")) {
            active = !strcmp(view.menu,f[1]);
            continue;
        }
        if (n != 6 || strcmp(f[0],"i"))
            return;
        int index = number++;
        if (!active || (*f[4] != 'a' && *f[4] != row->relation))
            continue;
        char state = specific[index] ? specific[index] : common[index] ? common[index] : *f[5];
        if (state != 'e' && state != 'd' && state != 'i')
            continue;
        char *path = ViewDecode(f[1]), *leaf = strchr(path,'/');
        if (leaf) {
            *leaf++ = 0;
            if (!ViewName(path) || (!ViewName(leaf) && strcmp(leaf,"-")))
                continue;
            if (!*selection.parent) {
                for (int j = 0; j < selection.total; ++j)
                    if (!strcmp(selection.item[j].path,path))
                        selection.item[j].submenu = 1;
                continue;
            }
            if (strcmp(path,selection.parent))
                continue;
            leaf[-1] = '/';
        } else if (*selection.parent || (!ViewName(path) && strcmp(path,"-")))
            continue;
        int k = selection.total++;
        strcpy(selection.item[k].path,path);
        selection.item[k].state = path[strlen(path)-1] == '-' ? 'i' : state;
        selection.item[k].submenu = 0;
        labels[k] = ViewDecode(f[2]);
        icons[k] = ViewDecode(f[3]);
    }
    float h = selection.height;
    selection.width = fminf(168,c->r.w);
    selection.x = fminf(selection.x,c->r.x+c->r.w-selection.width);
    selection.total = (int)fminf(selection.total,floorf(c->r.h/h));
    selection.top = fminf(selection.y,c->r.y+c->r.h-selection.total*h);
    ViewFill(c,selection.x,selection.top,selection.width,selection.total*h,(float[]){.045f,.055f,.065f,1});
    for (int j = 0; j < selection.total; ++j) {
        float y = selection.top+j*h;
        char line[512];
        ViewSubstitute(row,ViewLabel(labels[j]),line);
        BoardCanvas style = *c;
        if (selection.item[j].state == 'd') style.alpha *= .45f;
        if (selection.item[j].path[strlen(selection.item[j].path)-1] == '-') {
            ViewFill(c,selection.x+5,y+h*.5f,selection.width-10,1,(float[]){1,1,1,.35f});
            continue;
        }
        ViewIcon(&style,icons[j],selection.x,y,h,h,0);
        ViewText(&style,selection.x+h,y,selection.width-2*h,h,line,.23f,'l');
        if (selection.item[j].submenu)
            ViewText(&style,selection.x+selection.width-h,y,h,h,">",.23f,'c');
    }
}

static void ViewMenu(MenuControl *state, itemDef_t *item, float opacity)
{
    rectDef_t r = item->window.rect[0];
    if (r.w < 32 || r.h < 16 || r.w > 4096 || r.h > 4096)
        return;
    if (selection.menu != item->parent) {
        ViewClose(NULL);
        selection.menu = item->parent;
    }
    uiClientState_t client = {0};
    GetClientState(&client);
    if (!ViewLoad('m',selection.snapshot,client.clientNum)) {
        selection.snapshot = 0;
        selection.slot = -1;
        if (!ViewLoad('m',0,client.clientNum)) {
            selection.count = selection.pages = 0;
            return;
        }
    }
    MenuControl fallback = {0};
    BoardCanvas canvas = {r,opacity,15,state ? state->scroll : 0};
    ViewPaint(&canvas,state ? state : &fallback,0);
    if (state)
        ViewActions(&canvas);
}

static int ViewClick(displayContextDef_t *dc, MenuControl *control, float u, float v)
{
    const rectDef_t *r = control->item->window.rect;
    float x = r->x+u*r->w, y = r->y+v*r->h;
    if (selection.menu != control->menu)
        return 0;
    if (selection.slot >= 0) {
        if (selection.height > 0 && x >= selection.x && x < selection.x+selection.width && y >= selection.top &&
            y < selection.top+selection.height*selection.total) {
            int k = (int)((y-selection.top)/selection.height);
            if (k >= selection.total || selection.item[k].state != 'e')
                return 1;
            if (selection.item[k].submenu) {
                I_strncpyz(selection.parent,selection.item[k].path,sizeof(selection.parent));
                selection.total = 0;
                return 1;
            }
            if (ViewName(selection.action)) {
                char script[320];
                snprintf(script,sizeof(script),"scriptMenuResponse \"contextmenu:%s:%s:%d.%d\" ;",
                         selection.action,selection.item[k].path,selection.slot,selection.tag);
                Item_RunScript(dc,control->item,script);
            }
        }
        selection.slot = -1;
        return 1;
    }
    if (selection.pages > 1 && y < r->y+selection.height) {
        int page = (int)(u*selection.pages);
        if ((unsigned)page < (unsigned)selection.pages) {
            selection.snapshot = selection.ids[page];
            control->scroll = 0;
        }
        return 1;
    }
    for (int i = 0; !selection.snapshot && i < selection.count; ++i)
        if (y >= selection.row[i].y && y < selection.row[i].y+selection.row[i].height) {
            selection.slot = selection.row[i].slot;
            selection.tag = selection.row[i].tag;
            selection.x = x;
            selection.y = y;
            selection.total = 0;
            selection.parent[0] = 0;
            return 1;
        }
    return 0;
}
