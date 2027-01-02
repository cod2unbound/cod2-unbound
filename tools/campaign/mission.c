/* The script worker's local levelWorld. No engine settings, files or network. */
#include "probe.h"
#include "mission.h"
#include "vehicle.h"
#include "actor_vm.h"
#include "combat.h"
#include "controls.h"
#include "surface.h"
#include "world.h"
#include <ctype.h>
#include <strings.h>

extern void Scr_Error(const char *);
extern scr_entref_t Scr_GetEntityRef(unsigned);
extern void Scr_AddStruct(void), Scr_FreeEntityNum(int, int);
extern void Scr_SetClassMap(int), Scr_AddClassField(int, const char *, unsigned);
extern void Scr_AllocGameVariable(void), Scr_IncTime(void), Scr_RunCurrentThreads(void);
extern void Scr_FreeThread(int), Scr_ShutdownSystem(int, int);
extern scr_thread_t Scr_ExecThread(scr_func_t, unsigned);
extern unsigned Scr_GetNumParam(void), Scr_GetSelf(unsigned), FindNextSibling(unsigned);
extern int Scr_GetInt(unsigned), Scr_GetType(unsigned), GetVarType(unsigned), Scr_GetPointerType(unsigned);
extern float Scr_GetFloat(unsigned);
extern const char *Scr_GetString(unsigned), *Scr_GetIString(unsigned), *SL_ConvertToString(unsigned);
extern void Scr_GetVector(unsigned, float *), Scr_AddVector(const float *);
extern void Scr_AddUndefined(void), Scr_AddInt(int), Scr_AddBool(int), Scr_AddFloat(float), Scr_AddString(const char *);
extern void Scr_MakeArray(void), Scr_AddArray(void), Scr_AddEntityNum(int, int);
extern void Scr_SetThreadWaitTime(unsigned, unsigned), Scr_SetThreadNotifyName(unsigned, unsigned);
extern scrVarPub_t scrVarPub;
extern void SpDropWaitOutputs(unsigned, unsigned);
extern int SpCorpseUnreferenced(unsigned);

typedef struct { const char *key, *value; int saved; } Setting;
typedef SpPair Pair;
typedef SpRecord Record;
typedef struct LoopFx {
    struct LoopFx *next;
    SpId id;
    const char *name;
    unsigned interval, started;
    float radius, forward[3], up[3];
} LoopFx;
static SpWorld levelWorld;
typedef struct {
    Setting settings[512];
    Asset assets[SP_MISSION_ASSETS];
    SpEffect effects[2048];
    unsigned effectCount, messages;
    unsigned variables, resources;
    SpMission live;
    const char *viewModel, *ambient, *difficulty;
    LoopFx *loops;
} Mission;
const SpField spMissionFields[] = {
    SP_FIELD(Mission, live.checkpoint, "string"), SP_FIELD(Mission, live.checkpointTick, "u32"),
    SP_FIELD(Mission, live.checkpointId, "u32"), SP_FIELD(Mission, live.deferred, "i32"),
    SP_FIELD(Mission, settings, "key,value,saved[]"), SP_FIELD(Mission, assets, "kind,name[]"),
    SP_FIELD(Mission, effects, "resource,tick,owner,tag,origin,forward,up[]"),
    SP_FIELD(Mission, ambient, "string"), SP_FIELD(Mission, difficulty, "string"),
    SP_FIELD(Mission, live.cullDistance, "f32"), SP_FIELD(Mission, live.fog, "f32[7]"), SP_FIELD(Mission, viewModel, "string"), {0}
};
const SpField spCastFields[] = {
    SP_FIELD(SpCastMember, id, "slot+generation"),
    SP_FIELD(SpCastMember, body, "string"), SP_FIELD(SpCastMember, head, "string"),
    SP_FIELD(SpCastMember, hat, "string"), SP_FIELD(SpCastMember, weapon, "string"),
    SP_FIELD(SpCastMember, weaponTag, "string"),
    SP_FIELD(SpCastMember, prop, "string"), SP_FIELD(SpCastMember, propTag, "string"),
    SP_FIELD(SpCastMember, headTag, "string"), SP_FIELD(SpCastMember, hatTag, "string"),
    SP_FIELD(SpCastMember, finish, "f32[4]"), SP_FIELD(SpCastMember, scripted, "bool"),
    SP_FIELD(SpCastMember, lookWeight, "f32"), SP_FIELD(SpCastMember, painWeight, "f32"),
    SP_FIELD(SpCastMember, directions, "f32[4]"),
    SP_FIELD(SpCastMember, grenade, "weapon-id"),
    SP_FIELD(SpCastMember, release, "vec3"), SP_FIELD(SpCastMember, velocity, "vec3"),
    SP_FIELD(SpCastMember, straight, "string"), SP_FIELD(SpCastMember, down, "string"),
    SP_FIELD(SpCastMember, aimClips[0], "string"),
    SP_FIELD(SpCastMember, aimClips[1], "string"),
    SP_FIELD(SpCastMember, aimClips[2], "string"),
    SP_FIELD(SpCastMember, aimClips[3], "string"),
    SP_FIELD(SpCastMember, aimClips[4], "string"),
    SP_FIELD(SpCastMember, aimClips[5], "string"),
    SP_FIELD(SpCastMember, motion.animation, "string"),
    SP_FIELD(SpCastMember, motion.notify, "string"),
    SP_FIELD(SpCastMember, motion.began, "u32"),
    SP_FIELD(SpCastMember, motion.duration, "u32"),
    SP_FIELD(SpCastMember, motion.nextNote, "u32"),
    SP_FIELD(SpCastMember, motion.rate, "f32"),
    SP_FIELD(SpCastMember, motion.loop, "bool"),
    SP_FIELD(SpCastMember, face.animation, "string"),
    SP_FIELD(SpCastMember, face.notify, "string"),
    SP_FIELD(SpCastMember, face.began, "u32"),
    SP_FIELD(SpCastMember, face.duration, "u32"),
    SP_FIELD(SpCastMember, face.nextNote, "u32"),
    SP_FIELD(SpCastMember, face.rate, "f32"),
    SP_FIELD(SpCastMember, face.loop, "bool"),
    SP_FIELD(SpCastMember, equipment.animation, "string"),
    SP_FIELD(SpCastMember, equipment.began, "u32"),
    SP_FIELD(SpCastMember, equipment.duration, "u32"),
    SP_FIELD(SpCastMember, equipment.rate, "f32"),
    SP_FIELD(SpCastMember, equipment.loop, "bool"),
    {0}
};
static SpHost host;
static Mission mission;

SpMission *MissionLive(void) { return &mission.live; }
static Record *records;
static int observed;
static const char *fields[1024] = {"classname", "targetname", "target", "model", "script_noteworthy",
                               "origin", "angles", "spawnflags", "count", "health"};

static void *Allocate(size_t size)
{
    void *p = SpAlloc(&host, size);
    if (!p)
        Failure("mission-memory", 0);
    return p;
}

static char *Copy(const char *s)
{
    return strcpy(Allocate(strlen(s) + 1), s);
}

static const char *Read(unsigned slot, const char *key)
{
    return SpRead(records + slot, key);
}

static void Write(unsigned slot, const char *key, const char *value)
{
    Record *r = records + slot;
    for (unsigned i = 0; i < r->count; ++i)
        if (!strcasecmp(r->fields[i].key, key)) {
            r->fields[i].value = value;
            return;
        }
    Pair *p = Allocate((r->count + 1) * sizeof(*p));
    if (r->count)
        memcpy(p, r->fields, r->count * sizeof(*p));
    r->fields = p;
    p[r->count++] = (Pair){key, value};
}

static SpEntity *Create(void)
{
    SpEntity *e = SpSpawn(&host);
    if (!e)
        Failure("entity-limit", host.count);
    return e;
}

/* A record is a sequence of NUL-terminated key/value pairs and an empty
   key. The driver validates the BSP bounds before sending its entity data. */
static char *Token(char **cursor, char *end)
{
    char *start = *cursor;
    char *nul = memchr(start, 0, end - start);
    if (!nul)
        Failure("entity-text", host.count);
    *cursor = nul + 1;
    return start;
}

void MissionRead(unsigned bytes)
{
    if (!bytes || bytes > (16u << 20))
        Failure("entity-size", bytes);
    char *data = Allocate(bytes), *end = data + bytes;
    if (fread(data, 1, bytes, stdin) != bytes)
        Failure("entity-stream", 0);
    while (data < end) {
        char *start = data;
        unsigned n = 0;
        while (*Token(&data, end)) {
            Token(&data, end);
            if (++n > 512)
                Failure("field-count", n);
        }
        SpEntity *e = Create();
        unsigned slot = e->pose.id.slot;
        Record *r = &records[slot];
        r->fields = Allocate(n * sizeof(Pair));
        r->count = n;
        for (unsigned i = 0; i < n; ++i) {
            r->fields[i].key = Token(&start, end);
            r->fields[i].value = Token(&start, end);
        }

    }
}

static Setting *FindSetting(const char *key, int create)
{
    for (unsigned i = 0; i < mission.variables; i++)
        if (!strcasecmp(mission.settings[i].key, key))
            return &mission.settings[i];
    if (!create)
        return NULL;
    if (mission.variables == 512)
        Failure("settings", 512);
    Setting *v = &mission.settings[mission.variables++];
    v->key = Copy(key);
    return v;
}

void MissionInit(const char *map)
{
    if (!SpBegin(&host, 32768, 1))
        Failure("host", 0);
    mission.loops = NULL;
    mission.live.actors = Allocate(host.capacity * sizeof(SpCastMember *));
    records = Allocate(host.capacity * sizeof(*records));
    MissionWeapons(&mission.live.inventory);
    mission.difficulty = "medium";
    FindSetting("g_gameskill", 1)->value = "1";
    Create();
    Write(0, "classname", "player");
    Write(0, "team", "allies");
    Write(0, "health", "100");
    Write(0, "maxhealth", "100");
    FindSetting("mapname", 1)->value = map;
}

extern unsigned SL_GetCanonicalString(const char *);
extern void Scr_SetStructField(unsigned, unsigned);
extern scrVmPub_t scrVmPub;
static unsigned fieldCount = 10;
static const char *kinds[1024] = {"string", "string", "string", "string", "string",
                                   "vector", "vector", "int", "int", "int"};

void MissionField(const char *kind, const char *name)
{
    for (unsigned i = 0; i < fieldCount; ++i)
        if (!strcasecmp(fields[i], name))
            return;
    if (fieldCount >= 1024)
        Failure("field-limit", fieldCount);
    fields[fieldCount] = Copy(name);
    kinds[fieldCount++] = Copy(kind);
}

static void PushField(unsigned field, const char *s)
{
    if (!strcmp(kinds[field], "int"))
        Scr_AddInt(atoi(s));
    else if (!strcmp(kinds[field], "float"))
        Scr_AddFloat(strtof(s, NULL));
    else if (!strcmp(kinds[field], "vector")) {
        float v[3] = {0};
        sscanf(s, "%f %f %f", v, v+1, v+2);
        Scr_AddVector(v);
    } else
        Scr_AddString(s);
}

#include "save_mission.inc"

static void InitLevel(void)
{
    unsigned *objects = Allocate(host.count * sizeof(unsigned));
    Scr_MakeArray();
    for (unsigned i = 1; i < host.count; ++i) {
        const char *cls = Read(i, "classname");
        if (!cls || strcmp(cls, "script_struct"))
            continue;
        Scr_AddStruct();
        objects[i] = scrVmPub.top->u.pointerValue;
        Scr_AddArray();
    }
    Scr_SetStructField(scrVarPub.levelId, SL_GetCanonicalString("struct"));
    for (unsigned i = 1; i < host.count; ++i) {
        if (!objects[i])
            continue;
        for (unsigned j = 0; j < records[i].count; ++j) {
            Pair pair = records[i].fields[j];
            for (unsigned f = 0; f < fieldCount; ++f)
                if (!strcasecmp(pair.key, fields[f])) {
                    PushField(f, pair.value);
                    Scr_SetStructField(objects[i], SL_GetCanonicalString(fields[f]));
                    break;
                }
        }
    }
    Scr_AddEntityNum(0, 0);
    Scr_SetStructField(scrVarPub.levelId, SL_GetCanonicalString("player"));
    Scr_AddBool(0);
    Scr_SetStructField(scrVarPub.animId, SL_GetCanonicalString("chatinitialized"));
}

void MissionBind(void)
{
    MissionField("string", "type");
    MissionField("string", "team");
    MissionField("float", "radius");
    MissionField("string", "anim_movement");
    MissionField("string", "weapon");
    MissionField("string", "grenadeweapon");
    MissionField("int", "grenadeammo");
    MissionField("int", "dropweapon");
    MissionField("int", "holdfire");
    MissionField("string", "anim_gunhand");
    MissionField("string", "anim_guninhand");
    MissionField("int", "anim_prevputguninhandtime");
    MissionField("int", "anim_suppressingenemy");
    MissionField("string", "anim_pose");
    MissionField("float", "suppressionwait");
    Scr_AllocGameVariable();
    Scr_SetClassMap(0);
    MissionPresentation(&mission.live.display, &host);
    ActorVMBind();
    TurretBind();
    MissionField("int", "useable");
    /* Only maps with an authored value need a native field. Elsewhere
       the script owns the optional variable, including its lifetime. */
    for (unsigned i = 1; i < host.count; ++i)
        if (Read(i,"playerspread")) {
            MissionField("float","playerspread");
            break;
        }
    for (unsigned i = 0; i < fieldCount; ++i)
        Scr_AddClassField(0, fields[i], i);
}

static SpEntity *Entity(unsigned cls, unsigned n)
{
    if (cls || n >= host.count || !host.entities[n].pose.id.generation)
        Failure("entity", n);
    return &host.entities[n];
}

void Scr_GetObjectField(unsigned cls, int n, int field)
{
    if (cls == 1) {
        MissionHudField(n, field, 0);
        return;
    }
    SpEntity *e = Entity(cls, n);
    if (VehicleField(e->pose.id,fields[field],0)) return;
    if (ActorVMField(e->pose.id, fields[field], 0)) return;
    if (field == 5 || field == 6)
        Scr_AddVector(field == 5 ? e->pose.origin : e->pose.angles);
    else {
        const char *v = Read(n, fields[field]);
        if (v)
            PushField(field, v);
        else if (field == 3)
            Scr_AddString("");
        else if ((field >= 7 && field < 10) || !strcmp(fields[field],"grenadeammo") ||
                 !strcmp(fields[field],"useable"))
            Scr_AddInt(0);
    }
}

static void AssignOrigin(SpEntity *e)
{
    float p[3];
    Scr_GetVector(0,p);
    if (memcmp(p,e->pose.origin,sizeof(p))) {
        memcpy(e->pose.origin,p,sizeof(p));
        if (levelWorld.host->pictureCuts)
            levelWorld.host->pictureCuts[e->pose.id.slot] = levelWorld.host->state.tick;
        /* Script placement moves the start of the route, not its goal. */
        VehicleRelocated(e->pose.id);
        ActorVMRelocated(e->pose.id);
    }
}

int Scr_SetObjectField(unsigned cls, int n, int field)
{
    if (cls == 1) {
        MissionHudField(n, field, 1);
        return 1;
    }
    SpEntity *e = Entity(cls, n);
    if (VehicleField(e->pose.id,fields[field],1)) return 1;
    if (ActorVMField(e->pose.id, fields[field], 1)) return 1;
    if (!strcmp(kinds[field], "actor")) return 0;
    if (field == 5)
        AssignOrigin(e);
    else if (field == 6)
        Scr_GetVector(0,e->pose.angles);
    else if (!Scr_GetType(0))
        Write(n, fields[field], NULL);
    else if (!strcmp(kinds[field],"int")) {
        char number[32];
        int value = Scr_GetInt(0);
        snprintf(number,sizeof(number),"%d",value);
        Write(n,fields[field],Copy(number));
        if (field == 9) levelWorld.bodies[n].health = value;
    } else if (!strcmp(kinds[field],"float") || !strcmp(kinds[field],"vector")) {
        char number[96];
        if (*kinds[field] == 'f') snprintf(number,sizeof(number),"%.9g",Scr_GetFloat(0));
        else {
            vec3_t v;
            Scr_GetVector(0,v);
            snprintf(number,sizeof(number),"%.9g %.9g %.9g",v[0],v[1],v[2]);
        }
        Write(n,fields[field],Copy(number));
    } else
        Write(n,fields[field],Copy(Scr_GetString(0)));
    return 1;
}

static void Lookup(int array, int nodes)
{
    unsigned args = Scr_GetNumParam();
    if (args != 2 && !(array && !args))
        Failure("lookup-arguments", args);
    /* Pushing the first result drops the VM's argument references.
       Keep temporary strings alive for the entire entity scan. */
    extern unsigned Scr_GetConstString(unsigned);
    extern void SL_AddRefToString(unsigned), SL_RemoveRefToString(unsigned);
    unsigned valueId = args ? Scr_GetConstString(0) : 0;
    unsigned keyId = args ? Scr_GetConstString(1) : 0;
    if (args) {
        SL_AddRefToString(valueId);
        SL_AddRefToString(keyId);
    }
    const char *name = args ? SL_ConvertToString(valueId) : NULL;
    const char *key = args ? SL_ConvertToString(keyId) : NULL;
    int found = 0;
    if (array)
        Scr_MakeArray();
    for (unsigned i = 0; i < host.count; ++i) {
        if (!host.entities[i].pose.id.generation)
            continue;
        const char *cls = Read(i, "classname");
        if (!cls || nodes != (!strncmp(cls, "node_", 5) ? 1 :
                             !strncmp(cls, "info_vehicle_node", 17) ? 2 : 0))
            continue;
        const char *value = key ? Read(i, key) : NULL;
        if (key && (!value || strcmp(value, name)))
            continue;
        /* Named waves count the soldiers still in play. Keep the name
           on the corpse for existing references and death callbacks. */
        if (i && key && !strcasecmp(key,"targetname") && levelWorld.bodies[i].dead &&
            ActorVMCanFreeCorpse(host.entities[i].pose.id))
            continue;
        if (!array && found)
            Failure("ambiguous-entity", i);
        Scr_AddEntityNum(i, 0);
        if (array)
            Scr_AddArray();
        found = 1;
    }
    if (args) {
        SL_RemoveRefToString(keyId);
        SL_RemoveRefToString(valueId);
    }
}

/* A map actor with the spawner bit is a template, never a live person. */
static int ActorKind(unsigned slot)
{
    const char *cls = Read(slot, "classname");
    if (!cls || strncmp(cls, "actor_", 6))
        return 0;
    const char *flags = Read(slot, "spawnflags");
    return flags && (atoi(flags)&1) ? 2 : 1;
}

static const char *Team(unsigned slot)
{
    const char *team = Read(slot, "team");
    if (team) return team;
    const char *cls = Read(slot, "classname");
    if (!strncmp(cls, "actor_ally_", 11)) return "allies";
    if (!strncmp(cls, "actor_axis_", 11)) return "axis";
    return "neutral";
}

static SpCastMember *Actor(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum, ref.entnum);
    SpCastMember **slot = mission.live.actors + ref.entnum;
    if (!*slot || (*slot)->id.generation != e->pose.id.generation) {
        *slot = Allocate(sizeof(SpCastMember));
        (*slot)->id = e->pose.id;
        (*slot)->body = Read(ref.entnum, "model");
        (*slot)->motion.rate = 1;
        Write(ref.entnum, "anim_movement", "stop");
    }
    return *slot;
}
static void IsPlayer(void)
{
    if (Scr_GetType(0) != 1 || Scr_GetPointerType(0) != 0x15) { Scr_AddBool(0); return; }
    scr_entref_t ref = Scr_GetEntityRef(0);
    Scr_AddBool(!ref.classnum && !ref.entnum);
}

static void GetEnt(void) { Lookup(0, 0); }
static void GetEntArray(void) { Lookup(1, 0); }
static void Defined(void)
{
    int type = Scr_GetType(0);
    /* A script may still have a reference to a removed entity. */
    Scr_AddBool(type != 0 && (type != 1 || Scr_GetPointerType(0) != 0x14));
}
static void Set(int saved)
{
    Setting *v = FindSetting(Scr_GetString(0), 1);
    /* Failure messages carry a localization key, not a plain string. */
    v->value = Copy(Scr_GetType(1) == 3 ? Scr_GetIString(1) : Scr_GetString(1));
    v->saved |= saved;
    if (!strcasecmp(v->key,"ui_moscow_rec_skill") && (unsigned)atoi(v->value) < 4)
        mission.live.display.recommended = atoi(v->value);
}
static void SetCvar(void) { Set(0); }
static void SetSaved(void) { Set(1); }

/* Keep campaign awards in the same private, replayed settings as the
   mission flags. Only a successful transition publishes them to disk. */
static void GiveAchievement(void)
{
    const char *name = Scr_GetString(0);
    char key[96];
    if (!*name || strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != strlen(name) ||
        snprintf(key,sizeof(key),"award.%s",name) >= (int)sizeof(key)) {
        Stop("function invalid-achievement");
        return;
    }
    Setting *v = FindSetting(key,1);
    v->value = "1";
    v->saved = 1;
    printf("Campaign achievement %s at tick %u\n",name,host.state.tick);
}

const char *SpFailureReason(void)
{
    const Setting *setting = FindSetting("ui_deadquote",0);
    const char *text = setting ? setting->value : NULL;
    if (text && *text == '@') ++text;
    return text;
}

const char *SpMissionAward(unsigned index)
{
    for (unsigned i = 0; i < mission.variables; ++i) {
        const Setting *v = mission.settings+i;
        if (v->saved && !strncmp(v->key,"award.",6) && !index--) return v->key+6;
    }
    return NULL;
}
static const char *Value(void)
{
    const char *name = Scr_GetString(0);
    Setting *v = FindSetting(name, 0);
    /* A window without a menu profile starts with the same ten pages
       of five unplayed levels as progress.settings. The end script
       indexes this string before its first setSavedCvar. */
    if (!v && !strcasecmp(name,"mis_difficulty"))
        return "0000000000" "0000000000" "0000000000" "0000000000" "0000000000";
    return v ? v->value : "";
}

/* The level art script sets defaults and then overrides them by map.
   Pass only its final numeric bloom settings across the VM boundary.
   The player still controls whether the renderer enables glow. */
void SpApplyGlow(void (*set)(const char *, float))
{
    static const char *const names[] = {
        "r_glowRadius0", "r_glowRadius1", "r_glowBloomCutoff", "r_glowBloomDesaturation",
        "r_glowBloomIntensity0", "r_glowBloomIntensity1",
        "r_glowSkyBleedIntensity0", "r_glowSkyBleedIntensity1"
    };
    for (unsigned i = 0; i < sizeof(names)/sizeof(*names); ++i) {
        const Setting *setting = FindSetting(names[i],0);
        if (!setting || !setting->saved || !setting->value) continue;
        char *end;
        float value = strtof(setting->value,&end);
        if (end != setting->value && !*end && isfinite(value) && value >= 0)
            set(names[i],value);
    }
}

float SpCompassRange(void)
{
    const Setting *setting = FindSetting("cg_hudCompassMaxRange",0);
    float range = setting && setting->value ? strtof(setting->value,NULL) : 0;
    return isfinite(range) && range > 0 ? range : 1500;
}

static void GetCvar(void) { Scr_AddString(Value()); }
static void GetCvarInt(void) { Scr_AddInt(atoi(Value())); }
static void GetCvarFloat(void) { Scr_AddFloat(strtof(Value(), NULL)); }
static void GetTime(void) { Scr_AddInt(host.state.tick * SP_TICK_MS); }
static void Lower(void)
{
    char *text = Copy(Scr_GetString(0));
    for (char *p = text; *p; ++p)
        *p = tolower((unsigned char)*p);
    Scr_AddString(text);
}
static void Fog(int exponential)
{
    if (Scr_GetNumParam() != (exponential ? 5 : 6))
        Failure("fog-arguments", Scr_GetNumParam());
    float *f = mission.live.fog;
    f[0] = exponential ? 0 : Scr_GetFloat(0);
    f[1] = exponential ? 1 : Scr_GetFloat(1);
    f[2] = exponential ? Scr_GetFloat(0) : 1;
    for (int i = 3; i <= 6; i++)
        f[i] = Scr_GetFloat(i - 1 - exponential);
    if (f[0] < 0 || f[0] >= f[1] || f[6] < 0 || (exponential && (f[2] <= 0 || f[2] >= 1)))
        Failure("fog-range", 0);
    for (int i = 3; i <= 5; i++)
        if (f[i] < 0 || f[i] > 1)
            Failure("fog-color", i);
}
static void ExpFog(void) { Fog(1); }
static void CullFog(void) { Fog(0); }

/* Index by kind as well as name. The scene consumer loads these resources. */
static int Register(const char *kind, const char *name)
{
    /* G_ModelIndex compares without regard to case. The first spelling
       is also a script array key, including for damaged tank models. */
    int model = !strcmp(kind,"model");
    for (unsigned i = 0; i < mission.resources; ++i)
        if (!strcmp(mission.assets[i].kind, kind) &&
            !(model ? strcasecmp(mission.assets[i].name,name) : strcmp(mission.assets[i].name,name)))
            return i + 1;
    if (!*name || mission.resources == SP_MISSION_ASSETS)
        Failure("resource", mission.resources);
    mission.assets[mission.resources++] = (Asset){kind, Copy(name)};
    return mission.resources;
}
static void Model(void) { Register("model", Scr_GetString(0)); }
static void Item(void) { Register("item", Scr_GetString(0)); }
static void Shock(void) { Register("shellshock", Scr_GetString(0)); }
static void Menu(void) { Register("menu", Scr_GetString(0)); }
static void Shader(void) { Register("shader", Scr_GetString(0)); }
static void Localized(void) { Register("string", Scr_GetIString(0)); }
static void Fx(void) { Scr_AddInt(Register("fx", Scr_GetString(0))); }
static void ViewModel(scr_entref_t ref)
{
    if (ref.entnum || ref.classnum)
        Failure("player", ref.entnum);
    mission.live.hands = mission.viewModel = Copy(Scr_GetString(0));
}

static void GetNodeArray(void) { Lookup(1, 1); }
static void GetNode(void) { Lookup(0, 1); }
static void Turret(void) { Register("turret", Scr_GetString(0)); }
static void Vehicle(void) { Register("vehicle", Scr_GetString(0)); }
static void Rumble(void) { Register("rumble", Scr_GetString(0)); }
static void MusicPlay(void)
{
    SpPresentation *ui = &mission.live.display;
    const char *alias = Scr_GetString(0);
    if (!*alias || strlen(alias) >= sizeof(ui->music)) Failure("music-alias",0);
    strcpy(ui->music,alias);
    ui->musicFadeMs = 0;
    ++ui->musicSerial;
}
static void MusicStop(void)
{
    SpPresentation *ui = &mission.live.display;
    float seconds = Scr_GetNumParam() ? Scr_GetFloat(0) : 0;
    if (!(seconds >= 0 && seconds <= 3600)) Failure("music-fade",0);
    ui->music[0] = 0;
    ui->musicFadeMs = (unsigned)(seconds*1000 + .5f);
    ++ui->musicSerial;
}
static void Ambient(void) { mission.ambient = Copy(Scr_GetString(0)); }
static void Cull(void) { mission.live.cullDistance = Scr_GetFloat(0); }
static void Difficulty(void) { Scr_AddString(mission.difficulty); }
static void AssertTrue(void)
{
    if (!Scr_GetInt(0))
        Failure("assertion", host.state.tick);
}
static unsigned RandomBits(void)
{
    host.state.seed = 1664525u * host.state.seed + 1013904223u;
    return host.state.seed;
}
static void RandomInt(void)
{
    int n = Scr_GetInt(0);
    if (n <= 0) {
        if (!MissionPlayErrors()) Failure("random-limit", 0);
        Scr_Error("RandomInt parm must be positive integer.");
        return;
    }
    Scr_AddInt((int)(((uint64_t)RandomBits() * n) >> 32));
}
static void RandomFloat(void) { Scr_AddFloat((RandomBits() >> 8) * (1.f / 16777216) * Scr_GetFloat(0)); }
static const char *gunModels[SP_WEAPONS], *projectileModels[SP_WEAPONS];

static SpEntity *SpawnClass(const char *cls)
{
    SpEntity *e = Create();
    unsigned slot = e->pose.id.slot;
    records[slot] = (Record){0};
    Write(slot, "classname", Copy(cls));
    if (!strncasecmp(cls,"weapon_",7)) {
        const char *model = gunModels[SpWeaponIndex(&mission.live.inventory,cls+7)];
        if (model) {
            Write(slot,"model",model);
            e->visible = 1;
            SpBodyFor(&levelWorld,e->pose.id);
        }
    }
    return e;
}

/* Swap before movement reads the loadout. Keep the outgoing ammunition
   with the pickup until its trigger delivers the old gun to the script. */
int MissionTakePrimary(SpId pickup, int fixedAmmo)
{
    SpInventory *inv = &mission.live.inventory;
    const char *name = SpPickupName(&levelWorld,pickup);
    int index = name ? SpWeaponIndex(inv,name) : 0;
    SpWeapon *item = inv->items+index;
    if (!index || item->kind != SP_PRIMARY || item->owned) return 0;
    int old = 0;
    if (inv->slots[0] && inv->slots[1]) {
        old = inv->selected;
        if (old != inv->slots[0] && old != inv->slots[1]) return 0;
    }
    const char *ammo = Read(pickup.slot,"pickupammo");
    int clip = 0, reserve = 0;
    if (ammo && (sscanf(ammo,"%d %d",&clip,&reserve) != 2 || clip < 0 ||
                 clip > item->capacity || reserve < 0)) return 0;
    if (!SpTakePickup(&levelWorld,pickup)) return 0;
    if (old) {
        char rounds[48];
        snprintf(rounds,sizeof(rounds),"%d %d",inv->items[old].clip,inv->items[old].reserve);
        Write(pickup.slot,"exchangeammo",Copy(rounds));
        host.queue[host.pending-1].weapon = old;
        SpTake(inv,old);
    }
    if (!SpGive(inv,index)) return 0;
    if (ammo) {
        item->clip = clip;
        item->reserve = reserve;
    } else if (fixedAmmo > 0) {
        /* A fresh pickup can have a fixed supply even when giveweapon
           starts empty. A swapped gun always keeps its actual rounds. */
        int total = fixedAmmo < item->maximum ? fixedAmmo : item->maximum;
        item->clip = total < item->capacity ? total : item->capacity;
        item->reserve = total - item->clip;
    }
    inv->selected = index;
    return 1;
}

static void Spawn(void)
{
    SpEntity *e = SpawnClass(Scr_GetString(0));
    unsigned slot = e->pose.id.slot;
    Scr_GetVector(1, e->pose.origin);
    if (Scr_GetNumParam() > 2)
        Write(slot, "spawnflags", Copy(Scr_GetString(2)));
    Scr_AddEntityNum(slot, 0);
}
/* Damage and death listeners compare the attacker with the player.
   Use the map for environmental causes and stale generation IDs. */
static void PushAttacker(SpHost *h, SpId attacker)
{
    if (SpResolve(h,attacker)) {
        Scr_AddEntityNum(attacker.slot,0);
        return;
    }
    for (unsigned i = 1; i < h->count; ++i) {
        const char *cls = Read(i,"classname");
        if (cls && !strcmp(cls,"worldspawn") && h->entities[i].pose.id.generation) {
            Scr_AddEntityNum(i,0);
            return;
        }
    }
    Scr_AddUndefined();
}

/* A listener woken by the same notify can still hold the VM object
   after delete. This includes a vehicle crossing a trigger at the end
   of its route. Keep its type and authored script fields on that object,
   never on the next occupant of the slot. Native methods stay unavailable. */
static void RetainScriptFields(unsigned slot)
{
    extern unsigned Scr_GetEntityId(int,int), GetVariable(unsigned,unsigned), FindVariable(unsigned,unsigned);
    Record *r = records+slot;
    for (unsigned j = 0; j < r->count; ++j) {
        Pair pair = r->fields[j];
        if (!pair.value || (strncasecmp(pair.key,"script_",7) && strcasecmp(pair.key,"vehicletype"))) continue;
        for (unsigned f = 0; f < fieldCount; ++f) {
            if (strcasecmp(pair.key,fields[f])) continue;
            unsigned object = Scr_GetEntityId(slot,0);
            unsigned key = SL_GetCanonicalString(fields[f]);
            if (!FindVariable(object,key)) {
                GetVariable(object,key);
                PushField(f,pair.value);
                Scr_SetStructField(object,key);
            }
            break;
        }
    }
}

static void FreeEntity(SpId id)
{
    RetainScriptFields(id.slot);
    if (!SpRemove(&host,id)) Failure("delete",id.slot);
    Scr_FreeEntityNum(id.slot,0);
}

/* A dead passenger can still be linked when its carrier leaves the
   level. End that corpse's lifetime before the carrier's death listeners
   run. A fresh casualty still needs its own queued death notification. */
static void FreeDeadRiders(SpId parent)
{
    for (unsigned i = 1; i < host.count; ++i) {
        SpEntity *e = host.entities+i;
        if (e->parent.generation == parent.generation && ActorVMCanFreeCorpse(e->pose.id))
            FreeEntity(e->pose.id);
    }
}

static void Delete(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum, ref.entnum);
    extern void Scr_NotifyNum(int, int, unsigned, unsigned), SL_RemoveRefToString(unsigned);
    extern unsigned SL_GetString_(const char *, unsigned, int);
    if (!ref.entnum) Failure("delete-player",0);
    unsigned death = SL_GetString_("death",0,0xf);
    PushAttacker(&host,(SpId){0});
    Scr_NotifyNum(ref.entnum,ref.classnum,death,1);
    SL_RemoveRefToString(death);
    FreeDeadRiders(e->pose.id);
    FreeEntity(e->pose.id);
}
static void Hide(scr_entref_t ref) { Entity(ref.classnum, ref.entnum)->visible = 0; }
static void Show(scr_entref_t ref) { Entity(ref.classnum, ref.entnum)->visible = 1; }
static void Flag(scr_entref_t ref, const char *name, const char *value)
{
    Entity(ref.classnum, ref.entnum);
    Write(ref.entnum, name, value);
}
static void Solid(scr_entref_t ref) { SpBodyFor(&levelWorld, Entity(ref.classnum, ref.entnum)->pose.id)->solid = 1; }
static void NotSolid(scr_entref_t ref) { SpBodyFor(&levelWorld, Entity(ref.classnum, ref.entnum)->pose.id)->solid = 0; }
void MissionPaths(scr_entref_t ref, int disabled) { Flag(ref, "paths", disabled ? "0" : "1"); }
static void Disconnect(scr_entref_t ref) { Flag(ref, "paths", "0"); }
static void Connect(scr_entref_t ref) { Flag(ref, "paths", "1"); }

extern void vectoangles(const float *, float *), AngleVectors(const float *, float *, float *, float *);
static void VehicleNode(void) { Lookup(0, 2); }
static void VehicleNodes(void) { Lookup(1, 2); }
static void ToAngles(void)
{
    vec3_t v, angles;
    Scr_GetVector(0, v);
    vectoangles(v, angles);
    Scr_AddVector(angles);
}
static void Axis(int n)
{
    vec3_t angles, axes[3];
    Scr_GetVector(0, angles);
    AngleVectors(angles, axes[0], axes[1], axes[2]);
    Scr_AddVector(axes[n]);
}
static void Forward(void) { Axis(0); }
static void Right(void) { Axis(1); }
static void Up(void) { Axis(2); }
static void Cos(void) { Scr_AddFloat(cosf(Scr_GetFloat(0) * (float)(M_PI / 180))); }
static void Sin(void) { Scr_AddFloat(sinf(Scr_GetFloat(0) * (float)(M_PI / 180))); }
static void IntValue(void)
{
    if (Scr_GetType(0) == 2) {
        Scr_AddInt(atoi(Scr_GetString(0)));
        return;
    }
    float f = Scr_GetFloat(0);
    if (!isfinite(f) || f < -2147483648.f || f >= 2147483648.f)
        Failure("int-range", 0);
    Scr_AddInt((int)f);
}
static void PrintLine(void)
{
    /* Count diagnostic output without writing script data to the test log. */
    ++mission.messages;
}
static void SetModel(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum, ref.entnum);
    const char *name = Scr_GetString(0);
    e->pose.model = *name ? Register("model", name) : 0;
    Write(ref.entnum, "model", e->pose.model ? mission.assets[e->pose.model-1].name : "");
    /* A prop can already have an animation when the script swaps its
       rig. Both rendering and joint queries must use the new body. */
    SpCastMember *a = mission.live.actors[ref.entnum];
    if (ActorKind(ref.entnum) == 1 || (a && a->id.generation == e->pose.id.generation))
        Actor(ref)->body = Read(ref.entnum,"model");
    /* A death handler may already have hidden the vehicle in favour
       of a separate sinking model before the wreck animation starts. */
    const char *kind = Read(ref.entnum,"classname");
    if (e->visible || !levelWorld.bodies[ref.entnum].dead || !kind || strcmp(kind,"script_vehicle"))
        e->visible = *name != 0;
}
static void Shadow(scr_entref_t ref) { Flag(ref, "shadowhint", Copy(Scr_GetString(0))); }
static void LoopSound(scr_entref_t ref) { Flag(ref, "loopsound", Copy(Scr_GetString(0))); }
static void StopLoop(scr_entref_t ref) { Flag(ref, "loopsound", NULL); }
static void PlayEffect(void)
{
    int id = Scr_GetInt(0);
    if (id < 1 || (unsigned)id > mission.resources || strcmp(mission.assets[id-1].kind, "fx"))
        Failure("effect-id", id);
    if (Scr_GetNumParam() < 2 || Scr_GetNumParam() > 4)
        Failure("effect", mission.effectCount);
    SpEffect *fx = &mission.effects[mission.effectCount++ % 2048];
    *fx = (SpEffect){0};
    fx->resource = id;
    fx->tick = host.state.tick;
    for (unsigned i = 1; i < Scr_GetNumParam(); ++i)
        Scr_GetVector(i, fx->vectors[i-1]);
}

static void EffectOnTag(void)
{
    int id = Scr_GetInt(0);
    scr_entref_t ref = Scr_GetEntityRef(1);
    SpEntity *e = Entity(ref.classnum, ref.entnum);
    if (id < 1 || (unsigned)id > mission.resources || strcmp(mission.assets[id-1].kind,"fx"))
        Failure("effect-id", id);
    SpEffect *fx = &mission.effects[mission.effectCount++ % 2048];
    *fx = (SpEffect){.resource = id, .tick = host.state.tick, .owner = e->pose.id, .tag = Copy(Scr_GetString(2))};
    memcpy(fx->vectors[0], e->pose.origin, sizeof(vec3_t));
}

/* The presentation cursor is local to the client. A restored VM keeps
   its sight history, without playing a second copy of past explosions. */
/* Arms draws the burst itself, including its surface fallback. Store
   the sight history in the same checkpointed ring as scripted smoke. */
void MissionBurstSight(const char *name, const float *origin)
{
    const char *profile = CallsSightName(name);
    if (!profile) return;
    unsigned id = Register("burst",profile);
    SpEffect *fx = &mission.effects[mission.effectCount++ % 2048];
    *fx = (SpEffect){.resource = id, .tick = host.state.tick};
    memcpy(fx->vectors[0],origin,sizeof(vec3_t));
    if (getenv("COD2_CAMPAIGN_COMBAT"))
        fprintf(stderr,"Burst sight %s tick %u at %.1f %.1f %.1f\n",profile,fx->tick,
                origin[0],origin[1],origin[2]);
}

unsigned SpEffectCount(void) { return mission.effectCount; }

const char *SpNextEffect(unsigned *cursor, float *origin, float *direction)
{
    if (*cursor >= mission.effectCount) return NULL;
    unsigned capacity = sizeof(mission.effects)/sizeof(mission.effects[0]);
    if (mission.effectCount-*cursor > capacity) *cursor = mission.effectCount-capacity;
    const SpEffect *fx;
    do {
        if (*cursor >= mission.effectCount) return NULL;
        fx = mission.effects + (*cursor)++ % capacity;
    } while (!strcmp(mission.assets[fx->resource-1].kind,"burst"));
    memcpy(origin,fx->vectors[0],sizeof(vec3_t));
    memcpy(direction,fx->vectors[1],sizeof(vec3_t));
    SpEntity *e = SpResolve(&host,fx->owner);
    vec3_t transform[4];
    if (e && fx->tag && CallsTag(e,mission.live.actors[fx->owner.slot],
                                 Read(fx->owner.slot,"model"),fx->tag,transform)) {
        memcpy(origin,transform[3],sizeof(vec3_t));
        memcpy(direction,transform[0],sizeof(vec3_t));
    }
    float length = sqrtf(direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2]);
    for (int i = 0; i < 3; ++i) direction[i] = length ? direction[i]/length : i == 2;
    return mission.assets[fx->resource-1].name;
}

static void NormalHealth(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum, ref.entnum);
    SpBody *b = SpBodyFor(&levelWorld, e->pose.id);
    float fraction = Scr_GetFloat(0);
    if (!(fraction >= 0 && fraction <= 1))
        Failure("normal-health", ref.entnum);
    const char *limit = Read(ref.entnum, "maxhealth");
    int maximum = limit ? atoi(limit) : 100;
    b->health = (int)lroundf(maximum * fraction);
    char value[24];
    snprintf(value, sizeof(value), "%d", b->health);
    Write(ref.entnum, "health", Copy(value));
}

static void TurretMode(scr_entref_t ref) { Flag(ref, "mode", Copy(Scr_GetString(0))); }
static void TurretSpread(scr_entref_t ref)
{
    float spread = Scr_GetFloat(0);
    if (!(spread >= 0 && spread <= 180)) Stop("method turret-spread");
    char value[32];
    snprintf(value,sizeof(value),"%.9g",spread);
    Flag(ref,"aispread",Copy(value));
}
static void Alive(void)
{
    if (Scr_GetType(0) != 1 || Scr_GetPointerType(0) != 0x15) {
        Scr_AddBool(0);
        return;
    }
    scr_entref_t ref = Scr_GetEntityRef(0);
    SpBody *b = SpBodyFor(&levelWorld, Entity(ref.classnum, ref.entnum)->pose.id);
    Scr_AddBool(!b->dead && b->health > 0);
}

/* The targeting volume belongs to the controller assist system. Mouse
   input remains direct, even when a script enables that volume. */
static void EnableAssist(scr_entref_t ref) { Flag(ref,"aimassist","1"); }
static void DisableAssist(scr_entref_t ref) { Flag(ref,"aimassist","0"); }

static void Damageable(scr_entref_t ref)
{
    SpBodyFor(&levelWorld, Entity(ref.classnum, ref.entnum)->pose.id)->damageable = Scr_GetInt(0) ? 1 : -1;
}

static void IgnoreGoals(scr_entref_t ref)
{
    Flag(ref, "ignoregoals", Scr_GetInt(0) ? "1" : "0");
}

static Pair tags[32768];
static vec3_t tagPose[32768][4];
static unsigned tagCount;
void MissionTag(const char *model, const char *tag, const float transform[4][3])
{
    if (tagCount == 32768)
        Failure("tag-limit", tagCount);
    memcpy(tagPose[tagCount],transform,sizeof(tagPose[0]));
    tags[tagCount++] = (Pair){Copy(model), Copy(tag)};
}
extern void AnglesToAxis(const float *, vec3_t *), AxisToAngles(vec3_t *, float *);
extern void MatrixMultiply43(const float (*)[3], const float (*)[3], float (*)[3]);
/* The model catalogue retains part order from the first LOD. The head
   is a separate rig whose root is bound to the matching body joint. */
static int FindPart(const char *model, const char *name, int index)
{
    if (!model || index < 0) return -1;
    for (unsigned i = 0; i < tagCount; ++i) {
        if (strcasecmp(tags[i].key,model)) continue;
        if (name ? !strcasecmp(tags[i].value,name) : index-- == 0) return (int)i;
    }
    return -1;
}

static void PartName(void)
{
    int i = FindPart(Scr_GetString(0),NULL,Scr_GetInt(1));
    if (i < 0) Stop("function missing-model-part");
    Scr_AddString(tags[i].value);
}

const vec3_t *MissionFindTag(const char *model, const char *tag)
{
    for (unsigned i = 0; model && tag && i < tagCount; ++i)
        if (!strcasecmp(tags[i].key,model) && !strcasecmp(tags[i].value,tag)) return tagPose[i];
    return NULL;
}
static void TagPose(scr_entref_t ref, int angles)
{
    SpEntity *e = Entity(ref.classnum,ref.entnum);
    const char *model = Read(ref.entnum,"model"), *tag = Scr_GetString(0);
    SpCastMember *a = mission.live.actors[ref.entnum];
    vec3_t result[4], orientation;
    if (!CallsTag(e,a,model,tag,result)) {
        int root = a && a->id.generation == e->pose.id.generation ? FindPart(a->head,NULL,0) : -1;
        int part = root >= 0 ? FindPart(a->head,tag,0) : -1;
        vec3_t joint[4];
        if (part < 0 || !CallsTag(e,a,a->body,tags[root].value,joint))
            Stop("method missing-model-tag");
        MatrixMultiply43(tagPose[part],joint,result);
    }
    if (angles) AxisToAngles(result,orientation);
    Scr_AddVector(angles ? orientation : result[3]);
}
static void TagOrigin(scr_entref_t ref) { TagPose(ref,0); }
static void TagAngles(scr_entref_t ref) { TagPose(ref,1); }
static void Link(scr_entref_t ref)
{
    SpEntity *child = Entity(ref.classnum, ref.entnum);
    scr_entref_t other = Scr_GetEntityRef(0);
    SpEntity *base = Entity(other.classnum, other.entnum);
    unsigned args = Scr_GetNumParam();
    const char *tag = args >= 2 && Scr_GetType(1) ? Scr_GetString(1) : NULL;
    vec3_t parent[4], anchor[4];
    AnglesToAxis(base->pose.angles,parent);
    memcpy(parent[3],base->pose.origin,sizeof(vec3_t));
    memcpy(anchor,parent,sizeof(parent));
    if (tag && *tag) {
        const char *model = Read(other.entnum, "model");
        unsigned i = 0;
        while (model && i < tagCount &&
               (strcasecmp(tags[i].key, model) || strcasecmp(tags[i].value, tag)))
            ++i;
        if (!model || i == tagCount)
            Stop("method linkto-missing-tag");
        if (!levelWorld.bodies[ref.entnum].brush ||
            !CallsTag(base,mission.live.actors[other.entnum],model,tag,anchor))
            MatrixMultiply43(tagPose[i],parent,anchor);
    }
    if (args > 2) {
        vec3_t offset[4], orientation = {0}, result[4];
        if (args > 3) Scr_GetVector(3,orientation);
        AnglesToAxis(orientation,offset);
        Scr_GetVector(2,offset[3]);
        MatrixMultiply43(offset,anchor,result);
        memcpy(child->pose.origin,result[3],sizeof(vec3_t));
        AxisToAngles(result,child->pose.angles);
    }
    /* Without an explicit offset the world pose is retained. The tag is
       required by the animation consumer when the parent starts moving. */
    Write(ref.entnum, "parenttag", tag ? Copy(tag) : NULL);
    if (!SpLink(&host, child->pose.id, base->pose.id))
        Failure("link-cycle", ref.entnum);
    VehicleLink(child->pose.id,base->pose.id,tag);
}
static void Unlink(scr_entref_t ref)
{
    SpSyncLinks(&host);
    SpLink(&host, Entity(ref.classnum, ref.entnum)->pose.id, (SpId){0});
}

static void Motion(scr_entref_t ref, int turn, int axis)
{
    vec3_t to;
    SpPose *pose = &Entity(ref.classnum, ref.entnum)->pose;
    if (axis < 0)
        Scr_GetVector(0, to);
    else {
        memcpy(to, turn ? pose->angles : pose->origin, sizeof(to));
        to[axis] += Scr_GetFloat(0);
    }
    float t = Scr_GetFloat(1);
    float accel = Scr_GetNumParam() > 2 ? Scr_GetFloat(2) : 0;
    float decel = Scr_GetNumParam() > 3 ? Scr_GetFloat(3) : 0;
    if (axis == -2) {
        float area = t - .5f*(accel+decel);
        for (int i = 0; i < 3; ++i)
            to[i] = (turn ? pose->angles[i] : pose->origin[i]) + to[i]*area;
    }
    if (!SpMove(&levelWorld, pose->id, turn, to, t, accel, decel))
        Failure("motion", ref.entnum);
}
static void MoveGravity(scr_entref_t ref)
{
    vec3_t velocity;
    Scr_GetVector(0,velocity);
    if (!SpGravity(&levelWorld,Entity(ref.classnum,ref.entnum)->pose.id,velocity,Scr_GetFloat(1),800))
        Failure("gravity-motion",ref.entnum);
}
static void MoveTo(scr_entref_t ref) { Motion(ref, 0, -1); }
static void RotateVelocity(scr_entref_t ref) { Motion(ref, 1, -2); }
static void MoveVelocity(scr_entref_t ref) { Motion(ref, 0, -2); }
static void RotateTo(scr_entref_t ref) { Motion(ref, 1, -1); }
static void MoveX(scr_entref_t ref) { Motion(ref, 0, 0); }
static void MoveY(scr_entref_t ref) { Motion(ref, 0, 1); }
static void MoveZ(scr_entref_t ref) { Motion(ref, 0, 2); }
static void Pitch(scr_entref_t ref) { Motion(ref, 1, 0); }
static void Yaw(scr_entref_t ref) { Motion(ref, 1, 1); }
static void Roll(scr_entref_t ref) { Motion(ref, 1, 2); }

static void Origin(scr_entref_t r) { Scr_AddVector(Entity(r.classnum, r.entnum)->pose.origin); }
static void Angles(scr_entref_t r) { Scr_AddVector(Entity(r.classnum, r.entnum)->pose.angles); }
static void SetOrigin(scr_entref_t r) { AssignOrigin(Entity(r.classnum,r.entnum)); }
static void SetAngles(scr_entref_t r) { Scr_GetVector(0, Entity(r.classnum,r.entnum)->pose.angles); }
static void EntNumber(scr_entref_t r) { Scr_AddInt(Entity(r.classnum,r.entnum)->pose.id.slot); }
static void PlayerAngles(scr_entref_t r) { Scr_AddVector(Entity(r.classnum, r.entnum)->pose.angles); }
static float Dot(const float *a, const float *b)
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
static float Dist2(int dims)
{
    vec3_t a,b;
    Scr_GetVector(0,a);
    Scr_GetVector(1,b);
    float d = 0;
    for (int j = 0; j < dims; ++j) d += (a[j]-b[j])*(a[j]-b[j]);
    return d;
}
static void Distance(void) { Scr_AddFloat(sqrtf(Dist2(3))); }
static void Distance2D(void) { Scr_AddFloat(sqrtf(Dist2(2))); }
static void DistanceSquared(void) { Scr_AddFloat(Dist2(3)); }
static void Length(void) { vec3_t v; Scr_GetVector(0,v); Scr_AddFloat(sqrtf(Dot(v,v))); }
static void Normalize(void)
{
    vec3_t v;
    Scr_GetVector(0,v);
    float length = sqrtf(Dot(v,v));
    if (length > 0) for (int j = 0; j < 3; j++) v[j] /= length;
    Scr_AddVector(v);
}
static void Product(void) { vec3_t a,b; Scr_GetVector(0,a); Scr_GetVector(1,b); Scr_AddFloat(Dot(a,b)); }
static void AbsValue(void) { Scr_AddFloat(fabsf(Scr_GetFloat(0))); }
static void FloatRange(void)
{
    float a=Scr_GetFloat(0), b=Scr_GetFloat(1);
    Scr_AddFloat(a + (RandomBits() >> 8) * (1.f / 16777216) * (b-a));
}
static void IntRange(void)
{
    int a=Scr_GetInt(0), b=Scr_GetInt(1);
    if (b <= a) Failure("random-range",0);
    Scr_AddInt((int)(a + (int64_t)(((uint64_t)RandomBits() * ((int64_t)b-a)) >> 32)));
}

static void Substr(void) { Scr_AddBool(strstr(Scr_GetString(0), Scr_GetString(1)) != NULL); }
static void StringType(void) { Scr_AddBool(Scr_GetType(0) == 2); }
static void Split(void)
{
    char *text = strdup(Scr_GetString(0)), *save = NULL;
    if (!text) Failure("split",0);
    const char *separator = Scr_GetString(1);
    Scr_MakeArray();
    for (char *p = strtok_r(text,separator,&save); p; p = strtok_r(NULL,separator,&save)) {
        Scr_AddString(p);
        Scr_AddArray();
    }
    free(text);
}
static void LengthSquared(void) { vec3_t v; Scr_GetVector(0,v); Scr_AddFloat(Dot(v,v)); }
static void WorldNorth(void)
{
    const char *yaw = host.count > 1 ? Read(1,"northyaw") : NULL;
    Scr_AddFloat(yaw ? strtof(yaw,NULL) : 0);
}
static void SetTeam(scr_entref_t r) { Flag(r,"team",Copy(Scr_GetString(0))); }
static void Velocity(scr_entref_t r)
{
    if (r.entnum || r.classnum) Stop("method nonplayer-velocity");
    Scr_AddVector(host.state.velocity);
}

void MissionProjectile(const char *name, const char *model)
{
    int index = SpWeaponIndex(&mission.live.inventory, name);
    if (!index) Failure("projectile-model",0);
    projectileModels[index] = Copy(model);
}

void MissionGun(const char *name, const char *model)
{
    int index = SpWeaponIndex(&mission.live.inventory, name);
    if (!index) Failure("gun-model", 0);
    gunModels[index] = Copy(model);
}

static SpLineTrace lineTrace;
int MissionShotIndex(const char *name) { return SpWeaponIndex(&mission.live.inventory,name); }
static const char *shotAlias[SP_WEAPONS];
void MissionShotAlias(const char *name, const char *alias)
{
    int index = SpWeaponIndex(&mission.live.inventory,name);
    if (!index) Failure("shot-alias",0);
    shotAlias[index] = Copy(alias);
}

static void StableMissile(scr_entref_t ref)
{
    Actor(ref);
    Flag(ref,"stablemissile",Scr_GetInt(0) ? "1" : "0");
}

/* During a scripted demonstration the scene supplies the firing clip
   and assigns the impact separately with dodamage. */
static void AimLayers(scr_entref_t ref, int first);
static void ScriptShot(scr_entref_t ref)
{
    if (Scr_GetNumParam() && Scr_GetNumParam() != 2) Stop("method shoot-target");
    SpCastMember *a = Actor(ref);
    if (a->weapon) {
        for (int i = 1; i <= mission.live.inventory.count; ++i)
            if (gunModels[i] && shotAlias[i] && !strcasecmp(gunModels[i],a->weapon)) {
                if (Scr_GetNumParam()) {
                    const char *stable = Read(ref.entnum,"stablemissile");
                    CallsAimedShot(&mission.live,a,i,lineTrace,
                                   projectileModels[i] && stable && !strcmp(stable,"1"));
                }
                if (a->aimClips[3] && a->directions[0]) AimLayers(ref,3);
                MissionSound(ref,shotAlias[i],NULL);
                return;
            }
    }
    Stop("method shoot-weapon");
}

static void CheckThrow(scr_entref_t ref)
{
    CallsCheckThrow(&mission.live,Actor(ref),lineTrace);
}

static void ReleaseGrenade(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    const char *count = Read(ref.entnum,"grenadeammo");
    int ammo = count ? atoi(count) : 0;
    SpProjectile *g = SpFreeProjectile(mission.live.projectiles);
    if (!g || ammo <= 0 || !CallsRelease(&mission.live,a)) Stop("method throwgrenade-unavailable");
    g->owner = a->id;
    char left[16];
    snprintf(left,sizeof(left),"%d",ammo-1);
    Write(ref.entnum,"grenadeammo",Copy(left));
}

static void MagicGrenade(scr_entref_t ref)
{
    Entity(ref.classnum,ref.entnum);
    const char *gun = Read(ref.entnum,"grenadeweapon");
    int index = gun ? SpWeaponIndex(&mission.live.inventory,gun) : 0;
    vec3_t from,to;
    Scr_GetVector(0,from);
    Scr_GetVector(1,to);
    float fuse = Scr_GetNumParam() > 2 ? Scr_GetFloat(2) : 0;
    /* Trainyard repeatedly credits the first surviving soldier for
       throws from map points. Only his own animation spends ammo. */
    if (!mission.live.throwTo || !index || !(fuse >= 0 && fuse < 3600))
        Stop("method magicgrenade-unavailable");
    SpProjectile *g = SpFreeProjectile(mission.live.projectiles);
    if (!g || !mission.live.throwTo(index,from,to,fuse)) Stop("method magicgrenade-capacity");
    g->owner = host.entities[ref.entnum].pose.id;
}

/* Read an existing script field without creating a VM variable, string
   or class binding. All three can change object numbering in a save. */
unsigned MissionScriptVariable(unsigned object, const char *name)
{
    extern scrCompilePub_t scrCompilePub;
    extern unsigned SL_FindString(const char *), FindVariable(unsigned,unsigned);
    if (!object || !scrCompilePub.canonicalStrings) return 0;
    unsigned text = SL_FindString(name);
    unsigned key = text ? scrCompilePub.canonicalStrings[text] : 0;
    return key ? FindVariable(object,key) : 0;
}

static void ClosestEnt(void)
{
    extern unsigned Scr_GetObject(unsigned), GetArraySize(unsigned), FindArrayVariable(unsigned,int);
    extern unsigned Scr_GetEntityIdRef(unsigned);
    extern VariableUnion *GetVariableValueAddress(unsigned);
    vec3_t point;
    Scr_GetVector(0,point);
    if (Scr_GetPointerType(1) != 22) Stop("function getclosestent-array");
    unsigned array = Scr_GetObject(1), n = GetArraySize(array);
    float nearest = INFINITY;
    SpId best = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned entry = FindArrayVariable(array,i);
        if (!entry || GetVarType(entry) != 1) continue;
        unsigned object = GetVariableValueAddress(entry)->pointerValue;
        if (GetVarType(object) != 21) continue;
        unsigned slot = Scr_GetEntityIdRef(object);
        if (slot >= host.count) continue;
        SpPose *pose = &host.entities[slot].pose;
        float d = 0;
        for (int j = 0; j < 3; ++j) {
            float delta = pose->origin[j]-point[j];
            d += delta*delta;
        }
        if (pose->id.generation && d < nearest) {
            best = pose->id;
            nearest = d;
        }
    }
    if (best.generation) Scr_AddEntityNum(best.slot,0);
}

static void WeaponModel(void)
{
    const char *name = Scr_GetString(0);
    const char *model = gunModels[SpWeaponIndex(&mission.live.inventory,name)];
    Scr_AddString(model ? model : "");
}

static void AttachSize(scr_entref_t ref) { CallsAttachment(Actor(ref),0); }
static void AttachName(scr_entref_t ref) { CallsAttachment(Actor(ref),1); }
static void AttachTag(scr_entref_t ref) { CallsAttachment(Actor(ref),2); }

static void Attach(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    const char *model = Copy(Scr_GetString(0));
    const char *tag = Scr_GetNumParam() > 1 ? Scr_GetString(1) : "";
    if (!strncasecmp(tag,"tag_weapon",10)) {
        if (a->weapon && a->weaponTag && strcasecmp(tag,a->weaponTag)) {
            a->prop = model;
            a->propTag = Copy(tag);
        } else {
            a->weapon = model;
            a->weaponTag = Copy(tag);
        }
    } else if (strstr(model,"head_")) {
        a->head = model;
        a->headTag = Copy(tag);
    } else {
        a->hat = model;
        a->hatTag = Copy(tag);
    }
}

static int HasMortar(const SpCastMember *a)
{
    return (a->prop && !strcasecmp(a->prop,"xmodel/prop_mortar")) ||
           (a->weapon && !strcasecmp(a->weapon,"xmodel/prop_mortar"));
}

static void Detach(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    const char *model = Scr_GetString(0);
    const char *tag = Scr_GetNumParam() > 1 ? Scr_GetString(1) : NULL;
    if (a->prop && !strcasecmp(model,a->prop) && (!tag || !strcasecmp(tag,a->propTag)))
        a->prop = a->propTag = NULL;
    if (a->weapon && !strcasecmp(model,a->weapon) && (!tag || !strcasecmp(tag,a->weaponTag)))
        a->weapon = a->weaponTag = NULL;
    if (a->head && !strcasecmp(model,a->head)) a->head = NULL;
    if (a->hat && !strcasecmp(model,a->hat)) a->hat = NULL;
    if (!HasMortar(a)) a->equipment = (SpTrack){0};
}

static const char *Role(unsigned i)
{
    static char path[128];
    const char *name = Read(i,"classname")+6;
    if (strlen(name) > 112 || strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != strlen(name))
        Failure("actor-name", i);
    snprintf(path,sizeof(path),"aitype/%s",name);
    return path;
}

static scr_func_t *roles, initActor, engage, lostSight, react, arrive;
extern scr_thread_t Scr_ExecEntThreadNum(int, int, scr_func_t, unsigned);

void MissionLoadFight(void)
{
    extern unsigned Scr_LoadScript(const char *);
    extern scr_func_t Scr_GetFunctionHandle(const char *,const char *);
    if (!Scr_LoadScript("campaign/fight")) Failure("fight-script",0);
    engage = Scr_GetFunctionHandle("campaign/fight","engage");
    lostSight = Scr_GetFunctionHandle("campaign/fight","lostSight");
    react = Scr_GetFunctionHandle("campaign/fight","react");
    arrive = Scr_GetFunctionHandle("campaign/fight","arrive");
    if (!engage || !react || !arrive) Failure("fight-entry",0);
}

int MissionArmed(SpId id)
{
    SpCastMember *a = mission.live.actors[id.slot];
    const char *gun = Read(id.slot,"weapon");
    return engage && mission.live.definition && a && a->id.generation == id.generation &&
           a->weapon && gun && SpWeaponIndex(&mission.live.inventory,gun) &&
           host.entities[id.slot].visible && !host.entities[id.slot].parent.generation &&
           !MissionAnimating(id);
}

void MissionEngage(SpId id)
{
    Scr_FreeThread(Scr_ExecEntThreadNum(id.slot,0,engage,0));
}

void MissionLostSight(SpId id, int ready)
{
    if (!lostSight) return;
    Scr_AddBool(ready);
    Scr_FreeThread(Scr_ExecEntThreadNum(id.slot,0,lostSight,1));
}

static void React(SpCommand *event)
{
    static const char *locations[HITLOC_NUM] = {
        "none","helmet","head","neck","torso_upper","torso_lower",
        "right_arm_upper","left_arm_upper","right_arm_lower","left_arm_lower",
        "right_hand","left_hand","right_leg_upper","left_leg_upper",
        "right_leg_lower","left_leg_lower","right_foot","left_foot","gun"
    };
    unsigned slot = event->source.slot;
    SpCastMember *a = mission.live.actors[slot];
    if (!react || !slot || !a || a->id.generation != event->source.generation ||
        !ActorKind(slot) || !event->weapon || event->weapon > mission.live.inventory.count) return;
    SpEntity *e = host.entities+slot;
    /* Several projectiles may hit before the VM drains its queue. Only
       the last hit produced the death event and may drop the weapon. */
    int fatal = levelWorld.bodies[slot].dead;
    if (fatal)
        for (SpCommand *later = event+1; later < host.queue+host.pending; ++later)
            if (later->source.generation == event->source.generation && later->amount > 0) return;
    float yaw = atan2f(event->direction[1],event->direction[0])*(180/M_PI)-e->pose.angles[1];
    if (fatal) e->visible = 1;
    Scr_AddBool(fatal);
    Scr_AddVector(event->direction);
    Scr_AddFloat(remainderf(yaw,360));
    Scr_AddInt(event->amount);
    Scr_AddString(locations[event->location]);
    Scr_AddString(mission.live.inventory.items[event->weapon].name);
    Scr_FreeThread(Scr_ExecEntThreadNum(slot,0,react,6));
}

void MissionLoadRoles(void)
{
    extern unsigned Scr_LoadScript(const char *);
    extern scr_func_t Scr_GetFunctionHandle(const char *,const char *);
    roles = Allocate(host.capacity*sizeof(*roles));
    for (unsigned i = 1; i < host.count; ++i)
        if (ActorKind(i)) {
            if (Scr_LoadScript(Role(i))) roles[i] = Scr_GetFunctionHandle(Role(i),"main");
            if (!initActor && Scr_LoadScript("animscripts/init"))
                initActor = Scr_GetFunctionHandle("animscripts/init","main");
        }
}

static void Dress(unsigned n)
{
    extern scr_thread_t Scr_ExecEntThreadNum(int, int, scr_func_t, unsigned);
    if (!Read(n,"dropweapon")) Write(n,"dropweapon","1");
    scr_func_t entry = roles[n];
    if (entry)
        Scr_FreeThread(Scr_ExecEntThreadNum(n,0,entry,0));
    SpCastMember *a = mission.live.actors[n];
    const char *gun = Read(n,"weapon");
    if (gun && !a->weapon) {
        a->weapon = gunModels[SpWeaponIndex(&mission.live.inventory,gun)];
        a->weaponTag = "tag_weapon_right";
    }
    Write(n,"anim_prevputguninhandtime","-1");
    Write(n,"anim_suppressingenemy","0");
    Write(n,"anim_pose","stand");
    Write(n,"anim_gunhand",a->weapon ? "right" : "none");
    Write(n,"anim_guninhand",a->weapon ? a->weapon : "");
    entry = initActor;
    if (entry)
        Scr_FreeThread(Scr_ExecEntThreadNum(n,0,entry,0));
    printf("actor %u %s %s %s\n", n, a->body ? a->body : "-", a->head ? a->head : "-", a->weapon ? a->weapon : "-");
}

void MissionDressSpawn(unsigned source, SpId id, const char *team)
{
    unsigned n = id.slot;
    SpEntity *e = SpResolve(&host,id);
    if (!e) Failure("spawn-lifetime",n);
    Write(n,"spawnflags","0");
    Write(n,"team",team);
    Write(n,"health","100");
    e->visible = 1;
    SpBodyFor(&levelWorld,e->pose.id)->health = 100;
    Actor((scr_entref_t){.entnum=n});
    roles[n] = roles[source];
    Dress(n);
    extern void Scr_NotifyNum(int, int, unsigned, unsigned), SL_RemoveRefToString(unsigned);
    extern unsigned SL_GetString_(const char *, unsigned, int);
    unsigned name = SL_GetString_("spawned",0,0xf);
    Scr_AddEntityNum(n,0);
    Scr_NotifyNum(source,0,name,1);
    SL_RemoveRefToString(name);
}
static void Orient(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum,ref.entnum);
    const char *mode = Scr_GetString(0);
    if (!strcasecmp(mode,"face angle")) e->pose.angles[1] = Scr_GetFloat(1);
    Flag(ref,"orientmode",Copy(mode));
}

static int (*aliasLookup)(const char *);
void SpSetAliasLookup(int (*lookup)(const char *)) { aliasLookup = lookup; }
static void SoundExists(void)
{
    if (!aliasLookup) Stop("function soundexists-no-library");
    Scr_AddBool(aliasLookup(Scr_GetString(0)));
}

void SpSetLineTrace(SpLineTrace fn) { lineTrace = fn; }

static void ArrayKey(const char *text)
{
    extern unsigned SL_GetString_(const char *, unsigned, int);
    extern void Scr_AddArrayStringIndexed(unsigned), SL_RemoveRefToString(unsigned);
    unsigned key = SL_GetString_(text,0,0xf);
    Scr_AddArrayStringIndexed(key);
    SL_RemoveRefToString(key);
}

/* A dropped gun becomes an ordinary pickup. Sweep the free flight in
   simulation steps, then use the existing saved mover to reach first contact. */
static void LaunchItem(SpEntity *item, const float *velocity, SpId ignore)
{
    const float *origin = item->pose.origin;
    vec3_t from, to;
    memcpy(from,origin,sizeof(from));
    for (unsigned tick = 1; tick <= 100; ++tick) {
        float t = tick*SP_TICK_MS*.001f;
        for (int j = 0; j < 3; ++j) to[j] = origin[j]+t*velocity[j];
        to[2] -= 400*t*t;
        SpRayHit hit = lineTrace(&levelWorld,from,to,ignore);
        if (hit.fraction < 1 || tick == 100) {
            for (int j = 0; j < 3; ++j)
                to[j] = from[j]+(to[j]-from[j])*hit.fraction+hit.normal[j];
            if (!SpMove(&levelWorld,item->pose.id,0,to,t,0,0))
                Failure("launch-motion",item->pose.id.slot);
            levelWorld.bodies[item->pose.id.slot].move.gravity = 800;
            break;
        }
        memcpy(from,to,sizeof(from));
    }
}

static void Launch(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum,ref.entnum);
    if (!lineTrace) Stop("method launch-no-map");
    vec3_t velocity;
    Scr_GetVector(0,velocity);
    LaunchItem(e,velocity,e->pose.id);
}

static void DropWeapon(scr_entref_t ref)
{
    SpEntity *actor = Entity(ref.classnum,ref.entnum);
    unsigned n = Scr_GetNumParam();
    if (!ref.entnum || !ActorKind(ref.entnum) || (n && n != 3))
        Stop("method dropweapon-arguments");
    const char *gun = n ? Scr_GetString(0) : Read(ref.entnum,"weapon");
    const char *hand = n ? Scr_GetString(1) : "right";
    float speed = n ? Scr_GetFloat(2) : 0;
    int index = gun ? SpWeaponIndex(&mission.live.inventory,gun) : 0;
    if (!index || !gunModels[index] || !lineTrace || !(speed >= 0 && speed <= 10000))
        Stop("method dropweapon-unavailable");
    char cls[64];
    snprintf(cls,sizeof(cls),"weapon_%s",mission.live.inventory.items[index].name);
    SpEntity *item = SpawnClass(cls);
    float yaw = actor->pose.angles[1] + (!strcasecmp(hand,"left") ? 45 : -45);
    float radians = yaw * (float)(M_PI/180);
    vec3_t velocity = {speed*cosf(radians),speed*sinf(radians),speed*.5f};
    float *origin = item->pose.origin;
    memcpy(origin,actor->pose.origin,sizeof(vec3_t));
    origin[2] += 42;
    item->pose.angles[1] = yaw;
    item->pose.angles[2] = 90;
    LaunchItem(item,velocity,actor->pose.id);
    SpCastMember *a = Actor(ref);
    if (a->weapon && !strcasecmp(a->weapon,gunModels[index]))
        a->weapon = a->weaponTag = NULL;
    printf("Drop %u %u %s\n",host.state.tick,ref.entnum,cls);
    Scr_AddEntityNum(item->pose.id.slot,0);
}

static void PhysicsTrace(void)
{
    if (!lineTrace) Stop("function physicstrace-no-map");
    vec3_t from, to, point;
    Scr_GetVector(0,from);
    Scr_GetVector(1,to);
    SpRayHit hit = lineTrace(&levelWorld,from,to,(SpId){0});
    for (int j = 0; j < 3; ++j) point[j] = from[j]+(to[j]-from[j])*hit.fraction;
    Scr_AddVector(point);
}

static void MagicBullet(void) { CallsMagicBullet(&mission.live,lineTrace); }
SpId MissionTraceIgnore(void)
{
    if (Scr_GetNumParam() <= 3 || !Scr_GetType(3)) return (SpId){0};
    /* A spawn marker can be a script struct. It has a position but
       no collision body to exclude, including at the player slot. */
    if (Scr_GetType(3) == 1 && Scr_GetPointerType(3) == 0x13) return (SpId){0};
    scr_entref_t ref = Scr_GetEntityRef(3);
    return Entity(ref.classnum,ref.entnum)->pose.id;
}

static void BulletTrace(void)
{
    if (!lineTrace) Stop("function bullettrace-no-map");
    vec3_t from,to,position;
    Scr_GetVector(0,from);
    Scr_GetVector(1,to);
    int characters = Scr_GetInt(2);
    SpId ignore = MissionTraceIgnore();
    SpRayHit hit = lineTrace(&levelWorld,from,to,ignore);
    if (characters) SpTraceSoldiers(&hit,from,to,ignore);
    for (int j = 0; j < 3; ++j)
        position[j] = from[j]+(to[j]-from[j])*hit.fraction;
    Scr_MakeArray();
    Scr_AddFloat(hit.fraction);
    ArrayKey("fraction");
    Scr_AddVector(position);
    ArrayKey("position");
    Scr_AddVector(hit.normal);
    ArrayKey("normal");
    Scr_AddString(SpSurfaceName(hit.surfaceType));
    ArrayKey("surfacetype");
    if (SpResolve(&host,hit.surface)) {
        Scr_AddEntityNum(hit.surface.slot,0);
        ArrayKey("entity");
    }
}

static void PushPlayer(scr_entref_t ref)
{
    Flag(ref, "pushplayer", Scr_GetInt(0) ? "1" : "0");
}

static void Duration(void)
{
    const SpClip *clip = MissionClip(0);
    Scr_AddFloat((float)clip->frames / clip->rate);
}
static void PlayTrack(scr_entref_t ref, SpTrack *track, const SpClip *clip, const char *notify, float rate)
{
    if (!isfinite(rate) || rate < 0 || rate > 64) Failure("animation-rate",ref.entnum);
    track->animation = clip->name;
    track->notify = notify && *notify ? Copy(notify) : NULL;
    track->rate = rate;
    track->loop = clip->loop;
    track->began = host.state.tick;
    track->nextNote = 0;
    track->duration = rate > 0 ? (unsigned)fmin(2147483647.,fmax(1.,ceil(20.*clip->frames/(clip->rate*rate)))) : 0;
    printf("animation %u %u %s %u %d\n",host.state.tick,ref.entnum,track->animation,track->duration,track->loop);
}
static void PlayClip(scr_entref_t ref, const SpClip *clip, const char *notify, float rate)
{
    SpCastMember *a = Actor(ref);
    a->scripted = 0;
    a->straight = a->down = NULL;
    PlayTrack(ref,&a->motion,clip,notify,rate);
}

static void HasNote(void)
{
    const char *clip = Scr_GetType(0) == 2 ? Scr_GetString(0) : MissionClip(0)->name;
    const char *wanted = Scr_GetString(1);
    if (!mission.live.note) Stop("function animhasnotetrack-no-library");
    for (unsigned i = 0; ; ++i) {
        float fraction;
        const char *note = mission.live.note(clip,i,&fraction);
        if (!note || !strcasecmp(note,wanted)) {
            Scr_AddBool(note != NULL);
            return;
        }
    }
}

/* LinkTo without an offset preserves the old world pose. Record both
   ends of a scripted move in parent space. Otherwise the next link
   sync, including one inside Unlink, puts the rider back in the seat. */
static void RebaseAnimation(SpEntity *e)
{
    if (!SpResolve(&host,e->parent)) return;
    unsigned slot = e->pose.id.slot;
    if (!SpLink(&host,e->pose.id,e->parent)) Failure("animation-link",slot);
    VehicleLink(e->pose.id,e->parent,Read(slot,"parenttag"));
}

static void AnimScripted(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum,ref.entnum);
    const SpClip *clip = MissionClip(3);
    if (Scr_GetType(1)) Scr_GetVector(1,e->pose.origin);
    if (Scr_GetType(2)) Scr_GetVector(2,e->pose.angles);
    if (Scr_GetType(1) || Scr_GetType(2)) RebaseAnimation(e);
    PlayClip(ref,clip,Scr_GetString(0),Scr_GetNumParam() > 5 && Scr_GetType(5) ? Scr_GetFloat(5) : 1);
    SpCastMember *a = Actor(ref);
    a->scripted = 1;
    memcpy(a->finish,clip->finish,sizeof(a->finish));
}
static void SetAimAnims(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    if (Scr_GetNumParam() != 6) Stop("method setaimanims");
    for (unsigned i = 0; i < 6; ++i) a->aimClips[i] = MissionClip(i)->name;
}

/* The model blends the same three directions for a held pose and for
   recoil. The upper leaf owns the note clock in both cases. */
static void AimLayers(scr_entref_t ref, int first)
{
    SpCastMember *a = Actor(ref);
    PlayClip(ref,MissionNamedClip(a->aimClips[first+2]),NULL,1);
    a->straight = a->aimClips[first+1];
    a->down = a->aimClips[first];
}

static float EyeHeight(unsigned slot)
{
    const char *pose = Read(slot,"anim_pose");
    return pose && !strcmp(pose,"prone") ? 11 : pose && !strcmp(pose,"crouch") ? 40 : 60;
}

static void AimAtPos(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    if (!a->aimClips[0]) Stop("method aimatpos-without-clips");
    SpPose *pose = &host.entities[ref.entnum].pose;
    float point[3];
    Scr_GetVector(0,point);
    float x = point[0]-pose->origin[0], y = point[1]-pose->origin[1];
    /* As for vehicle steering, round the double angle once. This
       direction also controls the duration returned to the script. */
    float yaw = x || y ? (float)atan2(y,x)*(float)(180/M_PI) : pose->angles[1];
    float turn = fabsf(remainderf(yaw-pose->angles[1],360));
    pose->angles[1] = yaw;
    float height = point[2]-pose->origin[2]-EyeHeight(ref.entnum);
    float angle = (float)atan2(height,hypot(x,y));
    float tilt = fminf(1,fmaxf(-1,angle*(float)(4/M_PI)));
    a->directions[1] = fmaxf(0,tilt);
    a->directions[2] = 1-fabsf(tilt);
    a->directions[3] = fmaxf(0,-tilt);
    AimLayers(ref,0);
    Scr_AddFloat(turn/180);
}

static int AimGroup(const char *name)
{
    return !strcmp(name,"shoot") || !strcmp(name,"stand_aim") || !strcmp(name,"crouch_aim");
}

/* A zero-rate update holds a running clip. Keep the elapsed ticks
   and the next unread note until the script supplies a new rate. */
static void SetMotion(scr_entref_t ref, const SpClip *clip, const char *notify, float rate, int restart)
{
    SpTrack *track = &Actor(ref)->motion;
    if (!restart && track->duration && track->animation && !strcmp(track->animation,clip->name)) {
        if (!rate) {
            if (track->rate) track->began = host.state.tick-track->began;
            track->rate = 0;
            return;
        }
        if (!track->rate) {
            unsigned elapsed = track->began, duration = track->duration, next = track->nextNote;
            PlayClip(ref,clip,notify,rate);
            track->began = host.state.tick-(unsigned)llround((double)elapsed*track->duration/duration);
            track->nextNote = next;
            return;
        }
    }
    PlayClip(ref,clip,notify,rate);
}

static void SetAnimation(scr_entref_t ref, int restart)
{
    const SpClip *node = MissionNode(0);
    if (AimGroup(node->name)) {
        CallsDirection(Actor(ref),"combat_directions",Scr_GetFloat(1));
        return;
    }
    if (!strcmp(node->name,"minor_pain")) return;
    if (!strncmp(node->name,"minorpain_",10)) {
        SpCastMember *a = Actor(ref);
        /* A hit reaction is a layer. Replacing the scripted body
           would discard its displacement and any remaining notes. */
        if (a->scripted && a->motion.animation) return;
        if (a->motion.began == host.state.tick && a->motion.animation &&
            !strncmp(a->motion.animation,"minorpain_",10) && a->painWeight >= Scr_GetFloat(1)) return;
        a->painWeight = Scr_GetFloat(1);
    }
    if ((!strncmp(node->name,"combat_",7) || !strncmp(node->name,"scripted",8)) &&
        CallsDirection(Actor(ref),node->name,Scr_GetFloat(1))) return;
    if (!strcmp(node->name,"scripted_look_straight") || !strcmp(node->name,"scripted_talking")) {
        Actor(ref)->lookWeight = Scr_GetFloat(1);
        return;
    }
    const SpClip *clip = MissionClip(0);
    /* The attached tube opens on a note in the carrier's move. Its
       unflagged pose has no notes or displacement of its own. */
    if ((!strcmp(clip->name,"mortar_closed_setup") || !strcmp(clip->name,"mortar_open_setup")) &&
        HasMortar(Actor(ref))) {
        PlayTrack(ref,&Actor(ref)->equipment,clip,NULL,Scr_GetNumParam() > 3 ? Scr_GetFloat(3) : 1);
        return;
    }
    if (CallsCompanion(Actor(ref),clip->name)) return;
    SetMotion(ref,clip,NULL,Scr_GetNumParam() > 3 ? Scr_GetFloat(3) : 1,restart);
}
static void SetAnim(scr_entref_t ref) { SetAnimation(ref,0); }
static void RestartAnim(scr_entref_t ref) { SetAnimation(ref,1); }
static void TalkAnim(scr_entref_t ref)
{
    const SpClip *clip = MissionNode(0);
    if (!strncmp(clip->name,"generic_talker_",15))
        PlayTrack(ref,&Actor(ref)->face,MissionClip(0),NULL,Scr_GetNumParam() > 3 ? Scr_GetFloat(3) : 1);
    else SetAnim(ref);
}
static void ClearAnim(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    const char *name = MissionNode(0)->name;
    if (CallsDirection(a,AimGroup(name) ? "combat_directions" : name,0)) return;
    if (!strcmp(name,"scripted_look_straight") || !strcmp(name,"scripted_talking")) a->lookWeight = 0;
    if (a->face.animation && !strcmp(name,a->face.animation)) a->face = (SpTrack){0};
    if (a->equipment.animation && !strcmp(name,a->equipment.animation)) a->equipment = (SpTrack){0};
    if (a->motion.animation && !strcmp(name,a->motion.animation)) {
        a->motion = (SpTrack){0};
        a->scripted = 0;
    }
}
static void StopAnim(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    a->motion.animation = a->motion.notify = NULL;
    a->motion.duration = 0;
}
static void UseTree(scr_entref_t ref)
{
    char value[24];
    snprintf(value,sizeof(value),"%d",Scr_GetInt(0));
    Flag(ref,"animtree",Copy(value));
}

static void FlaggedMask(scr_entref_t ref, int restart)
{
    /* The mask selects a parent. The physical track owns the notes. */
    const char *root = MissionNode(2)->name;
    if (strcmp(root,"root") && strcmp(root,"body")) Stop("animation unsupported-mask");
    SpCastMember *a = Actor(ref);
    if (!strcmp(root,"root")) a->face = (SpTrack){0};
    SetMotion(ref,MissionClip(1),Scr_GetString(0),Scr_GetNumParam() > 5 ? Scr_GetFloat(5) : 1,restart);
}
static void FlaggedAll(scr_entref_t ref) { FlaggedMask(ref,0); }
static void RestartAll(scr_entref_t ref) { FlaggedMask(ref,1); }

static void FlaggedTrack(scr_entref_t ref, int restart)
{
    const char *notify = Scr_GetString(0);
    float rate = Scr_GetNumParam() > 4 ? Scr_GetFloat(4) : 1;
    const SpClip *clip = MissionClip(1);
    if (!strncmp(notify,"face_done_",10))
        PlayTrack(ref,&Actor(ref)->face,clip,notify,rate);
    else SetMotion(ref,clip,notify,rate,restart);
}
static void Flagged(scr_entref_t ref) { FlaggedTrack(ref,0); }
static void RestartFlagged(scr_entref_t ref) { FlaggedTrack(ref,1); }

static void SpawnVehicle(void)
{
    SpEntity *e = Create();
    unsigned n = e->pose.id.slot;
    records[n] = (Record){0};
    Write(n,"classname","script_vehicle");
    Write(n,"model",Copy(Scr_GetString(0)));
    if (Scr_GetType(1)) Write(n,"targetname",Copy(Scr_GetString(1)));
    Write(n,"vehicletype",Copy(Scr_GetString(2)));
    Scr_GetVector(3,e->pose.origin);
    Scr_GetVector(4,e->pose.angles);
    char height[32];
    snprintf(height,sizeof(height),"%.9g",e->pose.origin[2]);
    Write(n,"spawnheight",Copy(height));
    VehicleSpawn(e->pose.id);
    e->visible = 1;
    Scr_AddEntityNum(n,0);
}
static void DropPitch(scr_entref_t ref)
{
    char pitch[32];
    snprintf(pitch,sizeof(pitch),"%.9g",Scr_GetFloat(0));
    Flag(ref,"defaultdroppitch",Copy(pitch));
}

/* Rebuilt by the same script calls on resume. The renderer owns the
   clock, so drawing (or skipping a frame) never changes VM sight history.
   Like CG_PlayLoopedFx, advance across missed periods even when culled. */
void SpLoopEffects(unsigned previousMs, unsigned nowMs, const float *eye, SpPlayLoop play)
{
    if (nowMs <= previousMs) return;
    for (const LoopFx *fx = mission.loops; fx; fx = fx->next) {
        SpEntity *e = SpResolve(&host,fx->id);
        if (!e || nowMs < fx->started) continue;
        unsigned last = previousMs < fx->started ? 0 : previousMs;
        if (nowMs/fx->interval == last/fx->interval) continue;
        const float *p = e->pose.origin;
        if (fx->radius) {
            float x = p[0]-eye[0], y = p[1]-eye[1], z = p[2]-eye[2];
            if (x*x+y*y+z*z >= fx->radius*fx->radius) continue;
        }
        const float *f = fx->forward, *u = fx->up;
        play(fx->name,p,f[0] || f[1] || f[2] ? f : NULL,u[0] || u[1] || u[2] ? u : NULL);
    }
}

static void LoopAxis(float *v, const float *forward)
{
    if (forward) {
        float dot = v[0]*forward[0]+v[1]*forward[1]+v[2]*forward[2];
        for (int i = 0; i < 3; ++i) v[i] -= dot*forward[i];
    }
    float length = sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    if (!(length > 0)) Failure("loop-effect-axis",0);
    for (int i = 0; i < 3; ++i) v[i] /= length;
}

static void LoopEffect(void)
{
    int id = Scr_GetInt(0);
    if (id < 1 || (unsigned)id > mission.resources || strcmp(mission.assets[id-1].kind,"fx"))
        Failure("effect-id",id);
    float seconds = Scr_GetFloat(1);
    float interval = floorf(seconds*1000+.5f);
    if (!(interval >= 1 && interval < 4294967296.f)) Failure("loop-effect-delay",id);
    SpEntity *e = Create();
    unsigned n = e->pose.id.slot;
    /* A deleted loop's slot may now belong to an unrelated entity.
       Keep one entry per slot and resolve the full generation on draw. */
    LoopFx **link = &mission.loops;
    while (*link && (*link)->id.slot < n) link = &(*link)->next;
    LoopFx *fx = *link;
    if (!fx || fx->id.slot != n) {
        fx = Allocate(sizeof(*fx));
        fx->next = *link;
        *link = fx;
    }
    *fx = (LoopFx){.next=fx->next,.id=e->pose.id,.name=mission.assets[id-1].name,
                   .interval=(unsigned)interval,.started=host.state.tick*SP_TICK_MS};
    records[n] = (Record){0};
    Write(n,"classname","loopfx");
    Write(n,"effect",fx->name);
    char number[32];
    snprintf(number,sizeof(number),"%.9g",seconds);
    Write(n,"delay",Copy(number));
    Scr_GetVector(2,e->pose.origin);
    if (Scr_GetNumParam() > 3 && Scr_GetType(3)) {
        fx->radius = Scr_GetFloat(3);
        snprintf(number,sizeof(number),"%.9g",fx->radius);
        Write(n,"radius",Copy(number));
    }
    if (Scr_GetNumParam() > 4) {
        Scr_GetVector(4,fx->forward);
        vectoangles(fx->forward,e->pose.angles);
        LoopAxis(fx->forward,NULL);
        if (Scr_GetNumParam() > 5) {
            Scr_GetVector(5,fx->up);
            LoopAxis(fx->up,fx->forward);
        }
    }
    Scr_AddEntityNum(n,0);
}

static float SpeedOf(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum,ref.entnum);
    if (!ref.entnum)
        return hypotf(hypotf(host.state.velocity[0],host.state.velocity[1]),host.state.velocity[2]);
    float speed;
    /* Scripts scale the drive animation by speed, including in reverse. */
    if (VehicleSpeed(e->pose.id,&speed)) return fabsf(speed);
    SpMotion *m = &levelWorld.bodies[e->pose.id.slot].move;
    if (!m->duration) return 0;
    float t = (float)(host.state.tick-m->start)/m->duration;
    float fraction = t < m->accelerate ? t/m->accelerate :
                     t > 1-m->decelerate ? (1-t)/m->decelerate : 1;
    float distance = hypotf(hypotf(m->to[0]-m->from[0],m->to[1]-m->from[1]),m->to[2]-m->from[2]);
    return fraction*distance*20/(m->duration*(1-.5f*(m->accelerate+m->decelerate)));
}
static void Speed(scr_entref_t ref) { Scr_AddFloat(SpeedOf(ref)); }
static void SpeedMph(scr_entref_t ref) { Scr_AddFloat(SpeedOf(ref)/17.6f); }

static float ranges[SP_WEAPONS][2];
void MissionRange(const char *name, float fight, float distance)
{
    int index = SpWeaponIndex(&mission.live.inventory,name);
    if (!index || !isfinite(fight) || !isfinite(distance)) Failure("weapon-range",0);
    ranges[index][0] = fight;
    ranges[index][1] = distance;
}
static void WeaponFight(void) { Scr_AddFloat(ranges[SpWeaponIndex(&mission.live.inventory,Scr_GetString(0))][0]); }
static void WeaponMax(void) { Scr_AddFloat(ranges[SpWeaponIndex(&mission.live.inventory,Scr_GetString(0))][1]); }

void MissionNearMiss(SpId id, const float *point, const float *body)
{
    const char *wait = Read(id.slot,"suppressionwait");
    float seconds = wait ? strtof(wait,NULL) : 0;
    if (!(seconds > 0 && seconds <= 3600) || !lineTrace ||
        lineTrace(&levelWorld,point,body,id).fraction < 1) return;
    char value[24];
    unsigned ticks = (unsigned)ceilf(seconds*1000/SP_TICK_MS);
    snprintf(value,sizeof(value),"%u",host.state.tick+ticks);
    Write(id.slot,"suppresseduntil",Copy(value));
}

static void Suppressed(scr_entref_t ref)
{
    Entity(ref.classnum,ref.entnum);
    const char *until = Read(ref.entnum,"suppresseduntil");
    Scr_AddBool(until && strtoul(until,NULL,10) > host.state.tick);
}
static void Eye(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum,ref.entnum);
    vec3_t eye;
    memcpy(eye,e->pose.origin,sizeof(eye));
    eye[2] += EyeHeight(ref.entnum);
    Scr_AddVector(!ref.entnum && host.state.tick ? host.state.eye : eye);
}
static void AnimMode(scr_entref_t ref) { Flag(ref,"animmode",Copy(Scr_GetString(0))); }

int MissionInVolume(SpId id, const float *p)
{
    SpBody *body = SpBodyFor(&levelWorld,id);
    if (!body) return 0;
    SpPose *pose = &host.entities[id.slot].pose;
    if (body->brush)
        return mission.live.contact && mission.live.contact(body,pose,p);
    float radius = body->radius > 0 ? body->radius : 30;
    float height = body->height > 0 ? body->height : 72;
    const float *o = pose->origin;
    return hypotf(p[0]-o[0],p[1]-o[1]) <= radius && p[2] <= o[2]+height && p[2]+72 >= o[2];
}

static void Touching(scr_entref_t ref)
{
    scr_entref_t other = Scr_GetEntityRef(0);
    SpEntity *a = Entity(ref.classnum,ref.entnum);
    SpEntity *b = Entity(other.classnum,other.entnum);
    if (levelWorld.bodies[ref.entnum].trigger) {
        SpEntity *temp = b;
        b = a;
        a = temp;
    }
    SpBody *body = SpBodyFor(&levelWorld,b->pose.id);
    const float *p = a->pose.origin;
    if (body->brush) {
        const char *cls = Read(a->pose.id.slot,"classname");
        if (mission.live.projectileContact && cls && !strcmp(cls,"grenade"))
            Scr_AddBool(mission.live.projectileContact(body,&b->pose,p));
        else if (mission.live.contact) Scr_AddBool(mission.live.contact(body,&b->pose,p));
        else Scr_AddBool(!a->pose.id.slot && body->inside);
    } else {
        Scr_AddBool(MissionInVolume(b->pose.id,p));
    }
}

/* The autosave script checks for a previous failure before making its
   first request. Waiting for publication here would also prevent the
   intro from saving while that script owns the save slot. */
static void Saved(void)
{
    Scr_AddBool(CheckpointReady());
}
static void Checkpoint(void)
{
    ++mission.live.checkpointId;
    mission.live.deferred = 0;
    mission.live.checkpoint = Copy(Scr_GetString(0));
    mission.live.checkpointTick = host.state.tick;
    printf("checkpoint requested %u %s\n",host.state.tick,mission.live.checkpoint);
}

static void PrepareSave(void)
{
    Checkpoint();
    mission.live.deferred = 1;
    Scr_AddInt(mission.live.checkpointId);
}
static void CommitSave(void)
{
    SpMission *m = &mission.live;
    if (m->deferred != 1 || Scr_GetInt(0) != (int)m->checkpointId || !CheckpointPrepared())
        return;
    /* A fresh request token distinguishes publication from the original capture. */
    m->checkpoint = Copy(m->checkpoint);
    m->checkpointTick = host.state.tick;
    m->deferred = 2;
}
static void RecentlyLoaded(void)
{
    /* A staged request can only be acknowledged here by a verified reload. */
    Scr_AddBool(mission.live.deferred == 1 && CheckpointSucceeded());
}

static void FakeAI(scr_entref_t ref)
{
    Actor(ref);
    Flag(ref,"fakeai","1");
}
static void VehicleLock(scr_entref_t ref) { Flag(ref,"vehicleusable","0"); }
static void EnableLink(scr_entref_t ref) { Flag(ref,"linkenabled","1"); }
static void LookAtText(scr_entref_t ref)
{
    static const char *keys[] = {"lookatname","lookatrole"};
    Entity(ref.classnum,ref.entnum);
    for (unsigned i = 0; i < 2; ++i) {
        const char *text = NULL;
        if (i < Scr_GetNumParam() && Scr_GetType(i))
            text = Copy(Scr_GetType(i) == 3 ? Scr_GetIString(i) : Scr_GetString(i));
        Write(ref.entnum,keys[i],text);
    }
}
static void SetHint(scr_entref_t ref) { Flag(ref,"hintstring",Copy(Scr_GetType(0)==3 ? Scr_GetIString(0) : Scr_GetString(0))); }
static void SetCursorHint(scr_entref_t ref)
{
    /* A soldier can offer custom Use text without an icon. Do not
       discard the text or claim support for other cursor images. */
    if (strcasecmp(Scr_GetString(0),"HINT_NONE")) Stop("method setcursorhint icon");
    Flag(ref,"cursorhint","HINT_NONE");
}
static void GrenadeTouch(scr_entref_t ref, const char *enabled)
{
    Entity(ref.classnum,ref.entnum);
    if (levelWorld.bodies[ref.entnum].trigger != SP_DAMAGE)
        Stop("method grenade-touch-target");
    Write(ref.entnum,"grenadetouchdamage",enabled);
}
static void EnableGrenadeTouch(scr_entref_t ref) { GrenadeTouch(ref,"1"); }
static void DisableGrenadeTouch(scr_entref_t ref) { GrenadeTouch(ref,NULL); }

static void StartTransform(int angles)
{
    vec3_t origin,rotation,base[4],offset[4],result[4];
    Scr_GetVector(0,origin);
    Scr_GetVector(1,rotation);
    const float *start = MissionClip(2)->start;
    AnglesToAxis(rotation,base);
    memcpy(base[3],origin,sizeof(origin));
    AnglesToAxis((vec3_t){0,start[3],0},offset);
    memcpy(offset[3],start,sizeof(vec3_t));
    MatrixMultiply43(offset,base,result);
    if (angles) AxisToAngles(result,rotation);
    Scr_AddVector(angles ? rotation : result[3]);
}
static void StartOrigin(void) { StartTransform(0); }
static void StartAngles(void) { StartTransform(1); }
static void DetachAll(scr_entref_t ref)
{
    SpCastMember *a = Actor(ref);
    a->weapon = a->weaponTag = a->head = a->hat = NULL;
    a->prop = a->propTag = a->headTag = a->hatTag = NULL;
    a->equipment = (SpTrack){0};
}
/* The passenger tags describe the walkable portion of open trucks. Do
   not turn the entire vehicle bounding box into an invisible solid. */
static void PassengerDeck(SpBody *body, const char *model)
{
    unsigned seats = 0;
    int player = 0;
    for (unsigned i = 0; model && i < tagCount; ++i) {
        if (strcasecmp(tags[i].key, model)) continue;
        const float *p = tagPose[i][3];
        if (!strcasecmp(tags[i].value, "tag_player")) {
            body->deckZ = p[2];
            player = 1;
        }
        if (strncasecmp(tags[i].value, "tag_guy", 7)) continue;
        for (int j = 0; j < 2; ++j) {
            if (!seats || p[j] < body->deckMin[j]) body->deckMin[j] = p[j];
            if (!seats || p[j] > body->deckMax[j]) body->deckMax[j] = p[j];
        }
        ++seats;
    }
    body->deck = player && seats >= 4;
    if (body->deck) SpIndexCollider(&levelWorld,body->id.slot);
}
static void AttachPath(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum,ref.entnum);
    scr_entref_t arg = Scr_GetEntityRef(0);
    SpEntity *node = Entity(arg.classnum,arg.entnum);
    SpBodyFor(&levelWorld,e->pose.id)->target = node->pose.id;
    const char *height = Read(ref.entnum,"spawnheight");
    const char *ride = Read(ref.entnum,"script_vehicleride");
    if (height && ride && atoi(ride)) {
        e->pose.origin[2] = strtof(height,NULL);
        VehicleRelocated(e->pose.id);
        PassengerDeck(SpBodyFor(&levelWorld,e->pose.id), Read(ref.entnum,"model"));
    }
    VehicleAttach(e->pose.id,node->pose.id);
    printf("path %u %u %s %.1f %.1f %.1f\n",host.state.tick,ref.entnum,
           Read(ref.entnum,"vehicletype"),e->pose.origin[0],e->pose.origin[1],e->pose.origin[2]);
}

static void PotentialThreat(scr_entref_t ref)
{
    char value[32];
    snprintf(value,sizeof(value),"%.9g",Scr_GetFloat(0));
    Flag(ref,"potentialthreat",Copy(value));
}

BuiltinFunction MissionFunction(const char *name)
{
    BuiltinFunction turret = TurretFunction(name);
    if (turret) return turret;
    BuiltinFunction actor = ActorVMFunction(name);
    if (actor) return actor;
    static const struct { const char *name; void (*fn)(void); } table[] = {
        {"distance", Distance},
        {"distance2d", Distance2D},
        {"distancesquared", DistanceSquared},
        {"length", Length},
        {"vectornormalize", Normalize},
        {"vectordot", Product},
        {"abs", AbsValue},
        {"randomfloatrange", FloatRange},
        {"randomintrange", IntRange},
        {"issubstr", Substr},
        {"isstring", StringType},
        {"strtok", Split},
        {"lengthsquared", LengthSquared},
        {"getnorthyaw", WorldNorth},
        {"getdebugcvar", GetCvar},
        {"getdebugcvarint", GetCvarInt},
        {"setmissioncvar", SetCvar},
        {"getkeybinding", CallsBinding},
        {"getweaponmodel", WeaponModel},
        {"getcycleoriginoffset", CallsCycleOffset}, {"getanimlength", Duration},
        {"soundexists", SoundExists},
        {"spawnvehicle", SpawnVehicle},
        {"playloopedfx", LoopEffect},
        {"weaponfightdist", WeaponFight},
        {"weaponmaxdist", WeaponMax},
        {"savegame", Checkpoint}, {"issavesuccessful", Saved},
        {"savegamenocommit", PrepareSave}, {"commitsave", CommitSave},
        {"issaverecentlyloaded", RecentlyLoaded},
        {"getstartorigin", StartOrigin},
        {"getstartangles", StartAngles},
        {"isplayer", IsPlayer},
        {"isalive", Alive}, {"getnodearray", GetNodeArray}, {"getallnodes", GetNodeArray},
        {"getnode", GetNode},
        {"precacheturret", Turret},
        {"precachevehicle", Vehicle},
        {"precacherumble", Rumble},
        {"ambientplay", Ambient}, {"musicplay", MusicPlay}, {"musicstop", MusicStop},
        {"setculldist", Cull},
        {"getdifficulty", Difficulty},
        {"giveachievement", GiveAchievement}, {"missionsuccess", MissionWon}, {"missionfailed", MissionLost},
        {"assert", AssertTrue},
        {"assertex", AssertTrue},
        {"randomint", RandomInt},
        {"randomfloat", RandomFloat},
        {"spawnstruct", Scr_AddStruct},
        {"spawn", Spawn},
        {"getvehiclenode", VehicleNode},
        {"getvehiclenodearray", VehicleNodes}, {"getallvehiclenodes", VehicleNodes},
        {"vectortoangles", ToAngles},
        {"anglestoforward", Forward},
        {"anglestoright", Right},
        {"anglestoup", Up},
        {"cos", Cos},
        {"sin", Sin},
        {"int", IntValue},
        {"println", PrintLine},
        {"print", PrintLine},
        {"magicbullet", MagicBullet}, {"sighttracepassed", CallsSightPassed}, {"bullettracepassed", CallsBulletPassed},
        {"getfxvisibility", CallsSight}, {"playfx", PlayEffect}, {"playfxontag", EffectOnTag},
        {"getent", GetEnt}, {"getentarray", GetEntArray}, {"isdefined", Defined},
        {"setsavedcvar", SetSaved}, {"setcvar", SetCvar}, {"getcvar", GetCvar},
        {"getclosestent", ClosestEnt}, {"animhasnotetrack", HasNote}, {"bullettrace", BulletTrace},
        {"physicstrace", PhysicsTrace}, {"getpartname", PartName},
        {"getcvarint", GetCvarInt}, {"getcvarfloat", GetCvarFloat}, {"gettime", GetTime},
        {"tolower", Lower}, {"setexpfog", ExpFog}, {"setcullfog", CullFog},
        {"precachemodel", Model}, {"precacheitem", Item}, {"precacheshellshock", Shock},
        {"precachemenu", Menu}, {"precacheshader", Shader}, {"precachestring", Localized}, {"loadfx", Fx}, {0}
    };
    for (int i = 0; table[i].name; ++i)
        if (!strcmp(table[i].name, name))
            return (BuiltinFunction)table[i].fn;
    return MissionDisplayFunction(name);
}
BuiltinMethod MissionMethod(const char *name)
{
    BuiltinMethod vehicle = VehicleMethod(name);
    if (vehicle) return vehicle;
    if (!strcmp(name, "getorigin")) return (BuiltinMethod)Origin;
    if (!strcmp(name, "getangles")) return (BuiltinMethod)Angles;
    if (!strcmp(name, "setorigin")) return (BuiltinMethod)SetOrigin;
    if (!strcmp(name, "setangles")) return (BuiltinMethod)SetAngles;
    if (!strcmp(name, "getentitynumber")) return (BuiltinMethod)EntNumber;
    if (!strcmp(name, "getplayerangles")) return (BuiltinMethod)PlayerAngles;
    if (!strcmp(name, "setplayerangles")) return (BuiltinMethod)SetAngles;
    if (!strcmp(name, "getentnum")) return (BuiltinMethod)EntNumber;
    if (!strcmp(name, "getvelocity")) return (BuiltinMethod)Velocity;
    if (!strcmp(name, "setturretteam")) return (BuiltinMethod)SetTeam;
    if (!strcmp(name, "setvehicleteam")) return (BuiltinMethod)SetTeam;
    if (!strcmp(name, "orientmode")) return (BuiltinMethod)Orient;
    if (!strcmp(name, "teleport")) return (BuiltinMethod)SetOrigin;
    if (!strcmp(name, "getattachsize")) return (BuiltinMethod)AttachSize;
    if (!strcmp(name, "getattachmodelname")) return (BuiltinMethod)AttachName;
    if (!strcmp(name, "getattachtagname")) return (BuiltinMethod)AttachTag;
    if (!strcmp(name, "attach")) return (BuiltinMethod)Attach;
    if (!strcmp(name, "detach")) return (BuiltinMethod)Detach;
    if (!strcmp(name, "pushplayer")) return (BuiltinMethod)PushPlayer;
    if (!strcmp(name, "gettagorigin")) return (BuiltinMethod)TagOrigin;
    if (!strcmp(name, "gettagangles")) return (BuiltinMethod)TagAngles;
    if (!strcmp(name, "animcustom")) return (BuiltinMethod)CallsCustomAnim;
    if (!strcmp(name, "animscripted")) return (BuiltinMethod)AnimScripted;
    if (!strcmp(name, "setanimknobrestart")) return (BuiltinMethod)TalkAnim;
    if (!strcmp(name, "setanim")) return (BuiltinMethod)SetAnim;
    if (!strcmp(name, "setanimrestart")) return (BuiltinMethod)RestartAnim;
    if (!strcmp(name, "clearanim")) return (BuiltinMethod)ClearAnim;
    if (!strcmp(name, "stopanimscripted")) return (BuiltinMethod)StopAnim;
    if (!strcmp(name, "useanimtree")) return (BuiltinMethod)UseTree;
    if (!strcmp(name, "setflaggedanimknoball")) return (BuiltinMethod)FlaggedAll;
    if (!strcmp(name, "setflaggedanimknoballrestart")) return (BuiltinMethod)RestartAll;
    if (!strcmp(name, "setflaggedanim")) return (BuiltinMethod)Flagged;
    if (!strcmp(name, "setflaggedanimrestart") || !strcmp(name, "setflaggedanimknobrestart"))
        return (BuiltinMethod)RestartFlagged;
    if (!strcmp(name, "setflaggedanimknob")) return (BuiltinMethod)Flagged;
    if (!strcmp(name, "setaimanims")) return (BuiltinMethod)SetAimAnims;
    if (!strcmp(name, "aimatpos")) return (BuiltinMethod)AimAtPos;
    if (!strcmp(name, "setanimknob")) return (BuiltinMethod)SetAnim;
    if (!strcmp(name, "setdefaultdroppitch")) return (BuiltinMethod)DropPitch;
    if (!strcmp(name, "getspeed")) return (BuiltinMethod)Speed;
    if (!strcmp(name, "getspeedmph")) return (BuiltinMethod)SpeedMph;
    if (!strcmp(name, "issuppressed")) return (BuiltinMethod)Suppressed;
    if (!strcmp(name, "geteye")) return (BuiltinMethod)Eye;
    if (!strcmp(name, "animmode")) return (BuiltinMethod)AnimMode;
    if (!strcmp(name, "istouching")) return (BuiltinMethod)Touching;
    if (!strcmp(name, "makefakeai")) return (BuiltinMethod)FakeAI;
    if (!strcmp(name, "makevehicleunusable")) return (BuiltinMethod)VehicleLock;
    if (!strcmp(name, "enablelinkto")) return (BuiltinMethod)EnableLink;
    if (!strcmp(name, "sethintstring")) return (BuiltinMethod)SetHint;
    if (!strcmp(name, "setcursorhint")) return (BuiltinMethod)SetCursorHint;
    if (!strcmp(name, "enablegrenadetouchdamage")) return (BuiltinMethod)EnableGrenadeTouch;
    if (!strcmp(name, "disablegrenadetouchdamage")) return (BuiltinMethod)DisableGrenadeTouch;
    if (!strcmp(name, "detachall")) return (BuiltinMethod)DetachAll;
    if (!strcmp(name, "attachpath")) return (BuiltinMethod)AttachPath;
    if (!strcmp(name, "setpotentialthreat")) return (BuiltinMethod)PotentialThreat;
    if (!strcmp(name, "enableaimassist")) return (BuiltinMethod)EnableAssist;
    if (!strcmp(name, "disableaimassist")) return (BuiltinMethod)DisableAssist;
    if (!strcmp(name, "dropweapon")) return (BuiltinMethod)DropWeapon;
    if (!strcmp(name, "checkgrenadethrowpos")) return (BuiltinMethod)CheckThrow;
    if (!strcmp(name, "throwgrenade")) return (BuiltinMethod)ReleaseGrenade;
    if (!strcmp(name, "magicgrenademanual")) return CallsManualGrenade(&mission.live);
    if (!strcmp(name, "magicgrenade")) return (BuiltinMethod)MagicGrenade;
    if (!strcmp(name, "setstablemissile")) return (BuiltinMethod)StableMissile;
    if (!strcmp(name, "shoot")) return (BuiltinMethod)ScriptShot;
    if (!strcmp(name, "setlookattext")) return (BuiltinMethod)LookAtText;
    BuiltinMethod control = CallsPlayerMethod(name, &levelWorld);
    if (control) return control;
    if (!strcmp(name, "setcandamage")) return (BuiltinMethod)Damageable;
    BuiltinMethod weapon = MissionWeaponMethod(name);
    if (weapon) return weapon;
    BuiltinMethod actor = ActorVMMethod(name);
    if (actor) return actor;
    if (!strcmp(name, "setmode")) return (BuiltinMethod)TurretMode;
    if (!strcmp(name, "setaispread")) return (BuiltinMethod)TurretSpread;
    if (!strcmp(name, "setnormalhealth")) return (BuiltinMethod)NormalHealth;
    if (!strcmp(name, "delete")) return (BuiltinMethod)Delete;
    if (!strcmp(name, "hide")) return (BuiltinMethod)Hide;
    if (!strcmp(name, "show")) return (BuiltinMethod)Show;
    if (!strcmp(name, "solid")) return (BuiltinMethod)Solid;
    if (!strcmp(name, "notsolid")) return (BuiltinMethod)NotSolid;
    if (!strcmp(name, "disconnectpaths")) return (BuiltinMethod)Disconnect;
    if (!strcmp(name, "connectpaths")) return (BuiltinMethod)Connect;
    if (!strcmp(name, "setmodel")) return (BuiltinMethod)SetModel;
    if (!strcmp(name, "setshadowhint")) return (BuiltinMethod)Shadow;
    if (!strcmp(name, "playloopsound")) return (BuiltinMethod)LoopSound;
    if (!strcmp(name, "stoploopsound")) return (BuiltinMethod)StopLoop;
    if (!strcmp(name, "setturretignoregoals")) return (BuiltinMethod)IgnoreGoals;
    if (!strcmp(name, "linkto")) return (BuiltinMethod)Link;
    if (!strcmp(name, "unlink")) return (BuiltinMethod)Unlink;
    if (!strcmp(name, "movex")) return (BuiltinMethod)MoveX;
    if (!strcmp(name, "movey")) return (BuiltinMethod)MoveY;
    if (!strcmp(name, "movez")) return (BuiltinMethod)MoveZ;
    if (!strcmp(name, "rotatepitch")) return (BuiltinMethod)Pitch;
    if (!strcmp(name, "rotateyaw")) return (BuiltinMethod)Yaw;
    if (!strcmp(name, "rotateroll")) return (BuiltinMethod)Roll;
    if (!strcmp(name, "moveto")) return (BuiltinMethod)MoveTo;
    if (!strcmp(name, "rotatevelocity")) return (BuiltinMethod)RotateVelocity;
    if (!strcmp(name, "launch")) return (BuiltinMethod)Launch;
    if (!strcmp(name, "movegravity")) return (BuiltinMethod)MoveGravity;
    if (!strcmp(name, "movevelocity")) return (BuiltinMethod)MoveVelocity;
    if (!strcmp(name, "rotateto")) return (BuiltinMethod)RotateTo;
    if (!strcmp(name, "setviewmodel")) return (BuiltinMethod)ViewModel;
    return MissionDisplayMethod(name);
}

/* Observe the VM's own stack registrations. An endon watcher has another
   thread as its self, and must not be counted as a suspended script. */
void MissionWait(unsigned thread, unsigned when)
{
    Scr_SetThreadWaitTime(thread, when);
    if (!observed)
        printf("wait time %u %u\n", host.state.tick, when);
    observed = 1;
}
void MissionNotifyWait(unsigned thread, unsigned name)
{
    Scr_SetThreadNotifyName(thread, name);
    SpDropWaitOutputs(thread,name);
    if (name && getenv("COD2_CAMPAIGN_WAITS") && GetVarType(Scr_GetSelf(thread)) >= 19) {
        if (scrVmPub.function_frame) MissionLocation(scrVmPub.function_frame->fs.pos);
        fprintf(stderr,"waiting %u %u %s\n",host.state.tick,thread,SL_ConvertToString(name));
    }
    if (name && !observed && GetVarType(Scr_GetSelf(thread)) >= 19) {
        printf("wait notify %u %s\n", host.state.tick, SL_ConvertToString(name));
        observed = 1;
    }
}
extern void Scr_NotifyNum(int, int, unsigned, unsigned), SL_RemoveRefToString(unsigned);
extern unsigned SL_GetString_(const char *, unsigned, int);
int MissionAnimating(SpId id)
{
    SpCastMember *a = mission.live.actors[id.slot];
    return a && a->id.generation == id.generation && a->scripted && a->motion.duration;
}

static void Land(SpPose *pose, const float *offset)
{
    vec3_t axis[3];
    AnglesToAxis(pose->angles,axis);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            pose->origin[i] += axis[j][i]*offset[j];
    pose->angles[1] += offset[3];
}

/* Paired idle clips can share one scene marker but put their actors
   far apart. The loop boundary carries the authored root translation.
   Leave the marker in place for rendering and script coordinates. */
int MissionIdleOrigin(SpId id, float *out)
{
    if (!MissionAnimating(id)) return 0;
    const SpCastMember *a = mission.live.actors[id.slot];
    if (!a->motion.loop) {
        /* Scripts can repeat a one-shot idle with a new clip each
           time. Use the actual root, never its future end position. */
        if (!mission.live.settleActor || !a->body) return 0;
        mission.live.settleActor(id,out);
        return 1;
    }
    SpPose pose = host.entities[id.slot].pose;
    Land(&pose,a->finish);
    memcpy(out,pose.origin,sizeof(pose.origin));
    return 1;
}

/* Expose the actual flying prop to getentarray and istouching. The
   renderer owns its model, and the script VM owns its entity lifetime. */
static void SyncProjectiles(void)
{
    if (!mission.live.projectiles) return;
    for (unsigned i = 0; i < SP_PROJECTILES; ++i) {
        SpProjectile *g = mission.live.projectiles+i;
        int damage = mission.live.flight[i].damage;
        mission.live.flight[i].damage = 0;
        SpEntity *e = SpResolve(&host,g->id);
        if (!g->index) {
            if (e) Delete((scr_entref_t){.entnum = g->id.slot});
            g->id = (SpId){0};
            continue;
        }
        if (!e && g->id.generation) {
            *g = (SpProjectile){0};
            continue;
        }
        if (!e) {
            e = Create();
            g->id = e->pose.id;
            records[g->id.slot] = (Record){0};
            Write(g->id.slot,"classname","grenade");
            const char *model = projectileModels[g->index];
            if (!model) model = gunModels[g->index];
            Write(g->id.slot,"model",model ? model : "");
            SpBodyFor(&levelWorld,g->id);
        }
        memcpy(e->pose.origin,g->origin,sizeof(g->origin));
        if (damage <= 0 || !mission.live.grenadeSweep) continue;
        for (unsigned j = 1; j < host.count; ++j) {
            SpBody *b = levelWorld.bodies+j;
            if (b->trigger != SP_DAMAGE || b->dead || b->fired || b->damageable < 0 ||
                !SpResolve(&host,b->id) || !Read(j,"grenadetouchdamage")) continue;
            if (mission.live.grenadeSweep(b,&host.entities[j].pose,mission.live.flight[i].from,g->origin)
                && !SpHurtBy(&levelWorld,b->id,damage,g->id)) Failure("grenade-touch",j);
        }
    }
}

static void AdvanceTrack(SpHost *h, unsigned i, SpCastMember *a, SpTrack *track)
{
    unsigned age = h->state.tick - track->began;
    if (track->notify && mission.live.note) {
        for (;;) {
            float fraction;
            const char *event = mission.live.note(track->animation,track->nextNote,&fraction);
            if (!event || !strcmp(event,"end") || fraction*track->duration > age) break;
            ++track->nextNote;
            unsigned name = SL_GetString_(track->notify,0,0xf);
            Scr_AddString(event);
            Scr_NotifyNum(i,0,name,1);
            SL_RemoveRefToString(name);
            printf("notetrack %u %u %s %s\n",h->state.tick,i,track->animation,event);
        }
    }
    if (age < track->duration) return;
    if (track == &a->motion && a->scripted && !track->loop) {
        Land(&h->entities[i].pose,a->finish);
        RebaseAnimation(h->entities+i);
        a->scripted = 0;
    }
    if (track->notify) {
        unsigned name = SL_GetString_(track->notify,0,0xf);
        if (getenv("COD2_CAMPAIGN_TRACE")) fprintf(stderr,"End %u %u %s %s\n",h->state.tick,i,track->animation,track->notify);
        Scr_AddString("end");
        Scr_NotifyNum(i,0,name,1);
        SL_RemoveRefToString(name);
    }
    if (track->loop) {
        track->began += track->duration;
        track->nextNote = 0;
    } else {
        track->duration = 0;
        if (track == &a->motion && levelWorld.bodies[i].dead)
            h->entities[i].visible = 0;
        /* A finished prop holds its last pose until cleared or replaced.
           A linked door must stay open after its end notification. */
        const char *kind = Read(i,"classname");
        int prop = track == &a->motion && kind && !strcmp(kind,"script_model");
        if (!prop && !CallsCameraClip(track->animation)) track->animation = NULL;
    }
}

static void NotifyEvent(SpHost *h, SpCommand *event)
{
    if (!SpResolve(h, event->source))
        return;
    if (!strcmp(event->name,"item_taken")) {
        /* Infinite supplies watch the pickup entity's lifetime. */
        Delete((scr_entref_t){.entnum = event->source.slot});
        return;
    }
    int trigger = !strcmp(event->name, "trigger");
    if (trigger && event->attacker.generation && !SpResolve(h,event->attacker)) return;
    unsigned name = SL_GetString_(event->name, 0, 0xf);
    if (getenv("COD2_CAMPAIGN_TRACE")) fprintf(stderr,"Notify %u %u %s %s\n",h->state.tick,event->source.slot,event->name,Read(event->source.slot,"targetname") ?: "-");
    unsigned count = 0;
    if (trigger) {
        if (!event->attacker.generation &&
            !strcmp(Read(event->source.slot,"classname") ?: "","trigger_friendlychain"))
            ActorVMChainTouch(levelWorld.bodies[event->source.slot].target);
        if (event->weapon > 0 && event->weapon <= mission.live.inventory.count) {
            const char *ammo = Read(event->source.slot,"exchangeammo");
            if (ammo) {
                char cls[64];
                snprintf(cls,sizeof(cls),"weapon_%s",mission.live.inventory.items[event->weapon].name);
                SpEntity *old = SpawnClass(cls);
                const SpEntity *source = h->entities+event->source.slot;
                const SpPose *pose = source->parent.generation ? &source->pose : &h->entities[0].pose;
                memcpy(old->pose.origin,pose->origin,sizeof(vec3_t));
                memcpy(old->pose.angles,pose->angles,sizeof(vec3_t));
                if (!source->parent.generation) {
                    old->pose.origin[2] += 1;
                    old->pose.angles[0] = 0;
                    old->pose.angles[2] = 90;
                }
                Write(old->pose.id.slot,"pickupammo",ammo);
                Scr_AddEntityNum(old->pose.id.slot,0);
                ++count;
            }
        }
        Scr_AddEntityNum(event->attacker.generation ? event->attacker.slot : 0, 0);
        ++count;
    } else if (!strcmp(event->name,"death")) {
        PushAttacker(h,event->attacker);
        count = 1;
    } else if (event->amount > 0 && levelWorld.bodies[event->source.slot].trigger == SP_DAMAGE &&
               SpResolve(h,event->attacker) && !strcmp(Read(event->attacker.slot,"classname") ?: "","grenade")) {
        Scr_AddEntityNum(event->attacker.slot,0);
        Scr_AddInt(event->amount);
        count = 2;
    } else if (event->amount > 0) {
        React(event);
        /* Script health changes have no shooter. Keep the same five
           arguments so a damage listener can always inspect cause. */
        const WeaponDef *gun = event->weapon && !event->blast && mission.live.definition ?
                               mission.live.definition(event->weapon) : NULL;
        Scr_AddString(CombatDamageCause(event,gun));
        Scr_AddVector(event->point);
        Scr_AddVector(event->direction);
        PushAttacker(h,event->attacker);
        Scr_AddInt(event->amount);
        count = 5;
    }
    int firstArrival = !strcmp(event->name,"goal") && ActorVMGoal(event->source);
    Scr_NotifyNum(event->source.slot, 0, name, count);
    if (arrive && firstArrival && ActorKind(event->source.slot))
        Scr_FreeThread(Scr_ExecEntThreadNum(event->source.slot,0,arrive,0));
    SL_RemoveRefToString(name);
}

/* An unflagged idle or talking loop never finishes and cannot wake a
   script. Keep finite tracks and every pending animation notification. */
static int PendingDeathTrack(const SpTrack *track)
{
    return track->duration && (!track->loop || track->notify);
}

/* Death notification and the final pose precede retirement. Let the VM
   cancel self-waits and release fields through its normal free list. */
static void RetireCorpses(SpHost *h)
{
    for (unsigned i = 1; i < h->count; ++i) {
        SpEntity *e = h->entities+i;
        SpId id = e->pose.id;
        if (!id.generation || !levelWorld.bodies[i].dead || e->visible ||
            e->parent.generation || !ActorVMCanFreeCorpse(id) ||
            ActorVMHasDeferredReference(id) || !SpCorpseUnreferenced(i))
            continue;
        SpCastMember *a = mission.live.actors[i];
        if (a && a->id.generation == id.generation &&
            (PendingDeathTrack(&a->motion) || PendingDeathTrack(&a->face) ||
             PendingDeathTrack(&a->equipment)))
            continue;
        unsigned j;
        for (j = 0; j < SP_SOUNDS; ++j)
            if (mission.live.display.sounds[j].source.generation == id.generation) break;
        if (j != SP_SOUNDS) continue;
        for (j = 0; j < h->count; ++j)
            if (h->entities[j].parent.generation == id.generation) break;
        if (j != h->count) continue;
        if (!SpRemove(h,id)) Failure("retire",i);
        Scr_FreeEntityNum(i,0);
    }
}

#include "variables.inc"

int MissionTick(SpHost *h)
{
    Scr_IncTime();
    /* The map gives scripts 100 ms to set up before placing its weapons. */
    if (h->state.tick == 2 && levelWorld.itemTrace) {
        for (unsigned i = 1; i < h->count; ++i) {
            SpId id = h->entities[i].pose.id;
            if (!SpPlaceMapPickup(&levelWorld,id)) {
                const float *o = h->entities[i].pose.origin;
                fprintf(stderr,"Campaign %s in solid at %g %g %g\n",Read(i,"classname"),o[0],o[1],o[2]);
                FreeEntity(id);
            }
        }
    }
    SyncProjectiles();
    MissionFades();
    SpPresentation *ui = &mission.live.display;
    if (*ui->menu && *ui->reply) {
        const char *response = ui->reply;
        if (!strcmp(response,"choose_skill")) {
            static const char *names[] = {"easy","medium","hard","fu"};
            static const char *values[] = {"0","1","2","3"};
            if ((unsigned)ui->skill >= 4) Failure("skill",ui->skill);
            mission.difficulty = names[ui->skill];
            FindSetting("g_gameskill",1)->value = values[ui->skill];
        }
        unsigned name = SL_GetString_("menuresponse",0,0xf);
        printf("Menu response %s %s tick %u\n",ui->menu,response,h->state.tick);
        Scr_AddString(response);
        Scr_AddString(ui->menu);
        ui->menu[0] = 0;
        ui->reply[0] = 0;
        Scr_NotifyNum(0,0,name,2);
        SL_RemoveRefToString(name);
    }
    if (!ActorVMTick()) return 0;
    for (unsigned i = 0; i < SP_SOUNDS; ++i) {
        SpSound *sound = &mission.live.display.sounds[i];
        if (!sound->source.generation || !sound->due || sound->due > h->state.tick)
            continue;
        if (*sound->notify && SpResolve(h, sound->source)) {
            unsigned name = SL_GetString_(sound->notify, 0, 0xf);
            Scr_NotifyNum(sound->source.slot, 0, name, 0);
            SL_RemoveRefToString(name);
        }
        *sound = (SpSound){0};
    }
    /* As in G_RunFrame, give a trigger listener time to wait again
       between contacts in the same tick. Keep the recorded event queue
       intact and finish all passes before advancing animation notes. */
    unsigned round[SP_COMMANDS] = {0}, last = 0;
    for (unsigned i = 0; i < h->pending; ++i) {
        SpCommand *event = h->queue+i;
        if (!strcmp(event->name,"trigger")) {
            for (unsigned j = i; j-- > 0;) {
                const SpCommand *prior = h->queue+j;
                if (prior->source.generation == event->source.generation &&
                    !strcmp(prior->name,"trigger")) {
                    round[i] = round[j]+1;
                    if (round[i] > last) last = round[i];
                    break;
                }
            }
        }
        if (!round[i]) NotifyEvent(h,event);
    }
    Scr_RunCurrentThreads();
    for (unsigned pass = 1; pass <= last; pass++) {
        for (unsigned i = 0; i < h->pending; ++i)
            if (round[i] == pass) NotifyEvent(h,h->queue+i);
        Scr_RunCurrentThreads();
    }
    for (unsigned i = 1; i < h->count; ++i) {
        SpCastMember *a = mission.live.actors[i];
        if (!a || !SpResolve(h,a->id)) continue;
        CallsTickTracks(h,i,a,AdvanceTrack);
    }
    Scr_RunCurrentThreads();
    if (!(h->state.tick % 20)) RetireCorpses(h);
    if (!(h->state.tick % 500) && getenv("COD2_CAMPAIGN_VARIABLES")) MissionVariables(h);
    return 1;
}
void MissionStats(void)
{
    if (levelWorld.start.generation && host.entities) {
        const SpPose *pose = &host.entities[0].pose;
        printf("opening");
        for (int i = 0; i < 3; i++)
            printf(" %.9g", pose->origin[i]);
        for (int i = 0; i < 3; i++)
            printf(" %.9g", pose->angles[i]);
        printf(" %.9g", mission.live.cullDistance);
        for (int i = 0; i < 7; i++)
            printf(" %.9g", mission.live.fog[i]);
        puts("");
    }
    printf("spawn %s %u %u %u\n", levelWorld.vehicle.generation ? "vehicle" : "foot",
           levelWorld.starts, levelWorld.targets, levelWorld.triggers);
    printf("tick %u\nresources %u\n", host.state.tick, mission.resources);
}
static int PendingMotion(void)
{
    for (unsigned i = 1; i < host.count; ++i) {
        SpCastMember *a = mission.live.actors[i];
        if (a && ((a->motion.notify && a->motion.duration) || (a->face.notify && a->face.duration)) && SpResolve(&host,a->id)) return 1;
        SpBody *b = levelWorld.bodies + i;
        if (!b->dead && (b->move.duration || b->turn.duration) && SpResolve(&host, b->id))
            return 1;
    }
    return 0;
}
SpMission *MissionPrepare(void)
{
    if (!SpPrepare(&levelWorld, &host, records, FindSetting("mapname", 0)->value))
        Failure("world", 0);
    for (unsigned i = 1; i < host.count; ++i) {
        const char *cls = Read(i,"classname");
        if (cls && !strncmp(cls,"node_",5) && !Read(i,"type")) {
            if (!Read(i,"radius")) Write(i,"radius","0");
            char *label = Copy(cls+5);
            for (char *c = label; *c; ++c) {
                if (*c == '_') *c = ' ';
                else if (c == label || c[-1] == ' ') *c = toupper((unsigned char)*c);
            }
            Write(i,"type",label);
        }
        if (cls && !strcmp(cls,"script_vehicle")) {
            char height[32];
            snprintf(height,sizeof(height),"%.9g",host.entities[i].pose.origin[2]);
            Write(i,"spawnheight",Copy(height));
        }
        if (ActorKind(i) == 2 && !Read(i,"count")) Write(i,"count","1");
        if (ActorKind(i) != 1) continue;
        host.entities[i].visible = 1;
        Actor((scr_entref_t){.entnum=i});
        if (!Read(i,"health")) {
            Write(i,"health","100");
            levelWorld.bodies[i].health = 100;
        }
        Write(i, "team", Team(i));
    }
    levelWorld.healthShield = 1;
    levelWorld.bodies[0].health = 100;
    mission.live.world = &levelWorld;
    CallsSightStart(&levelWorld,&mission.effectCount,mission.effects,mission.assets);
    ActorVMReady(&levelWorld);
    VehicleReady(&mission.live,lineTrace,tags,tagPose,tagCount);
    return &mission.live;
}

void MissionRun(scr_func_t entry)
{
    RegisterSkill();
    InitLevel();
    /* Entries and AI roles have handles now. Drop the compiler's function
       dictionaries before the large entity and thread arrays are created. */
    extern scrCompilePub_t scrCompilePub;
    extern void ClearObject(unsigned), RemoveRefToObject(unsigned);
    ClearObject(scrCompilePub.scripts);
    RemoveRefToObject(scrCompilePub.scripts);
    scrCompilePub.scripts = 0;
    for (unsigned i = 1; i < host.count; ++i)
        if (ActorKind(i) == 1) Dress(i);
    Scr_FreeThread(Scr_ExecThread(entry, 0));
    Scr_RunCurrentThreads();
}

int MissionPending(void)
{
    return FindNextSibling(scrVarPub.timeArrayId) || PendingMotion() || ActorVMPending() || VehiclePending();
}

int MissionWaiting(void)
{
    return MissionPending() || FindNextSibling(scrVarPub.pauseArrayId);
}

void SpMissionFinish(void)
{
    if (!mission.live.stop)
        Scr_ShutdownSystem(1, 1);
    SpEnd(&host);
}
