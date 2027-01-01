/* The renderer consumes script values only after the tick is complete.
   Timing is in simulation ticks, including completion of spoken lines. */
#include "probe.h"
#include "overlay.h"
#include "vehicle.h"
#include "window_menu.h"
#include "window_controls.h"
#include "actor_vm.h"
#include "collision.h"
extern void AngleVectors(const float *, float *, float *, float *);
#include "find_text.h"

extern refexport_t re;
extern struct clientStatic_t cls;
extern const char *SEH_StringEd_GetString(const char *);
extern MaterialHandle CL_RegisterMaterial(const char *, int);
extern snd_alias_t *Com_PickSoundAlias(const char *);
extern int SND_PlaySoundAliasAsMaster(const snd_alias_t *, int, const float *, int, snd_alias_system_t);
extern int SND_PlaySoundAlias(const snd_alias_t *, int, const float *, int, snd_alias_system_t);
extern int ROQ_PlayCinematic(const char *, int, int, int, int, int);
extern e_status ROQ_RunCinematicFromHandle(int), ROQ_StopCinematicFromHandle(int);
extern void ROQ_DrawCinematicFromHandle(int);
extern cin_cache cinTable[];

static FontHandle font;
static MaterialHandle white;
static float sx, sy;
static const float gold[] = {1,.86f,.52f,1}, light[] = {1,1,1,1};
static unsigned warningUntil;
static int recordingSuspended;

void SpSaveWarning(unsigned tick, int suspended)
{
    warningUntil = tick + 6000 / SP_TICK_MS;
    recordingSuspended = suspended;
}

void SpOverlayInit(void)
{
    warningUntil = 0;
    recordingSuspended = 0;
    font = re.RegisterFont("fonts/normalFont", 3);
    white = CL_RegisterMaterial("white", 7);
    sx = cls.vidConfig.width / 640.f;
    sy = cls.vidConfig.height / 480.f;
}

static const char *Local(const char *text)
{
    if (!text || !*text) return "";
    const char *translated = SEH_StringEd_GetString(text);
    return translated && *translated ? translated : text;
}

static void Text(const char *text, float x, float y, float scale, const float *color, int centered)
{
    if (!font || !*text)
        return;
    char line[1024];
    if (strstr(text, "[{")) {
        snprintf(line,sizeof(line),"%s",text);
        for (char *p = line; (p = strstr(p,"[{")) != NULL; ) {
            char *end = strstr(p+2,"}]");
            if (!end) break;
            *end = 0;
            const char *key = SpBinding(p+2);
            if (!key) key = Local("KEY_UNBOUND");
            size_t n = strlen(key);
            if ((size_t)(p-line)+n+strlen(end+2) >= sizeof(line)) {
                *end = '}';
                break;
            }
            memmove(p+n,end+2,strlen(end+2)+1);
            memcpy(p,key,n);
            p += n;
        }
        text = line;
    }
    float w = re.TextWidth(text, 4096, font)*scale*sy;
    if (w > 600*sx) {
        scale *= 600*sx/w;
        w = 600*sx;
    }
    re.DrawText(text, 4096, font, x*sx - (centered ? w*.5f : 0), y*sy, scale*sy, scale*sy, color, 3);
}

static void Rect(float x, float y, float w, float h, const float *color, MaterialHandle material)
{
    if (material)
        re.DrawStretchPic(x*sx, y*sy, w*sx, h*sy, 0,0,1,1, color, material);
}

static void MenuArt(const char *name, float x, float y, float w, float h)
{
    if (name && *name && *name != '-')
        Rect(x,y,w,h,light,CL_RegisterMaterial(name,7));
}

int SpMenuRight(const char *preview)
{
    return preview && *preview && *preview != '-' ? 378 : 560;
}

void SpMenuDraw(const char *title, const char *const *labels, const char *const *values, const int *enabled, int count, int cursor,
                const char *top, const char *bottom, const char *preview)
{
    const float muted[] = {.7f,.71f,.67f,1}, selected[] = {.26f,.28f,.22f,.95f};
    const float panel[] = {.045f,.055f,.04f,.88f};
    float start = SpMenuTop(count), height = 66+30*count;
    int right = SpMenuRight(preview), picture = right < 560;
    if (picture && height < 215) height = 215;
    float y0 = (480-height)*.5f;
    MenuArt(top,0,0,640,320);
    MenuArt(bottom,0,320,640,160);
    Rect(0,0,640,480,(float[]){0,0,0,.24f},white);
    Rect(70,y0,500,height,panel,white);
    Rect(70,y0,500,2,gold,white);
    Text(Local(title),320,y0+30,.97f,gold,1);
    if (picture) {
        float w = 151, h = w*sx/sy*.75f;
        float y = fminf(240-h*.5f+20,y0+height-h-12);
        Rect(394,y-2,w+4,h+4,muted,white);
        MenuArt(preview,396,y,w,h);
    }
    for (int i = 0; i < count; ++i) {
        float y = start+30*i;
        if (i == cursor) {
            Rect(80,y,right-80,29,selected,white);
            Rect(80,y,3,29,gold,white);
        }
        const char *label = Local(labels[i]);
        float scale = .8f;
        float width = font ? re.TextWidth(label,4096,font)*scale*sy : 0;
        const char *value = values[i] ? Local(values[i]) : !enabled[i] ? Local("MENU_LOCKED") : NULL;
        float limit = (right-112-(value ? 130 : 0))*sx;
        if (width > limit) scale *= limit/width;
        Text(label,98,y+20,scale,enabled[i] <= 0 ? muted : i == cursor ? gold : light,0);
        if (value) {
            float size = .64f;
            float w = font ? re.TextWidth(value,4096,font)*size*sy : 0;
            if (w > 119*sx) size *= 119*sx/w;
            Text(value,right-70,y+20,size,i == cursor ? gold : muted,1);
        }
    }
}

static void DrawElement(const SpHud *e, unsigned tick)
{
    float rgba[] = {e->color[0], e->color[1], e->color[2], e->alpha};
    float x=e->x, y=e->y, w=e->width, h=e->height;
    if (!strcasecmp(e->horizontal,"center")) x += 320;
    if (!strcasecmp(e->horizontal,"right")) x += 640;
    if (!strcasecmp(e->vertical,"middle") || !strcasecmp(e->vertical,"center")) y += 240;
    if (!strcasecmp(e->vertical,"bottom")) y += 480;
    int center = !strcasecmp(e->alignX, "center");
    if (*e->text || *e->label) {
        const char *label = Local(e->label), *value = Local(e->text);
        char line[1024], key[64];
        if (e->boundKey && *label) {
            const unsigned char keys[4] = {e->boundKey};
            value = SpHintText(key,sizeof(key),"&&1",keys);
        }
        const char *replace = strstr(label,"&&1");
        if (replace)
            snprintf(line,sizeof(line),"%.*s%s%s",(int)(replace-label),label,value,replace+3);
        else
            snprintf(line,sizeof(line),"%s%s%s",label,*label && *value ? " " : "",value);
        float scale = e->scale*.48f;
        if (!strcasecmp(e->alignY,"middle") || !strcasecmp(e->alignY,"center")) y += 7*scale;
        if (!strcasecmp(e->alignX,"right")) x -= re.TextWidth(line,4096,font)*scale*sy/sx;
        Text(line, x, y, scale, rgba, center);
        return;
    }
    if (!*e->shader || w <= 0 || h <= 0)
        return;
    if (center) x -= w*.5f;
    if (!strcasecmp(e->alignX,"right")) x -= w;
    if (!strcasecmp(e->alignY,"middle") || !strcasecmp(e->alignY,"center")) y -= h*.5f;
    if (!strcasecmp(e->alignY,"bottom")) y -= h;
    /* Loaded materials have lowercase names, but lookup compares bytes.
       Keep the script spelling in the HUD and canonicalize both layers
       before registration so each clock frame reuses the same handles. */
    char name[sizeof(e->shader) + sizeof("needle")];
    size_t len = 0;
    for (; len < sizeof(e->shader) && e->shader[len]; ++len) {
        char ch = e->shader[len];
        name[len] = ch >= 'A' && ch <= 'Z' ? ch + ('a'-'A') : ch;
    }
    name[len] = 0;
    Rect(x,y,w,h,rgba,CL_RegisterMaterial(name,7));
    if (e->clockPeriod) {
        extern void CG_DrawRotatedPicPhysical(float,float,float,float,float,const float *,MaterialHandle);
        unsigned left = tick < e->clockEnd ? e->clockEnd-tick : 0;
        memcpy(name+len,"needle",sizeof("needle"));
        CG_DrawRotatedPicPhysical(x*sx,y*sy,w*sx,h*sy,360.f*(left%e->clockPeriod)/e->clockPeriod,
                                  rgba,CL_RegisterMaterial(name,7));
    }
}

#include "vehicle_compass.inc"

static void Objectives(const SpPresentation *ui, const SpFrame *f, int list)
{
    float y = 44;
    for (int i = 0; i < SP_OBJECTIVES; ++i) {
        const SpObjective *o = &ui->objectives[i];
        if (!*o->state || !strcmp(o->state, "invisible") || !strcmp(o->state, "empty"))
            continue;
        int current = (ui->current == i || o->additional) && strcmp(o->state, "done");
        int ping = o->ringUntil > f->state.tick;
        if (!current && !ping && !list)
            continue;
        const char *title = Local(o->text), *slot = strstr(title,"&&1");
        char line[1024];
        if (slot && *o->argument) {
            snprintf(line,sizeof(line),"%.*s%s%s",(int)(slot-title),title,o->argument,slot+3);
            title = line;
        }
        Text(title, 24, y, .63f, current ? gold : light, 0);
        y += 18;
        if ((!current && !ping) || (!o->positioned && !o->markers)) continue;
        const float *point = o->positioned ? o->location : NULL;
        if (o->entity.generation) {
            point = NULL;
            for (unsigned j = 0; j < f->count; ++j)
                if (f->poses[j].id.slot == o->entity.slot && f->poses[j].id.generation == o->entity.generation)
                    point = f->poses[j].origin;
        }
        float radius = 30;
        for (int j = 0; j < 32; ++j) {
            float a = j*(float)M_PI/16;
            Rect(55-radius*sinf(a)*sy/sx, 421-radius*cosf(a), 1, j%8 ? 1 : 3, light, white);
        }
        Text("N",55-21*cosf(f->state.player.yaw)*sy/sx,425-21*sinf(f->state.player.yaw),.45f,light,1);
        for (int k = -1; k < 32; ++k) {
            if (k >= 0 && !(o->markers & (1u<<k))) continue;
            const float *p = k < 0 ? point : o->points[k];
            if (!p) continue;
            float bearing = atan2f(p[1]-f->state.eye[1],p[0]-f->state.eye[0])-f->state.player.yaw;
            float x = 55-radius*sinf(bearing)*sy/sx, y = 421-radius*cosf(bearing);
            Rect(x-2,y-3,4,6,gold,white);
            if (ping) {
                float remaining = (o->ringUntil-f->state.tick)*SP_TICK_MS*.001f;
                float r = 4+10*(1-remaining);
                float color[4] = {gold[0],gold[1],gold[2],remaining};
                for (int j = 0; j < 32; ++j) {
                    float a = j*(float)M_PI/16;
                    Rect(x+r*cosf(a)*sy/sx,y+r*sinf(a),1.5f,1.5f,color,white);
                }
            }
        }
    }
}

/* Parse through the engine's menu reader. Only recognized training
   choices are data for the VM. Never dispatch an archive console script. */
typedef struct {
    const char *label, *reply;
    int toggle, skill;
} Choice;
typedef struct {
    const char *name, *title, *suggested[4], *current[4];
    Choice choices[4];
    int count;
} Prompt;
static Prompt prompts[4];
static Prompt *PromptFor(const char *name)
{
    static const char *names[] = {"invert_axis1","invert_axis2","moscow_skill","moscow_difficulty"};
    unsigned n = 0;
    while (n < 4 && strcmp(name,names[n])) ++n;
    if (n == 4) return NULL;
    Prompt *p = prompts+n;
    if (p->name) return p;
    extern MenuList *UI_LoadMenu(const char *,int);
    extern void String_Init(void), Menu_Setup(displayContextDef_t *);
    static displayContextDef_t dc;
    static int initialized;
    if (!initialized) {
        String_Init();
        Menu_Setup(&dc);
        initialized = 1;
    }
    char path[80];
    snprintf(path,sizeof(path),"ui/scriptmenus/%s.menu",names[n]);
    MenuList *list = UI_LoadMenu(path,3);
    if (!list) return NULL;
    for (int i = 0; i < list->menuCount; ++i) {
        menuDef_t *menu = list->menus[i];
        if (!menu->window.name || strcasecmp(menu->window.name,name)) continue;
        for (int j = 0; j < menu->itemCount; ++j) {
            itemDef_t *item = menu->items[j];
            if (!item->text || item->text[0] != '@') continue;
            const char *label = item->text+1, *action = item->action;
            if (!action) {
                if (item->dvarTest && item->enableDvar) {
                    const char *key = strpbrk(item->enableDvar,"0123");
                    if (key && !strcasecmp(item->dvarTest,"ui_moscow_rec_skill"))
                        p->suggested[*key-'0'] = label;
                    if (key && !strcasecmp(item->dvarTest,"g_gameskill"))
                        p->current[*key-'0'] = label;
                } else if (!p->title) p->title = label;
                continue;
            }
            const char *reply = SpFindText(action,"\"scriptmenuresponse\"");
            if (!reply) continue;
            Choice c = {.label = label};
            if (n < 2) {
                c.toggle = SpFindText(action,"\"toggle ui_mousepitch\"") != NULL;
                c.reply = c.toggle ? "try_invert" : "accept_normal";
            } else if (n == 2) {
                c.reply = !strcasecmp(label,"MENU_YES") ? "yes" : "no";
            } else {
                static const char *skills[] = {"difficultyeasy","difficultymedium","difficultyhard","difficultyfu"};
                for (int k = 0; k < 4; ++k)
                    if (SpFindText(action,skills[k])) c.skill = k+1;
                if (!c.skill) return NULL;
                c.reply = "choose_skill";
            }
            char expected[64];
            snprintf(expected,sizeof(expected),"\"scriptmenuresponse\" \"%s\"",c.reply);
            if (strncasecmp(reply,expected,strlen(expected))) return NULL;
            int k = c.skill ? c.skill-1 : !strcasecmp(label,"MENU_NO");
            if (p->choices[k].reply) return NULL;
            p->choices[k] = c;
            p->count++;
        }
    }
    if (!p->title || p->count != (n == 3 ? 4 : 2)) return NULL;
    p->name = names[n];
    fprintf(stderr,"Loaded %s with %d replies\n",path,p->count);
    return p;
}

int SpPromptHit(SpPresentation *ui, int x, int y)
{
    Prompt *p = PromptFor(ui->menu);
    if (!p || y < 263 || y >= 295) return -1;
    for (int k = 0; k < p->count; ++k)
        if (fabsf(x - (320+(k-(p->count-1)*.5f)*115)) < 56)
            return p->count == 2 ? k : k+2;
    return -1;
}

int SpMenuInput(SpPresentation *ui, int key)
{
    Prompt *p = PromptFor(ui->menu);
    if (!p) {
        fprintf(stderr,"Cannot read training menu %s\n",ui->menu);
        return 0;
    }
    if (key < 0 || (key < 2) != (p->count == 2)) return 1;
    int k = key < 2 ? key : key-2;
    if (k >= p->count) return 0;
    Choice c = p->choices[k];
    if (c.toggle) ui->inverted = !ui->inverted;
    if (c.skill) ui->skill = c.skill-1;
    snprintf(ui->reply,sizeof(ui->reply),"%s",c.reply);
    return 1;
}

static void DrawPrompt(SpPresentation *ui)
{
    Prompt *p = PromptFor(ui->menu);
    if (!p) return;
    const float shade[] = {.04f,.04f,.03f,.90f};
    Rect(80,161,480,158,shade,white);
    Text(Local(p->title),320,202,.78f,light,1);
    Text(Local(p->suggested[ui->recommended]),320,226,.68f,light,1);
    Text(Local(p->current[ui->skill]),320,246,.68f,light,1);
    for (int k = 0; k < p->count; ++k) {
        char label[144];
        snprintf(label,sizeof(label),"[%c]  %s",p->count == 2 ? "YN"[k] : '1'+k,Local(p->choices[k].label));
        Text(label,320+(k-(p->count-1)*.5f)*115,283,.7f,gold,1);
    }
}

static void LookAt(SpWorld *w, const SpClock *s)
{
    float forward[3], to[3];
    AngleVectors(s->viewAngles,forward,NULL,NULL);
    for (int i = 0; i < 3; i++) to[i] = s->eye[i]+forward[i]*512;
    SpId player = w->host->entities[0].pose.id;
    SpRayHit hit = {.fraction=1};
    SpTraceSoldiers(&hit,s->eye,to,player);
    if (!hit.surface.generation) return;
    SpRecord *record = w->records+hit.surface.slot;
    const char *name = SpRead(record,"lookatname");
    if (!name || !*name || SpLine(w,s->eye,to,player).fraction < hit.fraction) return;
    Text(Local(name),320,278,.63f,gold,1);
    Text(Local(SpRead(record,"lookatrole")),320,295,.53f,light,1);
}

static const char *subtitle;
static unsigned subtitleEnd;

static void Subtitle(unsigned tick, int presentation)
{
    if (!font || !subtitle || tick >= subtitleEnd) return;
    if (!SpShowSubtitles()) return;
    char copy[2048], *lines[8];
    snprintf(copy,sizeof(copy),"%s",Local(subtitle));
    int count = 0;
    float width = presentation ? 530 : 400;
    float scale = presentation ? .72f : .8f;
    for (char *p = copy; *p && count < 8; ) {
        lines[count++] = p;
        char *end = p, *space = NULL;
        while (*end && *end != '\n') {
            end += strcspn(end," \n");
            char save = *end;
            *end = 0;
            int wide = re.TextWidth(p,4096,font)*scale*sy > width*sx;
            *end = save;
            if (wide && space) {
                end = space;
                break;
            }
            if (save != ' ') break;
            space = end++;
        }
        if (!*end) break;
        *end = 0;
        p = end+1;
    }
    for (int i = 0; i < count; ++i) {
        float y = 453-20*(count-1-i);
        if (!presentation && *lines[i]) {
            /* Keep dialogue readable against bright sky and snow. */
            float w = fminf(600,re.TextWidth(lines[i],4096,font)*scale*sy/sx);
            Rect(320-w*.5f-5,y-14,w+10,20,(float[]){0,0,0,.62f},white);
        }
        Text(lines[i],320,y,scale,light,1);
    }
}

void SpOverlayDraw(SpMission *mission, const SpFrame *f, int list, int presentation)
{
    SpPresentation *ui = &mission->display;
    const SpHud *ordered[SP_HUD];
    int count = 0;
    for (int i = 0; i < SP_HUD; ++i) {
        const SpHud *e = &ui->hud[i];
        if (!e->used || e->alpha <= 0) continue;
        int j = count++;
        while (j > 0 && ordered[j-1]->sort > e->sort) {
            ordered[j] = ordered[j-1];
            --j;
        }
        ordered[j] = e;
    }
    for (int i = 0; i < count; ++i)
        DrawElement(ordered[i], f->state.tick);
    char hintText[1024];
    if (ui->hintUntil > f->state.tick)
        Text(SpHintText(hintText,sizeof(hintText),Local(ui->hint),ui->hintKeys),320,365,.65f,light,1);
    if (presentation) {
        Subtitle(f->state.tick,1);
        return;
    }
    if (f->state.tick < warningUntil) {
        const float shade[] = {0,0,0,.8f};
        Rect(90,63,460,26,shade,white);
        Text(recordingSuspended ? "Saving stopped. Restart the mission to save again." :
             "Couldn't save this checkpoint.",320,81,.65f,gold,1);
    }
    if (mission->world->bodies[0].dead) {
        const float red[] = {.35f,0,0,.7f};
        Rect(0,0,640,480,red,white);
        return;
    }
    if (*ui->menu) {
        DrawPrompt(ui);
        return;
    }
    if (!list) {
        LookAt(mission->world,&f->state);
        const char *hint = SpUseHint(mission->world);
        if (hint) Text(SpHintText(hintText,sizeof(hintText),Local(hint),NULL),320,325,.65f,light,1);
        /* Leave the lower corners free for the compass and ammunition. */
        Subtitle(f->state.tick,0);
    }
    VehicleCompass(mission->world, f);
    Objectives(ui, f, list);
    const SpInventory *inv = &mission->inventory;
    int mounted = SpPlayerAtGun(mission->world);
    if (inv->current && !inv->disabled && !mounted) {
        const SpWeapon *w = &inv->items[inv->current];
        char ammo[64];
        snprintf(ammo,sizeof(ammo),"%d  /  %d",w->clip,w->reserve);
        Text(ammo,584,444,.68f,light,1);
    }
    if (mounted || (inv->current && !inv->disabled && !inv->aiming)) {
        Rect(314,239.5f,4,1,light,white);
        Rect(322,239.5f,4,1,light,white);
        Rect(319.5f,232,1,5,light,white);
        Rect(319.5f,243,1,5,light,white);
    }
}

extern void SND_SetEnvironmentEffects(int, const char *, float, float, int);
extern void SND_DeactivateEnvironmentEffects(int, int);
int SpPlaySounds(SpMission *mission, uint16_t *delays, int replay)
{
    static unsigned applied[2], musicSerial;
    const SpPresentation *ui = &mission->display;
    if (!replay && ui->musicSerial != musicSerial) {
        extern void SND_PlayMusicAlias(const snd_alias_t *, snd_alias_system_t);
        extern void SND_StopMusic(int);
        if (*ui->music) {
            const snd_alias_t *alias = Com_PickSoundAlias(ui->music);
            if (!alias) {
                fprintf(stderr,"Missing campaign music alias %s\n",ui->music);
                return 0;
            }
            SND_PlayMusicAlias(alias,SASYS_CGAME);
        } else SND_StopMusic(ui->musicFadeMs);
        musicSerial = ui->musicSerial;
    }
    for (int i = 0; i < 2; ++i) {
        const SpReverb *e = mission->display.reverb+i;
        if (replay || applied[i] == e->serial) continue;
        applied[i] = e->serial;
        if (*e->room) SND_SetEnvironmentEffects(i+1,e->room,e->dry,e->wet,e->fadeMs);
        else SND_DeactivateEnvironmentEffects(i+1,e->fadeMs);
        fprintf(stderr,"Reverb %d %s %u ms\n",i+1,*e->room ? e->room : "off",e->fadeMs);
    }
    SpHost *h = mission->world->host;
    /* The mixer retires a spatial loop when we stop refreshing its
       entity. Hidden models can still emit sound, including a charge
       placed in place of its original use hint. */
    for (unsigned i = 0; !replay && i < h->count; ++i) {
        const SpPose *pose = &h->entities[i].pose;
        if (!pose->id.generation) continue;
        const char *name = SpRead(mission->world->records+i,"loopsound");
        if (!name || !*name) continue;
        const snd_alias_t *alias = Com_PickSoundAlias(name);
        if (!alias || !(alias->flags & 1)) continue;
        SND_PlaySoundAlias(alias,i,pose->origin,0,SASYS_CGAME);
        if (getenv("COD2_CAMPAIGN_TRACE") && !(h->state.tick%20))
            fprintf(stderr,"Loop %s tick %u source %u\n",name,h->state.tick,i);
    }
    for (int i = 0; i < SP_SOUNDS; ++i) {
        SpSound *sound = mission->display.sounds+i;
        int queued = sound->source.generation && !sound->due;
        SpEntity *e = queued ? SpResolve(h, sound->source) : NULL;
        if (replay) {
            /* Pitch variation and busy channels can change the mixer's
               answer. Never play historical cues into the new session. */
            if (!!delays[i] != !!(e && *sound->notify)) return 0;
            if (delays[i]) sound->due = h->state.tick + delays[i];
            else if (queued) *sound = (SpSound){0};
            continue;
        }
        if (!queued) continue;
        if (!e) {
            *sound = (SpSound){0};
            continue;
        }
        const snd_alias_t *alias = Com_PickSoundAlias(sound->alias);
        const float *origin = sound->source.slot ? e->pose.origin : h->state.eye;
        int ms = !alias ? 0 : sound->master ?
            SND_PlaySoundAliasAsMaster(alias,sound->source.slot,origin,0,SASYS_CGAME) :
            SND_PlaySoundAlias(alias,sound->source.slot,origin,0,SASYS_CGAME);
        fprintf(stderr, "Sound %s tick %u duration %d ms\n", sound->alias, h->state.tick, ms);
        if (ms > 0 && alias && alias->pszSubtitle && *alias->pszSubtitle) {
            subtitle = alias->pszSubtitle;
            subtitleEnd = h->state.tick + (ms+SP_TICK_MS-1)/SP_TICK_MS;
            fprintf(stderr,"Subtitle tick %u until %u localized %d\n",h->state.tick,
                    subtitleEnd,strcmp(Local(subtitle),subtitle) != 0);
        }
        if (!*sound->notify)
            *sound = (SpSound){0};
        else if (ms > 0)
            sound->due = h->state.tick + (ms+SP_TICK_MS-1)/SP_TICK_MS;
        else if (alias) {
            /* The mixer can decline a distant sound or a busy channel.
               There is no active voice to wait on. Deliver completion at
               the next script boundary, never from inside the renderer. */
            float d = hypotf(hypotf(origin[0]-h->state.eye[0],origin[1]-h->state.eye[1]),
                             origin[2]-h->state.eye[2]);
            fprintf(stderr,"No playback %s at %.1f (range %.1f)\n",sound->alias,d,alias->fDistMax);
            sound->due = h->state.tick+1;
        } else
            return 0;
        if (delays && sound->due) {
            unsigned ticks = sound->due - h->state.tick;
            if (ticks > UINT16_MAX) return 0;
            delays[i] = (uint16_t)ticks;
        }
    }
    return 1;
}

static int filmStart, filmTime;

int SpFilmMilliseconds(void)
{
    return filmTime;
}

/* Return 1 during playback, 0 at the requested transition, -1 on failure. */
int SpFilm(SpPresentation *ui, int skip, int check, int draw)
{
    static int handle = -1;
    static long decoded;
    if (handle < 0) {
        decoded = 0;
        filmTime = 0;
        filmStart = cls.realtime;
        handle = ROQ_PlayCinematic(ui->movie, 0,0,640,480,0);
        if (handle < 0) return -1;
        fprintf(stderr, "Film %s opened\n", ui->movie);
    }
    if (skip) ROQ_StopCinematicFromHandle(handle);
    else {
        /* A 50 ms tick can span two pictures. Observe each decode before
           a subsequent read at EOF clears the decoder's frame counter. */
        int elapsed = cls.realtime-filmStart;
        long fps = cinTable[handle].roqFPS;
        if (fps < 1 || fps > 1000) return -1;
        do {
            int step = 1000/fps;
            filmTime = filmTime+step < elapsed ? filmTime+step : elapsed;
            e_status status = ROQ_RunCinematicFromHandle(handle);
            if (status == FMV_EOF || status == FMV_IDLE) break;
            if (cinTable[handle].numQuads > decoded)
                decoded = cinTable[handle].numQuads;
            if (filmTime == elapsed) {
                if (check) fprintf(stderr,"Picture %d frame %ld fps %ld sound %d\n",
                                   elapsed,decoded,fps,cinTable[handle].sound);
                if (draw) ROQ_DrawCinematicFromHandle(handle);
                return 1;
            }
        } while (filmTime < elapsed);
    }
    fprintf(stderr, "Film %s %s decoded %ld\n", ui->movie, skip ? "skipped" : "ended", decoded);
    handle = -1;
    return skip || decoded > 0 ? 0 : -1;
}
