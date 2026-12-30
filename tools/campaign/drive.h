#ifndef CAMPAIGN_DRIVE_H
#define CAMPAIGN_DRIVE_H

/* Silent test only. Route instructions are optional. A timed instruction
   spends ticks on controls, never on changing simulation time. */
#include "nav.h"
typedef struct {
    float point[3], radius;
    unsigned ticks;
    char keys[12];
} SpLeg;
typedef struct {
    unsigned tick;
    float pitch, yaw;
    int warning, plant, use, clip, reserve, reloading, armed;
    int seen;
    float aimPitch, aimYaw;
    char reply;
} SpObservation;
typedef struct {
    float pitch, yaw;
    char keys[17];
} SpControls;
typedef struct {
    unsigned retreat, cover, lastSeen, lastUse, fire, walk, advance;
    unsigned scan, crouchUntil;
    float scanYaw;
    int used, planted;
} SpTactics;

float SpDriveAngle(float y, float x);
float SpDriveRange(const float *, float);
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
