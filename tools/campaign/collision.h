#ifndef CAMPAIGN_COLLISION_H
#define CAMPAIGN_COLLISION_H
#include "world.h"
int SpContactProjectile(const SpBody *, const SpPose *, const float *);
int SpContactBrush(const SpBody *, const SpPose *, const float *);
SpId SpTrace(SpWorld *, trace_t *, const float *, const float *, const float *, const float *, int);
#endif
