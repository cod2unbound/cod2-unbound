#include "actor_vm.h"
#include <stdio.h>
#include <string.h>

static int labels;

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
    /* Let a fixture nominate the actor to inspect with its trace. */
    if (labels && ignore.generation) {
        const char *role = NULL;
        const char *name = SpSoldierIdentity(ignore,&role);
        fprintf(stderr,"Identity [%s] [%s]\n",name ? name : "",role ? role : "");
    }
    return (SpRayHit){.fraction=1};
}
int main(int argc, char **argv)
{
    static const unsigned char paths[] = {8,0,0,0,2,0, 1,0,1,0,0,0,112,66, 0,0,254,3};
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i],"--play-errors")) SpUsePlayErrors();
        else if (!strcmp(argv[i],"--protect-squad")) SpProtectTestSquad();
        else if (!strcmp(argv[i],"--labels")) labels = 1;
        else return 2;
    }
    SpSetLineTrace(Line);
    return SpActorSweep("maps/demo", paths, sizeof(paths), Setup);
}
