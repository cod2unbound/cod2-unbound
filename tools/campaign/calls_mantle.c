/* Headless Pmove only. The client already supplies XAnim services. */
#include "probe.h"

extern const char *s_mantleAnimNames[];
typedef struct {
    unsigned frames, rate;
    vec3_t point[257];
} Climb;
static Climb tracks[11];

int CallsLoadMantles(void)
{
    char line[128], name[64];
    for (unsigned i = 1; i <= 10; ++i) {
        Climb *c = tracks+i;
        if (!fgets(line,sizeof(line),stdin) ||
            sscanf(line,"climb %63s %u %u",name,&c->frames,&c->rate) != 3 ||
            strcmp(name,s_mantleAnimNames[i]) || !c->frames || c->frames > 256 ||
            !c->rate || c->rate > 1000) return 0;
        for (unsigned j = 0; j <= c->frames; ++j) {
            float *p = c->point[j];
            if (!fgets(line,sizeof(line),stdin) || sscanf(line,"%f %f %f",p,p+1,p+2) != 3 ||
                !isfinite(p[0]+p[1]+p[2])) return 0;
        }
    }
    return 1;
}

static const Climb *ClimbTrack(unsigned i)
{
    if (!i || i > 10 || !tracks[i].rate) {
        fprintf(stderr,"Mantle requires animation data\n");
        exit(3);
    }
    return tracks+i;
}

int XAnimGetLengthMsec(const XAnim *a, unsigned i)
{
    const Climb *c = ClimbTrack(i);
    return (int)((float)c->frames/c->rate*1000);
}

void XAnimGetAbsDelta(const XAnim *a, unsigned i, float *r, float *d, float t)
{
    const Climb *c = ClimbTrack(i);
    float phase = fmaxf(0,fminf(1,t))*c->frames;
    unsigned lo = (unsigned)phase, hi = lo < c->frames ? lo+1 : lo;
    /* The ten mantle clips translate without rotating the root. */
    r[0] = 0;
    r[1] = 1;
    for (int j = 0; j < 3; ++j)
        d[j] = c->point[lo][j]+(phase-lo)*(c->point[hi][j]-c->point[lo][j]);
}
