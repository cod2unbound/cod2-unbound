#include "probe.h"
#include "calls_sound.h"
#include "vehicle_view.h"

extern snd_alias_t *Com_PickSoundAlias(const char *);
extern int SND_PlayBlendedSoundAliases(const snd_alias_t *, const snd_alias_t *, float, int,
                                        const float *, int, snd_alias_system_t);

/* A spatial loop must be submitted every mixer frame, even when its
   interpolation value has not changed since the preceding script tick. */
int CallsMix(const SpMission *mission)
{
    for (int i = 0; i < SP_BLENDS; ++i) {
        const SpBlend *item = mission->display.blends+i;
        SpEntity *e = SpResolve(mission->world->host,item->source);
        if (!e) continue;
        const snd_alias_t *a = Com_PickSoundAlias(item->low);
        const snd_alias_t *b = Com_PickSoundAlias(item->high);
        if (!SpCompatibleLoops(a,b) || !(a->flags & 1)) {
            fprintf(stderr,"Incompatible campaign loops %s and %s\n",item->low,item->high);
            return 0;
        }
        SND_PlayBlendedSoundAliases(a,b,item->amount,item->source.slot,e->pose.origin,0,SASYS_CGAME);
    }
    return 1;
}
