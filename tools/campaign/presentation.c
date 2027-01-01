#include "probe.h"
#include "mission.h"
#include "presentation.h"
#include "controls.h"
#include "calls_sound.h"
#include <strings.h>

extern void Scr_SetClassMap(int), Scr_AddClassField(int, const char *, unsigned);
extern int Scr_GetInt(unsigned), Scr_GetType(unsigned);
extern unsigned Scr_GetNumParam(void);
extern float Scr_GetFloat(unsigned);
extern const char *Scr_GetString(unsigned), *Scr_GetIString(unsigned);
extern void Scr_AddFloat(float), Scr_AddInt(int), Scr_AddBool(int), Scr_AddString(const char *);
extern void Scr_GetVector(unsigned, float *), Scr_AddVector(const float *);
extern void Scr_AddEntityNum(int, int), Scr_FreeEntityNum(int, int);
extern scr_entref_t Scr_GetEntityRef(unsigned);

#define REVERB_FIELDS(n) \
    SP_FIELD(SpPresentation, reverb[n].room, "string64"), \
    SP_FIELD(SpPresentation, reverb[n].dry, "f32"), SP_FIELD(SpPresentation, reverb[n].wet, "f32"), \
    SP_FIELD(SpPresentation, reverb[n].serial, "u32"), SP_FIELD(SpPresentation, reverb[n].fadeMs, "u32")
#define QUAKE_FIELDS(n) \
    SP_FIELD(SpPresentation, quakes[n].tick, "u32"), SP_FIELD(SpPresentation, quakes[n].origin, "vec3"), \
    SP_FIELD(SpPresentation, quakes[n].scale, "f32"), SP_FIELD(SpPresentation, quakes[n].ms, "f32"), \
    SP_FIELD(SpPresentation, quakes[n].radius, "f32")
const SpField spRumbleFields[] = {
    SP_FIELD(SpRumble, def, "u32"), SP_FIELD(SpRumble, tick, "u32"),
    SP_FIELD(SpRumble, loop, "bool"), SP_FIELD(SpRumble, source, "slot+generation"),
    SP_FIELD(SpRumble, origin, "vec3"), {0}
};
const SpField spTracerFields[] = {
    SP_FIELD(SpTracer, began, "u32"), SP_FIELD(SpTracer, from, "vec3"), SP_FIELD(SpTracer, to, "vec3"), {0}
};
const SpField spPresentationFields[] = {
    SP_FIELD(SpPresentation, sunOverride, "bool"), SP_FIELD(SpPresentation, sunColor, "vec3"),
    SP_FIELD(SpPresentation, kickStart, "u32"), SP_FIELD(SpPresentation, kickPitch, "f32"),
    SP_FIELD(SpPresentation, kickRoll, "f32"),
    SP_FIELD(SpPresentation, shock, "u32"), SP_FIELD(SpPresentation, shockStart, "u32"),
    SP_FIELD(SpPresentation, shockTicks, "u32"), SP_FIELD(SpPresentation, shockSerial, "u32"),
    SP_FIELD(SpPresentation, tracerCount, "u32"), SP_FIELD(SpPresentation, tracers, "tracer[]"),
    SP_FIELD(SpPresentation, rumbles, "rumble[]"),
    QUAKE_FIELDS(0), QUAKE_FIELDS(1), QUAKE_FIELDS(2), QUAKE_FIELDS(3),
    SP_FIELD(SpPresentation, blends, "blend[]"),
    SP_FIELD(SpPresentation, music, "string128"), SP_FIELD(SpPresentation, musicSerial, "u32"),
    SP_FIELD(SpPresentation, musicFadeMs, "u32"),
    REVERB_FIELDS(0), REVERB_FIELDS(1),
    SP_FIELD(SpPresentation, hud, "element[]"), SP_FIELD(SpPresentation, objectives, "objective[]"),
    SP_FIELD(SpPresentation, sounds, "sound[]"), SP_FIELD(SpPresentation, current, "i32"),
    SP_FIELD(SpPresentation, skip, "bool"), SP_FIELD(SpPresentation, menu, "string48"),
    SP_FIELD(SpPresentation, reply, "string48"), SP_FIELD(SpPresentation, inverted, "bool"),
    SP_FIELD(SpPresentation, skill, "i32"), SP_FIELD(SpPresentation, recommended, "i32"),
    SP_FIELD(SpPresentation, blur, "f32"), SP_FIELD(SpPresentation, blurFrom, "f32"),
    SP_FIELD(SpPresentation, blurTo, "f32"), SP_FIELD(SpPresentation, blurStart, "u32"),
    SP_FIELD(SpPresentation, blurTicks, "u32"),
    SP_FIELD(SpPresentation, hintUntil, "u32"), SP_FIELD(SpPresentation, hint, "string512"),
    SP_FIELD(SpPresentation, transition, "bool"), SP_FIELD(SpPresentation, movie, "string96"), SP_FIELD(SpPresentation, nextMap, "string96"), {0}
};
const SpField spHudFields[] = {
    SP_FIELD(SpHud, used, "bool"), SP_FIELD(SpHud, foreground, "bool"),
    SP_FIELD(SpHud, x, "f32"), SP_FIELD(SpHud, y, "f32"), SP_FIELD(SpHud, width, "f32"),
    SP_FIELD(SpHud, height, "f32"), SP_FIELD(SpHud, scale, "f32"), SP_FIELD(SpHud, sort, "f32"),
    SP_FIELD(SpHud, color, "vec3"), SP_FIELD(SpHud, alpha, "f32"), SP_FIELD(SpHud, from, "f32"),
    SP_FIELD(SpHud, target, "f32"), SP_FIELD(SpHud, start, "u32"), SP_FIELD(SpHud, duration, "u32"),
    SP_FIELD(SpHud, clockEnd, "u32"), SP_FIELD(SpHud, clockPeriod, "u32"),
    SP_FIELD(SpHud, moveStart, "u32"), SP_FIELD(SpHud, moveTicks, "u32"),
    SP_FIELD(SpHud, scaleStart, "u32"), SP_FIELD(SpHud, scaleTicks, "u32"),
    SP_FIELD(SpHud, moveFrom, "vec2"), SP_FIELD(SpHud, moveTo, "vec2"),
    SP_FIELD(SpHud, scaleFrom, "vec2"), SP_FIELD(SpHud, scaleTo, "vec2"),
    SP_FIELD(SpHud, alignX, "string16"), SP_FIELD(SpHud, alignY, "string16"),
    SP_FIELD(SpHud, horizontal, "string20"), SP_FIELD(SpHud, vertical, "string20"),
    SP_FIELD(SpHud, font, "string24"), SP_FIELD(SpHud, shader, "string128"),
    SP_FIELD(SpHud, text, "string512"), SP_FIELD(SpHud, label, "string512"), {0}
};
const SpField spObjectiveFields[] = {
    SP_FIELD(SpObjective, state, "string16"), SP_FIELD(SpObjective, text, "string512"),
    SP_FIELD(SpObjective, argument, "string64"),
    SP_FIELD(SpObjective, icon, "string96"), SP_FIELD(SpObjective, location, "vec3"),
    SP_FIELD(SpObjective, ringUntil, "u32"),
    SP_FIELD(SpObjective, additional, "bool"), SP_FIELD(SpObjective, markers, "mask"),
    SP_FIELD(SpObjective, points, "vec3[32]"),
    SP_FIELD(SpObjective, positioned, "bool"), SP_FIELD(SpObjective, entity, "slot+generation"), {0}
};
const SpField spBlendFields[] = {
    SP_FIELD(SpBlend, source, "slot+generation"), SP_FIELD(SpBlend, low, "string128"),
    SP_FIELD(SpBlend, high, "string128"), SP_FIELD(SpBlend, amount, "f32"), {0}
};
const SpField spSoundFields[] = {
    SP_FIELD(SpSound, source, "slot+generation"), SP_FIELD(SpSound, alias, "string128"),
    SP_FIELD(SpSound, notify, "string128"), SP_FIELD(SpSound, due, "u32"),
    SP_FIELD(SpSound, master, "bool"), {0}
};
static SpPresentation *ui;
static SpHost *host;
static const char *const names[] = {"x", "y", "fontscale", "sort", "alpha", "color", "foreground",
                                   "alignx", "aligny", "horzalign", "vertalign", "font", "label"};
static void Store(char *out, size_t size, const char *text)
{
    if (strlen(text) >= size)
        Failure("display-string", (unsigned)size);
    strcpy(out, text);
}
#define STORE(field, text) Store(field, sizeof(field), text)
static const char *Text(unsigned index)
{
    return Scr_GetType(index) == 3 ? Scr_GetIString(index) : Scr_GetString(index);
}
void MissionPresentation(SpPresentation *data, SpHost *h)
{
    ui = data;
    host = h;
    CallsObjectivesStart(ui,host);
    CallsShockStart(ui,host);
    CallsSunStart(ui);
    CallsTracersStart(ui,host);
    CallsRumbleStart(ui,host);
    CallsShakeStart(ui,host);
    ui->current = -1;
    ui->skill = 1;
    Scr_SetClassMap(1);
    for (unsigned i = 0; i < sizeof(names)/sizeof(*names); ++i)
        Scr_AddClassField(1, names[i], i);
}

static SpHud *Element(int n)
{
    if ((unsigned)n >= SP_HUD || !ui->hud[n].used)
        Failure("hud-element", n);
    return ui->hud+n;
}
static void NewHud(void)
{
    for (int i = 0; i < SP_HUD; ++i) {
        if (ui->hud[i].used) continue;
        ui->hud[i] = (SpHud){.used=1, .alpha=1, .color={1,1,1}, .scale=1};
        Scr_AddEntityNum(i, 1);
        return;
    }
    Failure("hud-limit", SP_HUD);
}
void MissionHudField(int n, int field, int set)
{
    SpHud *e = Element(n);
    float *scalars[] = {&e->x, &e->y, &e->scale, &e->sort, &e->alpha};
    if (field >= 0 && field <= 4) {
        if (!set) Scr_AddFloat(*scalars[field]);
        else if (field <= 1 && e->moveTicks && e->moveStart == host->state.tick)
            e->moveTo[field] = Scr_GetFloat(0);
        else if (field == 4 && e->duration && e->start == host->state.tick)
            e->target = Scr_GetFloat(0);
        else {
            *scalars[field] = Scr_GetFloat(0);
            if (field == 4) e->duration = 0;
            if (field <= 1) e->moveTicks = 0;
        }
    } else if (field == 5) {
        if (set) {
            if (e->start != host->state.tick) e->colorTicks = 0;
            Scr_GetVector(0, e->color);
        } else Scr_AddVector(e->color);
    } else if (field == 6) {
        if (set) e->foreground = Scr_GetInt(0);
        else Scr_AddBool(e->foreground);
    } else if (field == 12) {
        if (set) STORE(e->label, Scr_GetType(0) ? Text(0) : "");
        else if (*e->label) Scr_AddString(e->label);
    } else {
        char *values[] = {e->alignX, e->alignY, e->horizontal, e->vertical, e->font};
        size_t sizes[] = {sizeof(e->alignX), sizeof(e->alignY), sizeof(e->horizontal), sizeof(e->vertical), sizeof(e->font)};
        if (field < 7 || field > 11) Failure("hud-field", field);
        if (set) Store(values[field-7], sizes[field-7], Scr_GetString(0));
        else Scr_AddString(values[field-7]);
    }
}
static SpHud *Hud(scr_entref_t ref)
{
    if (ref.classnum != 1) Stop("method expected-hudelem");
    return Element(ref.entnum);
}
static void Destroy(scr_entref_t ref)
{
    Hud(ref)->used = 0;
    Scr_FreeEntityNum(ref.entnum, 1);
}
static void SetText(scr_entref_t ref)
{
    SpHud *e = Hud(ref);
    e->clockPeriod = 0;
    STORE(e->text, Text(0));
    e->boundKey = Scr_GetType(0) == 3 ? SpScriptKey(e->text) : 0;
    e->shader[0] = 0;
}
static void SetShader(scr_entref_t ref)
{
    SpHud *e = Hud(ref);
    e->scaleTicks = e->clockPeriod = 0;
    STORE(e->shader, Scr_GetString(0));
    e->boundKey = 0;
    e->text[0] = 0;
    if (Scr_GetNumParam() >= 3) {
        e->width = Scr_GetFloat(1);
        e->height = Scr_GetFloat(2);
    }
    printf("shader %u %s\n", host->state.tick, e->shader);
}
static unsigned Ticks(unsigned arg)
{
    float seconds = Scr_GetFloat(arg);
    if (!(seconds >= 0 && seconds <= 3600)) Failure("hud-time",arg);
    return (unsigned)ceilf(seconds*20);
}
/* A text countdown uses the saved clock without a dial shader. Round
   remaining time up to whole seconds as in CG_FormatTimerString. */
static void TimerText(SpHud *e)
{
    unsigned now = host->state.tick;
    unsigned left = now < e->clockEnd ? e->clockEnd-now : 0;
    if (*e->text && left % e->clockPeriod) return;
    unsigned seconds = (left+e->clockPeriod-1)/e->clockPeriod;
    if (seconds >= 3600)
        snprintf(e->text,sizeof(e->text),"%u:%02u:%02u",seconds/3600,seconds/60%60,seconds%60);
    else
        snprintf(e->text,sizeof(e->text),"%u:%02u",seconds/60,seconds%60);
    if (!left) e->clockPeriod = 0;
    printf("timer %u %s\n",now,e->text);
}
static void Timer(scr_entref_t ref)
{
    SpHud *e = Hud(ref);
    if (Scr_GetNumParam() != 1) Failure("timer-arguments",ref.entnum);
    unsigned ticks = Ticks(0);
    if (!ticks) Failure("timer-duration",ref.entnum);
    e->clockEnd = host->state.tick+ticks;
    e->clockPeriod = 1000/SP_TICK_MS;
    e->boundKey = 0;
    e->text[0] = e->shader[0] = 0;
    TimerText(e);
}
static void Clock(scr_entref_t ref)
{
    SpHud *e = Hud(ref);
    e->clockEnd = host->state.tick + Ticks(0);
    e->clockPeriod = Ticks(1);
    if (!e->clockPeriod) Failure("clock-period",ref.entnum);
    STORE(e->shader,Scr_GetString(2));
    e->boundKey = 0;
    e->text[0] = 0;
    e->width = Scr_GetFloat(3);
    e->height = Scr_GetFloat(4);
    printf("clock %u %u %s\n",host->state.tick,e->clockEnd,e->shader);
}
static void MoveHud(scr_entref_t ref)
{
    SpHud *e = Hud(ref);
    e->moveStart = host->state.tick;
    e->moveTicks = Ticks(0);
    e->moveFrom[0] = e->moveTo[0] = e->x;
    e->moveFrom[1] = e->moveTo[1] = e->y;
}
static void ScaleHud(scr_entref_t ref)
{
    SpHud *e = Hud(ref);
    e->scaleStart = host->state.tick;
    e->scaleTicks = Ticks(0);
    e->scaleFrom[0] = e->width;
    e->scaleFrom[1] = e->height;
    e->scaleTo[0] = Scr_GetFloat(1);
    e->scaleTo[1] = Scr_GetFloat(2);
    if (!e->scaleTicks) {
        e->width = e->scaleTo[0];
        e->height = e->scaleTo[1];
    }
}
static void Fade(scr_entref_t ref)
{
    SpHud *e = Hud(ref);
    SpHudColor(e,host->state.tick,e->colorFrom);
    e->start = host->state.tick;
    e->colorTicks = e->duration = Ticks(0);
    e->from = e->target = e->alpha;
}
static void Environment(scr_entref_t ref, int enable)
{
    const char *name = Scr_GetString(0);
    int index = !strcasecmp(name,"snd_enveffectsprio_level") ? 0 :
                !strcasecmp(name,"snd_enveffectsprio_shellshock") ? 1 : -1;
    if (ref.classnum || ref.entnum || index < 0) Stop("method reverb-priority");
    SpReverb *effect = ui->reverb+index;
    unsigned count = Scr_GetNumParam(), fade = enable ? 4 : 1;
    float seconds = count > fade ? Scr_GetFloat(fade) : 0;
    float dry = enable && count > 2 ? Scr_GetFloat(2) : 1;
    float wet = enable && count > 3 ? Scr_GetFloat(3) : 0;
    if (!isfinite(seconds) || seconds < 0 || seconds > 3600 ||
        !isfinite(dry) || !isfinite(wet)) Failure("reverb",count);
    STORE(effect->room,enable ? Scr_GetString(1) : "");
    effect->dry = dry;
    effect->wet = wet;
    effect->fadeMs = (unsigned)roundf(seconds*1000);
    ++effect->serial;
}
static void Reverb(scr_entref_t ref) { Environment(ref,1); }
static void Deactivate(scr_entref_t ref) { Environment(ref,0); }

static void OpenMenu(scr_entref_t ref)
{
    const char *name = Scr_GetString(0);
    if (ref.entnum || ref.classnum || (strcmp(name,"invert_axis1") && strcmp(name,"invert_axis2") &&
        strcmp(name,"moscow_skill") && strcmp(name,"moscow_difficulty"))) {
        fprintf(stderr,"Unsupported campaign menu %s\n",name);
        Stop("method openmenu");
    }
    STORE(ui->menu,name);
    ui->reply[0] = 0;
    printf("Menu %s tick %u\n",name,host->state.tick);
}
static void Blur(void)
{
    float radius = Scr_GetFloat(0), seconds = Scr_GetFloat(1);
    if (!(radius >= 0 && radius <= 128 && seconds >= 0 && seconds <= 3600))
        Failure("blur",0);
    ui->blurFrom = ui->blur;
    ui->blurTo = radius;
    ui->blurStart = host->state.tick;
    ui->blurTicks = (unsigned)ceilf(seconds*20);
    if (!ui->blurTicks) ui->blur = radius;
}
static void Tween(unsigned start, unsigned *ticks, const float *from, const float *to, float *x, float *y)
{
    if (!*ticks) return;
    unsigned elapsed = host->state.tick-start;
    float t = fminf(1,(float)elapsed / (float)*ticks);
    *x = from[0]+t*(to[0]-from[0]);
    *y = from[1]+t*(to[1]-from[1]);
    if (elapsed >= *ticks) *ticks = 0;
}
void MissionFades(void)
{
    CallsShockTick();
    if (ui->blurTicks) {
        unsigned elapsed = host->state.tick-ui->blurStart;
        float t = fminf(1,(float)elapsed/ui->blurTicks);
        ui->blur = ui->blurFrom + t*(ui->blurTo-ui->blurFrom);
        if (elapsed >= ui->blurTicks) ui->blurTicks = 0;
    }
    for (int i = 0; i < SP_HUD; ++i) {
        SpHud *e = &ui->hud[i];
        if (!e->used) continue;
        if (e->clockPeriod && !*e->shader) TimerText(e);
        Tween(e->moveStart,&e->moveTicks,e->moveFrom,e->moveTo,&e->x,&e->y);
        Tween(e->scaleStart,&e->scaleTicks,e->scaleFrom,e->scaleTo,&e->width,&e->height);
        if (!e->duration) continue;
        unsigned elapsed = host->state.tick - e->start;
        if (elapsed >= e->duration) {
            e->alpha = e->target;
            e->duration = 0;
        } else
            e->alpha = e->from + (e->target-e->from) * ((float)elapsed/e->duration);
    }
}
static void Hint(void)
{
    ui->hintStyle = 1;
    STORE(ui->hint, Text(0));
    for (unsigned i = 0; i < 4; ++i)
        ui->hintKeys[i] = i+1 < Scr_GetNumParam() && Scr_GetType(i+1) == 3 ?
                          SpScriptKey(Scr_GetIString(i+1)) : 0;
    ui->hintUntil = host->state.tick + 60;
}
static void BoldHint(void)
{
    Hint();
    ui->hintStyle = 2;
}

static void BoldHintPlayer(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum) Stop("method nonplayer-hint");
    BoldHint();
}

static void HintPlayer(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum) Stop("method nonplayer-hint");
    Hint();
}
static int ObjectiveIndex(void)
{
    int i = Scr_GetInt(0);
    if ((unsigned)i >= SP_OBJECTIVES) Failure("objective-index", i);
    return i;
}
static void Position(SpObjective *obj, unsigned n)
{
    obj->positioned = 1;
    obj->entity = (SpId){0};
    if (Scr_GetType(n) == 4) {
        Scr_GetVector(n, obj->location);
        /* As with an indexed marker, the zero vector clears the point. */
        obj->positioned = obj->location[0] || obj->location[1] || obj->location[2];
    } else {
        scr_entref_t ref = Scr_GetEntityRef(n);
        if (ref.classnum || ref.entnum >= host->count) Failure("objective-entity", ref.entnum);
        obj->entity = host->entities[ref.entnum].pose.id;
    }
}
/* A newly added task can be current without a separate objective_current
   call. Keep other current tasks until the script replaces the selection. */
static void SetState(int i, const char *state)
{
    SpObjective *obj = ui->objectives+i;
    STORE(obj->state,state);
    obj->additional = 0;
    if (!strcmp(state,"current")) {
        if (ui->current < 0) ui->current = i;
        else obj->additional = ui->current != i;
    } else if (ui->current == i) ui->current = -1;
}
static void Announce(SpObjective *obj)
{
    STORE(obj->notice,obj->text);
    STORE(obj->noticeArgument,obj->argument);
    obj->noticeTick = host->state.tick+1;
}

static void AddObjective(void)
{
    int i = ObjectiveIndex();
    SpObjective *obj = &ui->objectives[i];
    *obj = (SpObjective){0};
    SetState(i,Scr_GetString(1));
    if (Scr_GetNumParam() > 2 && Scr_GetType(2)) STORE(obj->text, Text(2));
    if (Scr_GetNumParam() > 3 && Scr_GetType(3)) Position(obj, 3);
    Announce(obj);
    printf("objective %u %d %s %s\n", host->state.tick, i, obj->state, obj->text);
}
static void State(void)
{
    int index = ObjectiveIndex();
    SpObjective *obj = ui->objectives+index;
    SetState(index,Scr_GetString(1));
    printf("objective-state %u %d %s\n",host->state.tick,index,obj->state);
}
static void SetTitle(int announce)
{
    SpObjective *obj = ui->objectives+ObjectiveIndex();
    STORE(obj->text, Text(1));
    STORE(obj->argument, Scr_GetNumParam() > 2 && Scr_GetType(2) ? Text(2) : "");
    if (announce) Announce(obj);
    printf("objective text %u %s %s\n",host->state.tick,obj->text,obj->argument);
}
static void String(void) { SetTitle(1); }
static void SilentString(void) { SetTitle(0); }
static void Icon(void) { SpObjective *obj = ui->objectives+ObjectiveIndex(); STORE(obj->icon, Scr_GetString(1)); }
static void MoveObjective(void) { Position(ui->objectives+ObjectiveIndex(), 1); }
static void RemoveObjective(void)
{
    int i = ObjectiveIndex();
    ui->objectives[i] = (SpObjective){0};
    if (ui->current == i) ui->current = -1;
}
static void QueueSound(scr_entref_t ref, const char *alias, const char *notify, int master)
{
    if (ref.classnum || ref.entnum >= host->count) Failure("sound-entity", ref.entnum);
    for (int i = 0; i < SP_SOUNDS; ++i) {
        SpSound *s = ui->sounds+i;
        if (s->source.generation) continue;
        s->source = host->entities[ref.entnum].pose.id;
        s->master = master;
        STORE(s->alias, alias);
        if (notify) STORE(s->notify, notify);
        printf("sound %u %s\n", host->state.tick, s->alias);
        return;
    }
    Stop("method playsound-queue-full");
}
void MissionSound(scr_entref_t ref, const char *alias, const char *notify)
{
    QueueSound(ref,alias,notify,0);
}
static void MasterSound(scr_entref_t ref)
{
    const char *notify = Scr_GetNumParam() > 1 && Scr_GetType(1) ? Scr_GetString(1) : NULL;
    QueueSound(ref,Scr_GetString(0),notify,1);
}
static void Sound(scr_entref_t ref)
{
    const char *notify = Scr_GetNumParam() > 1 && Scr_GetType(1) ? Scr_GetString(1) : NULL;
    MissionSound(ref,Scr_GetString(0),notify);
}
static void Cinematic(void)
{
    STORE(ui->movie, Scr_GetString(0));
    printf("movie %u %s\n", host->state.tick, ui->movie);
}
static void ChangeLevel(void)
{
    ui->transition = 1;
    STORE(ui->nextMap, Scr_GetType(0) ? Scr_GetString(0) : "");
    printf("transition %u %s\n", host->state.tick, *ui->nextMap ? ui->nextMap : "(end)");
}

BuiltinFunction MissionDisplayFunction(const char *name)
{
    static const struct { const char *name; void (*fn)(void); } table[] = {
        {"newhudelem",NewHud}, {"newclienthudelem",NewHud},
        {"setsunlight",CallsSetSun}, {"resetsunlight",CallsResetSun},
        {"bullettracer",CallsTracer}, {"playrumbleonpos",CallsRumbleAt}, {"earthquake",CallsEarthquake}, {"setblur",Blur}, {"objective_add",AddObjective}, {"objective_current",CallsCurrent},
        {"objective_additionalcurrent",CallsAdditional}, {"objective_additionalposition",CallsMarker},
        {"objective_ring",CallsRing}, {"objective_string_nomessage",SilentString}, {"objective_state",State},
        {"objective_string",String}, {"objective_icon",Icon}, {"objective_delete",RemoveObjective},
        {"objective_position",MoveObjective}, {"objective_onentity",MoveObjective},
        {"iprintln",Hint}, {"iprintlnbold",BoldHint}, {"cinematic",Cinematic}, {"changelevel",ChangeLevel}, {0}
    };
    for (int i = 0; table[i].name; ++i)
        if (!strcmp(table[i].name, name)) return (BuiltinFunction)table[i].fn;
    return NULL;
}
BuiltinMethod MissionDisplayMethod(const char *name)
{
    if (!strcmp(name,"viewkick")) return (BuiltinMethod)CallsKick;
    if (!strcmp(name,"shellshock")) return (BuiltinMethod)CallsShock;
    if (!strcmp(name,"playrumble")) return (BuiltinMethod)CallsRumble;
    if (!strcmp(name,"playlooprumble")) return (BuiltinMethod)CallsLoopRumble;
    if (!strcmp(name,"stoprumble")) return (BuiltinMethod)CallsStopRumble;
    if (!strcmp(name, "setsoundblend")) return (BuiltinMethod)CallsBlend;
    if (!strcmp(name, "setreverb")) return (BuiltinMethod)Reverb;
    if (!strcmp(name, "deactivatereverb")) return (BuiltinMethod)Deactivate;
    if (!strcmp(name, "openmenu")) return (BuiltinMethod)OpenMenu;
    if (!strcmp(name, "destroy")) return (BuiltinMethod)Destroy;
    if (!strcmp(name, "setclock")) return (BuiltinMethod)Clock;
    if (!strcmp(name, "settimer")) return (BuiltinMethod)Timer;
    if (!strcmp(name, "moveovertime")) return (BuiltinMethod)MoveHud;
    if (!strcmp(name, "scaleovertime")) return (BuiltinMethod)ScaleHud;
    if (!strcmp(name, "setshader")) return (BuiltinMethod)SetShader;
    if (!strcmp(name, "settext")) return (BuiltinMethod)SetText;
    if (!strcmp(name, "fadeovertime")) return (BuiltinMethod)Fade;
    if (!strcmp(name, "iprintln")) return (BuiltinMethod)HintPlayer;
    if (!strcmp(name, "iprintlnbold")) return (BuiltinMethod)BoldHintPlayer;
    if (!strcmp(name, "playsoundasmaster")) return (BuiltinMethod)MasterSound;
    if (!strcmp(name, "playsound")) return (BuiltinMethod)Sound;
    return NULL;
}
