/* Offline equivalent of FX_GetServerVisibility. Each blocksSight
   particle group contributes a time-varying volume at its emitter. */
#include "probe.h"
#include "mission.h"
#include "actor_vm.h"
extern int Scr_GetInt(unsigned);
extern void Scr_AddBool(int);
#include <strings.h>

extern void Scr_GetVector(unsigned, float *), Scr_AddFloat(float);
typedef struct {
    char name[128];
    float delay, life, radius[17], opacity[17];
} SightProfile;
static SightProfile profiles[256];
static unsigned count;
static unsigned *emitted;
static const SpEffect *effects;
static const Asset *assets;
static const char *sightNames[SP_MISSION_ASSETS];
static SpWorld *scene;

void CallsSightStart(SpWorld *w, unsigned *n, const SpEffect *fx, const Asset *library)
{
    scene = w;
    emitted = n;
    effects = fx;
    assets = library;
    memset(sightNames,0,sizeof(sightNames));
}

int CallsSightData(const char *line)
{
    if (strncmp(line,"sight ",6)) return 0;
    if (count == 256) Failure("sight-count",count);
    SightProfile *s = profiles+count++;
    if (sscanf(line+6,"%127[a-z0-9_/-] %f %f",s->name,&s->delay,&s->life) != 3 ||
        !(s->delay >= 0 && s->life > 0 && isfinite(s->delay+s->life))) Failure("sight-profile",count);
    char row[128];
    for (int i = 0; i <= 16; ++i)
        if (!fgets(row,sizeof(row),stdin) || sscanf(row,"%f %f",s->radius+i,s->opacity+i) != 2 ||
            !isfinite(s->radius[i]) || !isfinite(s->opacity[i])) Failure("sight-curve",i);
    return 1;
}

/* Weapon files and loadfx can name an asset by path or by stem. */
const char *CallsSightName(const char *name)
{
    if (!name || !*name) return NULL;
    if (*name == '/') ++name;
    if (!strncasecmp(name,"fx/",3)) name += 3;
    size_t n = strlen(name);
    if (n >= 4 && !strcasecmp(name+n-4,".efx")) n -= 4;
    for (unsigned i = 0; i < count; ++i)
        if (strlen(profiles[i].name) == n && !strncasecmp(name,profiles[i].name,n))
            return profiles[i].name;
    return NULL;
}

static float Transmission(const float *a, const float *delta, float length2,
                          const float *origin, const char *name, float age)
{
    float dot = 0, distance2 = 0;
    for (int i = 0; i < 3; ++i) dot += (origin[i]-a[i])*delta[i];
    float t = dot/length2;
    if (t < 0 || t > 1) return 1;
    for (int i = 0; i < 3; ++i) {
        float d = origin[i]-a[i]-t*delta[i];
        distance2 += d*d;
    }
    float result = 1;
    for (unsigned i = 0; i < count; ++i) {
        const SightProfile *s = profiles+i;
        float phase = (age-s->delay)*16/s->life;
        if (!(phase >= 0 && phase < 16) || strcasecmp(s->name,name)) continue;
        int n = (int)phase;
        float f = phase-n;
        float r = s->radius[n]*(1-f)+s->radius[n+1]*f;
        if (r <= 0 || distance2 >= r*r) continue;
        float alpha = s->opacity[n]*(1-f)+s->opacity[n+1]*f;
        result *= 1-fminf(1,fmaxf(0,alpha));
    }
    return result;
}

float SpVisibility(const float *a, const float *b)
{
    float delta[3], len2 = 0, result = 1;
    for (int i = 0; i < 3; ++i) {
        delta[i] = b[i]-a[i];
        len2 += delta[i]*delta[i];
    }
    if (len2 >= 80*80) {
        unsigned tick = scene->host->state.tick;
        for (unsigned i = 0; i < *emitted && i < 2048; ++i) {
            const SpEffect *fx = effects+i;
            unsigned index = fx->resource-1;
            /* Resource names are immutable for this mission. Most
               effects have no sight profile, even in a full ring. */
            if (!sightNames[index]) {
                const char *name = CallsSightName(assets[index].name);
                sightNames[index] = name ? name : "";
            }
            if (!*sightNames[index]) continue;
            float age = (tick-fx->tick)*(float)SP_TICK_MS;
            result *= Transmission(a,delta,len2,fx->vectors[0],sightNames[index],age);
        }
    }
    return result;
}

void CallsSight(void)
{
    float a[3], b[3];
    Scr_GetVector(0,a);
    Scr_GetVector(1,b);
    Scr_AddFloat(SpVisibility(a,b));
}

static SpMaskedLine masked;
SpMaskedLine CallsMaskedLine(void) { return masked; }
void SpSetMaskedLine(SpMaskedLine fn) { masked = fn; }

static void Passed(int sight)
{
    if (!masked) Stop("function tracepassed-no-map");
    float a[3], b[3];
    Scr_GetVector(0,a);
    Scr_GetVector(1,b);
    int characters = Scr_GetInt(2);
    SpId ignore = MissionTraceIgnore();
    int mask = (sight ? 0x00801803 : 0x00802831) | (characters ? 0x02000000 : 0);
    SpRayHit hit = masked(scene,a,b,ignore,mask);
    if (characters) SpTraceSoldiers(&hit,a,b,ignore);
    Scr_AddBool(hit.fraction >= 1 && (!sight || SpVisibility(a,b) >= .2f));
}

void CallsSightPassed(void) { Passed(1); }
void CallsBulletPassed(void) { Passed(0); }
