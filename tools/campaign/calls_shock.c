#include "probe.h"
#include "mission.h"
#include <strings.h>

extern const char *Scr_GetString(unsigned);
extern float Scr_GetFloat(unsigned);

typedef struct {
    char name[64], room[64];
    float blend, fade, period, kick, decay, sound, enter, leave, dry, wet, mouse, scale, mouseFade;
} ShockProfile;
static ShockProfile profiles[32];
static unsigned count;
static SpPresentation *ui;
static SpHost *host;

int CallsShockData(const char *line)
{
    if (strncmp(line,"shock ",6)) return 0;
    if (count == 32) Failure("shock-limit",count);
    ShockProfile *p = profiles+count++;
    if (sscanf(line+6,"%63[a-z0-9_] %63[a-zA-Z0-9_] %f %f %f %f %f %f %f %f %f %f %f %f %f",
               p->name,p->room,&p->blend,&p->fade,&p->period,&p->kick,&p->decay,&p->sound,
               &p->enter,&p->leave,&p->dry,&p->wet,&p->mouse,&p->scale,&p->mouseFade) != 15 ||
        !isfinite(p->blend+p->fade+p->period+p->kick+p->decay+p->sound+p->enter+p->leave+
                  p->dry+p->wet+p->mouse+p->scale+p->mouseFade) ||
        p->enter < 0 || p->leave < 0 || p->enter > 3600 || p->leave > 3600)
        Failure("shock-profile",count);
    return 1;
}

void CallsShockStart(SpPresentation *data, SpHost *level)
{
    ui = data;
    host = level;
}

static void CallsShockEnd(void)
{
    if (!ui->shock) return;
    SpReverb *r = ui->reverb+1;
    const ShockProfile *p = profiles+ui->shock-1;
    if (p->sound && ui->shockSerial == r->serial) {
        r->room[0] = 0;
        r->fadeMs = (unsigned)roundf(p->leave*1000);
        ++r->serial;
    }
    ui->shock = 0;
}

void CallsShock(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum) Stop("method shellshock-player");
    const char *name = Scr_GetString(0);
    float duration = Scr_GetFloat(1);
    if (!(duration >= 0 && duration <= 3600)) Failure("shock-time",0);
    unsigned i = 0;
    while (i < count && strcasecmp(name,profiles[i].name)) ++i;
    if (i == count) Stop("method shellshock-profile");
    CallsShockEnd();
    if (!duration) return;
    ui->shock = i+1;
    ui->shockStart = host->state.tick;
    ui->shockTicks = (unsigned)ceilf(duration*(1000/SP_TICK_MS));
    const ShockProfile *p = profiles+i;
    if (p->sound) {
        SpReverb *r = ui->reverb+1;
        strcpy(r->room,p->room);
        r->dry = p->dry;
        r->wet = p->wet;
        r->fadeMs = (unsigned)roundf(p->enter*1000);
        ui->shockSerial = ++r->serial;
    }
}

void CallsShockTick(void)
{
    if (ui->shock && host->state.tick-ui->shockStart >= ui->shockTicks) CallsShockEnd();
}

static float Weight(float left, float fade)
{
    return fade > 0 ? fminf(1,fmaxf(0,left/fade)) : 1;
}

extern void Scr_GetVector(unsigned, float *), AnglesToAxis(const float *,vec3_t *);

/* Project the impulse into the view axes as in g_active_mp. A source
   at the player produces the straight world kick. No damage event. */
void CallsKick(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum) Stop("method viewkick-player");
    float amount = Scr_GetFloat(0), from[3], axis[3][3], d2 = 0;
    if (!(amount >= 0 && amount <= 127)) Failure("viewkick",0);
    Scr_GetVector(1,from);
    float kick = amount ? fmaxf(5,amount*.2f) : 0;
    ui->kickStart = host->state.tick;
    ui->kickPitch = ui->kickRoll = 0;
    for (int i = 0; i < 3; ++i) {
        from[i] = host->entities[0].pose.origin[i]-from[i];
        d2 += from[i]*from[i];
    }
    if (!d2) { ui->kickPitch = -kick; return; }
    AnglesToAxis(host->state.viewAngles,axis);
    kick /= sqrtf(d2);
    for (int i = 0; i < 3; ++i) {
        ui->kickPitch += kick*from[i]*axis[0][i];
        ui->kickRoll -= kick*from[i]*axis[1][i];
    }
}

float SpShockView(const SpPresentation *data, unsigned tick, float *angles)
{
    float ms = (tick-data->kickStart)*(float)SP_TICK_MS;
    if (ms < 500) {
        /* BG_AddViewDamageKick uses the quadratic lean curve on both sides. */
        float f = ms < 100 ? 1-ms/100 : (500-ms)/400;
        float t = ms < 100 ? 1-f*f : f*f;
        angles[0] += t*data->kickPitch;
        angles[2] += t*data->kickRoll;
    }
    if (!data->shock || tick-data->shockStart >= data->shockTicks) return 0;
    const ShockProfile *p = profiles+data->shock-1;
    float elapsed = (tick-data->shockStart)*(SP_TICK_MS*.001f);
    float left = data->shockTicks*(SP_TICK_MS*.001f)-elapsed;
    if (p->period > 0) {
        float t = Weight(left,p->decay);
        float angle = t*t*(3-2*t)*atanf(p->kick)*(180/M_PI);
        float phase = elapsed*(2*M_PI)/p->period;
        angles[0] += angle*sinf(phase);
        angles[1] += angle*cosf(phase);
    }
    return 4*Weight(elapsed+SP_TICK_MS*.001f,p->blend)*Weight(left,p->fade);
}

float SpShockSensitivity(const SpPresentation *data)
{
    if (!data->shock) return 1;
    const ShockProfile *p = profiles+data->shock-1;
    float left = (data->shockTicks-(host->state.tick-data->shockStart))*(SP_TICK_MS*.001f);
    return p->mouse ? 1+(p->scale-1)*Weight(left,p->mouseFade) : 1;
}
