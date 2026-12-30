/* Explicit two-argument shoot calls in vehicle sequences are independent
   of autonomous enemy selection. Use the equipped weapon and its muzzle. */
#include "probe.h"
#include "mission.h"
#include "actor_vm.h"

extern float Scr_GetFloat(unsigned);
extern void Scr_GetVector(unsigned,float *);
typedef struct { float damage, minimum, near, far, spread; } Shot;
static Shot shots[SP_WEAPONS];

int CallsShotData(const char *line)
{
    if (strncmp(line,"ballistics ",11)) return 0;
    char name[48];
    Shot s;
    if (sscanf(line+11,"%47s %f %f %f %f %f",name,&s.damage,&s.minimum,&s.near,&s.far,&s.spread) != 6 ||
        !(s.damage >= 0 && s.damage <= 65535 && s.minimum >= 0 && s.minimum <= 65535 &&
          s.near >= 0 && s.far >= 0 && s.spread >= 0 && isfinite(s.near+s.far+s.spread)))
        Failure("ballistics",0);
    int index = MissionShotIndex(name);
    if (!index) Failure("shot-weapon",0);
    shots[index] = s;
    return 1;
}

static void Fire(SpMission *m, SpLineTrace trace, const Shot *s, SpId shooter,
                 const float *from, const float *target)
{
    SpRayHit hit = trace(m->world,from,target,shooter);
    SpTraceSoldiers(&hit,from,target,shooter);
    SpBulletPass(shooter,from,target,hit.fraction);
    float point[3];
    for (int i = 0; i < 3; ++i) point[i] = from[i]+(target[i]-from[i])*hit.fraction;
    CallsAddTracer(from,point);
    if (!hit.surface.generation) return;
    float distance = sqrtf(NavDistance2(from,point));
    float t = s->far > s->near ? fmaxf(0,fminf(1,(distance-s->near)/(s->far-s->near))) : 0;
    int amount = (int)(s->damage+(s->minimum-s->damage)*t);
    if (amount > 0) ActorVMImpact(hit.surface,shooter,amount,(int)(s-shots),from,point);
}

extern const char *Scr_GetString(unsigned);

void CallsMagicBullet(SpMission *m, SpLineTrace trace)
{
    int index = MissionShotIndex(Scr_GetString(0));
    if (!index || !trace) Stop("function magicbullet-weapon");
    float from[3], to[3];
    Scr_GetVector(1,from);
    Scr_GetVector(2,to);
    /* Scripts sometimes fire from inside a standing actor. Exclude
       only the hull containing the muzzle, never a body downrange. */
    SpRayHit origin = {.fraction=1};
    SpTraceSoldiers(&origin,from,from,(SpId){0});
    Fire(m,trace,shots+index,origin.surface,from,to);
}

void CallsAimedShot(SpMission *m, SpCastMember *a, int index, SpLineTrace trace, int stable)
{
    float scale = Scr_GetFloat(0), target[3], muzzle[4][3];
    SpHost *h = m->world->host;
    SpEntity *e = SpResolve(h,a->id);
    if (!trace || !e || !CallsTag(e,a,a->body,"tag_flash",muzzle))
        Stop("method shoot-muzzle");
    Scr_GetVector(1,target);
    const Shot *s = shots+index;
    if (!(scale >= 0 && isfinite(scale))) Failure("shot-scale",a->id.slot);
    float *from = muzzle[3], d[3], len2 = 0;
    for (int i = 0; i < 3; ++i) {
        d[i] = target[i]-from[i];
        len2 += d[i]*d[i];
    }
    if (!len2) return;
    /* A steady rocket still has to clear the muzzle and hit its target. */
    if (stable) {
        Fire(m,trace,s,a->id,from,target);
        return;
    }
    float length = sqrtf(len2);
    /* Use the host seed and clock for repeatable dispersion without
       consuming random numbers from the mission script. */
    unsigned seed = (h->state.seed ^ a->id.generation ^ h->state.tick)*1664525u+1013904223u;
    float azimuth = (seed & 65535)*(2*M_PI/65536);
    float radius = length*tanf(fminf(45,s->spread/fmaxf(.01f,scale))*(M_PI/180))*sqrtf((seed>>16)/65536.f);
    float horizontal = hypotf(d[0],d[1]);
    float x = horizontal ? d[0]/horizontal : 1, y = horizontal ? d[1]/horizontal : 0;
    target[0] -= radius*(y*cosf(azimuth)+x*d[2]/length*sinf(azimuth));
    target[1] += radius*(x*cosf(azimuth)-y*d[2]/length*sinf(azimuth));
    target[2] += radius*horizontal/length*sinf(azimuth);
    Fire(m,trace,s,a->id,from,target);
}
