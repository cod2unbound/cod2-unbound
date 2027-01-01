/* One local map owns a test. Keep only the current histogram and publish
   compact results to the menu. No sample ever goes to a service. */
#include "win32/win_cod2x_benchmark147.h"
extern void *imp_cl, *imp_clc;
extern const char *Dvar_GetString(const char *);
extern int Dvar_GetInt(const char *);
extern float Dvar_GetFloat(const char *);
extern void Dvar_SetCommand(const char *, const char *);
extern void Dvar_SetIntByName(const char *, int);
extern void Dvar_SetBoolByName(const char *, unsigned char);
extern void Dvar_SetFloatByName(const char *, float);
extern void Cbuf_AddText(const char *);
extern long long Win_Cod2xSampleTime(void);
extern unsigned Win_Cod2xAvailableModes(void);
extern struct serverStatic_t svs;
extern gentity_t g_entities[];
extern int BG_FindWeaponIndexForName(const char *);
extern gentity_t *fire_grenade(gentity_t *, vec_t *, vec_t *, int, int);
extern void UI_Cod2xTuneMenu(int);

enum { TUNE_IDLE, TUNE_LOAD, TUNE_WARM, TUNE_RUN, TUNE_DONE };
static struct {
    FramePlan147 plan;
    FrameSample147 sample;
    FrameSetup147 before, selected;
    long long since, previous;
    int phase, pass, index, best, skip, tick, step, undo;
    int cap, counter, freeze;
    char gametype[64], slots[16], bots[32];
} timing;

static void TuneApply147(FrameSetup147 c)
{
    Dvar_SetBoolByName("com_timerResolution",c.timer);
    Dvar_SetFloatByName("com_timerResolutionValue",c.resolution);
    Dvar_SetIntByName("com_frameSleepType",c.sleep);
    Dvar_SetIntByName("com_priority",c.priority);
    Dvar_SetIntByName("com_affinity",c.cpu);
}

int Cod2x_Tuning(void)
{
    return timing.phase >= TUNE_LOAD && timing.phase <= TUNE_RUN;
}

static int TuneLocal147(void)
{
    clientConnection_t *c = *(clientConnection_t **)imp_clc;
    return c && c->state == 8 && !c->demoplaying && c->serverAddress.type == NA_LOOPBACK &&
           Dvar_GetInt("sv_running") && !strcasecmp(Dvar_GetString("mapname"),"mp_toujane");
}

static void TuneRestoreMap147(void)
{
    Dvar_SetIntByName("com_maxfps",timing.cap);
    Dvar_SetIntByName("cg_drawFPS",timing.counter);
    Dvar_SetCommand("g_gametype",timing.gametype);
    Dvar_SetCommand("sv_maxclients",timing.slots);
    if (timing.step >= 4) Dvar_SetCommand("scr_bots_add",timing.bots);
    if (timing.step >= 5) Dvar_SetBoolByName("fx_freeze",timing.freeze);
}

static void TuneEnd147(int leave)
{
    if (Cod2x_Tuning()) {
        TuneApply147(timing.before);
        TuneRestoreMap147();
        timing.undo = 0;
    }
    if (timing.phase != TUNE_IDLE) {
        UI_Cod2xTuneMenu(0);
        if (leave && TuneLocal147()) Cbuf_AddText("disconnect\n");
    }
    timing.phase = TUNE_IDLE;
}

static void TuneCommand147(void)
{
    const char *arg = Cmd_Argc() > 1 ? Cmd_Argv(1) : "";
    if (!strcasecmp(arg,"reset")) {
        TuneEnd147(0);
        TuneApply147((FrameSetup147){1,0,0,0,.5f});
        timing.undo = 0;
        return;
    }
    if (!strcasecmp(arg,"restore")) {
        TuneEnd147(0);
        if (timing.undo) TuneApply147(timing.before);
        timing.undo = 0;
        return;
    }
    if (!strcasecmp(arg,"cancel")) {
        TuneEnd147(1);
        return;
    }
    if (*arg && strcasecmp(arg,"again")) {
        Com_Printf("Usage: fpstune [again | restore | cancel | reset]\n");
        return;
    }
    if (timing.phase != TUNE_IDLE) {
        TuneEnd147(0);
        if (!*arg) return;
    }
    const char *mod = Dvar_GetString("fs_game");
    if (*mod && strcasecmp(mod,"main")) {
        Com_Printf("Close the mod before running fpstune.\n");
        return;
    }
    const dvar_t *gt = Dvar_FindVar("g_gametype"), *clients = Dvar_FindVar("sv_maxclients");
    long long now = Win_Cod2xSampleTime();
    if (now < 0 || !gt || !clients || gt->type != 7 || clients->type != 5 ||
        !gt->latched.string || strlen(gt->latched.string) >= sizeof(timing.gametype)) {
        Com_Printf("Frame timing is unavailable.\n");
        return;
    }
    memset(&timing,0,sizeof(timing));
    timing.phase = TUNE_LOAD;
    timing.since = timing.previous = now;
    timing.before = (FrameSetup147){Dvar_GetInt("com_timerResolution"),Dvar_GetInt("com_frameSleepType"),
        Dvar_GetInt("com_priority"),Dvar_GetInt("com_affinity"),Dvar_GetFloat("com_timerResolutionValue")};
    timing.cap = Dvar_GetInt("com_maxfps");
    timing.counter = Dvar_GetInt("cg_drawFPS");
    timing.freeze = Dvar_GetInt("fx_freeze");
    strcpy(timing.gametype,gt->latched.string);
    snprintf(timing.slots,sizeof(timing.slots),"%d",clients->latched.integer);
    snprintf(timing.bots,sizeof(timing.bots),"%s",Dvar_GetString("scr_bots_add"));
    FramePrepare147(&timing.plan,timing.before,timing.cap,Win_Cod2xAvailableModes());
    timing.best = -1;
    if (clients->latched.integer < 12) Dvar_SetCommand("sv_maxclients","12");
    Dvar_SetCommand("g_gametype","strat");
    Cbuf_AddText("map mp_toujane\n");
    Com_Printf("Testing %d settings. Enter fpstune again to stop.\n",timing.plan.count);
}

static void TuneScene147(int ms)
{
    if (strcasecmp(Dvar_GetString("g_gametype"),"strat")) return;
    if (!timing.step) {
        Cbuf_AddText("openscriptmenu team_britishgerman spectator\n");
        timing.step = 1;
    }
    if (ms < 500) return;
    if (timing.step == 1) {
        Cbuf_AddText("setviewpos -450 850 520 33\n");
        timing.step = 2;
    }
    clientActive_t *cl = *(clientActive_t **)imp_cl;
    cl->viewangles[0] = 28 - cl->snap.ps.delta_angles[0]*(360.f/65536);
    cl->viewangles[1] = 33 - cl->snap.ps.delta_angles[1]*(360.f/65536);
    if (timing.step == 2 && ms >= 1000) {
        int id = cl->snap.ps.clientNum;
        const char *army[] = {"british","german","american","russian"};
        for (int i = 0; i < 8 && (unsigned)id < 64 && g_entities[id].client; ++i) {
            char name[64];
            snprintf(name,sizeof(name),"%ssmoke_grenade_%s_mp",i < 4 ? "c_" : "",army[i%4]);
            int weapon = BG_FindWeaponIndexForName(name);
            if (weapon <= 0) continue;
            float one[] = {140,1230,250}, two[] = {370,1400,250}, down[] = {0,0,-100};
            fire_grenade(&g_entities[id],one,down,weapon,300);
            fire_grenade(&g_entities[id],two,down,weapon,300);
            break;
        }
        timing.step = 3;
    }
    if (timing.step == 3 && ms >= 2500) {
        Dvar_SetCommand("scr_bots_add","10");
        timing.step = 4;
    }
    if (timing.step == 4 && ms >= 9000) {
        Dvar_SetBoolByName("fx_freeze",1);
        timing.step = 5;
    }
}

static void TuneStartBlock147(long long now)
{
    FramePlan147 *p = &timing.plan;
    FrameSetup147 next = p->choices[timing.pass == 2 ? timing.best : timing.index];
    if (timing.pass == 2) next.resolution = p->intervals[timing.index];
    timing.since = now;
    timing.skip = 3;
    memset(&timing.sample,0,sizeof(timing.sample));
    TuneApply147(next);
    Dvar_SetIntByName("com_maxfps",timing.pass ? p->limit : 0);
}

static void TuneAdvance147(long long now)
{
    FramePlan147 *p = &timing.plan;
    FrameScore147 *scores = timing.pass == 0 ? p->free : timing.pass == 1 ? p->capped : p->sweep;
    scores[timing.index] = FrameGrade147(&timing.sample,p->limit);
    if (++timing.index < (timing.pass == 2 ? p->intervalsCount : p->count)) {
        TuneStartBlock147(now);
        return;
    }
    timing.index = 0;
    if (++timing.pass == 1) {
        TuneStartBlock147(now);
        return;
    }
    if (timing.pass == 2) {
        timing.best = FrameBest147(p);
        if (timing.best < 0) {
            Com_Printf("Too few frames to compare. Your settings are unchanged.\n");
            TuneEnd147(0);
            return;
        }
        timing.selected = p->choices[timing.best];
        if (timing.selected.timer) {
            TuneStartBlock147(now);
            return;
        }
    } else {
        int i = FrameInterval147(p);
        if (i >= 0) timing.selected.resolution = p->intervals[i];
    }
    TuneApply147(timing.selected);
    TuneRestoreMap147();
    timing.undo = !FrameSame147(timing.before,timing.selected);
    timing.phase = TUNE_DONE;
    UI_Cod2xTuneMenu(timing.undo ? 3 : 2);
    Com_Printf("Frame timing finished. Use fpstune restore to undo the changes.\n");
}

void Cod2x_TuneFrame(void)
{
    if (timing.phase == TUNE_IDLE) return;
    long long now = Win_Cod2xSampleTime(), dt = now-timing.previous;
    timing.previous = now;
    if (now < 0 || dt < 0) { TuneEnd147(0); return; }
    int ms = (int)((now-timing.since)/1000);
    if (timing.phase == TUNE_LOAD) {
        if (ms > 120000) {
            Com_Printf("Frame timing stopped. The local map did not load.\n");
            TuneEnd147(0);
        } else if (TuneLocal147()) {
            timing.phase = TUNE_WARM;
            timing.since = now;
            Dvar_SetIntByName("cg_drawFPS",0);
            UI_Cod2xTuneMenu(1);
        }
        return;
    }
    if (!TuneLocal147()) { TuneEnd147(0); return; }
    if (timing.phase == TUNE_DONE) {
        UI_Cod2xTuneMenu(timing.undo ? 3 : 2);
        return;
    }
    UI_Cod2xTuneMenu(1);
    if (timing.phase == TUNE_WARM) {
        TuneScene147(ms);
        if (ms >= 10000) {
            timing.phase = TUNE_RUN;
            TuneStartBlock147(now);
        }
        return;
    }
    if (timing.step >= 2) TuneScene147(ms);
    if (svs.time != timing.tick) {
        timing.tick = svs.time;
        timing.skip = 3;
    }
    if (timing.skip) --timing.skip;
    else if (ms >= 300 && dt > 0 && dt < 10000000) FrameAdd147(&timing.sample,(unsigned)dt);
    if (ms >= timing.plan.duration[timing.pass]) TuneAdvance147(now);
}

const FramePlan147 *Cod2x_TuneResults(int *pass, int *index, int *best, FrameSetup147 *selected)
{
    if (timing.phase < TUNE_WARM) return NULL;
    *pass = timing.phase == TUNE_WARM ? -1 : timing.phase == TUNE_DONE ? 3 : timing.pass;
    *index = timing.index;
    *best = timing.best;
    *selected = timing.selected;
    return &timing.plan;
}
