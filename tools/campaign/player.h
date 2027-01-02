#ifndef CAMPAIGN_PLAYER_H
#define CAMPAIGN_PLAYER_H
#include "world.h"
typedef struct {
    int forward, right, buttons, use, weapon, offhand;
    float pitch, yaw;
} SpInput;
typedef struct SpPlayer {
    playerState_t ps;
    usercmd_t previous;
    SpInput input;
    SpWorld *scene;
    SpId support;
    float supportOrigin[3];
} SpPlayer;
extern const SpField spPlayerFields[];
void SpPlayerInit(SpPlayer *, SpWorld *);
void SpPlayerFreeze(SpPlayer *);
int SpPlayerStep(SpPlayer *);
int SpPlayerCommand(SpPlayer *, int passenger);
int SpPlayerProne(const SpPlayer *);
void SpPlayerEye(const SpPlayer *, float *);
#endif
