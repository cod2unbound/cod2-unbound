#include "actor_vm.h"

static int Empty(void *ctx, const float *from, const float *to, int stance)
{
    return 0;
}
static int Setup(Nav *g)
{
    g->trace = Empty;
    return 1;
}

static SpRayHit Line(SpWorld *w, const float *from, const float *to, SpId ignore)
{
    return (SpRayHit){.fraction=1};
}
int main(void)
{
    static const unsigned char paths[] = {8,0,0,0,2,0, 1,0,1,0,0,0,112,66, 0,0,254,3};
    SpSetLineTrace(Line);
    return SpActorSweep("maps/demo", paths, sizeof(paths), Setup);
}
