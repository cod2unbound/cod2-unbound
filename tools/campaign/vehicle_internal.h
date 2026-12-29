#ifndef CAMPAIGN_VEHICLE_INTERNAL_H
#define CAMPAIGN_VEHICLE_INTERNAL_H
#include "live.h"

#define INCHES_PER_MPH 17.6f
#define STEP_SECONDS (SP_TICK_MS / 1000.f)

typedef struct {
    char name[64], kind[32];
    float maximum, acceleration, turn;
} VehicleDef;

typedef struct {
    SpId id, next;
    float speed, look;
    int rotate;
} Waypoint;

typedef struct {
    SpId id, node, waitNode, junction, detour;
    float speed, cruise, override, rate, waitSpeed, look, distance;
    int running, blocked;
    const VehicleDef *def;
} Vehicle;

typedef struct {
    SpWorld *world;
    SpLineTrace line;
    Waypoint **points;
    Vehicle **bySlot;
    unsigned *slots;
    unsigned count, nodes, unresolved;
    const VehicleDef *defs;
    unsigned numDefs;
} Fleet;

extern const SpField vehicleFields[];
int FleetInit(Fleet *, SpWorld *, SpLineTrace, const VehicleDef *, unsigned);
Vehicle *FleetAdd(Fleet *, SpId);
Waypoint *FleetPoint(Fleet *, SpId);
Vehicle *FleetFind(Fleet *, SpId);
int RouteAttach(Fleet *, Vehicle *, SpId);
int RouteStep(Fleet *, Vehicle *);
float Approach(float, float, float);
float TurnToward(float, float, float);
#endif
