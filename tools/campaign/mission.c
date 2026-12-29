/* The script worker's local levelWorld. No engine settings, files or network. */
#include "probe.h"
#include "mission.h"
#include "actor_vm.h"
#include "world.h"
#include <ctype.h>
#include <strings.h>

extern scr_entref_t Scr_GetEntityRef(unsigned);
extern void Scr_AddStruct(void), Scr_FreeEntityNum(int, int);
extern void Scr_SetClassMap(int), Scr_AddClassField(int, const char *, unsigned);
extern void Scr_AllocGameVariable(void), Scr_IncTime(void), Scr_RunCurrentThreads(void);
extern void Scr_FreeThread(int), Scr_ShutdownSystem(int, int);
extern scr_thread_t Scr_ExecThread(scr_func_t, unsigned);
extern unsigned Scr_GetNumParam(void), Scr_GetSelf(unsigned), FindNextSibling(unsigned);
extern int Scr_GetInt(unsigned), Scr_GetType(unsigned), GetVarType(unsigned);
extern float Scr_GetFloat(unsigned);
extern const char *Scr_GetString(unsigned), *Scr_GetIString(unsigned), *SL_ConvertToString(unsigned);
extern void Scr_GetVector(unsigned, float *), Scr_AddVector(const float *);
extern void Scr_AddInt(int), Scr_AddBool(int), Scr_AddFloat(float), Scr_AddString(const char *);
extern void Scr_MakeArray(void), Scr_AddArray(void), Scr_AddEntityNum(int, int);
extern void Scr_SetThreadWaitTime(unsigned, unsigned), Scr_SetThreadNotifyName(unsigned, unsigned);
extern scrVarPub_t scrVarPub;

typedef struct { const char *key, *value; int saved; } Setting;
typedef struct { const char *kind, *name; } Asset;
typedef struct { int resource; unsigned tick; float vectors[3][3]; } SpEffect;
typedef SpPair Pair;
typedef SpRecord Record;
static SpWorld levelWorld;
typedef struct {
    Setting settings[512];
    Asset assets[8192];
    SpEffect effects[2048];
    unsigned effectCount, messages;
    unsigned variables, resources;
    SpMission live;
    const char *viewModel, *ambient, *difficulty;

} Mission;
const SpField spMissionFields[] = {
    SP_FIELD(Mission, settings, "key,value,saved[]"), SP_FIELD(Mission, assets, "kind,name[]"),
    SP_FIELD(Mission, effects, "resource,tick,origin,forward,up[]"),
    SP_FIELD(Mission, ambient, "string"), SP_FIELD(Mission, difficulty, "string"),
    SP_FIELD(Mission, live.cullDistance, "f32"), SP_FIELD(Mission, live.fog, "f32[7]"), SP_FIELD(Mission, viewModel, "string"), {0}
};
static SpHost host;
static Mission mission;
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
    records = Allocate(host.capacity * sizeof(*records));
    MissionWeapons(&mission.live.inventory);
    mission.difficulty = "medium";
    FindSetting("g_gameskill", 1)->value = "1";
    Create();
    Write(0, "classname", "player");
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
    Scr_AddInt(RegisterSkill());
    Scr_SetStructField(scrVarPub.levelId, SL_GetCanonicalString("gameskill"));
}

void MissionBind(void)
{
    Scr_AllocGameVariable();
    Scr_SetClassMap(0);
    MissionPresentation(&mission.live.display, &host);
    ActorVMBind();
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
    if (ActorVMField(e->pose.id, fields[field], 0)) return;
    if (field == 5 || field == 6)
        Scr_AddVector(field == 5 ? e->pose.origin : e->pose.angles);
    else {
        const char *v = Read(n, fields[field]);
        if (v)
            PushField(field, v);
        else if (field == 3)
            Scr_AddString("");
        else if (field >= 7 && field < 10)
            Scr_AddInt(0);
    }
}

int Scr_SetObjectField(unsigned cls, int n, int field)
{
    if (cls == 1) {
        MissionHudField(n, field, 1);
        return 1;
    }
    SpEntity *e = Entity(cls, n);
    if (ActorVMField(e->pose.id, fields[field], 1)) return 1;
    if (!strcmp(kinds[field], "actor")) return 0;
    if (field == 5 || field == 6)
        Scr_GetVector(0, field == 5 ? e->pose.origin : e->pose.angles);
    else
        Write(n, fields[field], Scr_GetType(0) ? Copy(Scr_GetString(0)) : NULL);
    return 1;
}

static void Lookup(int array, int nodes)
{
    unsigned args = Scr_GetNumParam();
    if (args != 2 && !(array && !args))
        Failure("lookup-arguments", args);
    const char *name = args ? Scr_GetString(0) : NULL;
    const char *key = args ? Scr_GetString(1) : NULL;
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
        if (!array && found)
            Failure("ambiguous-entity", i);
        Scr_AddEntityNum(i, 0);
        if (array)
            Scr_AddArray();
        found = 1;
    }
}

static void GetEnt(void) { Lookup(0, 0); }
static void GetEntArray(void) { Lookup(1, 0); }
static void Defined(void) { Scr_AddBool(Scr_GetType(0) != 0); }
static void Set(int saved)
{
    Setting *v = FindSetting(Scr_GetString(0), 1);
    v->value = Copy(Scr_GetString(1));
    v->saved |= saved;
}
static void SetCvar(void) { Set(0); }
static void SetSaved(void) { Set(1); }
static const char *Value(void)
{
    Setting *v = FindSetting(Scr_GetString(0), 0);
    return v ? v->value : "";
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
    for (unsigned i = 0; i < mission.resources; ++i)
        if (!strcmp(mission.assets[i].kind, kind) && !strcmp(mission.assets[i].name, name))
            return i + 1;
    if (!*name || mission.resources == 8192)
        Failure("resource", mission.resources);
    mission.assets[mission.resources++] = (Asset){kind, Copy(name)};
    return mission.resources;
}
static void Model(void) { Register("model", Scr_GetString(0)); }
static void Item(void) { Register("item", Scr_GetString(0)); }
static void Shock(void) { Register("shellshock", Scr_GetString(0)); }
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
    if (n <= 0)
        Failure("random-limit", 0);
    Scr_AddInt((int)(((uint64_t)RandomBits() * n) >> 32));
}
static void RandomFloat(void) { Scr_AddFloat((RandomBits() >> 8) * (1.f / 16777216) * Scr_GetFloat(0)); }
static void Spawn(void)
{
    const char *cls = Scr_GetString(0);
    SpEntity *e = Create();
    unsigned slot = e->pose.id.slot;
    records[slot] = (Record){0};
    Write(slot, "classname", Copy(cls));
    Scr_GetVector(1, e->pose.origin);
    if (Scr_GetNumParam() > 2)
        Write(slot, "spawnflags", Copy(Scr_GetString(2)));
    Scr_AddEntityNum(slot, 0);
}
static void Delete(scr_entref_t ref)
{
    SpEntity *e = Entity(ref.classnum, ref.entnum);
    if (!ref.entnum || !SpRemove(&host, e->pose.id))
        Failure("delete", ref.entnum);
    Scr_FreeEntityNum(ref.entnum, ref.classnum);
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
    Write(ref.entnum, "model", Copy(name));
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
    if (mission.effectCount == 2048 || Scr_GetNumParam() < 2 || Scr_GetNumParam() > 4)
        Failure("effect", mission.effectCount);
    SpEffect *fx = &mission.effects[mission.effectCount++];
    fx->resource = id;
    fx->tick = host.state.tick;
    for (unsigned i = 1; i < Scr_GetNumParam(); ++i)
        Scr_GetVector(i, fx->vectors[i-1]);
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
static void TurretOwner(scr_entref_t ref)
{
    Entity(ref.classnum, ref.entnum);
    for (unsigned i = 0; i < host.count; ++i)
        if (host.entities[i].parent.generation && host.entities[i].parent.slot == ref.entnum &&
            SpResolve(&host, host.entities[i].parent)) {
            Scr_AddEntityNum(i, 0);
            return;
        }
}
static void Alive(void)
{
    if (!Scr_GetType(0)) {
        Scr_AddBool(0);
        return;
    }
    scr_entref_t ref = Scr_GetEntityRef(0);
    SpBody *b = SpBodyFor(&levelWorld, Entity(ref.classnum, ref.entnum)->pose.id);
    Scr_AddBool(!b->dead && b->health > 0);
}

static void IgnoreGoals(scr_entref_t ref)
{
    Flag(ref, "ignoregoals", Scr_GetInt(0) ? "1" : "0");
}

static Pair tags[32768];
static unsigned tagCount;
void MissionTag(const char *model, const char *tag)
{
    if (tagCount == 32768)
        Failure("tag-limit", tagCount);
    tags[tagCount++] = (Pair){Copy(model), Copy(tag)};
}
static void Link(scr_entref_t ref)
{
    SpEntity *child = Entity(ref.classnum, ref.entnum);
    scr_entref_t other = Scr_GetEntityRef(0);
    SpEntity *base = Entity(other.classnum, other.entnum);
    if (Scr_GetNumParam() > 2)
        Stop("method linkto-offset");
    const char *tag = Scr_GetNumParam() == 2 ? Scr_GetString(1) : NULL;
    if (tag && *tag) {
        const char *model = Read(other.entnum, "model");
        unsigned i = 0;
        while (model && i < tagCount &&
               (strcasecmp(tags[i].key, model) || strcasecmp(tags[i].value, tag)))
            ++i;
        if (!model || i == tagCount)
            Stop("method linkto-missing-tag");
    }
    /* Without an explicit offset the world pose is retained. The tag is
       required by the animation consumer when the parent starts moving. */
    Write(ref.entnum, "parenttag", tag ? Copy(tag) : NULL);
    if (!SpLink(&host, child->pose.id, base->pose.id))
        Failure("link-cycle", ref.entnum);
}
static void Unlink(scr_entref_t ref)
{
    SpSyncLinks(&host);
    SpLink(&host, Entity(ref.classnum, ref.entnum)->pose.id, (SpId){0});
}

static void Motion(scr_entref_t ref, int turn)
{
    vec3_t to;
    Scr_GetVector(0, to);
    float t = Scr_GetFloat(1);
    float accel = Scr_GetNumParam() > 2 ? Scr_GetFloat(2) : 0;
    float decel = Scr_GetNumParam() > 3 ? Scr_GetFloat(3) : 0;
    if (!SpMove(&levelWorld, Entity(ref.classnum, ref.entnum)->pose.id, turn, to, t, accel, decel))
        Failure("motion", ref.entnum);
}
static void MoveTo(scr_entref_t ref) { Motion(ref, 0); }
static void RotateTo(scr_entref_t ref) { Motion(ref, 1); }

BuiltinFunction MissionFunction(const char *name)
{
    BuiltinFunction actor = ActorVMFunction(name);
    if (actor) return actor;
    static const struct { const char *name; void (*fn)(void); } table[] = {
        {"isalive", Alive}, {"getnodearray", GetNodeArray},
        {"getnode", GetNode},
        {"precacheturret", Turret},
        {"precachevehicle", Vehicle},
        {"precacherumble", Rumble},
        {"ambientplay", Ambient},
        {"setculldist", Cull},
        {"getdifficulty", Difficulty}, {"savegame", RequestCheckpoint},
        {"missionsuccess", MissionWon}, {"missionfailed", MissionLost},
        {"assert", AssertTrue},
        {"assertex", AssertTrue},
        {"randomint", RandomInt},
        {"randomfloat", RandomFloat},
        {"spawnstruct", Scr_AddStruct},
        {"spawn", Spawn},
        {"getvehiclenode", VehicleNode},
        {"getvehiclenodearray", VehicleNodes},
        {"vectortoangles", ToAngles},
        {"anglestoforward", Forward},
        {"anglestoright", Right},
        {"anglestoup", Up},
        {"cos", Cos},
        {"sin", Sin},
        {"int", IntValue},
        {"println", PrintLine},
        {"print", PrintLine},
        {"playfx", PlayEffect},
        {"getent", GetEnt}, {"getentarray", GetEntArray}, {"isdefined", Defined},
        {"setsavedcvar", SetSaved}, {"setcvar", SetCvar}, {"getcvar", GetCvar},
        {"getcvarint", GetCvarInt}, {"getcvarfloat", GetCvarFloat}, {"gettime", GetTime},
        {"tolower", Lower}, {"setexpfog", ExpFog}, {"setcullfog", CullFog},
        {"precachemodel", Model}, {"precacheitem", Item}, {"precacheshellshock", Shock},
        {"precacheshader", Shader}, {"precachestring", Localized}, {"loadfx", Fx}, {0}
    };
    for (int i = 0; table[i].name; ++i)
        if (!strcmp(table[i].name, name))
            return (BuiltinFunction)table[i].fn;
    return MissionDisplayFunction(name);
}
BuiltinMethod MissionMethod(const char *name)
{
    BuiltinMethod actor = ActorVMMethod(name);
    if (actor) return actor;
    if (!strcmp(name, "setmode")) return (BuiltinMethod)TurretMode;
    if (!strcmp(name, "getturretowner")) return (BuiltinMethod)TurretOwner;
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
    if (!strcmp(name, "moveto")) return (BuiltinMethod)MoveTo;
    if (!strcmp(name, "rotateto")) return (BuiltinMethod)RotateTo;
    if (!strcmp(name, "setviewmodel")) return (BuiltinMethod)ViewModel;
    BuiltinMethod fn = MissionWeaponMethod(name);
    return fn ? fn : MissionDisplayMethod(name);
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
    if (name && !observed && GetVarType(Scr_GetSelf(thread)) >= 19) {
        printf("wait notify %u %s\n", host.state.tick, SL_ConvertToString(name));
        observed = 1;
    }
}
extern void Scr_NotifyNum(int, int, unsigned, unsigned), SL_RemoveRefToString(unsigned);
extern unsigned SL_GetString_(const char *, unsigned, int);
int MissionTick(SpHost *h)
{
    Scr_IncTime();
    MissionFades();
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
    for (unsigned i = 0; i < h->pending; ++i) {
        SpCommand *event = h->queue + i;
        if (!SpResolve(h, event->source))
            continue;
        unsigned name = SL_GetString_(event->name, 0, 0xf);
        int trigger = !strcmp(event->name, "trigger");
        if (trigger)
            Scr_AddEntityNum(0, 0);
        Scr_NotifyNum(event->source.slot, 0, name, trigger);
        SL_RemoveRefToString(name);
    }
    Scr_RunCurrentThreads();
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
    mission.live.world = &levelWorld;
    ActorVMReady(&levelWorld);
    return &mission.live;
}

void MissionRun(scr_func_t entry)
{
    InitLevel();
    Scr_FreeThread(Scr_ExecThread(entry, 0));
    Scr_RunCurrentThreads();
}

int MissionPending(void)
{
    return FindNextSibling(scrVarPub.timeArrayId) || PendingMotion() || ActorVMPending();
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
