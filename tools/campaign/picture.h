#ifndef CAMPAIGN_PICTURE_H
#define CAMPAIGN_PICTURE_H
#include "host.h"

/* Owned by the scene. The VM only publishes complete, sorted pose lists.
   Sampling must not consume input, allocate entities or repeat events. */
typedef struct {
    SpFrame *previous, *current, *sample;
    const unsigned *cuts;
    int ready, continuous;
} SpPictures;

int SpPictureInit(SpPictures *, SpHost *);
void SpPictureTake(SpPictures *, const SpFrame *, int cut);
SpFrame *SpPictureAt(SpPictures *, float fraction);
float SpAngleBetween(float from, float to, float fraction);
#endif
