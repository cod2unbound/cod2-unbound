#ifndef CAMPAIGN_RIG_H
#define CAMPAIGN_RIG_H
#include "live.h"
const char *SpAnimationNote(const char *, unsigned, float *);
void SpRigCollision(SpMission *);
int SpSceneModel(SpMission *, const SpPose *, const refdef_t *);
/* Models and animation data are rebuilt from names at load time. */
typedef struct {
    DObj *object;
    XAnim *anims;
    XAnimTree *tree;
} SpRig;

int SpRigCreate(SpRig *, int, const char **, const char **, int, const char **, int);
int SpRigDraw(SpRig *, const float *, const float *, int, int);
void SpRigPlay(SpRig *, int, float, float);
#endif
