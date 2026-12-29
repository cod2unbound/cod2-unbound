/* A script tracer is a visual request. Damage and bullet impacts are
   independent script calls. Time and distance use the local client defaults. */
#include "probe.h"
#include "mission.h"

extern void Scr_GetVector(unsigned, float *);
static SpPresentation *ui;
static SpHost *host;

void CallsTracersStart(SpPresentation *data, SpHost *level)
{
    ui = data;
    host = level;
}

void CallsAddTracer(const float *from, const float *to)
{
    SpTracer *t = &ui->tracers[ui->tracerCount++ % SP_TRACERS];
    t->began = host->state.tick;
    memcpy(t->from,from,sizeof(t->from));
    memcpy(t->to,to,sizeof(t->to));
}

void CallsTracer(void)
{
    float from[3], to[3];
    Scr_GetVector(0,from);
    Scr_GetVector(1,to);
    CallsAddTracer(from,to);
}

int SpTracerSegment(const SpTracer *tr, unsigned tick, float *start, float *end)
{
    float length2 = 0, delta[3];
    for (int i = 0; i < 3; ++i) {
        delta[i] = tr->to[i]-tr->from[i];
        length2 += delta[i]*delta[i];
    }
    float length = sqrtf(length2);
    float travel = (tick-tr->began)*(SP_TICK_MS*.001f*4500);
    if (travel >= length || !isfinite(length)) return 0;
    for (int i = 0; i < 3; ++i) {
        start[i] = tr->from[i]+delta[i]*(travel/length);
        end[i] = tr->from[i]+delta[i]*fminf(1,(travel+160)/length);
    }
    return 1;
}
