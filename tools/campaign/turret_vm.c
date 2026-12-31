#include "probe.h"
#include "mission.h"
#include "turret.h"
#include "vehicle.h"

extern scr_entref_t Scr_GetEntityRef(unsigned);
extern unsigned Scr_GetNumParam(void);
extern float Scr_GetFloat(unsigned);
extern void Scr_AddFloat(float);
extern int Scr_GetType(unsigned);
extern void Scr_GetVector(unsigned,float *), Scr_AddEntityNum(int,int), Scr_AddBool(int);
extern const char *Scr_GetString(unsigned);

static Fleet *level;
static SpSquad *soldiers;
static GunDef definitions[256];
static unsigned count;

void VehicleSquad(SpSquad *s) { soldiers = s; }

int TurretDefinition(const char *line)
{
    if (strncmp(line,"mount ",6)) return 0;
    GunDef d = {0};
    float interval, damage, player;
    char extra;
    int fields = sscanf(line,"mount %63s %63s %f %f %f %f %f %f %f %f %f %63s %c",d.name,d.sound,
                        &d.left,&d.right,&d.up,&d.down,&d.rate,&d.range,&interval,&damage,&player,d.flash,&extra);
    if (count == 256 || (fields != 11 && fields != 12) ||
        (*d.flash && strcmp(d.flash,"-") && (strncmp(d.flash,"fx/",3) || strstr(d.flash,".."))) ||
        !(d.left >= 0 && d.left <= 180 && d.right >= 0 && d.right <= 180 &&
          d.up >= 0 && d.up <= 90 && d.down >= 0 && d.down <= 90 && d.rate > 0 &&
          d.rate <= 10000 && d.range >= 0 && d.range <= 100000 && interval >= 0 &&
          interval <= 60 && damage >= 0 && damage <= 1000000 && player >= 0 && player <= 1000000))
        Failure("turret-definition",count);
    d.cooldown = (unsigned)fmaxf(1,ceilf(interval/STEP_SECONDS));
    d.damage = (int)damage;
    d.playerDamage = (int)player;
    if (*d.sound == '-') *d.sound = 0;
    definitions[count++] = d;
    return 1;
}

static unsigned VehicleProtection(SpId id)
{
    Vehicle *v = FleetFind(level,id);
    return v ? v->def->protection : 0;
}

static void VehicleCenter(SpId id, float *point)
{
    Vehicle *v = FleetFind(level,id);
    if (!v || (strcmp(v->def->kind,"tank") && strcmp(v->def->kind,"4_wheel"))) return;
    /* Use the same physical midpoint as a cannon shot, even where
       the authored route passes above or below the road. */
    SpPose body = VehicleBody(level,id);
    LocalPoint(&body,(float[3]){0,0,36},point);
}

/* A mission can assign playerSpread and aiSpread after spawning a gun.
   Read the ordinary script variables in place. Registering a class field on
   every map would renumber VM objects in unrelated checkpoints. */
static float ScriptSpread(SpId id, const char *field)
{
    extern scrCompilePub_t scrCompilePub;
    extern unsigned FindEntityId(int,int), SL_FindString(const char *), FindVariable(unsigned,unsigned);
    extern VariableUnion *GetVariableValueAddress(unsigned);
    extern int GetVarType(unsigned);
    unsigned object = FindEntityId(id.slot,0), name = SL_FindString(field);
    if (!object || !name || !scrCompilePub.canonicalStrings) return -1;
    unsigned key = scrCompilePub.canonicalStrings[name];
    unsigned entry = key ? FindVariable(object,key) : 0;
    if (!entry) return -1;
    int type = GetVarType(entry);
    if (type == 5) return GetVariableValueAddress(entry)->floatValue;
    if (type == 6) return (float)GetVariableValueAddress(entry)->intValue;
    return -1;
}

void TurretReady(Fleet *f)
{
    level = f;
    f->scriptSpread = ScriptSpread;
    f->squad = soldiers;
    if (soldiers) {
        soldiers->vehicleCenter = VehicleCenter;
        soldiers->vehicleProtection = VehicleProtection;
    }
    if (!GunsInit(f,definitions,count)) Failure("turret-list",0);
}

/* A crew can narrow the firing sector after the gun is attached. Keep
   these values in the individual mount, alongside its saved cooldown. */
static const struct { const char *name; size_t offset; float limit; } limits[] = {
    {"leftarc", offsetof(GunDef,left), 180}, {"rightarc", offsetof(GunDef,right), 180},
    {"toparc", offsetof(GunDef,up), 90}, {"bottomarc", offsetof(GunDef,down), 90},
    {"maxrange", offsetof(GunDef,range), 100000}, {0}
};

void TurretBind(void)
{
    for (unsigned i = 0; limits[i].name; ++i) MissionField("float",limits[i].name);
}

int TurretField(Gun *g, const char *name, int set)
{
    for (unsigned i = 0; limits[i].name; ++i) {
        if (strcmp(name,limits[i].name)) continue;
        float *value = (float *)((char *)&g->def+limits[i].offset);
        if (!set) Scr_AddFloat(*value);
        else {
            float n = Scr_GetFloat(0);
            if (!(n >= 0 && n <= limits[i].limit)) Stop("field turret-limit");
            *value = n;
        }
        return 1;
    }
    return 0;
}

static SpId Id(scr_entref_t ref)
{
    SpHost *h = level->world->host;
    if (ref.classnum || ref.entnum >= h->count || !h->entities[ref.entnum].pose.id.generation)
        Failure("gun-entity",ref.entnum);
    return h->entities[ref.entnum].pose.id;
}

static Gun *Get(scr_entref_t ref)
{
    Gun *g = GunAdd(level,Id(ref));
    if (!g) Stop("method requires-turret");
    return g;
}

static void Spawn(void)
{
    SpHost *h = level->world->host;
    if (strcmp(Scr_GetString(0),"misc_turret")) Stop("function spawnturret-class");
    const char *type = Scr_GetString(2);
    SpPair *pairs = SpAlloc(h,3*sizeof(*pairs));
    char *weapon = SpAlloc(h,strlen(type)+1);
    SpEntity *e = SpSpawn(h);
    if (!e || !pairs || !weapon) Failure("turret-spawn",0);
    pairs[0] = (SpPair){"classname","misc_turret"};
    pairs[1] = (SpPair){"weaponinfo",strcpy(weapon,type)};
    pairs[2] = (SpPair){"weapon",weapon};
    level->world->records[e->pose.id.slot] = (SpRecord){pairs,3};
    Scr_GetVector(1,e->pose.origin);
    SpBodyFor(level->world,e->pose.id);
    if (!GunAdd(level,e->pose.id)) Failure("turret-spawn",e->pose.id.slot);
    Scr_AddEntityNum(e->pose.id.slot,0);
}

static void Use(scr_entref_t ref)
{
    Gun *g = Get(Scr_GetEntityRef(0));
    Scr_AddBool(GunUse(level,g,Id(ref)));
}

static void CanUse(scr_entref_t ref)
{
    Scr_AddBool(GunCanUse(level,Get(Scr_GetEntityRef(0)),Id(ref)));
}

static void Release(scr_entref_t ref)
{
    Gun *g = MannedBy(level,Id(ref));
    if (g && !GunRelease(level,g)) Failure("turret-release",ref.entnum);
}

static void Current(scr_entref_t ref)
{
    Gun *g = MannedBy(level,Id(ref));
    if (g && g->mounted) {
        Scr_AddEntityNum(g->id.slot,0);
        return;
    }
    /* A scene may link a performer directly to a gun without giving the
       performer an AI order or control of a vehicle. */
    SpId parent = level->world->host->entities[ref.entnum].parent;
    if (GunFor(level,parent) && !FleetFind(level,parent)) Scr_AddEntityNum(parent.slot,0);
}

static void Owner(scr_entref_t ref)
{
    Gun *g = Get(ref);
    SpHost *h = level->world->host;
    if (g->mounted && SpResolve(h,g->owner)) {
        Scr_AddEntityNum(g->owner.slot,0);
        return;
    }
    if (FleetFind(level,g->id)) return;
    for (unsigned i = 0; i < h->count; ++i) {
        SpEntity *e = h->entities+i;
        if (e->pose.id.generation && e->parent.slot == g->id.slot &&
            e->parent.generation == g->id.generation) {
            Scr_AddEntityNum(i,0);
            return;
        }
    }
}

static void Firing(scr_entref_t ref)
{
    Gun *g = MannedBy(level,Id(ref));
    if (!g) g = GunFor(level,Id(ref));
    Scr_AddBool(g && g->firing);
}

static void Ready(scr_entref_t ref)
{
    Gun *g = Get(ref);
    Scr_AddBool(!level->world->bodies[g->id.slot].dead && level->world->host->state.tick >= g->next);
}

static void Target(scr_entref_t ref)
{
    Gun *g = Get(ref);
    g->target = Id(Scr_GetEntityRef(0));
    g->aligned = 0;
    g->aimPoint = 0;
    memset(g->offset,0,sizeof(g->offset));
    if (Scr_GetNumParam() > 1 && Scr_GetType(1)) Scr_GetVector(1,g->offset);
}

static void GetTarget(scr_entref_t ref)
{
    Gun *g = Get(ref);
    if (SpResolve(level->world->host,g->target) && !level->world->bodies[g->target.slot].dead)
        Scr_AddEntityNum(g->target.slot,0);
}

static void Clear(scr_entref_t ref)
{
    Gun *g = Get(ref);
    g->target = (SpId){0};
    g->aimPoint = g->requested = g->aligned = 0;
}

static void GunPoint(scr_entref_t ref)
{
    Gun *g = Get(ref);
    g->target = (SpId){0};
    g->aimPoint = 1;
    g->aligned = 0;
    Scr_GetVector(0,g->offset);
}

static Gun *OrderGun(scr_entref_t ref, const char *reason)
{
    Gun *g = MannedBy(level,Id(ref));
    if (!g) g = GunAdd(level,Id(ref));
    if (!g) Stop(reason);
    return g;
}

static void StartFire(scr_entref_t ref)
{
    OrderGun(ref,"method startfiring")->fireOrder = 1;
}

static void StopFire(scr_entref_t ref)
{
    Gun *g = OrderGun(ref,"method stopfiring");
    g->fireOrder = -1;
    g->requested = g->firing = 0;
}

static void RestorePitch(scr_entref_t ref) { CallsGunRest(level,Get(ref),1); }

static void Request(scr_entref_t ref) { GunRequest(level,Get(ref)); }
static void Left(scr_entref_t ref) { TurretField(Get(ref),"leftarc",1); }
static void Right(scr_entref_t ref) { TurretField(Get(ref),"rightarc",1); }
static void Top(scr_entref_t ref) { TurretField(Get(ref),"toparc",1); }
static void Bottom(scr_entref_t ref) { TurretField(Get(ref),"bottomarc",1); }
static void Convergence(scr_entref_t ref)
{
    Get(ref);
    /* A zero delay uses the current aim from the first shot. */
    if (Scr_GetFloat(0) != 0) Stop("method turret-convergence-delay");
}
static void Enable(scr_entref_t ref) { Get(ref)->disabled = 0; }
static void Disable(scr_entref_t ref) { Get(ref)->disabled = 1; }

static void Active(void)
{
    Gun *g = Get(Scr_GetEntityRef(0));
    Scr_AddBool(SpResolve(level->world->host,g->owner) != NULL);
}

BuiltinFunction TurretFunction(const char *name)
{
    if (!strcmp(name,"isturretactive")) return (BuiltinFunction)Active;
    return !strcmp(name,"spawnturret") ? (BuiltinFunction)Spawn : NULL;
}

BuiltinMethod TurretMethod(const char *name)
{
    static const struct { const char *name; void (*fn)(scr_entref_t); } methods[] = {
        {"restoredefaultdroppitch",RestorePitch},
        {"setleftarc",Left}, {"setrightarc",Right}, {"settoparc",Top}, {"setbottomarc",Bottom},
        {"setconvergencetime",Convergence},
        {"startfiring",StartFire}, {"stopfiring",StopFire},
        {"useturret",Use}, {"canuseturret",CanUse}, {"stopuseturret",Release},
        {"getturret",Current}, {"getturretowner",Owner}, {"isfiringturret",Firing},
        {"getturrettarget",GetTarget}, {"shootturret",Request},
        {"isturretready",Ready}, {"fireturret",Request}, {"setturrettargetent",Target},
        {"settargetentity",Target}, {"cleartargetentity",Clear}, {"clearturrettarget",Clear},
        {"setturrettargetvec",GunPoint}, {"maketurretusable",Enable}, {"maketurretunusable",Disable}, {0}
    };
    for (unsigned i = 0; methods[i].name; ++i)
        if (!strcmp(name,methods[i].name)) return (BuiltinMethod)methods[i].fn;
    return NULL;
}
