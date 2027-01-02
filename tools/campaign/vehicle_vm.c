#include "probe.h"
#include "mission.h"
#include "vehicle.h"
#include "vehicle_internal.h"
#include "turret.h"
#include <strings.h>

extern scr_entref_t Scr_GetEntityRef(unsigned);
extern unsigned Scr_GetNumParam(void);
extern float Scr_GetFloat(unsigned);
extern void Scr_GetVector(unsigned,float *);
extern int Scr_GetType(unsigned), Scr_GetInt(unsigned);
extern void Scr_AddInt(int);
extern const char *Scr_GetString(unsigned), *Scr_GetIString(unsigned);
extern void Scr_AddEntityNum(int,int);

static Fleet fleet;
static SpVehicleContacts contacts;
static SpVehiclePush pushBody;

void SpVehiclePushProvider(SpVehiclePush query)
{
    pushBody = query;
}

void SpVehicleContactProvider(SpVehicleContacts query)
{
    contacts = query;
}

static const char *(*surfaceAt)(SpWorld *,const float *);

void SpVehicleGroundProvider(const char *(*query)(SpWorld *,const float *))
{
    surfaceAt = query;
}

#include "vehicle_save.inc"
static VehicleDef definitions[128];
static unsigned definitionCount;

int VehicleDefinition(const char *line)
{
    if (TurretDefinition(line)) return 1;
    if (!strncmp(line,"suspension ",11)) {
        if (!definitionCount) Failure("suspension-order",0);
        VehicleDef *d = definitions+definitionCount-1;
        char name[64], extra;
        if (sscanf(line,"suspension %63s %f %c",name,&d->suspensionTravel,&extra) != 2 ||
            strcmp(name,d->name) || !(d->suspensionTravel >= 0 && d->suspensionTravel <= 10000))
            Failure("suspension-definition",definitionCount);
        return 1;
    }
    if (!strncmp(line,"impact ",7)) {
        if (!definitionCount) Failure("impact-order",0);
        VehicleDef *d = definitions+definitionCount-1;
        char name[64], extra;
        if (sscanf(line,"impact %63s %f %f %c",name,&d->collisionDamage,&d->collisionSpeed,&extra) != 3 ||
            strcmp(name,d->name) || !(d->collisionDamage >= 0 && d->collisionDamage <= 1000000 &&
                                      d->collisionSpeed >= 0 && d->collisionSpeed <= 10000))
            Failure("impact-definition",definitionCount);
        return 1;
    }
    if (!strncmp(line,"protection ",11)) {
        if (!definitionCount) Failure("protection-order",0);
        VehicleDef *d = definitions+definitionCount-1;
        char name[64], flags[5], extra;
        if (sscanf(line,"protection %63s %c %c %c %c %c %c",name,
                   flags,flags+1,flags+2,flags+3,flags+4,&extra) != 6 || strcmp(name,d->name))
            Failure("protection-definition",definitionCount);
        d->protection = 0;
        for (unsigned i = 0; i < 5; ++i) {
            if (flags[i] == '0') d->protection |= 1u << i;
            else if (flags[i] != '1') Failure("protection-flag",definitionCount);
        }
        return 1;
    }
    if (!strncmp(line,"motor ",6)) {
        if (!definitionCount) Failure("motor-order",0);
        VehicleDef *d = definitions+definitionCount-1;
        char name[64], extra;
        if (sscanf(line,"motor %63s %f %f %63s %63s %63s %63s %63s %63s %c",
                   name,&d->scroll,&d->shift,d->sound[0],d->sound[1],d->sound[2],
                   d->sound[3],d->sound[4],d->sound[5],&extra) != 9 || strcmp(name,d->name) ||
            !(d->scroll >= 0 && d->scroll <= 10000 && d->shift >= 0 && d->shift <= 10000))
            Failure("motor-definition",definitionCount);
        return 1;
    }
    if (strncmp(line,"vehicle ",8)) return 0;
    VehicleDef d = {0};
    char extra;
    if (definitionCount == 128 ||
        sscanf(line,"vehicle %63s %31s %f %f %f %f %f %f %f %f %63s %c",d.name,d.kind,
               &d.maximum,&d.acceleration,&d.turn,&d.left,&d.right,&d.up,&d.down,&d.traverse,
               d.weapon,&extra) != 11 ||
        !(d.left >= 0 && d.left <= 180 && d.right >= 0 && d.right <= 180 &&
          d.up >= 0 && d.up <= 180 && d.down >= 0 && d.down <= 180 &&
          d.traverse >= 0 && d.traverse <= 10000) ||
        !(d.maximum >= 0 && d.maximum <= 10000 && d.acceleration >= 0 &&
          d.acceleration <= 10000 && d.turn >= 0 && d.turn <= 10000))
        Failure("vehicle-definition",definitionCount);
    definitions[definitionCount++] = d;
    return 1;
}

static void SetVehicleSurface(Vehicle *v)
{
    const float *wake = !strcmp(v->def->kind,"4_wheel") ? VehicleTag(&fleet,v->id,"tag_wake") : NULL;
    v->wakeHeight = wake && wake[2] > 0 ? wake[2] : 0;
    VehiclePlace(&fleet,v);
}

void VehicleReady(SpMission *m, SpLineTrace trace, const SpPair *tags,
                  const float (*poses)[4][3], unsigned count)
{
    if (!FleetInit(&fleet,m->world,trace,definitions,definitionCount))
        Failure("vehicle-map",0);
    fleet.contacts = contacts;
    fleet.tags = tags;
    fleet.poses = poses;
    fleet.tagCount = count;
    fleet.masked = CallsMaskedLine();
    for (unsigned i = 0; i < fleet.count; ++i) {
        unsigned slot = fleet.slots[i];
        /* Spawners supply the authored start of the first segment.
           Project each live vehicle when the script creates it. */
        if (!SpRead(m->world->records+slot,"script_vehiclespawngroup"))
            SetVehicleSurface(fleet.bySlot[slot]);
    }
    fleet.mission = m;
    TurretReady(&fleet);
    if (!RideInit(&fleet)) Failure("vehicle-seats",0);
    printf("vehicles %u nodes %u unresolved %u\n",fleet.count,fleet.nodes,fleet.unresolved);
}

void VehicleSpawn(SpId id)
{
    Vehicle *v = FleetAdd(&fleet,id);
    if (!v) Failure("vehicle-spawn",id.slot);
    else SetVehicleSurface(v);
}

void VehicleRelocated(SpId id)
{
    if (fleet.world) VehiclePlace(&fleet,FleetFind(&fleet,id));
}

void VehicleAttach(SpId id, SpId node)
{
    if (!RouteAttach(&fleet,FleetAdd(&fleet,id),node))
        Failure("vehicle-attach",id.slot);
}

int VehicleSpeed(SpId id, float *speed)
{
    Vehicle *v = FleetFind(&fleet,id);
    if (!v || (!v->running && !v->owner.generation)) return 0;
    *speed = VehicleScriptSpeed(v);
    return 1;
}

/* Route markers can sit far above the road. Use the same physical
   transform as damage and wrecks, without the visual suspension jolt. */
unsigned SpVehicleHull(SpWorld *w, SpId id, SpPose *pose)
{
    if (!w || fleet.world != w) return 0;
    Vehicle *v = FleetFind(&fleet,id);
    if (!v || v->wreck || !v->hull || !w->host->entities[id.slot].visible) return 0;
    if (pose) *pose = VehicleBody(&fleet,id);
    return v->hull;
}

int SpVehicleIdentity(SpWorld *w, SpId id, SpVehicleLabel *out)
{
    if (!w || fleet.world != w || !out) return 0;
    Vehicle *v = FleetFind(&fleet,id);
    if (!v || v->wreck || !w->host->entities[id.slot].visible || w->bodies[id.slot].dead) return 0;
    out->role = VehicleRole(v);
    if (!out->role) return 0;
    memcpy(out->name,v->label,v->nameLength);
    out->name[v->nameLength] = 0;
    out->body = VehicleBody(&fleet,id);
    out->hull = v->hull;
    return 1;
}

int SpVehicleViewFor(SpWorld *w, SpId id, SpVehicleView *view)
{
    if (!w || fleet.world != w || !view) return 0;
    Vehicle *v = FleetFind(&fleet,id);
    if (!v) return 0;
    const VehicleDef *d = v->def;
    *view = (SpVehicleView){.hull=v->hull,.wheels=v->wheels,.wreck=v->wreck,
                            .burning=v->burning,.compass=v->compass && !v->wreck,.speed=v->speed,.distance=v->distance,
                            .scroll=d->scroll,.sound=d->sound,.silent=v->silent};
    VehicleSuspension(&fleet,v,view->suspension);
    float shift = d->maximum*(d->shift > 0 ? d->shift : 1);
    view->rpm = shift > 0 ? fminf(1,fabsf(v->speed)/shift) : 0;
    Gun *g = GunFor(&fleet,id);
    if (g) {
        const SpPose *pose = &w->host->entities[id.slot].pose;
        view->turret = remainderf(g->angles[1]-pose->angles[1],360);
        view->barrel = remainderf(g->angles[0]-pose->angles[0],360);
    }
    return 1;
}

int SpVehiclePassenger(SpWorld *w)
{
    return w && fleet.world == w && PassengerSeat(&fleet);
}

/* A passenger link alone does not give the player control of a gun. */
int SpPlayerAtGun(SpWorld *w)
{
    if (!w || fleet.world != w) return 0;
    SpEntity *player = w->host->entities;
    SpId parent = player->parent;
    if (!SpResolve(w->host,parent)) return 0;
    Gun *g = GunFor(&fleet,parent);
    if (!g) return 0;
    Vehicle *v = FleetFind(&fleet,parent);
    return v ? v->owner.generation == player->pose.id.generation :
               g->mounted && g->owner.generation == player->pose.id.generation;
}

/* Movement can copy the previous view back into the command when
   the barrel turns. Keep the requested aim for the next mouse delta.
   A scripted lock releases the gun at its actual viewing angle. */
void SpMountedAim(SpWorld *w, float *pitch, float *yaw)
{
    if (!SpPlayerAtGun(w)) return;
    *pitch = fleet.input.active ? fleet.input.pitch : w->host->state.viewAngles[0];
    *yaw = fleet.input.active ? fleet.input.yaw : w->host->state.viewAngles[1];
}

const char *SpMountedWeapon(SpWorld *w)
{
    if (!SpPlayerAtGun(w)) return NULL;
    return GunFor(&fleet,w->host->entities[0].parent)->def.name;
}

const char *SpGunFlash(SpWorld *w, SpId id)
{
    Gun *g = w && fleet.world == w ? GunFor(&fleet,id) : NULL;
    return g && *g->def.flash && strcmp(g->def.flash,"-") ? g->def.flash : NULL;
}

const char *SpGunSound(SpWorld *w, SpId id)
{
    Gun *g = w && fleet.world == w ? GunFor(&fleet,id) : NULL;
    return g ? g->def.sound : NULL;
}

unsigned SpVehicleWheels(SpWorld *w, SpId id, SpWheel out[32])
{
    if (!w || fleet.world != w || !FleetFind(&fleet,id)) return 0;
    const char *model = SpRead(w->records+id.slot,"model");
    unsigned n = 0;
    for (unsigned i = 0; model && i < fleet.tagCount && n < 32; ++i) {
        const SpPair *tag = fleet.tags+i;
        if (strcasecmp(tag->key,model) || !strstr(tag->value,"wheel")) continue;
        out[n].name = tag->value;
        memcpy(out[n++].center,fleet.poses[i][3],sizeof(float)*3);
    }
    return n;
}

/* A setter can run after the VM's notification pass. The host freezes
   and drains this tick's public queue, so retain these events privately. */
int DeferVehicleEvents(Fleet *f, unsigned start)
{
    SpHost *h = f->world->host;
    unsigned n = h->pending-start;
    if (f->pending+n > SP_COMMANDS) return 0;
    memcpy(f->deferred+f->pending,h->queue+start,n*sizeof(SpCommand));
    f->pending += n;
    h->pending = start;
    return 1;
}

int VehicleField(SpId id, const char *name, int set)
{
    if (!fleet.world) return 0;
    if (id.slot && !strcmp(name,"useable")) {
        /* Ordinary handoffs use the mission field and ranked use ray.
           A gunner can offer his seat before releasing the mount. */
        SpBody *b = SpBodyFor(fleet.world,id);
        if (!b || (!MannedBy(&fleet,id) && !(b->trigger == SP_USE &&
            !b->brush && fleet.squad && ActorFor(fleet.squad,id)))) return 0;
        if (set) {
            b->trigger = Scr_GetInt(0) ? SP_USE : SP_NONE;
            b->inside = 0;
            b->radius = 96;
            b->height = 72;
        } else Scr_AddInt(b->trigger == SP_USE);
        return 1;
    }
    if (strcmp(name,"health")) {
        Gun *g = GunFor(&fleet,id);
        return g && TurretField(g,name,set);
    }
    Vehicle *v = FleetFind(&fleet,id);
    if (!v) return 0;
    SpBody *b = SpBodyFor(fleet.world,id);
    if (!set) Scr_AddInt(b->health);
    else {
        int value = Scr_GetInt(0);
        if (value <= 0 && !b->dead) {
            unsigned first = fleet.world->host->pending;
            if (!SpHurt(fleet.world,id,b->health) || !DeferVehicleEvents(&fleet,first))
                Failure("vehicle-health",id.slot);
        } else if (!b->dead) {
            /* A script may remove a temporary health buffer after a
               protected hit. Using that old peak to size burn damage
               would destroy a healthy vehicle on the next update. */
            if (value > v->fullHealth || value < b->health) v->fullHealth = value;
            b->health = value;
        }
    }
    return 1;
}

int VehiclePending(void)
{
    if (fleet.pending) return 1;
    for (unsigned i = 0; i < fleet.count; ++i) {
        Vehicle *v = fleet.bySlot[fleet.slots[i]];
        if ((v->running || (v->burning && !v->wreck)) && SpResolve(fleet.world->host,v->id)) return 1;
    }
    for (unsigned i = 0; i < fleet.gunCount; ++i) {
        Gun *g = fleet.guns[fleet.gunSlots[i]];
        if (g->owner.generation || g->requested ||
            ((!g->aligned || g->fireOrder > 0) && (g->aimPoint || SpResolve(fleet.world->host,g->target)))) return 1;
    }
    return 0;
}

void SpVehicleInput(int forward, int right, int attack, int use, float pitch, float yaw)
{
    if (fleet.mission && fleet.mission->inventory.frozen) {
        fleet.input.active = fleet.input.use = 0;
        fleet.input.previous = use;
        return;
    }
    fleet.input.forward = forward;
    fleet.input.right = right;
    fleet.input.attack = attack;
    fleet.input.use = use && !fleet.input.previous;
    fleet.input.previous = use;
    fleet.input.pitch = pitch;
    fleet.input.yaw = yaw;
    fleet.input.active = 1;
}

int VehicleTick(void)
{
    if (fleet.input.use && !TryUse(&fleet)) return 0;
    fleet.input.use = 0;
    SpHost *h = fleet.world->host;
    if (h->pending+fleet.pending > SP_COMMANDS) return 0;
    memmove(h->queue+fleet.pending,h->queue,h->pending*sizeof(SpCommand));
    memcpy(h->queue,fleet.deferred,fleet.pending*sizeof(SpCommand));
    h->pending += fleet.pending;
    fleet.pending = 0;
    for (unsigned i = 0; i < fleet.count; ++i) {
        Vehicle *v = fleet.bySlot[fleet.slots[i]];
        if (!DamageStep(&fleet,v)) return 0;
        SpPose before;
        SpBody *b = SpBodyFor(fleet.world,v->id);
        unsigned hull = pushBody && (v->running || v->owner.generation) && b && b->solid ?
                        SpVehicleHull(fleet.world,v->id,&before) : 0;
        if (!Drive(&fleet,v) || !RouteStep(&fleet,v)) return 0;
        if (hull && !VehicleTouch(&fleet,v,&before,pushBody)) return 0;
    }
    RidersStep(&fleet);
    return GunsStep(&fleet);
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

static void JoltBody(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    SpHost *h = fleet.world->host;
    float point[3], strength = Scr_GetFloat(1);
    Scr_GetVector(0,point);
    if (!isfinite(strength) || !isfinite(point[0]) || !isfinite(point[1]) || !isfinite(point[2]))
        Failure("vehicle-jolt",ref.entnum);
    VehicleJolt(v,&h->entities[v->id.slot].pose,h->state.tick,point,fminf(12,fmaxf(-12,strength)));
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
    const char *kind = SpRead(fleet.world->records+parent.slot,"classname");
    int panel = tag && *tag && fleet.world->bodies[child.slot].brush &&
                kind && !strcmp(kind,"script_model");
    if ((panel || FleetFind(&fleet,parent)) && !Ride(&fleet,child,parent,tag,0,0))
        Failure("vehicle-seat",child.slot);
}

/* A link suppresses Pmove, but the rope script still needs the command
   that would have moved the player. A frozen command is never reused. */
static void NormalizedMovement(scr_entref_t ref)
{
    extern void Scr_AddVector(const float *);
    if (ref.classnum || ref.entnum) Stop("method getnormalizedmovement");
    float move[3] = {0};
    if (fleet.input.active) {
        float scale = fmaxf(127,(float)hypot(fleet.input.forward,fleet.input.right));
        move[0] = fleet.input.forward/scale;
        move[1] = fleet.input.right/scale;
    }
    Scr_AddVector(move);
}

static void PlayerLink(scr_entref_t ref, int absolute)
{
    SpId child = Id(ref), parent = Id(Scr_GetEntityRef(0));
    const char *tag = Scr_GetNumParam() > 1 && Scr_GetType(1) ? Scr_GetString(1) : NULL;
    float turn = absolute ? 1 : 0;
    if (!absolute && Scr_GetNumParam() > 2 && Scr_GetType(2)) {
        turn = Scr_GetFloat(2);
        if (!(turn >= 0 && turn <= 1)) Failure("vehicle-turn-fraction",2);
    }
    if (child.slot || !Ride(&fleet,child,parent,tag,1,absolute))
        Stop("method playerlink-missing-seat");
    fleet.riders[0]->turnFraction = turn;
}

static void Delta(scr_entref_t ref) { PlayerLink(ref,0); }
static void Absolute(scr_entref_t ref) { PlayerLink(ref,1); }
static void Use(scr_entref_t ref)
{
    unsigned first = fleet.world->host->pending;
    SpId id = Id(ref), who = Id(Scr_GetEntityRef(0));
    Gun *g = GunFor(&fleet,id);
    if (g && !FleetFind(&fleet,id)) {
        int ok = g->owner.generation == who.generation ? GunRelease(&fleet,g) : GunUse(&fleet,g,who);
        if (!ok || !DeferVehicleEvents(&fleet,first)) Stop("method turret-seat-unavailable");
    } else if (!VehicleUse(&fleet,Car(ref),who,1) || !DeferVehicleEvents(&fleet,first))
        Stop("method vehicle-seat-unavailable");
}

static void FreeVehicle(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    v->speed = 0;
    v->running = 0;
    v->node = (SpId){0};
    if (SpResolve(fleet.world->host,v->owner)) LeaveRide(&fleet,v->owner,0);
}

static void WheelSurface(scr_entref_t ref)
{
    extern void Scr_AddString(const char *);
    Vehicle *v = Car(ref);
    const char *side = Scr_GetString(0);
    if (strcmp(side,"back_left") && strcmp(side,"back_right") &&
        strcmp(side,"front_left") && strcmp(side,"front_right"))
        Failure("vehicle-wheel",v->id.slot);
    char tag[32];
    snprintf(tag,sizeof(tag),"tag_wheel_%s",side);
    const float *wheel = VehicleTag(&fleet,v->id,tag);
    const SpPose *pose = &fleet.world->host->entities[v->id.slot].pose;
    float at[3];
    LocalPoint(pose,wheel ? wheel : (float[3]){0},at);
    Scr_AddString(surfaceAt ? surfaceAt(fleet.world,at) : "default");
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

static void Unlock(scr_entref_t ref)
{
    /* The mission's makevehicleunusable writes this record flag.
       No flag is the ordinary usable state. */
    SpRecord *r = fleet.world->records+Car(ref)->id.slot;
    for (unsigned i = 0; i < r->count; ++i)
        if (!strcasecmp(r->fields[i].key,"vehicleusable")) {
            r->fields[i].value = "1";
            return;
        }
}

static void StartMotor(scr_entref_t ref) { Car(ref)->silent = 0; }
static void StopMotor(scr_entref_t ref) { Car(ref)->silent = 1; }
static void MarkVehicle(scr_entref_t ref) { Car(ref)->compass = 1; }
static void UnmarkVehicle(scr_entref_t ref) { Car(ref)->compass = 0; }

static void LookAt(scr_entref_t ref)
{
    Vehicle *v = Car(ref);
    VehicleSetLabel(v,Label(0),Label(1));
}

BuiltinMethod VehicleMethod(const char *name)
{
    static const struct { const char *name; void (*fn)(scr_entref_t); } methods[] = {
        {"makevehicleusable",Unlock},
        {"startenginesound",StartMotor}, {"stopenginesound",StopMotor},
        {"addvehicletocompass",MarkVehicle}, {"removevehiclefromcompass",UnmarkVehicle},
        {"getwheelsurface",WheelSurface}, {"joltbody",JoltBody},
        {"freevehicle",FreeVehicle}, {"useby",Use}, {"getvehicleowner",Owner}, {"setvehiclelookattext",LookAt},
        {"getnormalizedmovement",NormalizedMovement},
        {"playerlinktodelta",Delta}, {"playerlinktoabsolute",Absolute},
        {"startpath",Start}, {"setspeed",Speed}, {"resumespeed",Resume},
        {"setswitchnode",Switch}, {"setwaitnode",WaitNode}, {"setwaitspeed",WaitSpeed}, {0}
    };
    for (unsigned i = 0; methods[i].name; ++i)
        if (!strcmp(name,methods[i].name)) return (BuiltinMethod)methods[i].fn;
    return TurretMethod(name);
}
