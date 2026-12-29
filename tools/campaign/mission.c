/* The script worker's local world. No engine settings, files or network. */
#include "probe.h"
#include "mission.h"
#include <ctype.h>
#include <strings.h>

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
typedef struct { const char *key, *value; } Pair;
typedef struct { Pair *fields; unsigned count; } Record;
typedef struct {
    Setting settings[512];
    Asset assets[8192];
    unsigned variables, resources;
    float fog[7];
    const char *viewModel;
} Mission;
const SpField spMissionFields[] = {
    SP_FIELD(Mission, settings, "key,value,saved[]"), SP_FIELD(Mission, assets, "kind,name[]"),
    SP_FIELD(Mission, fog, "f32[7]"), SP_FIELD(Mission, viewModel, "string"), {0}
};
static SpHost host;
static Mission mission;
static Record *records;
static int observed;
static const char *fields[] = {"classname", "targetname", "target", "model", "script_noteworthy",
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
    Record *r = records + slot;
    for (unsigned i = 0; i < r->count; ++i)
        if (!strcasecmp(r->fields[i].key, key))
            return r->fields[i].value;
    return NULL;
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
        const char *origin = Read(slot, "origin"), *angles = Read(slot, "angles");
        if (origin)
            sscanf(origin, "%f %f %f", e->pose.origin, e->pose.origin+1, e->pose.origin+2);
        if (angles)
            sscanf(angles, "%f %f %f", e->pose.angles, e->pose.angles+1, e->pose.angles+2);
        const char *cls = Read(slot, "classname");
        if (cls && !strcmp(cls, "info_player_start") && !Read(0, "start")) {
            host.entities[0].pose = (SpPose){.id = host.entities[0].pose.id};
            memcpy(host.entities[0].pose.origin, e->pose.origin, sizeof(vec3_t));
            memcpy(host.entities[0].pose.angles, e->pose.angles, sizeof(vec3_t));
            Write(0, "start", "1");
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
    Create();
    Write(0, "classname", "player");
    FindSetting("mapname", 1)->value = map;
}

void MissionBind(void)
{
    Scr_AllocGameVariable();
    Scr_SetClassMap(0);
    for (unsigned i = 0; i < sizeof(fields)/sizeof(*fields); ++i)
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
    SpEntity *e = Entity(cls, n);
    if (field == 5 || field == 6)
        Scr_AddVector(field == 5 ? e->pose.origin : e->pose.angles);
    else {
        const char *v = Read(n, fields[field]);
        if (field >= 7)
            Scr_AddInt(v ? atoi(v) : 0);
        else if (v)
            Scr_AddString(v);
    }
}

int Scr_SetObjectField(unsigned cls, int n, int field)
{
    SpEntity *e = Entity(cls, n);
    if (field == 5 || field == 6)
        Scr_GetVector(0, field == 5 ? e->pose.origin : e->pose.angles);
    else
        Write(n, fields[field], Scr_GetType(0) ? Copy(Scr_GetString(0)) : NULL);
    return 1;
}

static void Lookup(int array)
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

static void GetEnt(void) { Lookup(0); }
static void GetEntArray(void) { Lookup(1); }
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
    float *f = mission.fog;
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
    mission.viewModel = Copy(Scr_GetString(0));
}

BuiltinFunction MissionFunction(const char *name)
{
    static const struct { const char *name; void (*fn)(void); } table[] = {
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
    return NULL;
}
BuiltinMethod MissionMethod(const char *name)
{
    return !strcmp(name, "setviewmodel") ? (BuiltinMethod)ViewModel : NULL;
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
static int Tick(SpHost *h)
{
    Scr_IncTime();
    Scr_RunCurrentThreads();
    return 1;
}
void MissionStats(void)
{
    printf("tick %u\nresources %u\n", host.state.tick, mission.resources);
}
void MissionRun(scr_func_t entry)
{
    Scr_FreeThread(Scr_ExecThread(entry, 0));
    Scr_RunCurrentThreads();
    while (FindNextSibling(scrVarPub.timeArrayId) && host.state.tick < 100)
        if (!SpAdvance(&host, SP_TICK_MS, Tick, NULL, NULL))
            Failure("tick", host.state.tick);
    int waiting = FindNextSibling(scrVarPub.timeArrayId) || FindNextSibling(scrVarPub.pauseArrayId);
    MissionStats();
    Scr_ShutdownSystem(1, 1);
    SpEnd(&host);
    puts(waiting ? "waiting" : "returned");
}
