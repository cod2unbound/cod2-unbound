#include "probe.h"
#include "mission.h"
#include "vehicle.h"
#include "vehicle_internal.h"
#include <strings.h>

extern scr_entref_t Scr_GetEntityRef(unsigned);
extern unsigned Scr_GetNumParam(void);
extern float Scr_GetFloat(unsigned);
extern int Scr_GetType(unsigned);
extern const char *Scr_GetString(unsigned), *Scr_GetIString(unsigned);
extern void Scr_AddEntityNum(int,int);

static Fleet fleet;
static VehicleDef definitions[128];
static unsigned definitionCount;

int VehicleDefinition(const char *line)
{
    if (strncmp(line,"vehicle ",8)) return 0;
    VehicleDef d = {0};
    char extra;
    if (definitionCount == 128 ||
        sscanf(line,"vehicle %63s %31s %f %f %f %c",d.name,d.kind,&d.maximum,
               &d.acceleration,&d.turn,&extra) != 5 ||
        !(d.maximum >= 0 && d.maximum <= 10000 && d.acceleration >= 0 &&
          d.acceleration <= 10000 && d.turn >= 0 && d.turn <= 10000))
        Failure("vehicle-definition",definitionCount);
    definitions[definitionCount++] = d;
    return 1;
}

void VehicleReady(SpMission *m, SpLineTrace trace, const SpPair *tags,
                  const float (*poses)[4][3], unsigned count)
{
    if (!FleetInit(&fleet,m->world,trace,definitions,definitionCount))
        Failure("vehicle-map",0);
    fleet.tags = tags;
    fleet.poses = poses;
    fleet.tagCount = count;
    fleet.mission = m;
    if (!RideInit(&fleet)) Failure("vehicle-seats",0);
    printf("vehicles %u nodes %u unresolved %u\n",fleet.count,fleet.nodes,fleet.unresolved);
}

void VehicleAttach(SpId id, SpId node)
{
    if (!RouteAttach(&fleet,FleetAdd(&fleet,id),node))
        Failure("vehicle-attach",id.slot);
}

int VehicleSpeed(SpId id, float *speed)
{
    Vehicle *v = FleetFind(&fleet,id);
    if (!v || !v->running) return 0;
    *speed = v->speed*INCHES_PER_MPH;
    return 1;
}

int VehiclePending(void)
{
    for (unsigned i = 0; i < fleet.count; ++i) {
        Vehicle *v = fleet.bySlot[fleet.slots[i]];
        if (v->running && SpResolve(fleet.world->host,v->id)) return 1;
    }
    return 0;
}

int VehicleTick(void)
{
    for (unsigned i = 0; i < fleet.count; ++i)
        if (!RouteStep(&fleet,fleet.bySlot[fleet.slots[i]])) return 0;
    RidersStep(&fleet);
    return 1;
}

static SpId Id(scr_entref_t ref)
{
    SpHost *h = fleet.world->host;
    if (ref.classnum || ref.entnum >= h->count || !h->entities[ref.entnum].pose.id.generation)
        Failure("vehicle-entity",ref.entnum);
    return h->entities[ref.entnum].pose.id;
}

static Vehicle *Car(scr_entref_t ref)
{
    Vehicle *v = FleetAdd(&fleet,Id(ref));
    if (!v) Failure("vehicle-class",ref.entnum);
    return v;
}

static SpId RoutePointArg(unsigned arg)
{
    SpId id = Id(Scr_GetEntityRef(arg));
    if (!FleetPoint(&fleet,id)) Failure("vehicle-node",id.slot);
    return id;
}

static void Start(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    if (!FleetPoint(&fleet,v->node)) Failure("vehicle-path",ref.entnum);
    v->running = 1;
}

static float Number(unsigned arg)
{
    float value = Scr_GetFloat(arg);
    if (!(value >= 0 && value <= 10000)) Failure("vehicle-speed",arg);
    return value;
}

static void Speed(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    v->override = Number(0);
    v->rate = Scr_GetNumParam() > 1 ? Number(1) : v->def->acceleration;
}

static void Resume(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    v->override = -1;
    v->rate = Scr_GetNumParam() ? Number(0) : v->def->acceleration;
}

static void Switch(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    v->junction = RoutePointArg(0);
    v->detour = RoutePointArg(1);
}

static void WaitNode(scr_entref_t ref) { Car(ref)->waitNode = RoutePointArg(0); }
static void WaitSpeed(scr_entref_t ref) { Car(ref)->waitSpeed = Number(0); }

void VehicleLink(SpId child, SpId parent, const char *tag)
{
    if (FleetFind(&fleet,parent) && !Ride(&fleet,child,parent,tag,0,0))
        Failure("vehicle-seat",child.slot);
}

static void PlayerLink(scr_entref_t ref, int absolute)
{
    SpId child = Id(ref), parent = Id(Scr_GetEntityRef(0));
    const char *tag = Scr_GetNumParam() > 1 && Scr_GetType(1) ? Scr_GetString(1) : NULL;
    if (child.slot || !Ride(&fleet,child,parent,tag,1,absolute))
        Stop("method playerlink-missing-seat");
}

static void Delta(scr_entref_t ref) { PlayerLink(ref,0); }
static void Absolute(scr_entref_t ref) { PlayerLink(ref,1); }
static void Use(scr_entref_t ref)
{
    if (!VehicleUse(&fleet,Car(ref),Id(Scr_GetEntityRef(0)),1))
        Stop("method vehicle-seat-unavailable");
}

static void Owner(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    SpEntity *e = SpResolve(fleet.world->host,v->owner);
    if (e && e->parent.generation == v->id.generation) Scr_AddEntityNum(v->owner.slot,0);
}

static const char *Label(unsigned arg)
{
    return Scr_GetType(arg) == 3 ? Scr_GetIString(arg) : Scr_GetString(arg);
}

static void LookAt(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    snprintf(v->label,sizeof(v->label),"%s %s",Label(0),Label(1));
}

BuiltinMethod VehicleMethod(const char *name)
{
    static const struct { const char *name; void (*fn)(scr_entref_t); } methods[] = {
        {"useby",Use}, {"getvehicleowner",Owner}, {"setvehiclelookattext",LookAt},
        {"playerlinktodelta",Delta}, {"playerlinktoabsolute",Absolute},
        {"startpath",Start}, {"setspeed",Speed}, {"resumespeed",Resume},
        {"setswitchnode",Switch}, {"setwaitnode",WaitNode}, {"setwaitspeed",WaitSpeed}, {0}
    };
    for (unsigned i = 0; methods[i].name; ++i)
        if (!strcmp(name,methods[i].name)) return (BuiltinMethod)methods[i].fn;
    return NULL;
}
