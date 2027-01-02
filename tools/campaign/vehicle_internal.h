#ifndef CAMPAIGN_VEHICLE_INTERNAL_H
#define CAMPAIGN_VEHICLE_INTERNAL_H
#include "live.h"
#include "actor.h"

#define INCHES_PER_MPH 17.6f
#define STEP_SECONDS (SP_TICK_MS / 1000.f)

typedef struct {
    char name[64], kind[32], weapon[64];
    float left, right, up, down, traverse;
    float maximum, acceleration, turn, scroll, shift;
    float collisionDamage, collisionSpeed;
    char sound[6][64];
    unsigned protection;
    float suspensionTravel;
} VehicleDef;

typedef struct {
    SpId id, next, previous;
    unsigned incoming;
    float speed, look;
    int rotate;
} Waypoint;

typedef struct {
    SpId id, node, waitNode, junction, detour;
    float speed, cruise, override, rate, waitSpeed, look, distance;
    int running, blocked, grounded, parkedBelowNode;
    unsigned hull, wheels, burnTick, joltTick;
    float impulse[3];
    int wreck, tracked, burning, fullHealth, compass, silent;
    SpId owner;
    float routeHeight; /* Authored path height above the physical hull. */
    float wakeHeight; /* Derived from the model at spawn, not journal state. */
    char label[160];
    unsigned nameLength; /* Rebuilt by setvehiclelookattext on replay. */
    const VehicleDef *def;
} Vehicle;

typedef struct {
    SpId id, parent;
    float local[3], angle[3], yaw, turnFraction;
    int absolute;
    char tag[128];
} Rider;

typedef struct {
    unsigned pending;
    SpCommand deferred[SP_COMMANDS];
    struct { int forward, right, attack, use, previous, active; float pitch, yaw; } input;
    SpMission *mission;
    SpSquad *squad;
    struct Gun **guns;
    float (*scriptSpread)(SpId, const char *);
    const struct GunDef *weapons;
    unsigned *gunSlots, gunCount, gunDefs;
    const SpPair *tags;
    const float (*poses)[4][3];
    unsigned tagCount, riderCount, *riderSlots;
    Rider **riders;
    SpWorld *world;
    int (*contacts)(SpWorld *, SpId, unsigned, const float *, const float *);
    SpLineTrace line;
    SpMaskedLine masked;
    Waypoint **points;
    Vehicle **bySlot;
    unsigned *slots;
    unsigned count, nodes, unresolved;
    const VehicleDef *defs;
    unsigned numDefs;
} Fleet;

int DeferVehicleEvents(Fleet *, unsigned);
float VehicleScriptSpeed(const Vehicle *);
int Drive(Fleet *, Vehicle *);
SpRayHit VehicleGroundTrace(Fleet *,const Vehicle *,const float *,const float *);
void VehicleRouteSlope(Fleet *, Vehicle *, SpPose *);
int DamageStep(Fleet *, Vehicle *);
int VehicleTouch(Fleet *, Vehicle *, const SpPose *, SpVehiclePush);
int VehicleHealth(Fleet *, Vehicle *);
const float *VehicleTag(Fleet *, SpId, const char *);
void LocalPoint(const SpPose *, const float *, float *);
void VehicleJolt(Vehicle *, const SpPose *, unsigned, const float *, float);
void VehicleSetLabel(Vehicle *, const char *, const char *);
const char *VehicleRole(const Vehicle *);
void VehicleSuspension(Fleet *, const Vehicle *, float *);
float VehicleRoadAt(Fleet *, const Vehicle *, const float *);
float VehicleRoadOffset(Fleet *, const Vehicle *);
SpPose VehicleBody(Fleet *, SpId);
int PassengerSeat(Fleet *);
int RideInit(Fleet *);
int Ride(Fleet *, SpId, SpId, const char *, int, int);
int LeaveRide(Fleet *, SpId, int);
void RidersStep(Fleet *);
int VehicleUse(Fleet *, Vehicle *, SpId, int);
extern const SpField vehicleFields[], riderFields[];
int FleetInit(Fleet *, SpWorld *, SpLineTrace, const VehicleDef *, unsigned);
Vehicle *FleetAdd(Fleet *, SpId);
Waypoint *FleetPoint(Fleet *, SpId);
Vehicle *FleetFind(Fleet *, SpId);
int RouteAttach(Fleet *, Vehicle *, SpId);
void VehiclePlace(Fleet *, Vehicle *);
int RouteStep(Fleet *, Vehicle *);
float Approach(float, float, float);
float TurnToward(float, float, float);
#endif
