#ifndef CAMPAIGN_DRIVE_H
#define CAMPAIGN_DRIVE_H

/* Silent test only. Route instructions are optional. A timed instruction
   spends ticks on controls, never on changing simulation time. */
#include "nav.h"
#include "inventory.h"
typedef struct {
    float point[3], radius;
    unsigned ticks, node;
    char keys[12];
    unsigned sight;
    int facing, sustain, face;
    float yaw, pitch;
} SpLeg;
typedef struct {
    unsigned tick;
    float pitch, yaw;
    int warning, plant, use, clip, reserve, reloading, canTopUp, armed;
    int seen, driving, mounted, swap, prone, automatic;
    float armorRange, barrelPitch, barrelYaw;
    float aimPitch, aimYaw;
    char reply;
} SpObservation;
typedef struct {
    float pitch, yaw;
    char keys[17];
} SpControls;
typedef struct {
    unsigned retreat, cover, lastSeen, lastUse, fire, walk, advance;
    unsigned sidestep, attempts, rounds;
    int clip;
    float bearing, elevation;
    float armorYaw, armorRange;
    unsigned armorSince;
    unsigned scan, crouchUntil;
    float scanYaw;
    int used, planted;
} SpTactics;

typedef struct {
    unsigned began, attempts, stalled;
    float heading;
    int turning;
} SpDetour;
typedef struct { float start[3]; unsigned steps; } SpWalkProgress;
int SpDriveLoop(SpWalkProgress *, const float *, int);
int SpDriveTurn(const float *, const float *, const float *);
int SpDriveCoast(const float *, const float *, const float *);
void SpDriveWalk(const SpLeg *, float, int, SpControls *);
void SpDrivePathView(const SpLeg *, unsigned, SpControls *);
void SpDriveFacing(SpObservation *, const float *);
int SpDriveMove(SpLeg *, unsigned, unsigned *, const SpObservation *, SpControls *);
void SpDriveTank(SpDetour *, unsigned, unsigned, float, SpControls *);
int SpDriveAtNode(const Nav *, const float *, const float *, float, const NavLink *);
int SpDriveSwap(const SpInventory *);
int SpDriveScan(const SpObservation *, const SpLeg *);
int SpDriveArmor(const char *);
int SpDriveSurrender(const char *);
int SpDriveScreened(const float *, const float *, const float *);
float SpDriveAngle(float y, float x);
int SpDriveMarker(unsigned markers, unsigned turn);
float SpDriveRange(const float *, float);
int SpDriveSample(const float *, const float *, unsigned, int, unsigned, float *);
int SpInFrame(const float *, const float *, const float *, float, float, float);
int SpReposition(SpTactics *, const SpObservation *);
void SpReact(SpTactics *, const SpObservation *, SpControls *);
#ifdef CAMPAIGN_WINDOW
#include "live.h"
#include "player.h"
int SpDriveStart(Nav *);
void SpDriveCamera(const refdef_t *);
void SpDriveInput(SpMission *, const SpPlayer *, char *, size_t);
#endif
#endif
