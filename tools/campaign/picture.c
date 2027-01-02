#include "picture.h"
#include <math.h>
#include <string.h>

int SpPictureInit(SpPictures *p, SpHost *host)
{
    size_t bytes = sizeof(SpFrame)+host->capacity*sizeof(SpPose);
    host->pictureCuts = SpAlloc(host,host->capacity*sizeof(unsigned));
    *p = (SpPictures){.previous=SpAlloc(host,bytes),.current=SpAlloc(host,bytes),
                      .sample=SpAlloc(host,bytes),.cuts=host->pictureCuts};
    return p->previous && p->current && p->sample && p->cuts;
}

void SpPictureTake(SpPictures *p, const SpFrame *frame, int cut)
{
    SpFrame *old = p->previous;
    p->previous = p->current;
    p->current = old;
    memcpy(old,frame,sizeof(*frame)+frame->count*sizeof(SpPose));
    p->continuous = p->ready && !cut && frame->state.tick == p->previous->state.tick+1;
    p->ready = 1;
}

float SpAngleBetween(float from, float to, float fraction)
{
    return fraction >= 1 ? to : from+fraction*remainderf(to-from,360);
}

static int Nearby(const float *a, const float *b)
{
    /* A relocation can arrive without a script cut, e.g. a seat change.
       Leave room for travelling vehicles over the 50 ms interval. */
    float x = b[0]-a[0], y = b[1]-a[1], z = b[2]-a[2];
    return x*x+y*y+z*z < 128*128;
}

static void Blend(float *out, const float *a, const float *b, float f)
{
    for (int j = 0; j < 3; ++j) out[j] = a[j]+f*(b[j]-a[j]);
}

SpFrame *SpPictureAt(SpPictures *p, float fraction)
{
    const SpFrame *a = p->previous, *b = p->current;
    SpFrame *out = p->sample;
    out->state = b->state;
    out->commands = 0;
    out->count = b->count;
    memcpy(out->poses,b->poses,b->count*sizeof(SpPose));
    if (!p->continuous || fraction >= 1) return out;
    if (p->cuts[0] != b->state.tick && Nearby(a->state.eye,b->state.eye)) {
        Blend(out->state.eye,a->state.eye,b->state.eye,fraction);
        Blend(out->state.player.feet,a->state.player.feet,b->state.player.feet,fraction);
        for (int j = 0; j < 3; ++j)
            out->state.viewAngles[j] = SpAngleBetween(a->state.viewAngles[j],b->state.viewAngles[j],fraction);
    }
    /* SpFreeze emits visible slots in order. Never pair two objects by
       array position alone, even if the visible count hasn't changed. */
    unsigned old = 0;
    for (unsigned i = 0; i < b->count; ++i) {
        SpPose *pose = out->poses+i;
        unsigned slot = pose->id.slot;
        while (old < a->count && a->poses[old].id.slot < slot) ++old;
        if (old == a->count) break;
        const SpPose *from = a->poses+old;
        if (from->id.slot != slot || from->id.generation != pose->id.generation ||
            from->model != pose->model || p->cuts[slot] == b->state.tick ||
            !Nearby(from->origin,pose->origin)) continue;
        Blend(pose->origin,from->origin,pose->origin,fraction);
        for (int j = 0; j < 3; ++j)
            pose->angles[j] = SpAngleBetween(from->angles[j],pose->angles[j],fraction);
    }
    return out;
}
