#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>

static char *argument;
static int Cmd_Argc(void) { return argument ? 2 : 1; }
static char *Cmd_Argv(int i) { assert(i == 1); return argument; }
static void Com_Printf(const char *fmt, ...) { (void)fmt; }
static dvar_t gt, slots;
static const dvar_t *Dvar_FindVar(const char *name)
{
    assert(!strcmp(name,"g_gametype") || !strcmp(name,"sv_maxclients"));
    return !strcmp(name,"g_gametype") ? &gt : &slots;
}
#include "PC/qcommon/cod2x_tune147.inc"

static clientActive_t active, *activePtr = &active;
static clientConnection_t conn, *connPtr = &conn;
void *imp_cl = &activePtr, *imp_clc = &connPtr;
struct serverStatic_t svs;
gentity_t g_entities[64];
static gclient_t player;
static long long usec;
static int menu, disconnects, loads, smokes, mod, numSlots, bots;
static char gametype[64] = "dm";
static float interval = 1.7f;
static const char *names[] = {"com_timerResolution","com_frameSleepType","com_priority","com_affinity",
    "com_maxfps","cg_drawFPS","fx_freeze","sv_running"};
static int values[] = {1,1,1,0,85,4,0,1};

long long Win_Cod2xSampleTime(void) { return usec; }
unsigned Win_Cod2xAvailableModes(void) { return 1; }
void UI_Cod2xTuneMenu(int buttons) { menu = buttons; }
int BG_FindWeaponIndexForName(const char *n) { return !strcmp(n,"smoke_grenade_german_mp") ? 17 : 0; }
gentity_t *fire_grenade(gentity_t *e, vec_t *start, vec_t *dir, int w, int time)
{
    assert(e == g_entities && start[2] == 250 && dir[2] < 0 && w == 17 && time == 300);
    ++smokes;
    return e;
}
void Cbuf_AddText(const char *s)
{
    if (!strcmp(s,"disconnect\n")) ++disconnects;
    else if (!strcmp(s,"map mp_toujane\n")) ++loads;
    else assert(!strncmp(s,"setviewpos ",11) || !strncmp(s,"openscriptmenu ",15));
}
static int *Lookup(const char *s)
{
    for (unsigned i = 0; i < sizeof(names)/sizeof(*names); ++i)
        if (!strcmp(names[i],s)) return values+i;
    abort();
}
int Dvar_GetInt(const char *s) { return *Lookup(s); }
void Dvar_SetIntByName(const char *s, int v) { *Lookup(s) = v; }
void Dvar_SetBoolByName(const char *s, unsigned char v) { *Lookup(s) = v; }
float Dvar_GetFloat(const char *s) { assert(!strcmp(s,"com_timerResolutionValue")); return interval; }
void Dvar_SetFloatByName(const char *s, float f) { assert(!strcmp(s,"com_timerResolutionValue")); interval = f; }
const char *Dvar_GetString(const char *s)
{
    if (!strcmp(s,"fs_game")) return mod ? "test_mod" : "";
    if (!strcmp(s,"mapname")) return "mp_toujane";
    if (!strcmp(s,"g_gametype")) return gametype;
    assert(!strcmp(s,"scr_bots_add"));
    return "0";
}
void Dvar_SetCommand(const char *s, const char *v)
{
    if (!strcmp(s,"g_gametype")) snprintf(gametype,sizeof(gametype),"%s",v);
    else if (!strcmp(s,"sv_maxclients")) numSlots = atoi(v);
    else { assert(!strcmp(s,"scr_bots_add")); bots = atoi(v); }
}
static void Command(char *s) { argument = s; TuneCommand147(); }
static void Advance(long long us) { usec += us; Cod2x_TuneFrame(); }
static void Restored(void)
{
    assert(!Cod2x_Tuning() && !strcmp(gametype,"dm") && numSlots == 8);
    assert(values[4] == 85 && values[5] == 4 && !values[6] && !bots);
}
static void Warm(void)
{
    Command(NULL);
    assert(numSlots == 12 && !strcmp(gametype,"strat"));
    Advance(10000);
    assert(menu == 1 && Cod2x_Tuning());
    Advance(10000000);
    assert(values[6] && bots == 10 && !values[4]);
}
int main(void)
{
    FramePlan147 p;
    FrameSample147 sample = {0};
    FramePrepare147(&p,(FrameSetup147){1,2,1,0,.5f},125,15);
    assert(p.count == 72 && p.limit == 125 && p.intervalsCount == 17);
    assert(p.duration[1] > p.duration[0] && FrameBest147(&p) < 0);
    for (int i = 0; i < 49; ++i) FrameAdd147(&sample,4000);
    assert(!FrameGrade147(&sample,250).rate);
    FrameAdd147(&sample,150000);
    assert(FrameGrade147(&sample,250).low < 7);
    p.free[2].rate = 320; p.capped[2].rate = 125; p.capped[2].variation = 1;
    p.free[3].rate = 340; p.capped[3].rate = 125; p.capped[3].variation = 5;
    p.free[4].rate = 440; p.capped[4].rate = 125; p.capped[4].variation = 6;
    assert(FrameBest147(&p) == 3);
    gt.type = 7; gt.latched.string = "dm"; slots.type = 5; slots.latched.integer = 8;
    conn.state = 8; conn.serverAddress.type = NA_LOOPBACK;
    g_entities[0].client = &player;
    mod = 1; Command(NULL); assert(!loads);
    mod = 0; Warm(); assert(smokes == 2);
    Command("cancel"); Restored();
    assert(disconnects == 1 && !menu && values[0] && values[1] && values[2]);
    Warm(); conn.state = 1; Advance(1000); Restored();
    Command(NULL); Advance(121000000); Restored();
    conn.state = 8; Warm();
    for (int i = 0; i < 100 && Cod2x_Tuning(); ++i) Advance(4000000);
    Restored(); assert(!menu && interval == 1.7f);
    Warm();
    for (int i = 0; i < 100000 && Cod2x_Tuning(); ++i) {
        svs.time = (int)(usec/50000);
        int delta = values[4] ? 4000 : values[0] ? 2000 : 3000;
        if (timing.pass == 2 && interval > .51f) delta += 50;
        Advance(delta);
    }
    Restored();
    assert(menu == 3 && values[0] && interval == .5f);
    Command(NULL); assert(!menu && interval == .5f);
    Command("restore"); assert(interval == 1.7f && values[1] == 1 && values[2] == 1);
    Command("reset"); assert(interval == .5f && values[0] && !values[1] && !values[2]);
    puts("Windows tuning matrix, local scene, pacing, cancellation and rollback passed");
}
