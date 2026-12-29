/* The local camera uses the stronger channel of each active feedback
   curve. Curves come from the installed rumble definitions. */
#include "probe.h"
#include "mission.h"
#include <strings.h>

extern const char *Scr_GetString(unsigned);
extern void Scr_GetVector(unsigned, float *);
typedef struct { unsigned n; float t[64], y[64]; } Curve;
typedef struct { char name[64]; float ms, range; int local; Curve channels[2]; } Definition;
static Definition defs[128];
static unsigned count;
static SpHost *host;
static SpPresentation *ui;

void CallsRumbleStart(SpPresentation *data, SpHost *level)
{
    host = level;
    ui = data;
}

int CallsRumbleData(const char *line)
{
    if (strncmp(line,"rumble ",7)) return 0;
    if (count == 128) Failure("rumble-count",count);
    Definition *d = defs+count++;
    if (sscanf(line+7,"%63[a-z0-9_] %f %f %d",d->name,&d->ms,&d->range,&d->local) != 4 ||
        !(d->ms > 0 && d->ms <= 3600000 && d->range >= 0 && isfinite(d->range)) ||
        (!d->local && !d->range)) Failure("rumble-definition",count);
    for (int k = 0; k < 2; ++k) {
        char row[128];
        Curve *c = d->channels+k;
        if (!fgets(row,sizeof(row),stdin) || sscanf(row,"%u",&c->n) != 1 || c->n < 2 || c->n > 64)
            Failure("rumble-channel",k);
        for (unsigned i = 0; i < c->n; ++i) {
            if (!fgets(row,sizeof(row),stdin) || sscanf(row,"%f %f",c->t+i,c->y+i) != 2 ||
                !(c->t[i] >= 0 && c->t[i] <= 1 && c->y[i] >= 0 && c->y[i] <= 1) ||
                (i && c->t[i] < c->t[i-1])) Failure("rumble-point",i);
        }
    }
    return 1;
}

static float Sample(const Curve *c, float t)
{
    if (t <= c->t[0]) return c->y[0];
    for (unsigned i = 1; i < c->n; ++i) {
        if (t > c->t[i]) continue;
        float f = (t-c->t[i-1])/(c->t[i]-c->t[i-1]);
        return c->y[i-1]+f*(c->y[i]-c->y[i-1]);
    }
    return c->y[c->n-1];
}

static int Active(const SpRumble *r, unsigned tick)
{
    return r->def && (!r->source.generation || SpResolve(host,r->source)) &&
        (r->loop || (tick-r->tick)*(double)SP_TICK_MS < defs[r->def-1].ms);
}

float CallsRumbleLevel(const SpPresentation *frame, unsigned tick, const float *eye)
{
    float result = 0;
    for (int i = 0; i < SP_RUMBLES; ++i) {
        const SpRumble *r = frame->rumbles+i;
        if (!Active(r,tick)) continue;
        const Definition *d = defs+r->def-1;
        float f = fmod((tick-r->tick)*(double)SP_TICK_MS,d->ms)/d->ms;
        float amount = fmaxf(Sample(d->channels,f),Sample(d->channels+1,f));
        if (!d->local) {
            const float *point = r->source.generation ? SpResolve(host,r->source)->pose.origin : r->origin;
            float d2 = 0;
            for (int k = 0; k < 3; ++k) {
                float dx = eye[k]-point[k];
                d2 += dx*dx;
            }
            amount *= 1-sqrtf(d2)/d->range;
        }
        result = fmaxf(result,amount);
    }
    return result;
}

static void Play(const scr_entref_t *ref, int loop, int stop)
{
    const char *name = Scr_GetString(0);
    SpRumble request = {.loop=loop,.tick=host->state.tick};
    if (ref) {
        if (ref->classnum || ref->entnum >= host->count) Failure("rumble-source",ref->entnum);
        request.source = host->entities[ref->entnum].pose.id;
    } else Scr_GetVector(1,request.origin);
    for (unsigned i = 0; i < count; ++i)
        if (!strcasecmp(name,defs[i].name)) request.def = i+1;
    if (!request.def) Stop("method unknown-rumble");
    SpRumble *freeSlot = NULL;
    for (int i = 0; i < SP_RUMBLES; ++i) {
        SpRumble *r = ui->rumbles+i;
        if (ref && r->def == request.def && r->source.slot == request.source.slot &&
            r->source.generation == request.source.generation) {
            *r = stop ? (SpRumble){0} : request;
            return;
        }
        if (!freeSlot && !Active(r,request.tick)) freeSlot = r;
    }
    if (stop) return;
    if (!freeSlot) Failure("rumble-limit",request.tick);
    *freeSlot = request;
}

void CallsRumbleAt(void) { Play(NULL,0,0); }
void CallsRumble(scr_entref_t ref) { Play(&ref,0,0); }
void CallsLoopRumble(scr_entref_t ref) { Play(&ref,1,0); }
void CallsStopRumble(scr_entref_t ref) { Play(&ref,0,1); }
