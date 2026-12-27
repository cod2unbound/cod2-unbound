/* Every number a server sends that the client game follows as an index, made
 * wrong one at a time. Production cg_ents_mp.c, cg_snapshot_mp.c, cg_event_mp.c
 * and cg_servercmds_mp.c (whole files) and CG_SetupWeaponDef read a snapshot or a
 * server command; the engine around them is replaced here and checks what it is
 * given. Each case runs in its own process. A wrong number must be left out with
 * one console line; right numbers must pass unchanged and without a line. */
#include "common_types.h"
#include "headers/PC/cgame_mp/cg_local.h"
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>

cg_t cgArray[1];
unsigned char cgsArray[sizeof(cgs_t)] __attribute__((aligned(16)));
centity_t *cg_entities;
void *imp_cg_entities = &cg_entities;
static weaponInfo_t *weaponInfos;
void *imp_cg_weapons = &weaponInfos;
static itemInfo_t *itemInfos;
void *imp_cg_items = &itemInfos;
static int numItems = 132;
void *imp_bg_numItems = &numItems;
gitem_t bg_itemlist[132];
void *imp_bg_itemlist = bg_itemlist;
char *eventnames[199];
void *imp_eventnames = eventnames;
scr_const_t scr_const;
static LegacyHacks hacks;
LegacyHacks *legacyHacks = &hacks;
void *imp_legacyHacks = &legacyHacks;
static char *noDvar;
char **cg_dvar1 = &noDvar, **cg_dvar2 = &noDvar;
void *imp_cg_showmiss, *imp_cg_teamChatsOnly, *imp_cgDC, *imp_Hunk_AllocXAnimClient, *imp_Hunk_AllocXAnimPrecache;
int cod2_native_trace_enabled;
static dvar_t off, eight = { .current.integer = 8 };
const dvar_t *cg_debugEvents = &off, *cg_footsteps = &off, *cg_nopredict = &off, *cg_synchronousClients = &off;
const dvar_t *bg_fallDamageMinHeight = &off, *bg_fallDamageMaxHeight = &off;
const dvar_t *cg_chatHeight = &eight, *cg_chatTime = &eight, *cg_thirdPerson = &off;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d failed: %s\n", __LINE__, #x); _exit(1); } } while (0)

static int lines, drawn, sounds, effects, surfaces, commands;
static jmp_buf refused;
static const char *refusal;

void Com_Printf(const char *fmt, ...)
{
    va_list args;

    if (!strstr(fmt, "server sent a"))
        return;
    ++lines;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
}
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void Com_Error(int code, const char *fmt, ...)
{
    static char text[256];
    va_list args;

    (void)code;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    refusal = text;
    longjmp(refused, 1);
}

/* Weapons: a table with exactly the engine's 128 places. */
static WeaponDef **weaponDefs;
static int numWeapons;
int BG_GetNumWeapons(void) { return numWeapons; }
WeaponDef *BG_GetWeaponDef(int weapon) { WeaponDef *def = weaponDefs[weapon]; CHECK(def); return def; }
static void AddWeapon(const char *name)
{
    WeaponDef *def = calloc(1, sizeof(*def));

    def->szInternalName = strdup(name);
    def->killIcon = "";
    weaponDefs[numWeapons == 0 && !weaponDefs[0] ? 0 : ++numWeapons] = def;
}
int BG_GetWeaponIndexForName(const char *name, void *reg)
{
    int i;

    (void)reg;
    for (i = 1; i <= numWeapons; ++i)
        if (!strcasecmp(weaponDefs[i]->szInternalName, name))
            return i;
    AddWeapon(name);
    return numWeapons;
}
int BG_WeaponIsClipOnly(int weapon) { return BG_GetWeaponDef(weapon)->bClipOnly; }

static const char *configString[2048];
const char *CL_GetConfigString(int index)
{
    CHECK(index >= 0 && index < 2048);
    return configString[index] ? configString[index] : "";
}

char *Info_ValueForKey(const char *s, const char *key)
{
    static char name[401];

    (void)s; (void)key;
    memset(name, '7', sizeof(name) - 1);
    return name;
}
const char *GetBspExtension(void) { return "d3dbsp"; }
int Com_sprintf(char *dest, int size, const char *fmt, ...) { (void)fmt; if (size) dest[0] = 0; return 0; }

/* What the game would draw, play or remember. */
GfxEntity *R_AddRefEntityToScene(const GfxEntity *ent, GfxModel model, const centity_t *cent)
{ (void)ent; (void)model; (void)cent; ++drawn; return NULL; }
int CG_PlaySoundAliasByName(int entnum, const vec_t *origin, const char *name)
{ (void)name; CHECK((unsigned int)entnum < 1024 && origin[0] == 0.0f); ++sounds; return 0; }
int CG_PlaySoundAlias(int entnum, const vec_t *origin, snd_alias_list_t *list)
{ (void)origin; (void)list; CHECK((unsigned int)entnum < 1024); ++sounds; return 0; }
int CG_PlayEntitySoundAlias(int entnum, snd_alias_list_t *list)
{ (void)list; CHECK((unsigned int)entnum < 1024); ++sounds; return 0; }
void FX_PlayEffect(EffectTemplate *fx, const vec_t *org, const vec_t *fwd) { (void)fx; (void)org; (void)fwd; ++effects; }
void FX_PlayOrientedEffect(EffectTemplate *fx, const vec_t *o, const vec_t *f, const vec_t *u)
{ (void)fx; (void)o; (void)f; (void)u; ++effects; }
void FX_PlaySimpleEffect(EffectTemplate *fx, const vec_t *org) { (void)fx; (void)org; ++effects; }
void FX_PlayEntityEffect(EffectTemplate *fx, const vec_t *org, vec3_t *axis, const FxBoltInfo *bolt)
{ (void)fx; (void)org; (void)axis; (void)bolt; ++effects; }
int FX_GetBoneIndex(const int entNum, unsigned int bone) { (void)entNum; (void)bone; return 0; }
void FX_WarpTime(int t) { (void)t; }
void CG_BulletHitEvent(int ent, vec_t *pos, vec_t *normal, vec_t *reflected, int surfType, int event)
{ (void)ent; (void)pos; (void)normal; (void)reflected; (void)event; CHECK((unsigned int)surfType < 23); ++surfaces; }
void CG_BulletHitClientEvent(int ent, vec_t *pos, int surfType, int event)
{ (void)ent; (void)pos; (void)event; CHECK((unsigned int)surfType < 23); ++surfaces; }
void CL_AddLightToScene(const vec_t *org, float radius, float r, float g, float b)
{ (void)org; (void)radius; (void)r; (void)g; (void)b; ++drawn; }
void CL_DeathMessagePrint(const char *a, const vec_t *ac, const char *v, const vec_t *vc, const char *icon,
                          float w, float h, const vec_t *ic, int flip)
{ (void)a; (void)ac; (void)v; (void)vc; (void)w; (void)h; (void)ic; (void)flip; CHECK(!strcmp(icon, "killicondied")); }
void CL_DeathMessageExtendedIcons(int extended, const char *const *icons) { (void)extended; (void)icons; }
void CG_DrawScoreboard_GetTeamColor(int team, vec_t *color) { (void)team; (void)color; }
void CG_PriorityCenterPrint(const char *msg, float width, int priority) { (void)msg; (void)width; (void)priority; }
static void Player(const centity_t *cent) { CHECK((unsigned int)cent->nextState.clientNum < 64); ++drawn; }
void CG_Player(centity_t *cent) { Player(cent); }
void CG_ResetPlayerEntity(centity_t *cent) { CHECK((unsigned int)cent->nextState.clientNum < 64); }
void CG_UpdatePlayerDObj(centity_t *cent) { CHECK((unsigned int)cent->nextState.clientNum < 64); }
void CG_Corpse(centity_t *cent) { CHECK((unsigned int)(cent->nextState.number - 64) < 8); ++drawn; }
void CG_PrepOffHand(entityState_t *es, int event, int weapon) { (void)es; (void)event; CHECK((unsigned int)weapon < 128); ++commands; }
void CG_UseOffHand(centity_t *cent, int event, int weapon) { (void)cent; (void)event; CHECK((unsigned int)weapon < 128); ++commands; }
void CG_SetEquippedOffHand(int weapon) { CHECK(weapon >= 0 && weapon <= numWeapons); ++commands; }
void CG_SelectWeaponIndex(int weapon) { CHECK(weapon >= 0 && weapon <= numWeapons); ++commands; }
void CL_ResetPlayerMuting(int client) { CHECK((unsigned int)client < 64); ++commands; }
void SND_SetChannelVolumes(int prio, const float *volumes, int fade) { (void)volumes; (void)fade; CHECK((unsigned int)prio < 4); ++commands; }
void SND_DeactivateChannelVolumes(int prio, int fade) { (void)fade; CHECK(prio > 0 && prio < 4); ++commands; }
void SND_SetEnvironmentEffects(int prio, const char *room, float dry, float wet, int fade)
{ (void)room; (void)dry; (void)wet; (void)fade; CHECK((unsigned int)prio < 3); ++commands; }
void SND_DeactivateEnvironmentEffects(int prio, int fade) { (void)fade; CHECK(prio > 0 && prio < 3); ++commands; }

/* The rest of the engine a snapshot passes through. */
void BG_EvaluateTrajectory(const trajectory_t *tr, int atTime, vec_t *result) { (void)atTime; memcpy(result, tr->trBase, sizeof(vec3_t)); }
void BG_PlayerStateToEntityState(playerState_t *ps, entityState_t *es, int extrapolate, int snap)
{ (void)extrapolate; (void)snap; es->eType = 1; es->number = es->clientNum = ps->clientNum; es->weapon = ps->weapon; }
void CG_TransitionPlayerState(playerState_t *ps, playerState_t *ops) { (void)ps; (void)ops; }
void CG_SafeDObjFree(int entNum) { (void)entNum; }
void *Com_GetClientDObj(int handle, int client) { (void)client; CHECK((unsigned int)handle < 1152); return NULL; }
void XAnimCloneAnimTree(const struct XAnimTree_s *a, struct XAnimTree_s *b) { (void)a; (void)b; }
void CL_ResetSkeletonCache(int v) { (void)v; }
void CG_Respawn(void) { cg->predictedPlayerState = cg->snap->ps; }
void CG_BuildSolidList(void) { }
void CG_ClearSolidList(void) { }
void CG_PlaySmokeGrenadesAtTime(int t) { (void)t; }
void CG_InitView(void) { }
void CG_GameMessage(const char *msg) { (void)msg; }
const char *UI_SafeTranslateString(const char *s) { return s; }
void CL_SetADS(int ads) { (void)ads; }
void CG_FireWeapon(centity_t *cent, int event, int barrel) { (void)event; (void)barrel; CHECK(cent->nextState.weapon <= numWeapons); }
void *CL_RegisterMaterialNoMip(const char *name, int track) { (void)name; (void)track; return NULL; }
int Cod2x_TextEnabled(void) { return 0; }
int Cod2x_GameVersion(void) { return 6; }
void CG_Cod2xHeadEvent(const centity_t *cent, int event) { (void)cent; (void)event; }
void SND_SetListener(int entnum, const vec_t *origin, vec3_t *axis) { (void)entnum; (void)origin; (void)axis; }
void SND_FadeAllSounds(float volume, int duration) { (void)volume; (void)duration; }
int CL_DemoSeekReturned(void) { return 0; }
void AnglesToAxis(const vec_t *angles, vec3_t *axis) { (void)angles; memset(axis, 0, 9 * sizeof(float)); }
void AngleVectors(const vec_t *a, vec_t *f, vec_t *r, vec_t *u) { (void)a; (void)r; memset(f, 0, 12); memset(u, 0, 12); }
void ByteToDir(const int b, vec_t *dir) { (void)b; memset(dir, 0, sizeof(vec3_t)); }
const vec_t Vec3DistanceSq(const vec_t *a, const vec_t *b) { (void)a; (void)b; return 0; }
const float LerpAngle(const float from, const float to, const float frac) { (void)to; (void)frac; return from; }
const char *va(const char *fmt, ...) { return fmt; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }
void I_strncat(char *dest, int size, const char *src) { strlcat(dest, src, size); }
unsigned int SL_GetString(const char *s, unsigned int user) { (void)s; (void)user; return 1; }
void Scr_SetString(scr_string_t *to, unsigned int from) { *to = from; }

static const char *argument[8];
static int arguments;
const char *CG_Argv(int arg) { return arg < arguments ? argument[arg] : ""; }
int Cmd_Argc(void) { return arguments; }

#include "server_numbers_source.h"

static snapshot_t *snap;
static entityState_t *ent;

static void Fresh(int weapons)
{
    int i;

    cg_entities = calloc(1024, sizeof(*cg_entities));
    weaponInfos = calloc(128, sizeof(*weaponInfos));
    itemInfos = calloc(256, sizeof(*itemInfos));
    weaponDefs = calloc(128, sizeof(*weaponDefs));
    AddWeapon("none");
    for (i = 1; i <= weapons; ++i) {
        char name[16];
        snprintf(name, sizeof(name), "w%i", i);
        AddWeapon(name);
    }
    for (i = 0; i < 199; ++i)
        eventnames[i] = "EV";
    cgs->numInlineModels = 5;
    cgs->media.fx = calloc(1, sizeof(FxImpactTable));
    cgs->media.fx->table = calloc(12 * 23, sizeof(EffectTemplate *));
    for (i = 0; i < 64; ++i)
        cg->bgs.clientinfo[i].infoValid = 1;
    snap = &cg->activeSnapshots[0];
    snap->ps.clientNum = 2;
    snap->ps.viewlocked_entNum = 1023;
    snap->numEntities = 1;
    ent = &snap->entities[0];
    ent->number = 200;
}

/* The snapshot as the game takes it: read, then its entities drawn. */
static void Play(void)
{
    extern void CG_SetInitialSnapshot(snapshot_t *);
    extern void CG_SetNextSnap(snapshot_t *);
    extern void CG_AddPacketEntities(void);

    CG_SetInitialSnapshot(snap);
    CG_SetNextSnap(snap);
    cg->time = 1000;
    CG_AddPacketEntities();
}

static void Command(int count, const char *a, const char *b, const char *c, const char *d)
{
    extern void CG_ServerCommand(void);
    const char *all[] = { a, b, c, d, "0", "0" };

    memcpy(argument, all, sizeof(all));
    arguments = count;
    CG_ServerCommand();
}

/* An entity that is left out: no picture, no sound, one line. */
static void LeftOut(void)
{
    ent->loopSound = 1;
    ent->constantLight = 0x10ffffff;
    Play();
    CHECK(!drawn && !sounds && lines == 1);
}

static void BrushModelTable(void) { ent->eType = 6; ent->solid = 0x00FFFFFF; ent->index.brushmodel = 1023; cgs->numInlineModels = 1023; LeftOut(); }
static void BrushModelMap(void) { ent->eType = 6; ent->solid = 0x00FFFFFF; ent->index.brushmodel = 5; LeftOut(); }
static void BrushModelSound(void) { ent->eType = 0; ent->solid = 0x00FFFFFF; ent->index.brushmodel = 1023; LeftOut(); }
static void ModelGeneral(void) { ent->eType = 0; ent->index.xmodel = 256; LeftOut(); }
static void ModelMover(void) { ent->eType = 6; ent->index.xmodel = 1023; LeftOut(); }
static void ModelTurret(void) { ent->eType = 9; ent->index.xmodel = 300; LeftOut(); }
static void WeaponTurret(void) { ent->eType = 9; ent->weapon = 4; cgs->gameModels[0] = (struct XModel *)&off; LeftOut(); }
static void PlayerClient(void) { ent->number = 5; ent->eType = 1; ent->clientNum = 64; snap->numClients = 1; snap->clients[0].clientIndex = 5; LeftOut(); }
static void PlayerClientFar(void) { ent->eType = 1; ent->clientNum = 255; LeftOut(); }
static void CorpseClient(void) { ent->eType = 2; ent->number = 64; ent->clientNum = 200; LeftOut(); }
static void CorpseNumber(void) { ent->eType = 2; ent->number = 72; LeftOut(); }
static void CorpseNumberFar(void) { ent->eType = 2; ent->number = 1022; LeftOut(); }
static void CorpseNumberLow(void) { ent->eType = 2; ent->number = 3; ent->clientNum = 3; LeftOut(); }
static void ClientSlot(void)
{   /* a player's place taken by another kind of entity with a wrong player number */
    ent->number = 5; ent->eType = 5; ent->clientNum = 200;
    snap->numClients = 1; snap->clients[0].clientIndex = 5;
    Play();
    CHECK(lines == 1);
}

static void WeaponMissing(void)
{
    ent->eType = 1; ent->clientNum = 7; ent->weapon = 4;
    Play();
    CHECK(drawn == 1 && lines == 1 && cg_entities[200].nextState.weapon == 0);
}
static void Event(int event) { ent->eType = 10 + event; Play(); }
static void WeaponEvent(void) { ent->weapon = 127; Event(0xbc); CHECK(lines == 1); }

static void SurfaceEvents(void)
{
    static const int events[] = { 0xb5, 0xb6, 0xb7, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe };
    extern void CG_EntityEvent(centity_t *, int);
    unsigned int i;

    Play();
    for (i = 0; i < sizeof(events) / sizeof(events[0]); ++i) {
        cg_entities[200].nextState.surfType = i & 1 ? 23 : 255;
        CG_EntityEvent(&cg_entities[200], events[i]);
    }
    CHECK(surfaces == 5 && sounds == 4 && lines == 1);
}
static void EventWeapon(int event, int weapon)
{
    snap->ps.pm_flags = 0xc00000;
    ent->number = 2;
    ent->eventParm = weapon;
    Event(event);
    CHECK(lines == 1 && !commands);
}
static void OffHandPrepare(void) { EventWeapon(0xa5, 255); }
static void OffHandUse(void) { EventWeapon(0xa6, 128); }
static void OffHandSet(void) { EventWeapon(0xa7, 4); }
static void KillWeapon(void) { ent->eventParm = 12; ent->otherEntityNum = 1; ent->attackerEntityNum = 3; Event(0xc6); CHECK(lines == 1); }
static void EventNumber(void)
{
    if (!setjmp(refused)) {
        Event(245);
        CHECK(0);
    }
    CHECK(strstr(refusal, "Unknown event: '?'"));
}
static void EventNumberTrace(void)
{
    off.current.enabled = 1;
    EventNumber();
}
static void EffectName(const char *text)
{
    configString[0x38e + 1] = text;
    ent->eventParm = 1;
    Event(0xc3);
    CHECK(lines == 1 && !effects);
}
static void EffectNameHigh(void) { EffectName("99tag_origin"); }
static void EffectNameEmpty(void) { EffectName(""); }
static void EffectNameSigns(void) { EffectName("zztag_origin"); }
static void EffectRepeat(int repeat)
{
    ent->eType = 8; ent->scale = 1; ent->angles2[1] = repeat;
    alarm(5);
    Play();
}
static void EffectNever(void) { EffectRepeat(0); }
static void EffectBackwards(void) { EffectRepeat(-5); }

static void Own(int *number, int wrong, int instead)
{
    *number = wrong;
    Play();
    CHECK(lines == 1 && *number == instead);
}
static void OwnClient(void) { cg->clientNum = 9; Own(&snap->ps.clientNum, 64, 9); }
static void OwnClientPlaying(void) { snap->ps.pm_flags = 0xc00000; Own(&snap->ps.clientNum, 255, 0); CHECK(cg->predictedPlayerState.clientNum == 0); }
static void OwnConnection(void) { cg->clientNum = 5000; Play(); CHECK(lines == 1 && cg->clientNum == 0); }
static void OwnWeapon(void) { Own(&snap->ps.weapon, 4, 0); CHECK(cg->predictedPlayerState.weapon == 0); }
static void OwnOffHand(void) { Own(&snap->ps.offHandIndex, 127, 0); }
static void OwnGun(void) { Own(&snap->ps.viewlocked_entNum, 65535, 1023); }
static void OwnHint(void) { Own(&snap->ps.cursorHint, 133, 0); }
static void OwnClimb(void) { Own(&snap->ps.mantleState.transIndex, 8, 0); }
static void OwnSlots(void)
{
    snap->ps.weaponslots[1] = 4; snap->ps.weaponslots[2] = 3; snap->ps.weaponslots[7] = -1;
    Play();
    CHECK(lines == 1 && snap->ps.weaponslots[1] == 0 && snap->ps.weaponslots[2] == 3 && snap->ps.weaponslots[7] == 0);
}

static void Ignored(int count, const char *a, const char *b, const char *c, const char *d)
{
    Command(count, a, b, c, d);
    CHECK(lines == 1 && !commands);
}
static void CommandOffHand(void) { Ignored(2, "C", "4", "", ""); }
static void CommandOffHandNegative(void) { Ignored(2, "C", "-1", "", ""); }
static void CommandWeapon(void) { Ignored(2, "a", "100000", "", ""); }
static void CommandMute(void) { Ignored(2, "J", "64", "", ""); }
static void CommandMuteNegative(void) { Ignored(2, "J", "-20", "", ""); }
static void CommandVolumePriority(void) { Ignored(4, "E", "4", "1", "0"); }
static void CommandVolumeShock(void) { Ignored(4, "E", "3", "16", "0"); }
static void CommandVolumeEnd(void) { Ignored(3, "F", "0", "0", ""); }
static void CommandVolumeEndHigh(void) { Ignored(3, "F", "9", "0", ""); }
static void CommandEcho(void) { Ignored(6, "r", "3", "generic", "0"); }
static void CommandEchoEnd(void) { Ignored(3, "D", "0", "0", ""); }

static void Weapons(int count, const char *format)
{
    static char list[4096];
    int i, used = 0;

    for (i = 1; i <= count; ++i) {
        used += snprintf(list + used, sizeof(list) - used, "%s", i > 1 ? " " : "");
        used += snprintf(list + used, sizeof(list) - used, format, i);
    }
    configString[7] = list;
}
static const char *SetUp(int command)
{
    refusal = NULL;
    if (!setjmp(refused)) {
        if (command)
            Command(2, "d", "7", "", "");
        else
            CG_SetupWeaponDef();
    }
    return refusal;
}
static void ListFull(void)
{   /* 127 names, at the join and again during a match */
    numWeapons = 0;
    Weapons(127, "w%i");
    CHECK(!SetUp(0) && numWeapons == 127 && !SetUp(1) && numWeapons == 127);
}
static void ListOver(void) { numWeapons = 0; Weapons(128, "w%i"); CHECK(SetUp(0) && strstr(refusal, "more than 127")); }
static void ListOverCommand(void) { numWeapons = 0; Weapons(400, "w%i"); CHECK(SetUp(1) && strstr(refusal, "more than 127")); }
static void ListLonger(void)
{   /* a longer list that begins with the same names is taken, as before */
    Weapons(5, "w%i");
    CHECK(!SetUp(1) && numWeapons == 5);
}
static void ListChanged(void)
{
    numWeapons = 0;
    Weapons(127, "w%i");
    CHECK(!SetUp(0));
    Weapons(127, "other%i");
    CHECK(SetUp(1) && strstr(refusal, "mismatch") && numWeapons == 127);
}
static void ListLong(void)
{
    static char list[0x2100];

    memset(list, 'a', sizeof(list) - 1);
    configString[7] = list;
    CHECK(SetUp(0) && strstr(refusal, "too long"));
}

static void NamesLong(void)
{   /* not a number, but the same file: a name as long as its place, or longer, must still end */
    extern void CG_ParseServerinfo(void);
    cgs->localServer = 1;
    CG_ParseServerinfo();
    CHECK(memchr(cgs->szHostName, 0, sizeof(cgs->szHostName)) && strlen(cgs->szHostName) == 255);
    CHECK(memchr(cgs->gametype, 0, sizeof(cgs->gametype)) && strlen(cgs->gametype) == 31);
}

static void OneLine(void)
{   /* one line for a map, however often and however much is wrong; the next map may say it again */
    extern void CG_SetNextSnap(snapshot_t *);
    int i;

    ent->eType = 6; ent->solid = 0x00FFFFFF; ent->index.brushmodel = 1000;
    snap->ps.weapon = 100;
    Play();
    for (i = 0; i < 50; ++i) {
        cg->activeSnapshots[1] = *snap;
        cg->activeSnapshots[1].entities[0].eType = 0;
        cg->activeSnapshots[1].entities[0].solid = 0;
        cg->activeSnapshots[1].entities[0].index.xmodel = 900;
        cg->activeSnapshots[1].entities[0].number = 100 + i;
        CG_SetNextSnap(&cg->activeSnapshots[1]);
    }
    CHECK(lines == 1);
    ent->eType = 0; ent->solid = 0; ent->index.xmodel = 900;
    Play();
    CHECK(lines == 2);
}

static void Right(void)
{   /* the highest right number everywhere: nothing changed, nothing said */
    extern void CG_EntityEvent(centity_t *, int);
    static const entityState_t right[] = {
        { .number = 200, .eType = 0, .index.xmodel = 255 },
        { .number = 201, .eType = 6, .index.xmodel = 255 },
        { .number = 202, .eType = 6, .index.brushmodel = 4, .solid = 0x00FFFFFF, .loopSound = 255 },
        { .number = 203, .eType = 9, .weapon = 3 },
        { .number = 63, .eType = 1, .clientNum = 63, .weapon = 3, .surfType = 255, .dmgFlags = -1 },
        { .number = 71, .eType = 2, .clientNum = 63, .weapon = 3 },
        { .number = 204, .eType = 4, .weapon = 3, .clientNum = 255 },
        { .number = 205, .eType = 7, .clientNum = 255 },
        { .number = 206, .eType = 8, .scale = 63, .angles2 = { 0, 1, 0 } },
        { .number = 1022, .eType = 5, .index.xmodel = 1023, .clientNum = 255 },
    };
    snapshot_t *before = malloc(sizeof(*before));
    playerState_t *ps = &snap->ps;

    snap->numEntities = sizeof(right) / sizeof(right[0]);
    memcpy(snap->entities, right, sizeof(right));
    cg->clientNum = ps->clientNum = 63;
    ps->weapon = ps->offHandIndex = ps->weaponslots[0] = ps->weaponslots[7] = 3;
    ps->cursorHint = 132;
    ps->mantleState.transIndex = 7;
    *before = *snap;
    Play();
    CHECK(!lines && !memcmp(before, snap, sizeof(*snap)));
    CHECK(drawn == 3 && sounds == 1 && effects == 1);
    cg_entities[1022].nextState.surfType = 22;
    CG_EntityEvent(&cg_entities[1022], 0xb5);
    Command(2, "C", "3", "", "");
    Command(2, "a", "3", "", "");
    Command(2, "J", "63", "", "");
    Command(4, "E", "3", "15", "0");
    Command(3, "F", "1", "0", "");
    Command(6, "r", "2", "generic", "0");
    Command(3, "D", "2", "0", "");
    CHECK(!lines && surfaces == 1 && commands == 6);
}

static const struct { const char *name; void (*run)(void); } cases[] = {
#define CASE(x) { #x, x }
    CASE(Right), CASE(BrushModelTable), CASE(BrushModelMap), CASE(BrushModelSound), CASE(ModelGeneral), CASE(ModelMover),
    CASE(ModelTurret), CASE(WeaponTurret), CASE(PlayerClient), CASE(PlayerClientFar), CASE(CorpseClient), CASE(CorpseNumber),
    CASE(CorpseNumberFar), CASE(CorpseNumberLow), CASE(ClientSlot), CASE(WeaponMissing), CASE(WeaponEvent), CASE(SurfaceEvents),
    CASE(OffHandPrepare), CASE(OffHandUse), CASE(OffHandSet), CASE(KillWeapon), CASE(EventNumber), CASE(EventNumberTrace),
    CASE(EffectNameHigh), CASE(EffectNameEmpty), CASE(EffectNameSigns), CASE(EffectNever), CASE(EffectBackwards),
    CASE(OwnClient), CASE(OwnClientPlaying), CASE(OwnConnection), CASE(OwnWeapon), CASE(OwnOffHand), CASE(OwnGun),
    CASE(OwnHint), CASE(OwnClimb), CASE(OwnSlots), CASE(CommandOffHand), CASE(CommandOffHandNegative), CASE(CommandWeapon),
    CASE(CommandMute), CASE(CommandMuteNegative), CASE(CommandVolumePriority), CASE(CommandVolumeShock), CASE(CommandVolumeEnd),
    CASE(CommandVolumeEndHigh), CASE(CommandEcho), CASE(CommandEchoEnd), CASE(ListFull), CASE(ListOver), CASE(ListOverCommand),
    CASE(ListLonger), CASE(ListChanged), CASE(ListLong), CASE(NamesLong), CASE(OneLine),
};

int main(void)
{
    int total = sizeof(cases) / sizeof(cases[0]), failed = 0, i;

    for (i = 0; i < total; ++i) {
        int status;
        pid_t child;

        fflush(NULL);
        child = fork();
        if (!child) {
            Fresh(3);
            cases[i].run();
            _exit(0);
        }
        waitpid(child, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) {
            printf("FAIL server_numbers: %s\n", cases[i].name);
            ++failed;
        }
    }
    printf("server_numbers: %d of %d cases failed\n", failed, total);
    return failed != 0;
}
