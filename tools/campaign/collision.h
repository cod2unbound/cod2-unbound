#ifndef CAMPAIGN_COLLISION_H
#define CAMPAIGN_COLLISION_H
#include "live.h"
SpRayHit SpLineMask(SpWorld *,const float *,const float *,SpId,int);
SpRayHit SpLine(SpWorld *,const float *,const float *,SpId);
#ifdef CAMPAIGN_WINDOW
int SpDriveSight(SpWorld *, const float *, const float *, SpId);
#endif
int SpLookAtBrush(const SpBody *,const SpPose *,const SpClock *);
float SpUseScore(SpWorld *,const SpBody *,const SpPose *);
int SpContactProjectile(const SpBody *, const SpPose *, const float *);
int SpGrenadeSweep(const SpBody *, const SpPose *, const float *, const float *);
int SpContactBrush(const SpBody *, const SpPose *, const float *);
SpId SpTrace(SpWorld *, trace_t *, const float *, const float *, const float *, const float *, int);
#endif
