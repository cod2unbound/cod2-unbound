#include "picture.h"
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void Publish(SpHost *host, SpPictures *p, int cut)
{
    SpFrame *f = SpFreeze(host);
    assert(f);
    SpPictureTake(p,f,cut);
    free(f);
}

static int Move(SpHost *h)
{
    h->state.eye[0] += 3;
    h->entities[0].pose.origin[0] += 6;
    return SpEmit(h,h->entities[0].pose.id,"step");
}

static void ThreePictures(const SpFrame *f, void *ctx)
{
    SpPictures *p = ctx;
    SpPictureTake(p,f,0);
    assert(f->commands == 1 && f->events[0].sequence == f->state.sequence);
    for (int i = 1; i <= 3; ++i) {
        const SpFrame *sample = SpPictureAt(p,i/3.f);
        float x = f->state.eye[0]-(f->state.tick > 1 ? 3-i : 0);
        assert(sample->state.eye[0] == x && sample->poses[0].origin[0] == 2*x);
        assert(!sample->commands);
    }
}

static void CompareSteps(void)
{
    SpHost plain = {0}, drawn = {0};
    SpPictures p = {0};
    assert(SpBegin(&plain,8,7) && SpBegin(&drawn,8,7) && SpPictureInit(&p,&drawn));
    SpSpawn(&plain)->visible = SpSpawn(&drawn)->visible = 1;
    for (int i = 0; i < 600; ++i) {
        assert(SpAdvance(&plain,SP_TICK_MS,Move,NULL,NULL));
        assert(SpAdvance(&drawn,SP_TICK_MS,Move,ThreePictures,&p));
        assert(!memcmp(&plain.state,&drawn.state,sizeof(plain.state)));
        assert(!memcmp(plain.entities,drawn.entities,sizeof(SpEntity)));
    }
    SpEnd(&plain);
    SpEnd(&drawn);
}

int main(void)
{
    CompareSteps();
    SpHost h = {0};
    SpPictures p = {0};
    assert(SpBegin(&h,8,7) && SpPictureInit(&p,&h));
    SpEntity *a = SpSpawn(&h), *b = SpSpawn(&h), *c = SpSpawn(&h);
    a->visible = b->visible = c->visible = 1;
    h.state.tick = 1;
    h.state.eye[0] = 4;
    a->pose.angles[1] = 359;
    Publish(&h,&p,0);
    assert(SpPictureAt(&p,0)->state.eye[0] == 4);
    h.state.tick++;
    h.state.eye[0] = 16;
    a->pose.origin[0] = 12;
    a->pose.angles[1] = 1;
    b->visible = 0;
    c->pose.origin[1] = -24;
    assert(SpEmit(&h,c->pose.id,"sound"));
    Publish(&h,&p,0);
    SpClock before = h.state;
    for (int i = 1; i <= 3; ++i) {
        const SpFrame *v = SpPictureAt(&p,i/3.f);
        assert(v->count == 2 && v->state.eye[0] == 4+4*i);
        assert(v->poses[0].origin[0] == 4*i && v->poses[1].origin[1] == -8*i);
        assert(fabsf(remainderf(v->poses[0].angles[1],360)) <= 1);
        assert(!v->commands && !memcmp(&before,&h.state,sizeof(before)));
    }
    assert(p.current->commands == 1 && p.current->poses[0].angles[1] == 1);
    /* Returning visibility, new generation, script placement and a fast
       relocation must not sweep a model across the intervening space. */
    h.state.tick++;
    b->visible = 1;
    b->pose.origin[0] = 20;
    assert(SpRemove(&h,c->pose.id));
    c = SpSpawn(&h);
    c->visible = 1;
    c->pose.origin[1] = 7;
    h.pictureCuts[a->pose.id.slot] = h.state.tick;
    a->pose.origin[0] = 14;
    Publish(&h,&p,0);
    const SpFrame *f = SpPictureAt(&p,.5f);
    assert(f->poses[0].origin[0] == 14 && f->poses[1].origin[0] == 20 && f->poses[2].origin[1] == 7);
    assert(SpLink(&h,b->pose.id,a->pose.id));
    h.state.tick++;
    a->pose.origin[0] += 16;
    h.pictureCuts[a->pose.id.slot] = h.state.tick;
    SpSyncLinks(&h);
    Publish(&h,&p,0);
    assert(SpPictureAt(&p,.25f)->poses[1].origin[0] == 36);
    h.state.tick++;
    h.state.eye[0] += 500;
    b->pose.origin[0] += 512;
    Publish(&h,&p,0);
    f = SpPictureAt(&p,.25f);
    assert(f->state.eye[0] == 516 && f->poses[1].origin[0] == 548);
    h.state.tick++;
    h.state.eye[0] += 1;
    Publish(&h,&p,1);
    assert(SpPictureAt(&p,0)->state.eye[0] == 517);
    h.state.tick += 10;
    h.state.eye[0] += 1;
    Publish(&h,&p,0);
    assert(SpPictureAt(&p,0)->state.eye[0] == 518);
    SpEnd(&h);
    return 0;
}
