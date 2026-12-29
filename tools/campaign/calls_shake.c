/* Use the local client's four-source shake, falloff and angular periods
   (cg_draw_mp.c). Keep the phase deterministic across checkpoint replay
   and never perturb the aim sent to Pmove. */
#include "probe.h"
#include "mission.h"

extern float Scr_GetFloat(unsigned);
extern void Scr_GetVector(unsigned, float *);
static SpPresentation *display;
static SpHost *host;

void CallsShakeStart(SpPresentation *data, SpHost *level)
{
    display = data;
    host = level;
}

static float Strength(const SpQuake *q, unsigned now, const float *eye, float *rumble)
{
    float age = (float)(now-q->tick)*SP_TICK_MS;
    if (age >= q->ms || !q->radius) return 0;
    float d2 = 0;
    for (int i = 0; i < 3; ++i) {
        float d = q->origin[i]-eye[i];
        d2 += d*d;
    }
    *rumble = (1-age/q->ms)*q->scale;
    return (1-sqrtf(d2)/q->radius)* *rumble;
}

void CallsEarthquake(void)
{
    SpQuake q = {.tick=host->state.tick, .scale=Scr_GetFloat(0),
                 .ms=Scr_GetFloat(1)*1000, .radius=Scr_GetFloat(3)};
    Scr_GetVector(2,q.origin);
    if (!(q.scale >= 0 && q.scale <= 64 && q.ms > 0 && q.ms <= 3600000 &&
          q.radius > 0 && isfinite(q.radius))) Failure("earthquake",q.tick);
    float rumble, weakest = Strength(&q,q.tick,host->state.eye,&rumble);
    SpQuake *slot = NULL;
    for (int i = 0; i < 4; ++i) {
        SpQuake *old = display->quakes+i;
        if ((q.tick-old->tick)* (double)SP_TICK_MS >= old->ms) {
            slot = old;
            break;
        }
        float size = Strength(old,q.tick,host->state.eye,&rumble);
        if (size < weakest) {
            weakest = size;
            slot = old;
        }
    }
    if (slot) *slot = q;
}

void SpShake(const SpPresentation *ui, unsigned tick, const float *eye, float *angles)
{
    float size = 0, rumble = 0;
    for (int i = 0; i < 4; ++i) {
        float r = 0, s = Strength(ui->quakes+i,tick,eye,&r);
        if (s > size) {
            size = s;
            rumble = r;
        }
    }
    float feedback = CallsRumbleLevel(ui,tick,eye);
    if (feedback > size) size = rumble = feedback;
    if (!size) return;
    double phase = tick*(double)SP_TICK_MS*M_PI/600;
    float amount = fminf(1,size)*rumble;
    angles[0] += sin(phase*8)*18*amount;
    angles[1] += sin(phase*15)*16*amount;
    angles[2] += sin(phase*12)*10*amount;
}
