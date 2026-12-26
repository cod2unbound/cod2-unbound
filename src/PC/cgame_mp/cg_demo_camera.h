#ifndef CG_DEMO_CAMERA_H
#define CG_DEMO_CAMERA_H

#include "PC/client_mp/cl_demo_control.h"

/* What the camera did by itself, and why. */
typedef enum {
    DEMO_CAMERA_LINE_NONE,
    DEMO_CAMERA_LINE_AWAY,      /* the followed player is not on the new map */
    DEMO_CAMERA_LINE_OUTSIDE    /* the free camera's place is outside the new map */
} demoCameraLine_t;

void CL_DemoCameraRegisterCommands(void);
void CL_DemoCameraRemoveCommands(void);
demoCameraMode_t CL_DemoCameraMode(void);
int CL_DemoCameraKey(int key, int down, const char *binding);
int CL_DemoCameraMouse(int dx, int dy);
void CG_DemoCameraKeys(int *up, int *down, int *fast);

/* The recording bar owns this while it is showing the pointer. */
void CL_DemoCameraSetPointer(int visible);
int CG_DemoCameraFollowMissing(void);
const char *CG_DemoCameraFollowName(void);
/* 1: the picture is the recording player's until the followed player is on this map. */
int CG_DemoCameraAway(void);
demoCameraLine_t CG_DemoCameraLine(void);

int CG_DemoCameraDetached(void);
/* 1: the camera is in this player's head, so the player is not drawn. */
int CG_DemoCameraInside(const float origin[3], int eFlags);
/* 1: the camera is right at this icon over a player, so the icon is not drawn. */
int CG_DemoCameraAtIcon(const float origin[3]);
void CG_DemoCameraUpdate(void);
void CG_DemoCameraApply(void);
void CG_DemoCameraDrawPlayer(void);
void CG_OffsetThirdPersonView(float height, int clientNum, int chase);

#endif
